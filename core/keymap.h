// Character -> keystroke lookup for the supported keyboard layouts.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  uint16_t cp;
  uint8_t key1, mod1;  // USB HID usage and modifier bits
  uint8_t key2, mod2;  // second stroke after a dead key, or 0
} fk_key_t;

typedef struct {
  const char *name;
  const fk_key_t *keys;
  uint16_t count;
} fk_layout_t;

uint8_t fk_layout_count(void);
const char *fk_layout_name(uint8_t layout);
const fk_key_t *fk_key_for(uint8_t layout, uint32_t cp);
// True when every character of the UTF-8 text exists on this layout.
bool fk_typeable(uint8_t layout, const uint8_t *text, size_t len);
