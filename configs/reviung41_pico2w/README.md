# REVIUNG41 on a Raspberry Pi Pico 2 W

This config runs a [REVIUNG41](https://github.com/gtips/reviung) keyboard (41 keys, 11 underglow LEDs) from a Raspberry Pi Pico 2 W in place of the Pro Micro. The keyboard types over USB and over Bluetooth Classic HID at the same time. It is written for the Vitadeck, whose PlayStation Vita takes a Bluetooth keyboard.

It is for someone who is wiring a Pico 2 W into a REVIUNG41 PCB (version 1.4) and flashing PicoMK2 onto it. The keymap is the stock QMK keymap of `keyboards/reviung/reviung41/keymaps/default`.

| File | What it holds |
| ---- | ------------- |
| `board.cmake` | Selects the Pico 2 W, Bluetooth and the double-reset bootloader entry |
| `config.h` | USB and Bluetooth names, scan settings, the tri-layer layers |
| `layout.cc` | The pin map, the four layers, the mod-tap keys, the registered devices |

## Wiring

The Pro Micro footprint (U1) on the PCB carries 14 signals, power and reset. Connect them to the Pico 2 W with 17 wires. All 14 signals go to one side of the Pico (pins 4 to 20, GP2 to GP15), in the order rows, columns, LED, so a ribbon cable stays untwisted. GP0 and GP1 stay free for the debug console.

### Wiring table

| Pro Micro pad (U1 #, silk) | AVR pin | REVIUNG41 net | Pico 2 W GPIO | Pico physical pin | Firmware role |
| -------------------------- | ------- | ------------- | ------------- | ----------------- | ------------- |
| 20, `A3/F4` | F4 | row0 | GP2 | 4 | source R0 (driven low) |
| 19, `A2/F5` | F5 | row1 | GP3 | 5 | source R1 |
| 18, `A1/F6` | F6 | row2 | GP4 | 6 | source R2 |
| 17, `A0/F7` | F7 | row3 | GP5 | 7 | source R3 |
| 16, `15/B1` | B1 | row4 | GP6 | 9 | source R4 |
| 15, `14/B3` | B3 | row5 | GP7 | 10 | source R5 |
| 14, `16/B2` | B2 | row6 | GP8 | 11 | source R6 (thumb row) |
| 7, `D4/4` | D4 | col0 | GP9 | 12 | sink C0 (pull-up) |
| 8, `C6/5` | C6 | col1 | GP10 | 14 | sink C1 |
| 9, `D7/6` | D7 | col2 | GP11 | 15 | sink C2 |
| 10, `E6/7` | E6 | col3 | GP12 | 16 | sink C3 |
| 11, `B4/8` | B4 | col4 | GP13 | 17 | sink C4 |
| 12, `B5/9` | B5 | col5 | GP14 | 19 | sink C5 |
| 1, `D3/TX0` | D3 | LED (WS2812 DIN of L1) | GP15 | 20 | PIO0 SM0 data |
| 21, `VCC` | - | VCC (LED supply only) | VSYS | 39 | power out to the LEDs |
| 23, `GND` (or 3 or 4) | - | GND | GND | 38 | ground |
| 22, `RST` | - | reset (tact switch to GND) | RUN | 30 | hardware reset; double press enters BOOTSEL |

The GPIO numbers in this table are the pin defines at the top of `layout.cc`: `R0` to `R6` are GP2 to GP8, `C0` to `C5` are GP9 to GP14 and `RGB_PIN` is GP15.

### Pico 2 W header

The diagram shows the Pico 2 W from above with the USB connector at the top. Used pins carry the REVIUNG41 signal. Unused pins say "free".

```text
                              ┌────[USB]────┐
     free (UART0 TX)   GP0  1 │●           ●│ 40  VBUS
     free (UART0 RX)   GP1  2 │●           ●│ 39  VSYS      ──► PCB VCC  (U1 pad 21)
                       GND  3 │●           ●│ 38  GND       ──► PCB GND  (U1 pad 23)
  row0  A3/F4  pad20   GP2  4 │●           ●│ 37  3V3_EN
  row1  A2/F5  pad19   GP3  5 │●           ●│ 36  3V3(OUT)
  row2  A1/F6  pad18   GP4  6 │●           ●│ 35  ADC_VREF
  row3  A0/F7  pad17   GP5  7 │●           ●│ 34  GP28      free
                       GND  8 │●           ●│ 33  AGND
  row4  15/B1  pad16   GP6  9 │●           ●│ 32  GP27      free
  row5  14/B3  pad15   GP7 10 │●           ●│ 31  GP26      free
  row6  16/B2  pad14   GP8 11 │●           ●│ 30  RUN       ──► PCB RST  (U1 pad 22)
  col0  D4/4   pad7    GP9 12 │●           ●│ 29  GP22      free
                       GND 13 │●           ●│ 28  GND
  col1  C6/5   pad8   GP10 14 │●           ●│ 27  GP21      free
  col2  D7/6   pad9   GP11 15 │●           ●│ 26  GP20      free
  col3  E6/7   pad10  GP12 16 │●           ●│ 25  GP19      free
  col4  B4/8   pad11  GP13 17 │●           ●│ 24  GP18      free
                       GND 18 │●           ●│ 23  GND
  col5  B5/9   pad12  GP14 19 │●           ●│ 22  GP17      free
  RGB   D3/TX0 pad1   GP15 20 │●           ●│ 21  GP16      free
                              └─────────────┘
  Internal to the CYW43439, not on the header: GP23 (WL_ON), GP24 (WL data/IRQ),
  GP25 (WL CS), GP29 (WL CLK / VSYS sense). Status LED = CYW43 WL_GPIO0.
```

When the Pico lies in the case bay with its USB end at the right wall, header pins 1 to 20 run along the rear edge and pins 21 to 40 along the front edge. This orientation comes from the case CAD and has not been checked on a built unit. Count pins from the pin-1 marking on the Pico, not from the case.

### Pro Micro pad map

U1 has two columns of 12 pads. The labels below are exactly the silk on the PCB, with the USB end at the top. The pad number is in brackets, and a pad that the firmware uses carries the Pico pin it is wired to.

| Left column | Right column |
| ----------- | ------------ |
| `RAW` (24), not connected | `D3/TX0` (1), LED data: GP15 |
| `GND` (23): GND | `D2/RX1` (2), not connected |
| `RST` (22): RUN | `GND` (3) |
| `VCC` (21): VSYS | `GND` (4) |
| `A3/F4` (20): GP2 | `SDA/D1/2` (5), not connected |
| `A2/F5` (19): GP3 | `SCL/D0/3` (6), not connected |
| `A1/F6` (18): GP4 | `D4/4` (7): GP9 |
| `A0/F7` (17): GP5 | `C6/5` (8): GP10 |
| `15/B1` (16): GP6 | `D7/6` (9): GP11 |
| `14/B3` (15): GP7 | `E6/7` (10): GP12 |
| `16/B2` (14): GP8 | `B4/8` (11): GP13 |
| `10/B6` (13), not connected | `B5/9` (12): GP14 |

Pads 3 and 4 are also GND, so any of pads 3, 4 and 23 can carry the ground wire.

### Power, WS2812 level and reset

* **VCC comes from VSYS (pin 39).** VSYS is about 4.7 to 4.8 V on USB, through the Pico's Schottky diode. The LED chain is the only load on the PCB's `VCC`. The `RST` pad goes only to the PCB's reset switch. Use `3V3(OUT)` only as a fallback: the WS2812B takes 3.5 to 5.3 V, and `3V3(OUT)` shares its regulator with the RP2350 and the radio.
* **The LED data level is marginal.** GP15 drives 3.3 V. A WS2812B at 4.7 V wants about 3.3 V for a high, and at 3.7 to 4.2 V from a battery it wants 2.6 to 2.9 V. This is calculated from the WS2812B datasheet and has not been measured on the hardware. If L1 flickers:
  1. Keep the RGB off (it is off by default).
  2. Add a 220 to 470 ohm series resistor at GP15.
  3. Fit a 74AHCT1G125 buffer, powered from VSYS, between GP15 and the data line.
* **Current.** 11 LEDs draw up to 660 mA at full white. The firmware caps brightness at half of full output, so typical draw is at most about 165 mA.
* **Reset and BOOTSEL.** `RST` goes to `RUN`, so the PCB's reset switch resets the Pico. A double press within 200 ms reboots into the USB bootloader. The Pico's own BOOTSEL button is under the case hatch, so use this instead.
* **Debug console.** UART0 is GP0 (transmit) and GP1 (receive) at 115200 baud. It prints the Bluetooth and pairing log. Nothing on the PCB uses GP0 or GP1.

## Build and flash

```bash
cmake -S . -B build/r41 -DBOARD_CONFIG=reviung41_pico2w
cmake --build build/r41 -j"$(nproc)"
```

Put the Pico into the bootloader: hold BOOTSEL while you plug it in, press the reset switch twice within 200 ms, or press `QK_BOOT` (see [Keymap](#keymap)) on a keyboard that already runs this firmware. Copy `build/r41/firmware.uf2` to the `RP2350` drive.

The configuration filesystem ends below the flash area that BTstack stores its pairings in, so reflashing is meant to keep the pairing with the Vita. Hardware check 7 below confirms it.

## Keymap

The keymap has four layers, translated cell by cell from QMK's `keymap.c`.

| Layer | How it is active | What it holds |
| ----- | ---------------- | ------------- |
| BASE | Always | QWERTY, Tab, Ctrl, Shift on the left, Backspace and `'` on the right |
| LOWER | Hold the left thumb key `LOWER` | Shifted number-row symbols, `_ + { } \|`, arrows, `` ` `` and `~`, Home, End, Page Up and Down, Print Screen, Enter on the middle thumb key |
| RAISE | Hold the right thumb key `RAISE` | Digits, `- = [ ] \`, F1 to F12, Backspace on the middle thumb key |
| ADJUST | Hold LOWER and RAISE together | RGB keys and `QK_BOOT` |

* **Tri-layer.** ADJUST is active exactly while both LOWER and RAISE are held. It is set by `CONFIG_TRI_LAYER_*` in `config.h`.
* **Mod-tap.** The bottom-right key on BASE is `RSFT_T(KC_ENT)`: tap for Enter, hold for right Shift. On LOWER the same key is `RSFT_T(KC_SPC)`: tap for Space, hold for right Shift. The timing is QMK's default. Holding for 200 ms makes a hold, and pressing again within 200 ms after a tap repeats the tap. A key pressed while the mod-tap is undecided waits for the decision, then is sent with or without Shift.
* **Layer changes while a key is held.** A key keeps the meaning it had when it was pressed until it is released, so releasing LOWER or RAISE never leaves a key stuck.
* **Dead keys.** The `XXXXXX` cells on ADJUST do nothing. The `______` cells fall through to the layer below.
* **Bootloader.** `QK_BOOT` is on ADJUST, right-hand side, bottom finger row, first key.
* **USB identity.** The keyboard reports `eceb:3041`, named `REVIUNG41`, not QMK's `7807:DCCB`, because this firmware has none of the QMK features (such as VIA) that ID stands for.

QMK's `nkro`, `console`, `command`, `bootmagic` and `locking` options are not carried over.

## RGB underglow

The 11 LEDs are off after every reset. The keys are on the ADJUST layer.

| Key | Position on ADJUST | Action |
| --- | ------------------ | ------ |
| `UG_TOGG` | left hand, top row, last key | LEDs on or off |
| `UG_NEXT`, `UG_PREV` | left hand, top row and middle row, fourth key | Next and previous animation |
| `UG_HUEU`, `UG_HUED` | left hand, top row and middle row, third key | Hue up and down |
| `UG_SATU`, `UG_SATD` | left hand, top row and middle row, second key | Saturation up and down |
| `UG_VALU`, `UG_VALD` | left hand, top row and middle row, first key | Brightness up and down |

* **Animations.** `UG_NEXT` and `UG_PREV` cycle through `SOLID`, `BREATH` and `ROTATE`. Brightness applies to all three. Hue and saturation apply to `SOLID`, the only animation that draws one colour. `BREATH` and `ROTATE` pick a random colour per LED.
* **Deviation from QMK.** QMK's REVIUNG41 offers ten animations (breathing, rainbow mood, rainbow swirl, snake, knight, christmas, static gradient, RGB test, alternating and twinkle) with hue and saturation in each. PicoMK2's WS2812 driver has only these three, so the animation set is smaller.
* **Runtime only.** The RGB state is not saved, so the LEDs are off again after a reset.
* **Sleep.** The LEDs go dark when USB is suspended and no Bluetooth host is connected. While a Bluetooth host is connected they stay lit.

## Pair with the Vita

The keyboard never connects to the Vita by itself. The Vita connects to it. The pairing is open: the keyboard is always discoverable and needs no passkey, so anyone in range can pair with it.

1. Watch the Pico's onboard LED. A blink once a second means the keyboard is waiting for a host.
2. On the Vita, open **Settings > Devices > Bluetooth Devices**.
3. Select **Vitadeck REVIUNG41** in the list. It has a keyboard icon, and its name ends with the Pico's Bluetooth address.
4. Pairing finishes without a passkey. If the Vita asks for one, enter `0000`.
5. Check the LED. It stays on once the Vita is connected. If the Vita lists the keyboard but the LED still blinks, select it and choose **Connect**.
6. Open a text field and type.

The pairing is stored in flash and is meant to survive power cycles and reflashing (hardware check 7 below). USB and Bluetooth work together: every key goes to both, so the Vita keeps working while the Pico charges from a PC.

## Onboard LED

The LED on the Pico 2 W shows the Bluetooth state. It sits on the wireless chip, not on a GPIO.

| The keyboard is | The LED |
| --------------- | ------- |
| Waiting for a Bluetooth host | Blinks once a second |
| Connected to a Bluetooth host | On |

## Hardware test checklist

These checks need the Pico 2 W wired to the PCB. They have not been run yet.

1. **Pins.** With a continuity tester, check all 17 wires from Pico pin to U1 pad. VSYS reaches the LED supply and GND is common.
2. **Matrix.** Every one of the 41 keys gives the right BASE code over USB (use `evtest`, `wev` or a key-tester page). Three-key chords on adjacent rows and columns show no ghost keys.
3. **Layers.** LOWER and RAISE give every cell of the keymap above, including the shifted symbols. LOWER and RAISE together give ADJUST. The `XXXXXX` cells send nothing. Releasing a layer key while holding a key keeps the key's original code.
4. **Mod-tap.** A tap of the bottom-right key gives Enter. Holding it for more than 200 ms and pressing `a` gives `A`. A fast roll from the key to `a` gives Enter then `a`. A tap followed by a hold repeats Enter.
5. **Mod-tap on LOWER.** The same checks with Space. Holding the key on BASE and then pressing LOWER never leaves Shift stuck.
6. **RGB.** The LEDs are dark at power-up. `UG_TOGG` turns them on. `UG_NEXT` and `UG_PREV` cycle `SOLID`, `BREATH` and `ROTATE`. Hue and saturation change the `SOLID` colour and brightness changes every animation. With only USB connected, suspending the host blanks the LEDs. With a Bluetooth host connected they stay lit. L1 does not flicker. If it does, apply the mitigations under [Power, WS2812 level and reset](#power-ws2812-level-and-reset).
7. **Bluetooth.** The Vita lists **Vitadeck REVIUNG41** and pairs. Typing works. After a power cycle the Vita reconnects without pairing again. After a reflash the pairing is still there.
8. **USB and Bluetooth together.** Both hosts receive the keys. A charger-only USB supply does not affect the Bluetooth link.
9. **Onboard LED.** It blinks once a second while waiting and stays on while connected.
10. **Bootloader.** `QK_BOOT` mounts the `RP2350` drive. A double press of the reset switch within 200 ms does too. A single press only resets.
11. **Debug console.** UART0 at 115200 baud on GP0 prints `Bluetooth is on` and the pairing lines.
12. **Watchdog.** The Pico does not reset itself while pairing or while saving the configuration.
