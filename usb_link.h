#ifndef USB_LINK_H_
#define USB_LINK_H_

// Sets the wireless link state on the USB input, for the Bluetooth output.
// Defined in usb.cc. Declared here rather than in usb.h so bt_hid.cc can
// share the signature without including TinyUSB, which defines HID types
// that clash with BTstack's.
void SetUSBWirelessLinkUp(bool up);

#endif  // USB_LINK_H_
