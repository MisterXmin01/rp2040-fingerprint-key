#include <string.h>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "platform.h"
#include "wipe.h"

// The last two sectors of flash. A firmware update does not touch them.
#define SECTOR(i) (PICO_FLASH_SIZE_BYTES - (2u - (i)) * FLASH_SECTOR_SIZE)
#define SLOT(i)   ((const fk_slot_t *)(XIP_BASE + SECTOR(i)))

static uint8_t page_buf[FLASH_SECTOR_SIZE] __attribute__((aligned(4)));

static void erase(int i) {
  uint32_t irq = save_and_disable_interrupts();
  flash_range_erase(SECTOR(i), FLASH_SECTOR_SIZE);
  restore_interrupts(irq);
  pump();
}

static int newest(void) {
  bool a = fk_slot_plausible(SLOT(0)), b = fk_slot_plausible(SLOT(1));
  if (a && b) return SLOT(1)->seq > SLOT(0)->seq ? 1 : 0;
  return a ? 0 : b ? 1 : -1;
}

uint8_t store_bind_mode(void) {
  int i = newest();
  return i < 0 ? 0 : SLOT(i)->bind_mode;
}

store_state_t store_load(const fk_hw_t *hw, fk_vault_t *v) {
  int i = newest();
  if (i < 0) return STORE_EMPTY;
  // If power failed while writing the newest copy, the previous one still opens.
  if (fk_slot_open(SLOT(i), hw, v) || fk_slot_open(SLOT(1 - i), hw, v)) return STORE_OK;
  return STORE_FOREIGN;
}

bool store_save(const fk_hw_t *hw, const fk_vault_t *v) {
  static fk_vault_t check;
  // Overwrite the copy that is not the one currently in use.
  int cur = newest();
  if (cur >= 0 && !fk_slot_open(SLOT(cur), hw, &check)) cur = 1 - cur;
  int dst = cur < 0 ? 0 : 1 - cur;
  uint32_t seq = 1;
  for (int i = 0; i < 2; i++)
    if (fk_slot_plausible(SLOT(i)) && SLOT(i)->seq >= seq) seq = SLOT(i)->seq + 1;

  memset(page_buf, 0xFF, sizeof page_buf);
  bool ok = fk_slot_seal((fk_slot_t *)page_buf, v, seq, hw);
  if (ok) {
    erase(dst);
    uint32_t irq = save_and_disable_interrupts();
    flash_range_program(SECTOR(dst), page_buf, FLASH_SECTOR_SIZE);
    restore_interrupts(irq);
    ok = fk_slot_open(SLOT(dst), hw, &check) && fk_equal(&check, v, sizeof check);
    // Only now drop the old copy. Its key goes with it, so deleted passwords
    // cannot be recovered from flash.
    erase(ok ? 1 - dst : dst);
  }
  fk_wipe(&check, sizeof check);
  fk_wipe(page_buf, sizeof page_buf);
  return ok;
}

void store_erase(void) {
  erase(0);
  erase(1);
}
