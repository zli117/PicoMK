// Derived from the WS2812 example in pico-example

#ifndef WH2812_H_
#define WH2812_H_

#include <vector>

#include "FreeRTOS.h"
#include "base.h"
#include "configuration.h"
#include "hardware/pio.h"
#include "semphr.h"
#include "utils.h"

class WS2812 : public LEDOutputDevice {
 public:
  // SOLID is last so that the saved config values stay valid.
  enum Mode { SET_PIXEL = 0, BREATH, ROTATE, SOLID, TOTAL };

  WS2812(uint8_t pin, uint8_t num_pixels, float max_brightness, PIO pio,
         uint8_t state_machine, bool default_enabled = true,
         Mode default_mode = BREATH);

  void OutputTick() override;

  void StartOfInputTick() override;
  void FinalizeInputTickOutput() override;

  void IncreaseBrightness() override;
  void DecreaseBrightness() override;
  void IncreaseAnimationSpeed() override;
  void DecreaseAnimationSpeed() override;
  void Toggle() override;
  void NextAnimation() override;
  void PreviousAnimation() override;
  void IncreaseHue() override;
  void DecreaseHue() override;
  void IncreaseSaturation() override;
  void DecreaseSaturation() override;
  size_t NumPixels() const override { return double_buffer_[0].size(); }
  void SetFixedColor(uint8_t w, uint8_t r, uint8_t g, uint8_t b) override;
  void SetPixel(size_t idx, uint8_t w, uint8_t r, uint8_t g,
                uint8_t b) override;

  void OnUpdateConfig(const Config* config) override;
  void SetConfigMode(bool is_config_mode) override;
  std::pair<std::string, std::shared_ptr<Config>> CreateDefaultConfig()
      override;

  void SetLedStatus(LEDIndicators indicators) override {}

  void SuspendEvent(bool is_suspend) override;

 protected:
  uint32_t RescaleByBrightness(float brightness, uint32_t pixel);
  uint32_t CombineColors(uint8_t r, uint8_t g, uint8_t b);
  void SeparateColors(uint32_t pixel, uint8_t* r, uint8_t* g, uint8_t* b);
  void PutPixel(uint32_t pixel);

  // How much one key press changes the hue and the saturation. Same as QMK's
  // hue_steps and sat_steps.
  static constexpr uint8_t kHueStep = 16;
  static constexpr uint8_t kSatStep = 16;

  // Hue, saturation and value are all in [0, 255].
  uint32_t HsvToRgb(uint8_t hue, uint8_t sat, uint8_t val);
  // Moves to the next (step > 0) or previous animation of the cycle that the
  // animation keys go through. Call with the semaphore held.
  void StepAnimation(int step);

  void BreathAnimation(float brightness);
  void RotateAnimation(float brightness);
  void SolidAnimation(float brightness, uint8_t hue, uint8_t sat);

  const uint8_t pin_;
  const PIO pio_;
  const uint8_t sm_;
  const float max_brightness_;
  const bool default_enabled_;
  const Mode default_mode_;
  float brightness_;
  Mode mode_;
  bool redraw_;
  bool enabled_;
  bool buffer_changed_;
  uint8_t active_buffer_;
  uint8_t tick_divider_;
  uint8_t counter_;
  std::vector<std::vector<uint32_t>> double_buffer_;
  std::vector<uint32_t> random_buffer_;
  uint8_t rotate_idx_;
  float breath_scalar_;
  float breath_scalar_delta_;
  bool suspend_;
  // The colour of SOLID.
  uint8_t hue_;
  uint8_t sat_;

  SemaphoreHandle_t semaphore_;
};

Status RegisterWS2812(uint8_t tag, uint8_t pin, uint8_t num_pixels,
                      float max_brightness = 0.5, PIO pio = pio0,
                      uint8_t state_machine = 0, bool default_enabled = true,
                      WS2812::Mode default_mode = WS2812::BREATH);

#endif /* WH2812_H_ */
