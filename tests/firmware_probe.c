#include "firmware_probe.h"

#include <stdio.h>
#include <string.h>

bool probe_cable = true, probe_radio;
uint8_t probe_flash[3][FLASH_SECTOR] __attribute__((aligned(4)));
int probe_power = -1;
static bool caps_lock;
static char *log_out;
static int presses, move_after, hint;
static uint32_t t;

uint32_t now_ms(void) { return t; }
void pump(void) { t++; }
void pause_ms(uint32_t ms) { t += ms; }

static bool key(bool up, const char *mark, uint8_t mod, uint8_t k) {
  if (up && (k || mod)) { sprintf(log_out + strlen(log_out), "%s%02X/%02X ", mark, k, mod); presses++; }
  return up;
}
static int hint_of(bool up) { return !up ? -1 : move_after >= 0 && presses >= move_after ? 0 : hint; }
bool usb_connected(void) { return probe_cable; }
bool usb_send(uint8_t mod, uint8_t k) { return key(probe_cable, "", mod, k); }
bool usb_caps_lock(void) { return caps_lock; }
int usb_hint(void) { return hint_of(probe_cable); }
bool bt_connected(void) { return probe_radio; }
bool bt_send(uint8_t mod, uint8_t k) { return key(probe_radio, "b", mod, k); }
bool bt_caps_lock(void) { return caps_lock; }
int bt_hint(void) { return hint_of(probe_radio); }

const void *flash_sector(int i) { return probe_flash[i]; }
static bool powered(void) { return probe_power < 0 || (probe_power > 0 && probe_power--); }
void flash_erase(int i) { if (powered()) memset(probe_flash[i], 0xFF, FLASH_SECTOR); }
void flash_write(int i, const uint8_t d[FLASH_SECTOR]) { if (powered()) memcpy(probe_flash[i], d, FLASH_SECTOR); }

void probe_reset(bool caps, int after) { caps_lock = caps; move_after = after; presses = 0; hint = after >= 0 ? 2 : -1; }
type_result_t probe_type(uint8_t layout, uint8_t flags, const char *text, char *log) {
  log_out = log;
  log[0] = 0;
  return type_secret(link_now(), layout, flags, (const uint8_t *)text, (uint8_t)strlen(text), hint);
}
