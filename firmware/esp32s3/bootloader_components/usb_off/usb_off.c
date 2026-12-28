// After a reset, the ESP32-S3 connects its built-in debug port to the USB
// connector. Through it, a PC could stop the processor, read the flash and load
// other firmware, all without anyone touching the board. This runs before
// anything else in the bootloader and takes the port off the bus again, long
// before Windows would have noticed it. Holding BOOT while plugging in still
// works for updates, because then the chip never gets here.
#include "soc/usb_serial_jtag_reg.h"

void bootloader_hooks_include(void) {}  // makes the linker keep this file

void bootloader_before_init(void) {
  REG_SET_BIT(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
  REG_CLR_BIT(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_USB_PAD_ENABLE);
}
