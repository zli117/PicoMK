#include "keyscan.h"

#include <stdio.h>

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "FreeRTOS.h"
#include "hardware/gpio.h"
#include "hardware/timer.h"
#include "layout.h"
#include "pico/stdlib.h"
#include "runner.h"
#include "semphr.h"
#include "tusb.h"
#include "utils.h"

#if PICO_RP2350 && !CONFIG_SCAN_ACTIVE_LOW
#error "RP2350-E9: inputs with internal pull-downs can latch high. Set CONFIG_SCAN_ACTIVE_LOW 1 and write G(row, col) for COL2ROW diodes."
#endif

void KeyScan::SetMouseButtonState(uint8_t mouse_key, bool is_pressed) {
  for (auto output : *mouse_output_) {
    if (is_pressed) {
      output->MouseKeycode(mouse_key);
    }
  }
}

void KeyScan::RGBControl(RgbAction action) {
  for (auto& led : *led_output_) {
    switch (action) {
      case RGB_ACT_TOGGLE:
        led->Toggle();
        break;
      case RGB_ACT_MODE_NEXT:
        led->NextAnimation();
        break;
      case RGB_ACT_MODE_PREV:
        led->PreviousAnimation();
        break;
      case RGB_ACT_HUE_UP:
        led->IncreaseHue();
        break;
      case RGB_ACT_HUE_DOWN:
        led->DecreaseHue();
        break;
      case RGB_ACT_SAT_UP:
        led->IncreaseSaturation();
        break;
      case RGB_ACT_SAT_DOWN:
        led->DecreaseSaturation();
        break;
      case RGB_ACT_VAL_UP:
        led->IncreaseBrightness();
        break;
      case RGB_ACT_VAL_DOWN:
        led->DecreaseBrightness();
        break;
    }
  }
}

void KeyScan::ConfigUp() { config_modifier_->Up(); }

void KeyScan::ConfigDown() { config_modifier_->Down(); }

void KeyScan::ConfigSelect() { config_modifier_->Select(); }

void KeyScan::InputLoopStart() { LayerChanged(); }

void KeyScan::InputTick() {
  const std::vector<uint8_t> active_layers = GetActiveLayers();
  tick_keycodes_.clear();
  tap_emit_.clear();

  for (size_t i = 0; i < GetTotalScans(); ++i) {
    const uint8_t source_pin = GetSourceGPIO(i);
    if (IsSourceChange(i)) {
#if CONFIG_SCAN_ACTIVE_LOW
      // Only source is the output, driven low. Others are all input with pull
      // up.
      for (size_t j = 0; j < GetTotalNumGPIOs(); ++j) {
        const uint8_t sink_pin = GetGPIOPin(j);
        if (sink_pin == source_pin) {
          continue;
        }
        gpio_set_dir(sink_pin, false);
        gpio_pull_up(sink_pin);
      }
      gpio_set_dir(source_pin, true);
      gpio_put(source_pin, false);
#else
      // Only source is the output. Others are all input with pull down.
      for (size_t j = 0; j < GetTotalNumGPIOs(); ++j) {
        const uint8_t sink_pin = GetGPIOPin(j);
        if (sink_pin == source_pin) {
          continue;
        }
        gpio_set_dir(sink_pin, false);
        gpio_pull_down(sink_pin);
      }
      gpio_set_dir(source_pin, true);
      gpio_put(source_pin, true);
#endif
      SinkGPIODelay();
    }

    DebounceTimer& d_timer = debounce_timer_[i];

#if CONFIG_SCAN_ACTIVE_LOW
    const bool pressed = !gpio_get(GetSinkGPIO(i));
#else
    const bool pressed = gpio_get(GetSinkGPIO(i));
#endif

    bool key_event = false;
    if (pressed != d_timer.pressed) {
      d_timer.tick_count += CONFIG_SCAN_TICKS;
      if (d_timer.tick_count >= CONFIG_DEBOUNCE_TICKS) {
        d_timer.pressed = !d_timer.pressed;
        d_timer.tick_count = 0;
        key_event = true;
      }
    }

    // A pressed key keeps the keycode it had at the press edge, so that a layer
    // change can't leave it stuck. The release edge is the one tick where the
    // key is no longer pressed but still has its keycode.
    Keycode kc;
    if (d_timer.pressed) {
      if (!has_held_kc_[i]) {
        held_kc_[i] = ResolveKeycode(active_layers, i);
        has_held_kc_[i] = true;
      }
      kc = held_kc_[i];
    } else if (has_held_kc_[i]) {
      kc = held_kc_[i];
      has_held_kc_[i] = false;
    } else {
      kc = ResolveKeycode(active_layers, i);
    }

    if (kc.is_custom) {
      auto* handler =
          HandlerRegistry::RegisteredHandlerFactory(kc.keycode, this);
      if (handler != NULL) {
        handler->ProcessKeyState(kc, d_timer.pressed, i);
        if (key_event) {
          handler->ProcessKeyEvent(kc, d_timer.pressed, i);
        }
      } else {
        LOG_WARNING("Custom Keycode (%d) missing handler", kc.keycode);
      }
    } else if (d_timer.pressed) {
      const bool held_back =
          key_event ? tap_hold_.FilterPress(i) : tap_hold_.IsHeldBack(i);
      if (!held_back) {
        AppendKey(kc);
      }
    } else if (key_event) {
      tap_hold_.FilterRelease(i, kc);
    }
  }

  tap_hold_.EndTick(&tap_emit_);
  for (const Keycode& kc : tap_emit_) {
    AppendKey(kc);
  }

  NotifyOutput(tick_keycodes_);
}

Keycode KeyScan::ResolveKeycode(const std::vector<uint8_t>& active_layers,
                                size_t scan_idx) const {
  for (uint8_t l : active_layers) {
    const Keycode layer_kc = GetKeycodeAtLayer(l, scan_idx);
    if (layer_kc.is_custom || layer_kc.keycode != HID_KEY_NONE) {
      return layer_kc;
    }
  }
  return Keycode{0};
}

void KeyScan::AppendKey(const Keycode& kc) {
  if (!kc.is_custom && kc.custom_info != 0) {
    const uint8_t first_mod =
        HID_KEY_CONTROL_LEFT + ((kc.custom_info & IMOD_RIGHT) ? 4 : 0);
    for (uint8_t bit = 0; bit < 4; ++bit) {
      if (kc.custom_info & (1 << bit)) {
        tick_keycodes_.push_back(static_cast<uint8_t>(first_mod + bit));
      }
    }
  }
  tick_keycodes_.push_back(kc.keycode);
}

void KeyScan::SetConfigMode(bool is_config_mode) {
  is_config_mode_ = is_config_mode;
}

status KeyScan::RegisterCustomKeycodeHandler(
    uint8_t keycode, bool overridable, CustomKeycodeHandlerCreator creator) {
  return HandlerRegistry::RegisterHandler(keycode, overridable, creator);
}

KeyScan::KeyScan() : is_config_mode_(false) {
  for (size_t i = 0; i < GetTotalNumGPIOs(); ++i) {
    gpio_init(GetGPIOPin(i));
  }

  debounce_timer_.resize(GetTotalScans());
  held_kc_.resize(GetTotalScans());
  has_held_kc_.resize(GetTotalScans());
  tap_hold_.Resize(GetTotalScans());
  // Enough for the six key rollover plus modifiers. The report only grows past
  // it when more keys are pressed.
  tick_keycodes_.reserve(16);
  tap_emit_.reserve(4);

  active_layers_.resize(GetKeyboardNumLayers());
  active_layers_[0] = true;
}

Status KeyScan::SetLayerStatus(uint8_t layer, bool active) {
  if (layer >= active_layers_.size()) {
    return ERROR;
  }
  if (layer == 0) {
    return OK;
  }
  if (active_layers_[layer] == active) {
    return OK;
  }
  active_layers_[layer] = active;
#ifdef CONFIG_TRI_LAYER_ADJUST
  // Same as QMK's update_tri_layer_state: ADJUST is active exactly when LOWER
  // and RAISE both are.
  if (layer == CONFIG_TRI_LAYER_LOWER || layer == CONFIG_TRI_LAYER_RAISE) {
    active_layers_[CONFIG_TRI_LAYER_ADJUST] =
        active_layers_[CONFIG_TRI_LAYER_LOWER] &&
        active_layers_[CONFIG_TRI_LAYER_RAISE];
  }
#endif
  LayerChanged();
  return OK;
}

Status KeyScan::ToggleLayerStatus(uint8_t layer) {
  return SetLayerStatus(layer, !active_layers_[layer]);
}

std::vector<uint8_t> KeyScan::GetActiveLayers() {
  std::vector<uint8_t> output;
  for (int16_t i = active_layers_.size() - 1; i >= 0; --i) {
    if (active_layers_[i]) {
      output.push_back(i);
    }
  }
  return output;
}

void KeyScan::SinkGPIODelay() { busy_wait_us_32(CONFIG_GPIO_SINK_DELAY_US); }

KeyScan::HandlerRegistry* KeyScan::HandlerRegistry::GetRegistry() {
  static HandlerRegistry instance;
  return &instance;
}

status KeyScan::HandlerRegistry::RegisterHandler(
    uint8_t keycode, bool overridable, CustomKeycodeHandlerCreator creator) {
  HandlerRegistry* instance = GetRegistry();
  auto it = instance->custom_handlers_.find(keycode);
  if (it != instance->custom_handlers_.end()) {
    // Not overridable
    if (!it->second.first) {
      return ERROR;
    }
  }
  instance->custom_handlers_.insert(
      {keycode, std::make_pair(overridable, creator)});
  return OK;
}

CustomKeycodeHandler* KeyScan::HandlerRegistry::RegisteredHandlerFactory(
    uint8_t keycode, KeyScan* outer) {
  HandlerRegistry* instance = GetRegistry();
  auto it = instance->handler_singletons_.find(keycode);
  if (it != instance->handler_singletons_.end()) {
    return it->second;
  } else {
    auto creator_it = instance->custom_handlers_.find(keycode);
    if (creator_it == instance->custom_handlers_.end()) {
      return NULL;
    }
    auto* handler = creator_it->second.second();
    handler->SetKeyScan(outer);
    instance->handler_singletons_[keycode] = handler;
    return handler;
  }
}

void KeyScan::NotifyOutput(const std::vector<uint8_t>& pressed_keycode) {
  for (auto output : *keyboard_output_) {
    output->SendKeycode(pressed_keycode);
  }
}

void KeyScan::LayerChanged() {
  for (auto output : *keyboard_output_) {
    output->ChangeActiveLayers(active_layers_);
  }
}

Status RegisterKeyscan(uint8_t tag) {
  return DeviceRegistry::RegisterInputDevice(
      tag, []() { return std::shared_ptr<KeyScan>(new KeyScan()); });
}
