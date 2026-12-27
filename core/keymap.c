#include "keymap.h"

#include "utf8.h"

#include "layouts.inc"

#define COUNT (sizeof layouts / sizeof layouts[0])

uint8_t fk_layout_count(void) { return COUNT; }
const char *fk_layout_name(uint8_t l) { return l < COUNT ? layouts[l].name : ""; }

// Scans the whole table on purpose: a search that stops early would make typing
// time depend on the characters of the password.
const fk_key_t *fk_key_for(uint8_t l, uint32_t cp) {
  const fk_key_t *found = NULL;
  if (l >= COUNT) return NULL;
  for (uint16_t i = 0; i < layouts[l].count; i++)
    if (layouts[l].keys[i].cp == cp) found = &layouts[l].keys[i];
  return found;
}

bool fk_typeable(uint8_t l, const uint8_t *p, size_t len) {
  const uint8_t *end = p + len;
  if (!len) return false;
  while (p < end) {
    uint32_t cp;
    if (!fk_utf8_next(&p, end, &cp) || !fk_key_for(l, cp)) return false;
  }
  return true;
}
