// Bluetooth Classic HID keyboard output, ported from the daisybell test image.
//
// BTstack is single threaded. Everything that calls into it runs on the task
// of the CYW43 async context: the setup, the packet handlers and the timer.
// The input task only fills a queue and wakes that context with
// async_context_set_work_pending().

#include "bt_hid.h"

#include <string.h>

#include <array>
#include <atomic>
#include <vector>

#include "FreeRTOS.h"
#include "base.h"
#include "bt_policy.h"
#include "btstack.h"
#include "config.h"
#include "hid_report.h"
#include "pico/async_context_freertos.h"
#include "pico/critical_section.h"
#include "pico/cyw43_arch.h"
#include "queue.h"
#include "task.h"
#include "utils.h"

#ifndef CONFIG_BT_LOCAL_NAME
#error "CONFIG_BT_LOCAL_NAME is required when Bluetooth is enabled"
#endif
#ifndef CONFIG_BT_DEVICE_NAME
#error "CONFIG_BT_DEVICE_NAME is required when Bluetooth is enabled"
#endif

// Defined in usb.cc. usb.h can't be included here, because TinyUSB and BTstack
// define clashing HID types.
void SetUSBWirelessLinkUp(bool up);

namespace {

constexpr UBaseType_t kBtTaskCore = 1;
constexpr UBaseType_t kBtTaskPriority = CONFIG_TASK_PRIORITY - 1;
constexpr configSTACK_DEPTH_TYPE kBtTaskStackWords = 2048;
constexpr configSTACK_DEPTH_TYPE kInitTaskStackWords = 1024;
constexpr UBaseType_t kReportQueueLen = 32;
constexpr uint32_t kTickMs = 10;
constexpr size_t kReportLen = 8;

// The highest keycode the report descriptor below can express.
constexpr uint8_t kMaxDescriptorKeycode = 0x65;

// Peripheral, keyboard. The Vita lists devices by this and draws its keyboard
// icon for it.
constexpr uint32_t kKeyboardClassOfDevice = 0x002540;

// The standard keyboard report: a modifier byte, a reserved byte, six key
// slots, and the LED byte the host sends back. It has report ID 1: BTstack's
// HID driver works out report sizes by ID.
constexpr uint8_t kKeyboardReportId = 0x01;

const uint8_t keyboard_report_descriptor[] = {
    0x05, 0x01,  // Usage Page (Generic Desktop)
    0x09, 0x06,  // Usage (Keyboard)
    0xa1, 0x01,  // Collection (Application)
    0x85, 0x01,  //   Report ID (1)
    0x05, 0x07,  //   Usage Page (Keyboard/Keypad)
    0x19, 0xe0,  //   Usage Minimum (Left Control)
    0x29, 0xe7,  //   Usage Maximum (Right GUI)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x01,  //   Logical Maximum (1)
    0x75, 0x01,  //   Report Size (1)
    0x95, 0x08,  //   Report Count (8)
    0x81, 0x02,  //   Input (Data, Variable, Absolute): modifiers
    0x95, 0x01,  //   Report Count (1)
    0x75, 0x08,  //   Report Size (8)
    0x81, 0x01,  //   Input (Constant): reserved
    0x95, 0x05,  //   Report Count (5)
    0x75, 0x01,  //   Report Size (1)
    0x05, 0x08,  //   Usage Page (LEDs)
    0x19, 0x01,  //   Usage Minimum (Num Lock)
    0x29, 0x05,  //   Usage Maximum (Kana)
    0x91, 0x02,  //   Output (Data, Variable, Absolute): LEDs
    0x95, 0x01,  //   Report Count (1)
    0x75, 0x03,  //   Report Size (3)
    0x91, 0x03,  //   Output (Constant): LED padding
    0x95, 0x06,  //   Report Count (6)
    0x75, 0x08,  //   Report Size (8)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x65,  //   Logical Maximum (101)
    0x05, 0x07,  //   Usage Page (Keyboard/Keypad)
    0x19, 0x00,  //   Usage Minimum (0)
    0x29, 0x65,  //   Usage Maximum (101)
    0x81, 0x00,  //   Input (Data, Array): keys
    0xc0,        // End Collection
};

////////////////////////////////////////////////////////////////////////////////
// State shared between the input task and the Bluetooth context.
////////////////////////////////////////////////////////////////////////////////

async_context_freertos_t bt_context;
async_when_pending_worker_t send_worker;

// Every report that changed, in order. Keeps each key transition, so a quick
// tap is not lost to the connection interval.
QueueHandle_t report_queue;

// The newest report, for when the queue overflowed or a host just connected.
critical_section_t latest_lock;
uint8_t latest_report[kReportLen];
std::atomic<bool> overflow{false};

// Set once BTstack is set up and may be woken.
std::atomic<bool> bt_ready{false};

////////////////////////////////////////////////////////////////////////////////
// State owned by the Bluetooth context.
////////////////////////////////////////////////////////////////////////////////

uint16_t hid_cid;       // the HID connection, 0 while there is none
bool send_pending;      // waiting for HID_SUBEVENT_CAN_SEND_NOW
uint8_t input_report[kReportLen];  // the last report sent
uint8_t led_state;      // the last LED byte the host sent
bool led_on;            // the last value written to the status LED
btstack_timer_source_t tick_timer;
btstack_packet_callback_registration_t hci_event_callback_registration;

void DrainQueue() {
  uint8_t discard[kReportLen];
  while (xQueueReceive(report_queue, discard, 0) == pdTRUE) {
  }
}

bool HasPendingReports() {
  return uxQueueMessagesWaiting(report_queue) > 0 || overflow.load();
}

// Asks BTstack for a slot on the interrupt channel.
void RequestSend() {
  if (hid_cid != 0 && !send_pending) {
    send_pending = true;
    hid_device_request_can_send_now_event(hid_cid);
  }
}

// Runs on the Bluetooth context when the input task queued a report.
void SendWorkerDoWork(async_context_t* context,
                      async_when_pending_worker_t* worker) {
  (void)context;
  (void)worker;
  if (HasPendingReports()) {
    RequestSend();
  }
}

// The interrupt channel can take a report.
void SendNextReport() {
  send_pending = false;
  // The slot can arrive after the link stopped being trusted.
  if (!policy_link_trusted()) {
    return;
  }

  uint8_t report[kReportLen];
  if (xQueueReceive(report_queue, report, 0) != pdTRUE) {
    // The queue is empty. After an overflow, or on a new connection, the
    // newest report is the one that matters.
    if (!overflow.exchange(false)) {
      return;
    }
    critical_section_enter_blocking(&latest_lock);
    memcpy(report, latest_report, kReportLen);
    critical_section_exit(&latest_lock);
  }
  memcpy(input_report, report, kReportLen);

  // 0xa1 marks an input report. The report ID follows it, except in the plain
  // boot protocol, which has no report IDs.
  uint8_t message[2 + kReportLen] = {0xa1, kKeyboardReportId};
  const size_t id = hid_device_in_boot_protocol_mode(hid_cid) ? 0 : 1;
  memcpy(message + 1 + id, report, kReportLen);
  hid_device_send_interrupt_message(hid_cid, message, 1 + id + kReportLen);

  if (HasPendingReports()) {
    RequestSend();
  }
}

void PacketHandler(uint8_t packet_type, uint16_t channel, uint8_t* packet,
                   uint16_t size) {
  // Pairing and link security are the policy's. Everything here is the
  // keyboard itself.
  policy_event(packet_type, channel, packet, size);

  if (packet_type != HCI_EVENT_PACKET ||
      hci_event_packet_get_type(packet) != HCI_EVENT_HID_META) {
    return;
  }

  bd_addr_t addr;
  switch (hci_event_hid_meta_get_subevent_code(packet)) {
    case HID_SUBEVENT_CONNECTION_OPENED:
      if (hid_subevent_connection_opened_get_status(packet) != 0) {
        hid_cid = 0;
        break;
      }
      hid_cid = hid_subevent_connection_opened_get_hid_cid(packet);
      SetUSBWirelessLinkUp(true);
      hid_subevent_connection_opened_get_bd_addr(packet, addr);
      printf("Connected to %s.\n", bd_addr_to_str(addr));
      // Keys typed while no host was connected are stale. Send the newest
      // report so that the host has the current state.
      DrainQueue();
      overflow = true;
      RequestSend();
      break;

    case HID_SUBEVENT_CONNECTION_CLOSED:
      hid_cid = 0;
      SetUSBWirelessLinkUp(false);
      send_pending = false;
      DrainQueue();
      overflow = false;
      printf("Disconnected. Waiting for a host.\n");
      break;

    case HID_SUBEVENT_CAN_SEND_NOW:
      SendNextReport();
      break;

    case HID_SUBEVENT_SUSPEND:
      printf("The host suspended the keyboard.\n");
      break;

    case HID_SUBEVENT_VIRTUAL_CABLE_UNPLUG:
      printf("The host unplugged the keyboard.\n");
      break;

    default:
      break;
  }
}

// The host asks for the keyboard's state.
int ReportRequest(uint16_t cid, hid_report_type_t report_type,
                  uint16_t report_id, int* report_size, uint8_t* report) {
  (void)cid;
  (void)report_id;
  switch (report_type) {
    case HID_REPORT_TYPE_INPUT:
      // Over a link that is not trusted, the host learns no key state.
      memset(report, 0, kReportLen);
      if (policy_link_trusted()) {
        memcpy(report, input_report, kReportLen);
      }
      *report_size = kReportLen;
      return 1;
    case HID_REPORT_TYPE_OUTPUT:
      report[0] = led_state;
      *report_size = 1;
      return 1;
    default:
      return -1;
  }
}

// The host sets the LEDs. The report starts with the report ID. Nothing shows
// them: the output is kept so that the host can read it back.
void ReportSet(uint16_t cid, hid_report_type_t report_type, int report_size,
               uint8_t* report) {
  (void)cid;
  if (report_type == HID_REPORT_TYPE_OUTPUT && report_size == 2 &&
      report[0] == kKeyboardReportId) {
    led_state = report[1];
  }
}

// Runs every kTickMs on the Bluetooth context.
void Tick(btstack_timer_source_t* timer) {
  const uint32_t now = btstack_run_loop_get_time_ms();

  policy_tick(now);

  // The LED hangs off the radio chip, so only write it when it changes.
  const bool on = hid_cid != 0 ? true : policy_idle_led(now);
  if (on != led_on) {
    led_on = on;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on);
  }

  btstack_run_loop_set_timer(timer, kTickMs);
  btstack_run_loop_add_timer(timer);
}

// Runs on the Bluetooth context through async_context_execute_sync().
uint32_t SetupBtstack(void* param) {
  (void)param;

  policy_init(/*trigger_held=*/false);

  gap_set_class_of_device(kKeyboardClassOfDevice);
  // BTstack swaps the zeroes in the name for the Pico's Bluetooth address, so
  // two Picos never share a name.
  gap_set_local_name(CONFIG_BT_LOCAL_NAME);
  gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_ROLE_SWITCH |
                                       LM_LINK_POLICY_ENABLE_SNIFF_MODE);
  gap_set_allow_role_switch(true);

  l2cap_init();
  sdp_init();

  // The service record the host reads before it connects. The Pico never pages
  // the host and cannot wake it, so it says so.
  static uint8_t hid_service_buffer[300];
  hid_sdp_record_t hid_params = {
      .hid_device_subclass = 0x2540,  // keyboard
      .hid_country_code = 33,         // US
      .hid_virtual_cable = 0,
      .hid_remote_wake = 0,
      .hid_reconnect_initiate = 0,
      .hid_normally_connectable = true,
      .hid_boot_device = true,
      .hid_ssr_host_max_latency = 1600,
      .hid_ssr_host_min_timeout = 3200,
      .hid_supervision_timeout = 3200,
      .hid_descriptor = keyboard_report_descriptor,
      .hid_descriptor_size = sizeof(keyboard_report_descriptor),
      .device_name = CONFIG_BT_DEVICE_NAME,
  };
  hid_create_sdp_record(hid_service_buffer, sdp_create_service_record_handle(),
                        &hid_params);
  btstack_assert(de_get_len(hid_service_buffer) <= sizeof(hid_service_buffer));
  sdp_register_service(hid_service_buffer);

  // Boot protocol as well as report protocol: a host may fall back to the
  // plain eight-byte report.
  hid_device_init(true, sizeof(keyboard_report_descriptor),
                  keyboard_report_descriptor);
  hid_device_register_packet_handler(PacketHandler);
  hid_device_register_report_request_callback(ReportRequest);
  hid_device_register_set_report_callback(ReportSet);

  hci_event_callback_registration.callback = &PacketHandler;
  hci_add_event_handler(&hci_event_callback_registration);

  send_worker.do_work = SendWorkerDoWork;
  async_context_add_when_pending_worker(&bt_context.core, &send_worker);

  btstack_run_loop_set_timer_handler(&tick_timer, Tick);
  btstack_run_loop_set_timer(&tick_timer, kTickMs);
  btstack_run_loop_add_timer(&tick_timer);

  hci_power_control(HCI_POWER_ON);

  bt_ready = true;
  return 0;
}

// Starts the CYW43 driver and BTstack, then ends. It is a task because
// cyw43_arch_init() waits on the async context, which needs the scheduler.
void BtInitTask(void* parameter) {
  (void)parameter;

  async_context_freertos_config_t config =
      async_context_freertos_default_config();
  config.task_core_id = kBtTaskCore;
  config.task_priority = kBtTaskPriority;
  config.task_stack_size = kBtTaskStackWords;

  if (!async_context_freertos_init(&bt_context, &config)) {
    LOG_ERROR("Bluetooth: can't create the async context.");
    vTaskDelete(NULL);
  }
  cyw43_arch_set_async_context(&bt_context.core);

  if (cyw43_arch_init() != PICO_OK) {
    LOG_ERROR("Bluetooth: cyw43_arch_init failed.");
    vTaskDelete(NULL);
  }

  async_context_execute_sync(&bt_context.core, SetupBtstack, NULL);
  vTaskDelete(NULL);
}

}  // namespace

class BTKeyboardOutput : public KeyboardOutputDevice {
 public:
  BTKeyboardOutput() {
    report_queue = xQueueCreate(kReportQueueLen, kReportLen);
    critical_section_init(&latest_lock);
    if (report_queue == NULL ||
        xTaskCreateAffinitySet(&BtInitTask, "bt_init", kInitTaskStackWords,
                               NULL, kBtTaskPriority, 1u << kBtTaskCore,
                               NULL) != pdPASS) {
      LOG_ERROR("Bluetooth: can't start the init task.");
    }
  }

  // Nothing to do here: reports are sent from the Bluetooth context.
  void OutputTick() override {}

  void SetConfigMode(bool is_config_mode) override {
    is_config_mode_ = is_config_mode;
  }

  void StartOfInputTick() override {
    report_.fill(0);
    slot_count_ = 0;
  }

  void FinalizeInputTickOutput() override {
    // Don't report key strokes to the host while in config mode.
    if (is_config_mode_) {
      report_.fill(0);
    }
    if (report_ == last_queued_) {
      return;
    }

    critical_section_enter_blocking(&latest_lock);
    memcpy(latest_report, report_.data(), kReportLen);
    critical_section_exit(&latest_lock);

    if (xQueueSend(report_queue, report_.data(), 0) != pdTRUE) {
      // The newest report is still delivered, from the snapshot above.
      overflow = true;
    }
    last_queued_ = report_;

    if (bt_ready) {
      async_context_set_work_pending(&bt_context.core, &send_worker);
    }
  }

  void SendKeycode(uint8_t keycode) override {
    if (keycode > kMaxDescriptorKeycode && !IsModifierKeycode(keycode)) {
      // The report descriptor can't express it.
      return;
    }
    BootReportAddKeycode(report_.data(), &slot_count_, keycode);
  }

  void SendKeycode(const std::vector<uint8_t>& keycode) override {
    for (const uint8_t code : keycode) {
      SendKeycode(code);
    }
  }

  // The report descriptor has no consumer page.
  void SendConsumerKeycode(uint16_t keycode) override {}

  void ChangeActiveLayers(const std::vector<bool>& layers) override {}

 private:
  std::array<uint8_t, kReportLen> report_{};
  std::array<uint8_t, kReportLen> last_queued_{};
  uint8_t slot_count_ = 0;
  std::atomic<bool> is_config_mode_{false};
};

Status RegisterBTKeyboardOutput(uint8_t tag) {
  return DeviceRegistry::RegisterKeyboardOutputDevice(
      tag, false, []() { return std::make_shared<BTKeyboardOutput>(); });
}
