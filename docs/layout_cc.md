# Anatomy of layout.cc

This doc shows the structure of a `layout.cc` file, including what are the required elements of the file. For the also required `config.h` file, please take a look at the default config's `config.h` at `configs/default/config.h`. For this tutorial we'll use a toy keyboard layout with the following key matrix and setup:
| Schematic                         | Layout                         |
| --------------------------------- | ------------------------------ |
| ![Schematic](small_keymatrix.png) | ![Layout](small_keylayout.png) |

First, we need to include a helper file at the very top

```cpp
#include "layout_helper.h"
```

Then we need to define the required variables. Note that all the variables here should at least be `constexpr`.

```cpp
static constexpr GPIO kGPIOMatrix[3][3] = {
  {G(0, 11), G(0, 12), G(0, 13)},
  {G(1, 11), G(1, 12), G(1, 13)},
  {G(2, 11), G(2, 12)},
};
```

`kGPIOMatrix` translates the **physical layout** of the keyboard to the GPIO wiring of each key. The `G` macro takes two parameters: the row GPIO and column GPIO. The `kGPIOMatrix` array has the shape of the maximum layout size so in our case it's 3x3 even though the bottom row only has 2 keys. The keys are represented in a row major left to right fasion, so for the bottom row even though in the physical layout the gap is in between the left arrow and right arrow, we still put them together next to each other. Each element of the matrix represents the scanning direction for the switch. For example `G(0, 11)` means pin 0 is the source, which the scan drives, and pin 11 is the sink, which the scan reads. The direction of the current depends on `CONFIG_SCAN_ACTIVE_LOW` in `config.h`. With `CONFIG_SCAN_ACTIVE_LOW 0` the scan drives the source high and reads the sink with a pull-down, so current flows from the source to the sink: put the diode cathode on the sink side for `G(0, 11)`. With `CONFIG_SCAN_ACTIVE_LOW 1` the scan drives the source low and reads the sink with a pull-up, so current flows from the sink to the source. For COL2ROW diodes (anode on the column) write `G(row, col)`. RP2350 boards must use `CONFIG_SCAN_ACTIVE_LOW 1`, because RP2350-E9 can make an input with an internal pull-down latch high; the build fails with an error otherwise. Note that a pin can be either the source or sink on the matrix, as long as it's not both for the same switch. In other words, `G(0, 0)` will be invalid, but `G(11, 0)` is fine. This allows us to support arbitrary multiplexing wirings. See `config/cyberkeeb_2040` for an example of Japanese Duplexing. Of course, the hardware design has to ensure no ghosting can happen.

```cpp
static constexpr Keycode kKeyCodes[][3][3] = {
  [0]={
    {K(K_1),     K(K_2),      K(K_3)},
    {K(K_4),     K(K_5),      K(K_6)},
    {K(K_ARR_L), K(K_ARR_R)},
  },
  [1]={
    {______,     K(K_B)},
    {K(K_A)},
    {K(K_ARR_U), K(K_ARR_D)},
  },
};
```

`kKeyCodes` defines the actual keymap, i.e. which switch does what when it's pressed. The first dimenion of the array is the layer, and the other two dimensions are the layout. The layout arrays should match up exactly with the `kGPIOMatrix`. Similar to `kGPIOMatrix` the order of each row is left to right compact. In this example, if layer 1 is active, the top left key will still be `1` and the one to its right will be `B`. The top right key will still be `3`. This is because that location will be zero initialized, which has the same effect as `______` (nop key). At this point, we have successfully defined the key layout.

```cpp
// Compile time validation and conversion for the key matrix. Must include this.
#include "layout_internal.inc"
```
`layout_internal.inc` is a required include, and has to be done after the layout definition. It checks and converts the layouts defined above at compile time (that why we need `constexpr` for the above variables), so that we don't need to do it at runtime.

At this point, if you compile and flash the firmware, the keyboard still won't do anything. It's because there's no device registered to scan the key matrix and handle the USB communication. We need to register those devices. Registration is similar to the traditional conditional compilation with macro setup, that only necessary code will be linked. Registration is better than conditional compilation as we don't need to have a centralized place for all the macros. For this example, we will register the only necessary device, the key scanner.

```cpp
static Status register1 = RegisterKeyscan(/*tag=*/0);
```

A few notes here. First, the return value has to be assigned to a static variable otherwise compiler will strip out the call. Second, each device needs a unique tag at registration. Other devices such as screen or joystick might need extra parameters. Please see their corresponding documentations.

The whole file looks like this:

```cpp
#include "layout_helper.h"

static constexpr GPIO kGPIOMatrix[3][3] = {
  {G(0, 11), G(0, 12), G(0, 13)},
  {G(1, 11), G(1, 12), G(1, 13)},
  {G(2, 11), G(2, 12)},
};

static constexpr Keycode kKeyCodes[][3][3] = {
  [0]={
    {K(K_1),     K(K_2),      K(K_3)},
    {K(K_4),     K(K_5),      K(K_6)},
    {K(K_ARR_L), K(K_ARR_R)},
  },
  [1]={
    {______,     K(K_B)},
    {K(K_A)},
    {K(K_ARR_U), K(K_ARR_D)},
  },
};

#include "layout_internal.inc"

static Status register1 = RegisterKeyscan(/*tag=*/0);
```

For next step you can take a look at the default layout at `configs/default/layout.cc` for [Pico-Keyboard](https://github.com/zli117/Pico-Keyboard). Please also take a look at the `layout_helper.h` for helper macros and keycodes.

# Special keys and layer behavior

These keys are defined in `layout_helper.h`. They work in any `kKeyCodes` layer.

## Keys with modifiers

`KS(keycode)` sends the keycode with Shift held, so `KS(K_1)` types `!`. `KM(mods, keycode)` does the same with any combination of the `ImplicitMod` bits `IMOD_CTRL`, `IMOD_SHIFT`, `IMOD_ALT` and `IMOD_GUI`, for example `KM(IMOD_CTRL | IMOD_ALT, K_DEL)`. Add `IMOD_RIGHT` to use the right-hand modifiers instead of the left-hand ones.

## Keys that do nothing

`______` is transparent: the key scan falls through to the layers below. `XXXXXX` does nothing and is opaque: the key scan stops there, so the key is dead on that layer.

## RGB keys

These keys control every registered LED device, such as the [WS2812](devices.md#ws2812) strip.

| Key       | Action                                     |
| --------- | ------------------------------------------ |
| `UG_TOGG` | Turn the LEDs on or off                    |
| `UG_NEXT` | Next animation                             |
| `UG_PREV` | Previous animation                         |
| `UG_HUEU` | Hue up                                     |
| `UG_HUED` | Hue down                                   |
| `UG_SATU` | Saturation up                              |
| `UG_SATD` | Saturation down                            |
| `UG_VALU` | Brightness up                              |
| `UG_VALD` | Brightness down                            |

`UG(action)` is the underlying macro. Its argument is one of the `RgbAction` values in `layout.h`, such as `RGB_ACT_TOGGLE`.

## Bootloader

`QK_BOOT` reboots into the USB bootloader. It is the same key as `CK(BOOTSEL)`.

## Tri-layer

To make a layer follow two other layers, define these in `config.h`:

```cpp
#define CONFIG_TRI_LAYER_LOWER 1
#define CONFIG_TRI_LAYER_RAISE 2
#define CONFIG_TRI_LAYER_ADJUST 3
```

The `ADJUST` layer is active exactly when both the `LOWER` and the `RAISE` layer are. Leave `CONFIG_TRI_LAYER_ADJUST` undefined to turn the feature off.

## Mod-tap

A mod-tap key sends one keycode when tapped and a modifier when held, with QMK's default timing: holding for 200 ms makes it a hold, and pressing it again within 200 ms after a tap repeats the tap keycode. A key that is pressed while the mod-tap is undecided waits for the decision. If the mod-tap turns out to be a tap, its keycode goes out first. If it turns out to be a hold, the waiting key is sent with the modifier.

Create the handler with `ModTapHandler<modifier, tap_keycode, term_ms>` from `tap_hold_handler.h`, register it as a custom keycode, and use that keycode in the layout. The third template argument is optional and defaults to 200.

```cpp
#include "layout_helper.h"
#include "tap_hold_handler.h"

enum { RSFT_ENT = TOTAL_BUILT_IN_KC };

using RsftEnt = ModTapHandler<HID_KEY_SHIFT_RIGHT, HID_KEY_ENTER>;
REGISTER_CUSTOM_KEYCODE_HANDLER(RSFT_ENT, false, RsftEnt);

// In kKeyCodes: CK(RSFT_ENT)
```

The alias `RsftEnt` is needed because the template arguments contain a comma, which the macro can't take.

## Layer changes while a key is held

A key keeps the meaning it had when it was pressed until it is released. If you hold `F1` on a layer, then release the layer key, the keyboard keeps sending `F1` until you release `F1`. The release of a `MO()` key always reaches the layer switch, so a layer never gets stuck.

# Migrate from old config
Note that in order to support arbitrary duplexing, `kRowGPIO`, `kColGPIO`, and `kDiodeColToRow` are deprecated. If you're using the old config, all you have to do is to remove these three variables. The new `kGPIOMatrix` supports a superset of what the old `kGPIOMatrix` can express, namely now a pin can be both a source and a sink, as long as not for the same switch.
