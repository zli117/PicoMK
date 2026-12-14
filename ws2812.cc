#include "ws2812.h"

#include <iterator>
#include <vector>

#include "FreeRTOS.h"
#include "configuration.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/timer.h"
#include "pico/rand.h"
#include "semphr.h"
#include "utils.h"
#include "ws2812.pio.h"

WS2812::WS2812(uint8_t pin, uint8_t num_pixels, float max_brightness, PIO pio,
               uint8_t state_machine, bool default_enabled,
               Mode default_mode)
    : pin_(pin),
      pio_(pio),
      sm_(state_machine),
      max_brightness_(max_brightness > 1 ? 1 : max_brightness),
      default_enabled_(default_enabled),
      default_mode_(default_mode),
      brightness_(0.25 < max_brightness ? 0.25 : max_brightness),
      mode_(default_mode),
      // Draw once at boot so that a disabled strip is blanked.
      redraw_(true),
      enabled_(default_enabled),
      buffer_changed_(false),
      active_buffer_(0),
      tick_divider_(0),
      counter_(0),
      double_buffer_(2, std::vector<uint32_t>(num_pixels)),
      rotate_idx_(0),
      breath_scalar_(1.0),
      breath_scalar_delta_(-0.02),
      suspend_(false),
      hue_(0),
      sat_(255) {
  semaphore_ = xSemaphoreCreateBinary();
  xSemaphoreGive(semaphore_);

  // Seed the random number generator (note we only need good enough
  // randomness. Not anything for key generation).
  srand(get_rand_32());

  // Initialize PIO. Claim the state machine so that other PIO users, like the
  // CYW43 driver, can't pick it.
  pio_sm_claim(pio, sm_);
  const uint32_t offset = pio_add_program(pio, &ws2812_program);
  ws2812_program_init(pio, sm_, offset, pin, 800000, false);

  // Fill random buffer
  random_buffer_.reserve(NumPixels());
  for (size_t i = 0; i < NumPixels(); ++i) {
    random_buffer_.push_back(rand() % 0x00ffffff);
  }
}

void WS2812::OutputTick() {
  const uint64_t start_time = time_us_64();

  Mode mode;
  bool enabled;
  float brightness;
  uint8_t hue;
  uint8_t sat;
  {
    LockSemaphore lock(semaphore_);
    enabled = enabled_ && !suspend_;
    if (!enabled && !redraw_) {
      return;
    }
    if (!redraw_) {
      return;
    }
    if (counter_++ < tick_divider_) {
      return;
    }
    counter_ = 0;
    mode = mode_;
    brightness = brightness_;
    hue = hue_;
    sat = sat_;
    redraw_ = false;
  }

  if (!enabled) {
    for (size_t i = 0; i < NumPixels(); ++i) {
      PutPixel(0);
    }
    return;
  }

  switch (mode) {
    case SET_PIXEL: {
      std::vector<uint32_t> copy;
      copy.reserve(NumPixels());
      {
        LockSemaphore lock(semaphore_);
        std::copy(double_buffer_[active_buffer_].begin(),
                  double_buffer_[active_buffer_].end(), copy.begin());
      }
      for (const uint32_t pixel : copy) {
        PutPixel(RescaleByBrightness(brightness, pixel));
      }
      break;
    }
    case BREATH:
      BreathAnimation(brightness);
      break;
    case ROTATE:
      RotateAnimation(brightness);
      break;
    case SOLID:
      SolidAnimation(brightness, hue, sat);
      break;
  }

  const uint64_t end_time = time_us_64();
  LOG_DEBUG("LED write time: %d us", end_time - start_time);
}

void WS2812::StartOfInputTick() {
  LockSemaphore lock(semaphore_);
  // SOLID only needs a redraw when something changed.
  if ((mode_ == BREATH || mode_ == ROTATE) && enabled_ && !suspend_) {
    redraw_ = true;
  }
}

void WS2812::FinalizeInputTickOutput() {
  LockSemaphore lock(semaphore_);
  if (mode_ == SET_PIXEL && buffer_changed_ && enabled_ && !suspend_) {
    active_buffer_ = (active_buffer_ + 1) % 2;
    redraw_ = true;
  }
}

void WS2812::IncreaseBrightness() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  brightness_ += 0.05;
  if (brightness_ > max_brightness_) {
    brightness_ = max_brightness_;
  }
  redraw_ = true;
}

void WS2812::DecreaseBrightness() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  brightness_ -= 0.05;
  if (brightness_ < 0) {
    brightness_ = 0;
  }
  redraw_ = true;
}

void WS2812::IncreaseAnimationSpeed() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  if (tick_divider_ != 1) {
    tick_divider_ -= 1;
  }
  redraw_ = true;
}

void WS2812::DecreaseAnimationSpeed() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  if (tick_divider_ != 0xff) {
    tick_divider_ += 1;
  }
  redraw_ = true;
}

void WS2812::Toggle() {
  LockSemaphore lock(semaphore_);
  enabled_ = !enabled_;
  redraw_ = true;
}

void WS2812::NextAnimation() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  StepAnimation(1);
  redraw_ = true;
}

void WS2812::PreviousAnimation() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  StepAnimation(-1);
  redraw_ = true;
}

void WS2812::IncreaseHue() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  // The hue is a circle, so it wraps around.
  hue_ += kHueStep;
  redraw_ = true;
}

void WS2812::DecreaseHue() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  hue_ -= kHueStep;
  redraw_ = true;
}

void WS2812::IncreaseSaturation() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  sat_ = sat_ > 255 - kSatStep ? 255 : sat_ + kSatStep;
  redraw_ = true;
}

void WS2812::DecreaseSaturation() {
  LockSemaphore lock(semaphore_);
  if (!enabled_) {
    return;
  }
  sat_ = sat_ < kSatStep ? 0 : sat_ - kSatStep;
  redraw_ = true;
}

void WS2812::SetFixedColor(uint8_t w, uint8_t r, uint8_t g, uint8_t b) {
  {
    LockSemaphore lock(semaphore_);
    if (!enabled_) {
      return;
    }
  }
  if (mode_ != SET_PIXEL) {
    return;
  }
  const uint32_t color = CombineColors(r, g, b);
  auto& buffer = double_buffer_[(active_buffer_ + 1) % 2];
  std::fill(buffer.begin(), buffer.end(), color);
  buffer_changed_ = true;
}

void WS2812::SetPixel(size_t idx, uint8_t w, uint8_t r, uint8_t g, uint8_t b) {
  {
    LockSemaphore lock(semaphore_);
    if (!enabled_) {
      return;
    }
  }
  if (mode_ != SET_PIXEL || idx >= NumPixels()) {
    return;
  }
  auto& buffer = double_buffer_[(active_buffer_ + 1) % 2];
  buffer[idx] = CombineColors(r, g, b);
  buffer_changed_ = true;
}

void WS2812::OnUpdateConfig(const Config* config) {
  LockSemaphore lock(semaphore_);
  if (config->GetType() != Config::OBJECT) {
    LOG_ERROR("Root config has to be an object.");
    return;
  }
  const auto& root_map = *((ConfigObject*)config)->GetMembers();
  auto it = root_map.find("brightness");
  if (it == root_map.end()) {
    LOG_ERROR("Can't find `brightness` in config");
    return;
  }
  if (it->second->GetType() != Config::FLOAT) {
    LOG_ERROR("`brightness` invalid type");
    return;
  }
  brightness_ = ((ConfigFloat*)it->second.get())->GetValue();

  it = root_map.find("tick_dividier");
  if (it == root_map.end()) {
    LOG_ERROR("Can't find `tick_dividier` in config");
    return;
  }
  if (it->second->GetType() != Config::INTEGER) {
    LOG_ERROR("`tick_dividier` invalid type");
    return;
  }
  tick_divider_ = ((ConfigInt*)it->second.get())->GetValue();
  counter_ = 0;

  it = root_map.find("enabled");
  if (it == root_map.end()) {
    LOG_ERROR("Can't find `enabled` in config");
    return;
  }
  if (it->second->GetType() != Config::INTEGER) {
    LOG_ERROR("`enabled` invalid type");
    return;
  }
  enabled_ = ((ConfigInt*)it->second.get())->GetValue();

  it = root_map.find("animation");
  if (it == root_map.end()) {
    LOG_ERROR("Can't find `animation` in config");
    return;
  }
  if (it->second->GetType() != Config::INTEGER) {
    LOG_ERROR("`animation` invalid type");
    return;
  }
  mode_ = (Mode)(((ConfigInt*)it->second.get())->GetValue());
}

void WS2812::SetConfigMode(bool is_config_mode) {
  LockSemaphore lock(semaphore_);
  redraw_ = true;
}

std::pair<std::string, std::shared_ptr<Config>> WS2812::CreateDefaultConfig() {
  auto config = CONFIG_OBJECT(
      CONFIG_OBJECT_ELEM("brightness",
                         CONFIG_FLOAT(0.25, 0.0, max_brightness_, 0.02)),
      CONFIG_OBJECT_ELEM("tick_dividier", CONFIG_INT(10, 1, 250)),
      CONFIG_OBJECT_ELEM("enabled",
                         CONFIG_INT(default_enabled_ ? 1 : 0, 0, 1)),
      CONFIG_OBJECT_ELEM("animation", CONFIG_INT(default_mode_, 0, TOTAL - 1)));
  return {"WS2812 LED", config};
}

void WS2812::SuspendEvent(bool is_suspend) {
  LockSemaphore lock(semaphore_);
  suspend_ = is_suspend;
  redraw_ = true;
}

uint32_t WS2812::RescaleByBrightness(float brightness, uint32_t pixel) {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  SeparateColors(pixel, &r, &g, &b);
  return CombineColors((uint8_t)(r * brightness), (uint8_t)(g * brightness),
                       (uint8_t)(b * brightness));
}

uint32_t WS2812::CombineColors(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint32_t)(r) << 8) | ((uint32_t)(g) << 16) | (uint32_t)(b);
}

void WS2812::SeparateColors(uint32_t pixel, uint8_t* r, uint8_t* g,
                            uint8_t* b) {
  *r = (uint8_t)((pixel >> 8) & 0xff);
  *g = (uint8_t)((pixel >> 16) & 0xff);
  *b = (uint8_t)(pixel & 0xff);
}

void WS2812::PutPixel(uint32_t pixel) {
  pio_sm_put_blocking(pio_, sm_, pixel << 8u);
}

uint32_t WS2812::HsvToRgb(uint8_t hue, uint8_t sat, uint8_t val) {
  if (sat == 0) {
    return CombineColors(val, val, val);
  }
  // Six hue regions of 43 steps each.
  const uint8_t region = hue / 43;
  const uint8_t remainder = (hue - region * 43) * 6;
  const uint8_t p = (val * (255 - sat)) >> 8;
  const uint8_t q = (val * (255 - ((sat * remainder) >> 8))) >> 8;
  const uint8_t t = (val * (255 - ((sat * (255 - remainder)) >> 8))) >> 8;
  switch (region) {
    case 0:
      return CombineColors(val, t, p);
    case 1:
      return CombineColors(q, val, p);
    case 2:
      return CombineColors(p, val, t);
    case 3:
      return CombineColors(p, q, val);
    case 4:
      return CombineColors(t, p, val);
    default:
      return CombineColors(val, p, q);
  }
}

void WS2812::StepAnimation(int step) {
  // The animations the keys cycle through. Other modes, like SET_PIXEL, join
  // the cycle at its start (going forward) or its end (going backward).
  static constexpr Mode kCycle[] = {BREATH, ROTATE, SOLID};
  constexpr int kLen = std::size(kCycle);
  int idx = step > 0 ? kLen - 1 : 0;
  for (int i = 0; i < kLen; ++i) {
    if (kCycle[i] == mode_) {
      idx = i;
    }
  }
  mode_ = kCycle[(idx + step + kLen) % kLen];
}

void WS2812::BreathAnimation(float brightness) {
  const float new_brightness = brightness * breath_scalar_;
  for (size_t i = 0; i < NumPixels(); ++i) {
    PutPixel(RescaleByBrightness(new_brightness, random_buffer_[i]));
  }
  if (breath_scalar_delta_ < 0) {
    if (breath_scalar_ <= 0.2) {
      breath_scalar_delta_ *= -1;
    }
  } else {
    if (breath_scalar_ >= 0.96) {
      breath_scalar_delta_ *= -1;
    }
  }
  breath_scalar_ += breath_scalar_delta_;
}

void WS2812::SolidAnimation(float brightness, uint8_t hue, uint8_t sat) {
  const uint32_t pixel =
      RescaleByBrightness(brightness, HsvToRgb(hue, sat, 255));
  for (size_t i = 0; i < NumPixels(); ++i) {
    PutPixel(pixel);
  }
}

void WS2812::RotateAnimation(float brightness) {
  for (size_t i = 0; i < random_buffer_.size(); ++i) {
    PutPixel(RescaleByBrightness(
        brightness, random_buffer_[(i + rotate_idx_) % random_buffer_.size()]));
  }
  rotate_idx_ = (rotate_idx_ + 1) % random_buffer_.size();
}

Status RegisterWS2812(uint8_t tag, uint8_t pin, uint8_t num_pixels,
                      float max_brightness, PIO pio, uint8_t state_machine,
                      bool default_enabled, WS2812::Mode default_mode) {
  DeviceRegistry::RegisterLEDOutputDevice(tag, /*slow=*/false, [=]() {
    return std::make_shared<WS2812>(pin, num_pixels, max_brightness, pio,
                                    state_machine, default_enabled,
                                    default_mode);
  });
  return OK;
}
