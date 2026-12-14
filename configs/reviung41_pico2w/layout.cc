// REVIUNG41 (gtips) on a Raspberry Pi Pico 2 W. The keymap is the stock QMK
// keymap of keyboards/reviung/reviung41/keymaps/default. See README.md in this
// folder for the wiring from the Pro Micro footprint to the Pico 2 W, and
// board.cmake for the board settings.

// layout_helper.h defines the helper macros as well as short alias to each
// keycode. Please include it at the top of the layout.cc file.
#include "layout_helper.h"

#include "bt_hid.h"
#include "tap_hold_handler.h"

// The Pico 2 W pins that the Pro Micro footprint's rows, columns and LED data
// line are wired to. The comment on each line is the Pro Micro pad on the PCB
// (silk label and pad number of U1).
#define R0 2    // A3/F4, pad 20
#define R1 3    // A2/F5, pad 19
#define R2 4    // A1/F6, pad 18
#define R3 5    // A0/F7, pad 17
#define R4 6    // 15/B1, pad 16
#define R5 7    // 14/B3, pad 15
#define R6 8    // 16/B2, pad 14 (thumb row)
#define C0 9    // D4/4, pad 7
#define C1 10   // C6/5, pad 8
#define C2 11   // D7/6, pad 9
#define C3 12   // E6/7, pad 10
#define C4 13   // B4/8, pad 11
#define C5 14   // B5/9, pad 12
#define RGB_PIN 15  // D3/TX0, pad 1, the data line of the WS2812B chain

// The keys are in 3 rows of 12 and a thumb row of 5.
#define CONFIG_NUM_PHY_ROWS 4
#define CONFIG_NUM_PHY_COLS 12

// The layers. The numbers have to match CONFIG_TRI_LAYER_* in config.h.
enum Layer { BASE = 0, LOWER, RAISE, ADJUST };

// Custom keycodes. They don't conflict with the built-in custom keycodes.
enum {
  RSFT_ENT = TOTAL_BUILT_IN_KC,  // Right shift when held, Enter when tapped
  RSFT_SPC,                      // Right shift when held, Space when tapped
};

// clang-format off

// QMK's LAYOUT macro of the REVIUNG41. The parameters are named after the
// switch's position [row, column] in QMK's key matrix, which has the right
// hand keys at rows 3 to 5. The macro folds them into the physical layout of 3
// rows of 12 and a thumb row of 5. A layer with fewer or more than 41 keys
// doesn't compile.
#define LAYOUT(                                                         \
  k00, k01, k02, k03, k04, k05,      k30, k31, k32, k33, k34, k35,      \
  k10, k11, k12, k13, k14, k15,      k40, k41, k42, k43, k44, k45,      \
  k20, k21, k22, k23, k24, k25,      k50, k51, k52, k53, k54, k55,      \
                 k60, k61, k62, k63, k64)                               \
  {                                                                     \
    {k00, k01, k02, k03, k04, k05, k30, k31, k32, k33, k34, k35},       \
    {k10, k11, k12, k13, k14, k15, k40, k41, k42, k43, k44, k45},       \
    {k20, k21, k22, k23, k24, k25, k50, k51, k52, k53, k54, k55},       \
    {k60, k61, k62, k63, k64},                                          \
  }

// Keyboard switch physical GPIO connection setup. The diodes are COL2ROW: the
// anode is on the column. With CONFIG_SCAN_ACTIVE_LOW the scan drives the row
// (source) low and reads the column (sink) with a pull-up, so each switch is
// G(row, col).
static constexpr GPIO kGPIOMatrix[CONFIG_NUM_PHY_ROWS][CONFIG_NUM_PHY_COLS] = LAYOUT(
  G(R0,C0), G(R0,C1), G(R0,C2), G(R0,C3), G(R0,C4), G(R0,C5),   G(R3,C0), G(R3,C1), G(R3,C2), G(R3,C3), G(R3,C4), G(R3,C5),
  G(R1,C0), G(R1,C1), G(R1,C2), G(R1,C3), G(R1,C4), G(R1,C5),   G(R4,C0), G(R4,C1), G(R4,C2), G(R4,C3), G(R4,C4), G(R4,C5),
  G(R2,C0), G(R2,C1), G(R2,C2), G(R2,C3), G(R2,C4), G(R2,C5),   G(R5,C0), G(R5,C1), G(R5,C2), G(R5,C3), G(R5,C4), G(R5,C5),
                      G(R6,C0), G(R6,C1), G(R6,C2), G(R6,C3), G(R6,C4));

// The keymap. KS() keys send the keycode with Shift held, which is how QMK's
// KC_EXLM, KC_AT, KC_PIPE and the other shifted keycodes are defined. XXXXXX
// is QMK's XXXXXXX (a dead key) and ______ is QMK's _______ (transparent).
static constexpr Keycode kKeyCodes[][CONFIG_NUM_PHY_ROWS][CONFIG_NUM_PHY_COLS] = {
  [BASE] = LAYOUT(
    K(K_TAB),   K(K_Q), K(K_W), K(K_E), K(K_R), K(K_T),        K(K_Y), K(K_U), K(K_I),     K(K_O),     K(K_P),     K(K_BACKS),
    K(K_CTR_L), K(K_A), K(K_S), K(K_D), K(K_F), K(K_G),        K(K_H), K(K_J), K(K_K),     K(K_L),     K(K_SEMIC), K(K_APST),
    K(K_SFT_L), K(K_Z), K(K_X), K(K_C), K(K_V), K(K_B),        K(K_N), K(K_M), K(K_COMMA), K(K_PERID), K(K_SLASH), CK(RSFT_ENT),
                        K(K_ALT_L), MO(LOWER), K(K_SPACE), MO(RAISE), K(K_GUI_R)),
  [LOWER] = LAYOUT(
    ______, KS(K_1),     KS(K_2),     KS(K_3),     KS(K_4),     KS(K_5),       KS(K_6),    KS(K_7),    KS(K_8),    KS(K_9),    KS(K_0),     K(K_DEL),
    ______, KS(K_MINUS), KS(K_EQUAL), KS(K_BRKTL), KS(K_BRKTR), KS(K_BKSL),    K(K_ARR_L), K(K_ARR_D), K(K_ARR_U), K(K_ARR_R), K(K_GRAVE), KS(K_GRAVE),
    ______, K(K_ESC),    K(K_GUI_L),  K(K_ALT_L),  K(K_CAPS),   KS(K_APST),    K(K_HOME),  K(K_END),   K(K_PAGEU), K(K_PAGED), K(K_PRTSC),  CK(RSFT_SPC),
                         ______, ______, K(K_ENTER), ______, ______),
  [RAISE] = LAYOUT(
    ______, K(K_1),     K(K_2),     K(K_3),     K(K_4),     K(K_5),          K(K_6),  K(K_7),  K(K_8),  K(K_9),   K(K_0),   K(K_DEL),
    ______, K(K_MINUS), K(K_EQUAL), K(K_BRKTL), K(K_BRKTR), K(K_BKSL),       K(K_F1), K(K_F2), K(K_F3), K(K_F4),  K(K_F5),  K(K_F6),
    ______, K(K_ESC),   K(K_GUI_R), K(K_ALT_R), K(K_CAPS),  K(K_APST),       K(K_F7), K(K_F8), K(K_F9), K(K_F10), K(K_F11), K(K_F12),
                        ______, ______, K(K_BACKS), ______, ______),
  [ADJUST] = LAYOUT(
    UG_VALU, UG_SATU, UG_HUEU, UG_NEXT, XXXXXX, UG_TOGG,     XXXXXX,  XXXXXX, XXXXXX, XXXXXX, XXXXXX, XXXXXX,
    UG_VALD, UG_SATD, UG_HUED, UG_PREV, XXXXXX, XXXXXX,      XXXXXX,  XXXXXX, XXXXXX, XXXXXX, XXXXXX, XXXXXX,
    XXXXXX,  XXXXXX,  XXXXXX,  XXXXXX,  XXXXXX, XXXXXX,      QK_BOOT, XXXXXX, XXXXXX, XXXXXX, XXXXXX, XXXXXX,
                        ______, ______, XXXXXX, ______, ______),
};

// clang-format on

// Compile time validation and conversion for the key matrix. Must include this.
#include "layout_internal.inc"

// Compile time checks that the keymap has no gaps.
static_assert(ArraySize(kKeyCodes) == 4, "REVIUNG41 keymap has 4 layers");
static_assert(CountKeyScans(kKeys) == 41, "all 41 switches are scanned");

constexpr bool BaseLayerHasNoGaps() {
  for (size_t r = 0; r < CONFIG_NUM_PHY_ROWS; ++r) {
    for (size_t c = 0; c < (r == 3 ? 5 : 12); ++c) {
      if (!kKeyCodes[BASE][r][c].is_custom &&
          kKeyCodes[BASE][r][c].keycode == HID_KEY_NONE) {
        return false;
      }
    }
  }
  return true;
}
static_assert(BaseLayerHasNoGaps(), "every base-layer key is defined");

// Mod-tap keys, with QMK's default timing. The alias is needed because the
// template arguments contain a comma, which the macro can't take.
using RsftEnt = ModTapHandler<HID_KEY_SHIFT_RIGHT, HID_KEY_ENTER>;
REGISTER_CUSTOM_KEYCODE_HANDLER(RSFT_ENT, false, RsftEnt);
using RsftSpc = ModTapHandler<HID_KEY_SHIFT_RIGHT, HID_KEY_SPACE>;
REGISTER_CUSTOM_KEYCODE_HANDLER(RSFT_SPC, false, RsftSpc);

// Register all the devices

// Each device is registered with a unique tag.
enum {
  KEYSCAN = 0,
  USB_KEYBOARD,
  USB_INPUT,
  BT_KEYBOARD,
  LED,
};

// The keyboard sends every key to both outputs, so a host on USB and a host on
// Bluetooth receive the same keys. The 11 underglow LEDs are off after every
// reset, and UG_TOGG turns them on.

static Status register1 = RegisterKeyscan(KEYSCAN);
static Status register2 = RegisterUSBKeyboardOutput(USB_KEYBOARD);
static Status register3 = RegisterUSBInput(USB_INPUT);
static Status register4 = RegisterBTKeyboardOutput(BT_KEYBOARD);
static Status register5 = RegisterWS2812(LED, RGB_PIN, 11, 0.5f, pio0, 0,
                                         /*default_enabled=*/false,
                                         WS2812::SOLID);
