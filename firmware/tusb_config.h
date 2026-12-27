#pragma once

#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUD_ENDPOINT0_SIZE 64

// Keyboard + optional hint interface, or config interface + config drive.
// No serial port, no debug output, no vendor reset interface.
#define CFG_TUD_HID 2
#define CFG_TUD_HID_EP_BUFSIZE 64
#define CFG_TUD_MSC 1
#define CFG_TUD_MSC_EP_BUFSIZE 512
#define CFG_TUD_CDC 0
#define CFG_TUD_VENDOR 0
