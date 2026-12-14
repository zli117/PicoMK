#ifndef LAYOUT_H_
#define LAYOUT_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

// For a plain (non custom) key, custom_info holds ImplicitMod bits. KeyScan
// reports those modifiers together with the key.
struct Keycode {
  uint8_t keycode;
  bool is_custom : 1;
  uint8_t custom_info : 7;
};

// QMK's 5 bit modifier encoding. IMOD_RIGHT selects the right hand modifiers
// for all the other bits that are set.
enum ImplicitMod : uint8_t {
  IMOD_CTRL = 1,
  IMOD_SHIFT = 2,
  IMOD_ALT = 4,
  IMOD_GUI = 8,
  IMOD_RIGHT = 16,
};

struct GPIO {
  // The pin the scan drives. Current flows source to sink when
  // CONFIG_SCAN_ACTIVE_LOW is 0, and sink to source when it is 1.
  uint8_t source;
  // The pin the scan reads.
  uint8_t sink;
};

size_t GetKeyboardNumLayers();
size_t GetTotalNumGPIOs();
uint8_t GetGPIOPin(size_t gpio_idx);

size_t GetTotalScans();
uint8_t GetSourceGPIO(size_t scan_idx);
uint8_t GetSinkGPIO(size_t scan_idx);
bool IsSourceChange(size_t scan_idx);
Keycode GetKeycodeAtLayer(uint8_t layer, size_t scan_idx);

enum BuiltInCustomKeyCode {
  // Do not change the order of the mouse buttons, nor adding new items in
  // between mouse buttons.
  MSE_L = 0,
  MSE_R,
  MSE_M,
  MSE_BACK,
  MSE_FORWARD,
  LAYER_SWITCH,
  ENTER_CONFIG,
  CONFIG_SEL,
  BOOTSEL,
  REBOOT,
  NO_OP,
  RGB_CTRL,
  TOTAL_BUILT_IN_KC
};

// The custom_info of an RGB_CTRL key.
enum RgbAction : uint8_t {
  RGB_ACT_TOGGLE = 0,
  RGB_ACT_MODE_NEXT,
  RGB_ACT_MODE_PREV,
  RGB_ACT_HUE_UP,
  RGB_ACT_HUE_DOWN,
  RGB_ACT_SAT_UP,
  RGB_ACT_SAT_DOWN,
  RGB_ACT_VAL_UP,
  RGB_ACT_VAL_DOWN,
};

#endif /* LAYOUT_H_ */