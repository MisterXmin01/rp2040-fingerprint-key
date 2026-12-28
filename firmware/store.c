#include <string.h>

#include "platform.h"
#include "wipe.h"

#define SLOT(i) ((const fk_slot_t *)flash_sector(i))

static uint8_t page_buf[FLASH_SECTOR] __attribute__((aligned(4)));

static void erase(int i) {
  flash_erase(i);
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
    flash_write(dst, page_buf);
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
  erase(SECTOR_VAULT_A);
  erase(SECTOR_VAULT_B);
#if FK_BLUETOOTH
  erase(SECTOR_BOND);
#endif
}

#if FK_BLUETOOTH
#define BOND ((const fk_bond_slot_t *)flash_sector(SECTOR_BOND))

bool store_bond_load(const fk_hw_t *hw, fk_bond_t *b) { return fk_bond_open(BOND, hw, b); }

// One copy only: if power fails right here, the computer has to be paired again.
bool store_bond_save(const fk_hw_t *hw, const fk_bond_t *b) {
  fk_bond_t check;
  memset(page_buf, 0xFF, sizeof page_buf);
  bool ok = fk_bond_seal((fk_bond_slot_t *)page_buf, b, hw);
  if (ok) {
    erase(SECTOR_BOND);
    flash_write(SECTOR_BOND, page_buf);
    ok = fk_bond_open(BOND, hw, &check) && fk_equal(&check, b, sizeof check);
  }
  fk_wipe(&check, sizeof check);
  return ok;
}

void store_bond_erase(void) { erase(SECTOR_BOND); }
#endif
