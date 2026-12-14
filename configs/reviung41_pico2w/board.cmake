# Board settings for a REVIUNG41 driven by a Raspberry Pi Pico 2 W, with USB and
# Bluetooth Classic HID keyboard output. config.cmake includes this file before
# the SDK loads.

set(PICO_BOARD pico2_w)
set(PICO_PLATFORM rp2350-arm-s)
set(PICOMK_ENABLE_BT ON)
set(PICOMK_BT_POLICY open)
set(PICOMK_STDIO_UART 1)

# The Pico's own BOOTSEL button is under the case hatch. With this library, a
# double press of the REVIUNG41 reset switch (wired to RUN) within 200 ms
# reboots into the USB bootloader.
set(PICOMK_BOARD_LIBS pico_bootsel_via_double_reset)
