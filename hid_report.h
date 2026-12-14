#ifndef HID_REPORT_H_
#define HID_REPORT_H_

#include <stddef.h>
#include <stdint.h>

// This header must stay free of TinyUSB and BTstack includes, because the two
// stacks define clashing HID names and bt_hid.cc uses both this and BTstack.

// The modifier keys have the keycodes 0xE0 (Left Control) to 0xE7 (Right GUI).
inline bool IsModifierKeycode(uint8_t keycode) {
  return keycode >= 0xE0 && keycode <= 0xE7;
}

// Adds one keycode to an 8 byte boot protocol keyboard report: the modifier
// byte, a reserved byte, then six key slots. `count` is the number of key
// slots in use so far and the caller zeroes both it and the report before the
// first keycode. A modifier keycode only sets its bit in the modifier byte. A
// seventh key replaces all six slots with ErrorRollOver (0x01).
inline void BootReportAddKeycode(uint8_t report[8], uint8_t* count,
                                 uint8_t keycode) {
  if (IsModifierKeycode(keycode)) {
    report[0] |= (1 << (keycode - 0xE0));
  } else if (*count < 6) {
    report[2 + (*count)++] = keycode;
  } else if (report[2] != 0x01) {
    for (size_t i = 2; i < 8; ++i) {
      report[i] = 0x01;  // ErrorRollOver
    }
  }
}

#endif /* HID_REPORT_H_ */
