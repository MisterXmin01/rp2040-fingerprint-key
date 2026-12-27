#include "typer_probe.h"

#include <stdio.h>
#include <string.h>

#include "tusb.h"

uint8_t caps_lock_on;
static char *log_out;
static int presses, move_after, hint;
static uint32_t t;

uint32_t now_ms(void) { return t; }
void pump(void) { t++; }
void pause_ms(uint32_t ms) { t += ms; }
usb_mode_t usb_mode(void) { return USB_TYPE_HINTS; }
int usb_hint(void) { return move_after >= 0 && presses >= move_after ? 0 : hint; }
bool tud_hid_n_ready(uint8_t i) { (void)i; return true; }
bool tud_mounted(void) { return true; }
bool tud_suspended(void) { return false; }
bool tud_hid_n_keyboard_report(uint8_t i, uint8_t id, uint8_t mod, const uint8_t keys[6]) {
  (void)i; (void)id;
  if (keys[0] || mod) { sprintf(log_out + strlen(log_out), "%02X/%02X ", keys[0], mod); presses++; }
  return true;
}
void probe_reset(bool caps, int after) { caps_lock_on = caps; move_after = after; presses = 0; hint = after >= 0 ? 2 : -1; }
type_result_t probe_type(uint8_t layout, uint8_t flags, const char *text, char *log) {
  log_out = log;
  log[0] = 0;
  return type_secret(layout, flags, (const uint8_t *)text, (uint8_t)strlen(text), hint);
}
