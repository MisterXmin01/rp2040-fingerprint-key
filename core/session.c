#include "session.h"

#include <string.h>

#include "keymap.h"
#include "wipe.h"

#define MAX_BAD_UNLOCKS 5

// Bounds-checked cursor over an incoming message.
typedef struct { const uint8_t *p; uint16_t left; bool bad; } rd_t;

static const uint8_t *take(rd_t *r, uint16_t n) {
  if (r->bad || r->left < n) { r->bad = true; return NULL; }
  const uint8_t *p = r->p;
  r->p += n;
  r->left = (uint16_t)(r->left - n);
  return p;
}
static uint8_t u8(rd_t *r) { const uint8_t *p = take(r, 1); return p ? *p : 0; }
static bool done(const rd_t *r) { return !r->bad && r->left == 0; }

typedef struct { uint8_t *b; uint16_t n; } wr_t;
static void put(wr_t *w, const void *d, uint16_t n) {
  if (w->n + n > FK_TX_MAX) return;
  memcpy(w->b + w->n, d, n);
  w->n = (uint16_t)(w->n + n);
}
static void put8(wr_t *w, uint8_t v) { put(w, &v, 1); }
static void put_str(wr_t *w, const char *s, uint8_t n) { put8(w, n); put(w, s, n); }

static bool bit(const uint8_t *m, uint8_t i) { return m[i >> 3] >> (i & 7) & 1; }
static void set_bit(uint8_t *m, uint8_t i) { m[i >> 3] |= (uint8_t)(1u << (i & 7)); }
static void clr_bit(uint8_t *m, uint8_t i) { m[i >> 3] &= (uint8_t)~(1u << (i & 7)); }

void fk_session_begin(fk_session_t *s, const fk_platform_t *io, const fk_vault_t *v,
                      const uint8_t *prot_key) {
  memset(s, 0, sizeof *s);
  s->io = *io;
  s->vault = *v;
  if (prot_key && fk_pass_key_ok(v, prot_key)) {
    memcpy(s->prot_key, prot_key, FK_KEY_LEN);
    s->unlocked = true;
  }
}

void fk_session_end(fk_session_t *s) {
  for (int i = 0; i < 256; i++)
    if (bit(s->added, (uint8_t)i)) s->io.delete_template(s->io.ctx, (uint8_t)i);
  memset(s->added, 0, sizeof s->added);
}

static const uint8_t *pk(const fk_session_t *s) { return s->unlocked ? s->prot_key : NULL; }

static void write_state(const fk_session_t *s, wr_t *w) {
  const fk_vault_t *v = &s->vault;
  put8(w, v->layout);
  put8(w, v->options);
  put(w, &v->light, sizeof v->light);
  put8(w, v->pass_set);
  put8(w, s->unlocked);
  put(w, v->pass_salt, 16);
  put8(w, s->dirty);
  put8(w, s->io.bind_mode);
  put8(w, s->io.bt_state ? s->io.bt_state(s->io.ctx) : FK_BT_NONE);
  uint8_t n = 0;
  for (int i = 0; i < FK_MAX_ENTRIES; i++) n += v->entries[i].used;
  put8(w, n);
  for (uint8_t i = 0; i < FK_MAX_ENTRIES; i++) {
    const fk_entry_t *e = &v->entries[i];
    if (!e->used) continue;
    put8(w, i);
    put8(w, e->flags);
    put_str(w, e->label, e->label_len);
  }
  put8(w, fk_finger_count(v));
  for (uint8_t i = 0; i < FK_MAX_FINGERS; i++) {
    const fk_finger_t *f = &v->fingers[i];
    if (!f->used) continue;
    put8(w, i);
    put_str(w, f->label, f->label_len);
    put(w, f->map, sizeof f->map);
  }
}

// Every password that can be read right now must still be typeable.
static bool layout_fits(const fk_session_t *s, uint8_t layout) {
  uint8_t secret[FK_SECRET_MAX], len;
  bool ok = true;
  for (uint8_t i = 0; i < FK_MAX_ENTRIES; i++)
    if (fk_entry_read(&s->vault, i, pk(s), secret, &len) == FK_OK &&
        !fk_typeable(layout, secret, len)) ok = false;
  fk_wipe(secret, sizeof secret);
  return ok;
}

static fk_status_t op_entry_put(fk_session_t *s, rd_t *r, wr_t *w) {
  uint8_t idx = u8(r), flags = u8(r), llen = u8(r);
  const uint8_t *label = take(r, llen);
  uint8_t slen = u8(r);
  const uint8_t *secret = slen ? take(r, slen) : NULL;
  if (!done(r)) return FK_ERR_ARG;
  if (secret && !fk_typeable(s->vault.layout, secret, slen)) return FK_ERR_UNTYPEABLE;
  fk_status_t st = fk_entry_put(&s->vault, &idx, flags, (const char *)label, llen, secret, slen, pk(s));
  if (st == FK_OK) put8(w, idx);
  return st;
}

static fk_status_t op_enroll(fk_session_t *s, rd_t *r, wr_t *w) {
  uint8_t llen = u8(r);
  const uint8_t *label = take(r, llen);
  if (!done(r) || !fk_label_ok((const char *)label, llen)) return FK_ERR_ARG;
  if (fk_finger_count(&s->vault) == FK_MAX_FINGERS) return FK_ERR_FULL;
  uint8_t slot, idx;
  fk_status_t st = s->io.enroll(s->io.ctx, s->removed, &slot);
  if (st != FK_OK) return st;
  st = fk_finger_add(&s->vault, slot, (const char *)label, llen, &idx);
  if (st != FK_OK) { s->io.delete_template(s->io.ctx, slot); return st; }
  set_bit(s->added, slot);
  put8(w, idx);
  return FK_OK;
}

static fk_status_t op_finger_delete(fk_session_t *s, uint8_t idx) {
  if (idx >= FK_MAX_FINGERS || !s->vault.fingers[idx].used) return FK_ERR_NOT_FOUND;
  uint8_t slot = s->vault.fingers[idx].slot;
  if (bit(s->added, slot)) {
    s->io.delete_template(s->io.ctx, slot);
    clr_bit(s->added, slot);
  } else {
    set_bit(s->removed, slot);  // erased from the sensor only after saving
  }
  return fk_finger_delete(&s->vault, idx);
}

static fk_status_t op_commit(fk_session_t *s) {
  if (fk_finger_count(&s->vault) == 0) return FK_ERR_ARG;  // would lock the owner out
  fk_status_t st = s->io.commit(s->io.ctx, &s->vault);
  if (st != FK_OK) return st;
  memset(s->added, 0, sizeof s->added);
  for (int i = 0; i < 256; i++)
    if (bit(s->removed, (uint8_t)i)) s->io.delete_template(s->io.ctx, (uint8_t)i);
  memset(s->removed, 0, sizeof s->removed);
  s->dirty = false;
  return FK_OK;
}

static fk_status_t op_unlock(fk_session_t *s, const uint8_t *stretched) {
  uint8_t key[FK_KEY_LEN];
  fk_status_t st = fk_pass_unlock(&s->vault, stretched, key);
  if (st == FK_OK) {
    memcpy(s->prot_key, key, FK_KEY_LEN);
    s->unlocked = true;
    s->bad_unlocks = 0;
  } else if (st == FK_ERR_PASSPHRASE && ++s->bad_unlocks >= MAX_BAD_UNLOCKS) {
    s->exit = true;  // back to button + finger before trying again
  }
  fk_wipe(key, sizeof key);
  return st;
}

static void forget_key(fk_session_t *s) {
  fk_wipe(s->prot_key, sizeof s->prot_key);
  s->unlocked = false;
}

void fk_session_handle(fk_session_t *s, const uint8_t *msg, uint16_t len) {
  rd_t r = {msg, len, false};
  wr_t w = {s->tx, 0};
  uint8_t op = u8(&r);
  fk_status_t st = FK_ERR_ARG;
  bool changes = false;
  put8(&w, op | 0x80);
  put8(&w, 0);

  switch (op) {
    case FK_OP_HELLO: {
      uint8_t ver = u8(&r);
      const uint8_t *seed = take(&r, 32);
      if (!done(&r) || ver != FK_PROTO_VERSION) break;
      s->io.add_entropy(s->io.ctx, seed, 32);
      put8(&w, FK_PROTO_VERSION);
      put_str(&w, FK_VERSION_STRING, sizeof FK_VERSION_STRING - 1);
      put8(&w, FK_MAX_ENTRIES);
      put8(&w, FK_MAX_FINGERS);
      put8(&w, FK_LABEL_MAX);
      put8(&w, FK_SECRET_MAX);
      put8(&w, FK_CONTEXTS);
      put8(&w, fk_layout_count());
      for (uint8_t i = 0; i < fk_layout_count(); i++)
        put_str(&w, fk_layout_name(i), (uint8_t)strlen(fk_layout_name(i)));
      st = FK_OK;
      break;
    }
    case FK_OP_STATE:
      if (!done(&r)) break;
      write_state(s, &w);
      st = FK_OK;
      break;
    case FK_OP_ENTRY_PUT:
      st = op_entry_put(s, &r, &w);
      changes = true;
      break;
    case FK_OP_ENTRY_DELETE: {
      uint8_t idx = u8(&r);
      if (done(&r)) st = fk_entry_delete(&s->vault, idx);
      changes = true;
      break;
    }
    case FK_OP_FINGER_ENROLL:
      st = op_enroll(s, &r, &w);
      changes = true;
      break;
    case FK_OP_FINGER_PUT: {
      uint8_t idx = u8(&r), llen = u8(&r);
      const uint8_t *label = take(&r, llen), *map = take(&r, 1 + FK_CONTEXTS);
      if (done(&r)) st = fk_finger_put(&s->vault, idx, (const char *)label, llen, map);
      changes = true;
      break;
    }
    case FK_OP_FINGER_DELETE: {
      uint8_t idx = u8(&r);
      if (done(&r)) st = op_finger_delete(s, idx);
      changes = true;
      break;
    }
    case FK_OP_CANCEL:  // only meaningful while something is waiting
      if (done(&r)) st = FK_OK;
      break;
    case FK_OP_OPTIONS: {
      uint8_t layout = u8(&r), opts = u8(&r);
      const uint8_t *l = take(&r, sizeof(fk_light_t));
      if (!done(&r) || layout >= fk_layout_count() || (opts & ~FK_OPT_FLAGS) ||
          !fk_light_ok((const fk_light_t *)l)) break;
      if (!layout_fits(s, layout)) { st = FK_ERR_UNTYPEABLE; break; }
      s->vault.layout = layout;
      s->vault.options = opts;
      memcpy(&s->vault.light, l, sizeof s->vault.light);
      st = FK_OK;
      changes = true;
      break;
    }
    case FK_OP_PASS_SALT:
      if (!done(&r)) break;
      s->salt_ready = fk_random(s->salt, sizeof s->salt);
      if (s->salt_ready) put(&w, s->salt, sizeof s->salt);
      st = s->salt_ready ? FK_OK : FK_ERR_CRYPTO;
      break;
    case FK_OP_PASS_SET: {
      const uint8_t *k = take(&r, 32);
      if (!done(&r) || !s->salt_ready) break;
      st = fk_pass_set(&s->vault, s->salt, k, pk(s), s->prot_key);
      if (st == FK_OK) s->unlocked = true;
      s->salt_ready = false;
      changes = true;
      break;
    }
    case FK_OP_PASS_UNLOCK: {
      const uint8_t *k = take(&r, 32);
      if (done(&r)) st = op_unlock(s, k);
      break;
    }
    case FK_OP_PASS_REMOVE:
      if (!done(&r)) break;
      st = s->vault.pass_set && !s->unlocked ? FK_ERR_LOCKED : fk_pass_remove(&s->vault);
      if (st == FK_OK) forget_key(s);
      changes = true;
      break;
    case FK_OP_PASS_FORGET:
      if (!done(&r)) break;
      fk_pass_forget(&s->vault);
      forget_key(s);
      st = FK_OK;
      changes = true;
      break;
    case FK_OP_COMMIT:
      if (done(&r)) st = op_commit(s);
      break;
    case FK_OP_EXIT:
      if (!done(&r)) break;
      s->exit = true;
      st = FK_OK;
      break;
    case FK_OP_FACTORY_RESET:
      if (done(&r)) st = s->io.factory_reset(s->io.ctx);
      if (st == FK_OK) s->exit = true;
      break;
    case FK_OP_BT_PAIR:
      if (done(&r) && s->io.bt_pair) st = s->io.bt_pair(s->io.ctx);
      break;
    case FK_OP_BT_FORGET:
      if (done(&r) && s->io.bt_forget) st = s->io.bt_forget(s->io.ctx);
      break;
    default:
      break;
  }

  if (st == FK_OK) { if (changes) s->dirty = true; }
  else w.n = 2;  // an error carries no data
  s->tx[1] = (uint8_t)st;
  s->io.send(s->io.ctx, s->tx, w.n);
}
