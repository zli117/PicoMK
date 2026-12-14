# Devices and Registration Functions

## Config Modifier

Registration function:

```cpp
Status RegisterConfigModifier(uint8_t screen_tag);
```

Unlike others, config modifier doesn't need a tag to identify it, since there can be at most one. It takes the tag of the screen to display the config menu as input.


## USB I/O

Registration functions:

```cpp
Status RegisterUSBKeyboardOutput(uint8_t tag);
Status RegisterUSBMouseOutput(uint8_t tag);
Status RegisterUSBInput(uint8_t tag);
```

`USBKeyboardOutput` is responsible for sending keyboard HID reports to the host, and `USBMouseOutput` is for sending mouse HID reports to the host. `USBInput` is for handling various requests from host, such as suspend, capslock LED etc.

## Bluetooth keyboard

Registration function:

```cpp
Status RegisterBTKeyboardOutput(uint8_t tag);
```

`BTKeyboardOutput` sends keyboard HID reports to a host over Bluetooth Classic. It only builds on a board with the CYW43 radio: the config's `board.cmake` has to set `PICOMK_ENABLE_BT ON`, and `config.h` has to define `CONFIG_BT_LOCAL_NAME` and `CONFIG_BT_DEVICE_NAME`. See the [Pico 2 W section of the README](../README.md#pico-2-w) for the settings and `configs/examples/pico2w_bluetooth` for an example.

Register it next to `RegisterUSBKeyboardOutput`. Both outputs then receive every key, so a USB host and a Bluetooth host type at the same time.

The Bluetooth output sends the standard six-key boot keyboard report. It differs from the USB output in these ways:

* It has no N-key rollover. A seventh key sends ErrorRollOver, as on USB.
* It drops keycodes above `0x65` that are not modifiers, because the report descriptor can't express them.
* It sends no consumer keys.
* Every change of the key state is queued (up to 32 reports), so a quick tap is not lost between two Bluetooth connection intervals. If the queue overflows, the newest state is still sent.
* Keys typed while no host is connected are dropped when a host connects. The host then gets the current key state.

The pairing behavior is a link policy, selected with `PICOMK_BT_POLICY`. The `open` policy is always discoverable, accepts Secure Simple Pairing without a passkey, and answers a legacy PIN request with `0000`.

## Key Scan

Registration function:

```cpp
Status RegisterKeyscan(uint8_t tag);
```

For scanning the key matrix.

## Joystick

Registration function:

```cpp
Status RegisterJoystick(uint8_t tag, uint8_t x_adc_pin, uint8_t y_adc_pin,
                        size_t buffer_size, bool flip_x_dir, bool flip_y_dir,
                        bool flip_vertical_scroll, uint8_t alt_layer);
```

The default implementation of a joystick. You can register multiple instances. Normally, it sends joystick input as mouse movement. `buffer_size` is the size of smoothing buffer. The larger the buffer, the less noisy the reading, and longer it takes for movement to show up on screen. `alt_layer` is the layer number that if activated, will send joystick input as horizontal and vertical scrolling.

## Rotary Encoder

Registration function:

```cpp
Status RegisterEncoder(uint8_t tag, uint8_t pin_a, uint8_t pin_b,
                       uint8_t resolution);
```

The default implementation of a rotary encoder. You can register multiple instances. `resolution` is how many readings to count as one movement.

## WS2812

Registration function:

```cpp
Status RegisterWS2812(uint8_t tag, uint8_t pin, uint8_t num_pixels,
                      float max_brightness = 0.5, PIO pio = pio0,
                      uint8_t state_machine = 0, bool default_enabled = true,
                      WS2812::Mode default_mode = WS2812::BREATH);
```

`pin` is for the pin connecting to DIN. `max_brightness` is a scaler in range of [0, 1] that controls how bright **each** RGB LED can get. If `max_brightness` is 1, then each RGB LED can get max brightness of `255`, and if `max_brightness` is 0.2, then each RGB LED can get max brightness of `51`. Don't modify `pio` and `state_machine` unless you know what they do (i.e. you know how pio works on RP2040 and RP2350). The driver claims the state machine, so no other PIO user, such as the Pico 2 W's wireless chip driver, can take it.

`default_enabled` and `default_mode` are the values the config file starts with. The LEDs are on and in `WS2812::BREATH` mode by default. The saved config overrides both. A disabled strip is blanked at boot.

The modes are `BREATH` and `ROTATE`, which draw a random colour for each LED, `SOLID`, which draws one colour on all LEDs, and `SET_PIXEL`, which draws what other devices set. Use the `UG_*` keys (see [Anatomy of layout.cc](layout_cc.md#rgb-keys)) to change the strip at runtime:

- `UG_TOGG` turns the strip on and off, also when it starts off.
- `UG_NEXT` and `UG_PREV` cycle through `BREATH`, `ROTATE` and `SOLID`.
- `UG_HUEU`, `UG_HUED`, `UG_SATU` and `UG_SATD` change the colour of `SOLID` in steps of 16. The other modes ignore them.
- `UG_VALU` and `UG_VALD` change the brightness in every mode.

The `UG_*` changes are not saved, so the strip starts from the config again after a reset.

The LEDs turn off when USB is suspended, unless a Bluetooth host is connected.

## Temperature Sensor

Read the RP2040 onboard temperature sensor.

Registration function:

```cpp
Status RegisterTemperatureInput(uint8_t tag);
```
