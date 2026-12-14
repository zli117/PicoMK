// A minimal keyboard for the Raspberry Pi Pico 2 W that types over USB and
// Bluetooth Classic HID at the same time. See board.cmake for the board
// settings and README.md in the repository root ("Pico 2 W") for how to build
// and pair it.
#include "layout_helper.h"

#include "bt_hid.h"

// The matrix is two rows and two columns. A diode per switch has its anode on
// the column pin. The scan drives the row low and reads the column with a
// pull-up (CONFIG_SCAN_ACTIVE_LOW), so each switch is G(row, col).
#define R0 2
#define R1 3
#define C0 9
#define C1 10

#define CONFIG_NUM_PHY_ROWS 2
#define CONFIG_NUM_PHY_COLS 2

// clang-format off

static constexpr GPIO kGPIOMatrix[CONFIG_NUM_PHY_ROWS][CONFIG_NUM_PHY_COLS] = {
  {G(R0, C0), G(R0, C1)},
  {G(R1, C0), G(R1, C1)},
};

static constexpr Keycode kKeyCodes[][CONFIG_NUM_PHY_ROWS][CONFIG_NUM_PHY_COLS] = {
  [0]={
    {K(K_A), K(K_B)},
    {K(K_C), K(K_D)},
  },
};

// clang-format on

// Compile time validation and conversion for the key matrix. Must include this.
#include "layout_internal.inc"

enum {
  KEYSCAN = 0,
  USB_KEYBOARD,
  USB_INPUT,
  BT_KEYBOARD,
};

// The keyboard sends every key to both outputs, so a host on USB and a host on
// Bluetooth receive the same keys.

static Status register1 = RegisterKeyscan(KEYSCAN);
static Status register2 = RegisterUSBKeyboardOutput(USB_KEYBOARD);
static Status register3 = RegisterUSBInput(USB_INPUT);
static Status register4 = RegisterBTKeyboardOutput(BT_KEYBOARD);
