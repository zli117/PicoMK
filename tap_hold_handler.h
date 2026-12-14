#ifndef TAP_HOLD_HANDLER_H_
#define TAP_HOLD_HANDLER_H_

#include <cstdint>
#include <string>

#include "hardware/timer.h"
#include "keyscan.h"
#include "layout.h"
#include "tap_hold.h"

// Custom keycode handler for a mod-tap key: a tap sends the HID keycode TAP,
// holding for TERM_MS sends the HID modifier keycode MOD. Register it with an
// alias, because the macro can't take template arguments with commas:
//
//   using RsftEnt = ModTapHandler<HID_KEY_SHIFT_RIGHT, HID_KEY_ENTER>;
//   REGISTER_CUSTOM_KEYCODE_HANDLER(RSFT_ENT, false, RsftEnt);
template <uint8_t MOD, uint8_t TAP, uint32_t TERM_MS = 200>
class ModTapHandler : public CustomKeycodeHandler {
 public:
  void ProcessKeyState(Keycode kc, bool is_pressed, size_t key_idx) override {
    (void)kc;
    logic_.OnState(is_pressed, key_idx, time_us_64(), *key_scan_);
  }

  void ProcessKeyEvent(Keycode kc, bool is_pressed, size_t key_idx) override {
    (void)kc;
    logic_.OnEvent(is_pressed, key_idx, time_us_64(), *key_scan_);
  }

  std::string GetName() const override { return "Mod-tap key handler"; }

 private:
  ModTapLogic<MOD, TAP, TERM_MS> logic_;
};

#endif /* TAP_HOLD_HANDLER_H_ */
