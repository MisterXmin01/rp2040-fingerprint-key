#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "platform.h"

// BOOT is wired to the flash chip-select line. It can be read at run time by
// briefly letting go of that line, with everything else stopped and this
// function running from RAM.
bool __no_inline_not_in_flash_func(boot_pressed)(void) {
  const uint cs = 1;
  uint32_t irq = save_and_disable_interrupts();
  hw_write_masked(&ioqspi_hw->io[cs].ctrl,
                  GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                  IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
  for (volatile int i = 0; i < 1000; i++) {}
  bool pressed = !(sio_hw->gpio_hi_in & (1u << cs));
  hw_write_masked(&ioqspi_hw->io[cs].ctrl,
                  GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                  IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
  restore_interrupts(irq);
  return pressed;
}
