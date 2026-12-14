/*
 * The open link policy: the Pico is always discoverable and pairs with
 * anyone, without a passkey.
 */

#include <stdio.h>

#include "btstack.h"

#include "bt_policy.h"

void policy_init(bool trigger_held) {
    UNUSED(trigger_held);

    /* Be found: the Vita searches for keyboards by class and name. */
    gap_discoverable_control(1);
}

void policy_event(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);
    bd_addr_t addr;

    if (packet_type != HCI_EVENT_PACKET) return;

    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE:
            if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
                printf("Bluetooth is on. Pair from the Vita's Bluetooth Devices screen.\n");
            }
            break;

        case HCI_EVENT_USER_CONFIRMATION_REQUEST:
            /* Secure Simple Pairing, "just works": there is nothing to show
               or type on either side. */
            hci_event_user_confirmation_request_get_bd_addr(packet, addr);
            printf("Pairing with %s.\n", bd_addr_to_str(addr));
            gap_ssp_confirmation_response(addr);
            break;

        case HCI_EVENT_PIN_CODE_REQUEST:
            /* An old host that pairs the Bluetooth 2.0 way. */
            hci_event_pin_code_request_get_bd_addr(packet, addr);
            printf("Pairing with %s: passkey 0000.\n", bd_addr_to_str(addr));
            gap_pin_code_response(addr, "0000");
            break;

        default:
            break;
    }
}

void policy_tick(uint32_t now_ms) {
    UNUSED(now_ms);
}

void policy_console_line(const char *line) {
    UNUSED(line);
}

bool policy_link_trusted(void) {
    return true;
}

bool policy_idle_led(uint32_t now_ms) {
    return now_ms % 1000 < 500; // waiting for the Vita: slow blink
}
