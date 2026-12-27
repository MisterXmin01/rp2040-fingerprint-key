#include "utf8.h"

bool fk_utf8_next(const uint8_t **p, const uint8_t *end, uint32_t *cp) {
  const uint8_t *s = *p;
  if (s >= end) return false;
  uint32_t c = *s++;
  int extra;
  uint32_t min;
  if (c < 0x80) { *cp = c; *p = s; return true; }
  if ((c & 0xE0) == 0xC0) { extra = 1; min = 0x80; c &= 0x1F; }
  else if ((c & 0xF0) == 0xE0) { extra = 2; min = 0x800; c &= 0x0F; }
  else if ((c & 0xF8) == 0xF0) { extra = 3; min = 0x10000; c &= 0x07; }
  else return false;
  if (end - s < extra) return false;
  while (extra--) {
    if ((*s & 0xC0) != 0x80) return false;
    c = (c << 6) | (*s++ & 0x3F);
  }
  if (c < min || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return false;
  *cp = c;
  *p = s;
  return true;
}
