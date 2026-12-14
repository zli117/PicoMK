#ifndef BT_HID_H_
#define BT_HID_H_

#include <stdint.h>

#include "utils.h"

// Registers a keyboard output that sends key reports to a Bluetooth Classic
// HID host. It needs a board with a CYW43 radio (see PICOMK_ENABLE_BT in
// config.cmake), and CONFIG_BT_LOCAL_NAME and CONFIG_BT_DEVICE_NAME in
// config.h. The Bluetooth stack starts when the keyboard output is created.
Status RegisterBTKeyboardOutput(uint8_t tag);

#endif /* BT_HID_H_ */
