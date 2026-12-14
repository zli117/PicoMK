/* The Bluetooth link policy: what the Pico answers when a device pairs with it
 * or connects to it.
 *
 * Each firmware image links exactly one implementation, chosen by
 * PICOMK_BT_POLICY in the config's board.cmake. bt_policy_open.c is always
 * discoverable and takes no passkey. The policy runs on the BTstack thread. */

#ifndef BT_POLICY_H_
#define BT_POLICY_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Configures the stack. Call it after cyw43_arch_init and before any
 * service or profile is initialized. `trigger_held` asks a policy to pair
 * again; PicoMK has no pairing trigger yet and passes false. */
void policy_init(bool trigger_held);

/* Sees every packet the firmware receives, before bt_hid.cc handles it. */
void policy_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size);

/* Runs about every ten milliseconds, for timeouts. */
void policy_tick(uint32_t now_ms);

/* Handles one line typed on the serial console. */
void policy_console_line(const char *line);

/* True when the connected host may receive key presses. */
bool policy_link_trusted(void);

/* The LED while no host is connected. Returns whether it is on. */
bool policy_idle_led(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
