# Board settings for a Raspberry Pi Pico 2 W with USB and Bluetooth Classic HID
# keyboard output. config.cmake includes this file before the SDK loads.

set(PICO_BOARD pico2_w)
set(PICO_PLATFORM rp2350-arm-s)
set(PICOMK_ENABLE_BT ON)
set(PICOMK_BT_POLICY open)
set(PICOMK_STDIO_UART 1)
