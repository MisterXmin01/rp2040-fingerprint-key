#include "board.h"
#include "keymap.h"
#include "platform.h"
#include "tusb.h"
#include "utf8.h"

extern uint8_t caps_lock_on;

static bool send(uint8_t mod, uint8_t key) {
  uint8_t keys[6] = {key};
  uint32_t t0 = now_ms();
  while (!tud_hid_n_ready(0)) {
    if (!tud_mounted() || now_ms() - t0 > 500) return false;
    pump();
  }
  if (!tud_hid_n_keyboard_report(0, 0, mod, keys)) return false;
  pause_ms(10);
  return true;
}

static bool stroke(uint8_t mod, uint8_t key) { return send(mod, key) && send(0, 0); }

type_result_t type_secret(uint8_t layout, uint8_t flags, const uint8_t *text, uint8_t len, int hint) {
  if (usb_mode() == USB_CONFIG || !tud_mounted() || tud_suspended()) return TYPE_NOT_CONNECTED;
  // All or nothing: half a password typed somewhere is still a leak.
  if (!fk_typeable(layout, text, len)) return TYPE_BAD_CHAR;

  bool ok = true;
  if (flags & FK_ENTRY_WINDOWS) {
    ok = stroke(0, HID_KEY_BACKSPACE);  // dismisses the lock screen picture
    pause_ms(WAKE_DELAY_MS);
  }
  bool caps = caps_lock_on;
  if (ok && caps) ok = stroke(0, HID_KEY_CAPS_LOCK);

  const uint8_t *p = text, *end = text + len;
  bool moved = false;
  while (ok && p < end) {
    // If the desktop app says the focus has moved, stop at once.
    if (hint >= 0 && usb_hint() != hint) { moved = true; break; }
    uint32_t cp;
    const fk_key_t *k = fk_utf8_next(&p, end, &cp) ? fk_key_for(layout, cp) : NULL;
    ok = k && stroke(k->mod1, k->key1) && (!k->key2 || stroke(k->mod2, k->key2));
  }
  if (ok && !moved && (flags & FK_ENTRY_ENTER)) ok = stroke(0, HID_KEY_ENTER);
  if (caps) stroke(0, HID_KEY_CAPS_LOCK);
  send(0, 0);  // never leave a key held down
  return moved ? TYPE_ABORTED : ok ? TYPED : TYPE_NOT_CONNECTED;
}
