// TinyUSB settings for FLYDEK: USB device with one HID (gamepad) interface.
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

// The Pico SDK already sets CFG_TUSB_MCU and CFG_TUSB_OS.
#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS OPT_OS_PICO
#endif

// USB port 0 works as a device (not a host)
#define CFG_TUSB_RHPORT0_MODE   OPT_MODE_DEVICE

#define CFG_TUD_ENDPOINT0_SIZE  64

// Only HID. Everything else off.
#define CFG_TUD_HID             1
#define CFG_TUD_CDC             0
#define CFG_TUD_MSC             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

// Big enough for one 11-byte gamepad report
#define CFG_TUD_HID_EP_BUFSIZE  16

#endif