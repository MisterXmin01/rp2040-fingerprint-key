#include "class/hid/hid.h"
#include "keymap.h"
#include "platform.h"
#include "utf8.h"

link_t link_now(void) { return usb_connected() ? LINK_USB : bt_connected() ? LINK_BT : LINK_NONE; }
int link_hint(link_t l) { return l == LINK_USB ? usb_hint() : l == LINK_BT ? bt_hint() : -1; }

static bool send(link_t l, uint8_t mod, uint8_t key) {
  return l == LINK_USB ? usb_send(mod, key) : l == LINK_BT && bt_send(mod, key);
}
static bool stroke(link_t l, uint8_t mod, uint8_t key) { return send(l, mod, key) && send(l, 0, 0); }

// The link stays the same to the end: if it breaks, the rest is not typed elsewhere.
type_result_t type_secret(link_t link, uint8_t layout, uint8_t flags, const uint8_t *text, uint8_t len, int hint) {
  if (link == LINK_NONE) return TYPE_NOT_CONNECTED;
  // All or nothing: half a password typed somewhere is still a leak.
  if (!fk_typeable(layout, text, len)) return TYPE_BAD_CHAR;

  bool ok = true;
  if (flags & FK_ENTRY_WINDOWS) {
    ok = stroke(link, 0, HID_KEY_BACKSPACE);  // dismisses the lock screen picture
    pause_ms(WAKE_DELAY_MS);
  }
  bool caps = link == LINK_USB ? usb_caps_lock() : bt_caps_lock();
  if (ok && caps) ok = stroke(link, 0, HID_KEY_CAPS_LOCK);

  const uint8_t *p = text, *end = text + len;
  bool moved = false;
  while (ok && p < end) {
    // If the desktop app says the focus has moved, stop at once.
    if (hint >= 0 && link_hint(link) != hint) { moved = true; break; }
    uint32_t cp;
    const fk_key_t *k = fk_utf8_next(&p, end, &cp) ? fk_key_for(layout, cp) : NULL;
    ok = k && stroke(link, k->mod1, k->key1) && (!k->key2 || stroke(link, k->mod2, k->key2));
  }
  if (ok && !moved && (flags & FK_ENTRY_ENTER)) ok = stroke(link, 0, HID_KEY_ENTER);
  if (caps) stroke(link, 0, HID_KEY_CAPS_LOCK);
  send(link, 0, 0);  // never leave a key held down
  return moved ? TYPE_ABORTED : ok ? TYPED : TYPE_NOT_CONNECTED;
}
