/*
 * BTstack settings for the PicoMK Bluetooth keyboard output on a Pico 2 W.
 *
 * The buffer sizes and the flow control settings are the ones Raspberry Pi's
 * examples use, because more overruns the CYW43's shared SPI bus. The
 * starting point was pico-examples/bluetooth/config/btstack_config_common.h;
 * the audio, file transfer and BLE settings are left out.
 */
#ifndef PICOMK_BTSTACK_CONFIG_H
#define PICOMK_BTSTACK_CONFIG_H

// BTstack has no malloc on the Pico: every table is a fixed array.
#define HCI_OUTGOING_PRE_BUFFER_SIZE 4
#define HCI_ACL_PAYLOAD_SIZE (1691 + 4)
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT 4
#define MAX_NR_HCI_CONNECTIONS 2
#define MAX_NR_L2CAP_CHANNELS 4
#define MAX_NR_L2CAP_SERVICES 3
#define MAX_NR_SERVICE_RECORD_ITEMS 4
#define NVM_NUM_LINK_KEYS 16

// Limit the buffers the stack uses, and switch on controller-to-host flow
// control, to avoid overrunning the CYW43's shared bus. BTstack wants the
// voice (SCO) numbers too, although a keyboard never sends voice.
#define MAX_NR_CONTROLLER_ACL_BUFFERS 3
#define MAX_NR_CONTROLLER_SCO_PACKETS 3
#define ENABLE_HCI_CONTROLLER_TO_HOST_FLOW_CONTROL
#define HCI_HOST_ACL_PACKET_LEN 1024
#define HCI_HOST_ACL_PACKET_NUM 3
#define HCI_HOST_SCO_PACKET_LEN 120
#define HCI_HOST_SCO_PACKET_NUM 3

// Secure Simple Pairing encrypts with AES-128: the software implementation.
#define ENABLE_SOFTWARE_AES128

// The Pico SDK compiles BTstack's packet log into every Bluetooth build, and
// that file needs this. The log itself stays off.
#define ENABLE_PRINTF_HEXDUMP

// BTstack HAL configuration
#define HAVE_EMBEDDED_TIME_MS

// map btstack_assert onto Pico SDK assert()
#define HAVE_ASSERT

#endif
