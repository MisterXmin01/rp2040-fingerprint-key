#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "platform.h"

// The last two sectors of flash.
#define SECTOR(i) (PICO_FLASH_SIZE_BYTES - (2u - (uint)(i)) * FLASH_SECTOR_SIZE)
_Static_assert(FLASH_SECTOR == FLASH_SECTOR_SIZE, "sector size");

const void *flash_sector(int i) { return (const void *)(XIP_BASE + SECTOR(i)); }

void flash_erase(int i) {
  uint32_t irq = save_and_disable_interrupts();
  flash_range_erase(SECTOR(i), FLASH_SECTOR_SIZE);
  restore_interrupts(irq);
}

void flash_write(int i, const uint8_t data[FLASH_SECTOR]) {
  uint32_t irq = save_and_disable_interrupts();
  flash_range_program(SECTOR(i), data, FLASH_SECTOR_SIZE);
  restore_interrupts(irq);
}
