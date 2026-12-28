#include "vault.h"

#include <string.h>

#include "utf8.h"
#include "wipe.h"

#define SLOT_AD_LEN offsetof(fk_slot_t, dev_key)
#define VAULT_KEY   "fpk vault v1"

static bool root_key(const uint8_t dev_key[FK_KEY_LEN], const fk_hw_t *hw, const char *purpose,
                     uint8_t out[FK_KEY_LEN]) {
  uint8_t ikm[1 + 32 + 32 + 8];
  if (hw->bind_mode != FK_BIND_NOTEPAD && hw->bind_mode != FK_BIND_SERIAL) return false;
  ikm[0] = hw->bind_mode;
  if (hw->bind_mode == FK_BIND_NOTEPAD) memcpy(ikm + 1, hw->sensor_secret, 32);
  else memset(ikm + 1, 0, 32);
  memcpy(ikm + 33, hw->sensor_serial, 32);
  memcpy(ikm + 65, hw->board_id, 8);
  bool ok = fk_kdf(dev_key, FK_KEY_LEN, ikm, sizeof ikm, purpose, out);
  fk_wipe(ikm, sizeof ikm);
  return ok;
}

static const fk_light_t default_light = {FK_LIGHT_OFF, FK_LIGHT_BREATHE, 1, 2};

bool fk_light_ok(const fk_light_t *l) {
  return l->show <= FK_LIGHT_READY && l->style <= FK_LIGHT_BREATHE && l->color >= 1 &&
         l->color <= 7 && l->sleep < FK_LIGHT_SLEEPS;
}

bool fk_vault_init(fk_vault_t *v) {
  memset(v, 0, sizeof *v);
  v->light = default_light;
  return fk_random(v->basic_key, FK_KEY_LEN);
}

bool fk_slot_plausible(const fk_slot_t *s) {
  return s->magic == FK_VAULT_MAGIC && s->version >= 1 && s->version <= FK_VAULT_VERSION;
}

// Version 1 ended before the light settings.
static size_t body_len(uint8_t version) {
  return version == 1 ? offsetof(fk_vault_t, light) : sizeof(fk_vault_t);
}

bool fk_slot_seal(fk_slot_t *s, const fk_vault_t *v, uint32_t seq, const fk_hw_t *hw) {
  return fk_slot_seal_as(FK_VAULT_VERSION, s, v, seq, hw);
}

bool fk_slot_seal_as(uint8_t version, fk_slot_t *s, const fk_vault_t *v, uint32_t seq,
                     const fk_hw_t *hw) {
  uint8_t key[FK_KEY_LEN];
  memset(s, 0, sizeof *s);
  s->magic = FK_VAULT_MAGIC;
  s->version = version;
  s->bind_mode = hw->bind_mode;
  s->seq = seq;
  // A fresh device key per save means a (key, nonce) pair never repeats, and
  // erasing an old sector destroys the only key that could open it.
  bool ok = fk_random(s->dev_key, FK_KEY_LEN) && fk_random(s->nonce, FK_NONCE_LEN) &&
            root_key(s->dev_key, hw, VAULT_KEY, key) &&
            fk_seal(key, s->nonce, (const uint8_t *)s, SLOT_AD_LEN,
                    (const uint8_t *)v, body_len(version), s->ct, s->tag);
  fk_wipe(key, sizeof key);
  if (!ok) fk_wipe(s, sizeof *s);
  return ok;
}

// Decrypted data is authenticated, but a firmware bug could still have saved
// nonsense. Everything used as an index is range-checked before it is trusted.
static bool sane(const fk_vault_t *v) {
  if ((v->options & ~FK_OPT_FLAGS) || !fk_light_ok(&v->light)) return false;
  for (int i = 0; i < FK_MAX_ENTRIES; i++) {
    const fk_entry_t *e = &v->entries[i];
    if (e->used > 1 || e->label_len > FK_LABEL_MAX || (e->flags & ~FK_ENTRY_FLAGS)) return false;
  }
  for (int i = 0; i < FK_MAX_FINGERS; i++) {
    const fk_finger_t *f = &v->fingers[i];
    if (f->used > 1 || f->label_len > FK_LABEL_MAX) return false;
    if (!f->used) continue;
    for (int c = 0; c <= FK_CONTEXTS; c++)
      if (f->map[c] != FK_NONE &&
          (f->map[c] >= FK_MAX_ENTRIES || !v->entries[f->map[c]].used)) return false;
  }
  return true;
}

bool fk_slot_open(const fk_slot_t *s, const fk_hw_t *hw, fk_vault_t *v) {
  uint8_t key[FK_KEY_LEN];
  if (!fk_slot_plausible(s) || s->bind_mode != hw->bind_mode) return false;
  bool ok = root_key(s->dev_key, hw, VAULT_KEY, key) &&
            fk_open(key, s->nonce, (const uint8_t *)s, SLOT_AD_LEN, s->ct,
                    body_len(s->version), (uint8_t *)v, s->tag);
  fk_wipe(key, sizeof key);
  if (ok && s->version == 1) v->light = default_light;
  if (ok && !sane(v)) ok = false;
  if (!ok) fk_wipe(v, sizeof *v);
  return ok;
}

// --- Bluetooth pairing ----------------------------------------------------

#define BOND_MAGIC  0x314C4246u  // "FBL1"
#define BOND_KEY    "fpk bluetooth v1"
#define BOND_AD_LEN offsetof(fk_bond_slot_t, dev_key)

bool fk_bond_seal(fk_bond_slot_t *s, const fk_bond_t *b, const fk_hw_t *hw) {
  uint8_t key[FK_KEY_LEN];
  memset(s, 0, sizeof *s);
  s->magic = BOND_MAGIC;
  s->bind_mode = hw->bind_mode;
  bool ok = fk_random(s->dev_key, FK_KEY_LEN) && fk_random(s->nonce, FK_NONCE_LEN) &&
            root_key(s->dev_key, hw, BOND_KEY, key) &&
            fk_seal(key, s->nonce, (const uint8_t *)s, BOND_AD_LEN,
                    (const uint8_t *)b, sizeof *b, s->ct, s->tag);
  fk_wipe(key, sizeof key);
  if (!ok) fk_wipe(s, sizeof *s);
  return ok;
}

bool fk_bond_open(const fk_bond_slot_t *s, const fk_hw_t *hw, fk_bond_t *b) {
  uint8_t key[FK_KEY_LEN];
  bool ok = s->magic == BOND_MAGIC && s->bind_mode == hw->bind_mode &&
            root_key(s->dev_key, hw, BOND_KEY, key) &&
            fk_open(key, s->nonce, (const uint8_t *)s, BOND_AD_LEN, s->ct, sizeof *b, (uint8_t *)b, s->tag);
  fk_wipe(key, sizeof key);
  if (!ok) fk_wipe(b, sizeof *b);
  return ok;
}

// --- passphrase -----------------------------------------------------------

static const uint8_t WRAP_AD[] = "fpk wrap v1";

static bool key_check(const uint8_t *prot_key, uint8_t out[8]) {
  uint8_t t[FK_KEY_LEN];
  bool ok = fk_kdf(NULL, 0, prot_key, FK_KEY_LEN, "fpk key check v1", t);
  memcpy(out, t, 8);
  fk_wipe(t, sizeof t);
  return ok;
}

bool fk_pass_key_ok(const fk_vault_t *v, const uint8_t prot_key[FK_KEY_LEN]) {
  uint8_t c[8];
  return v->pass_set && key_check(prot_key, c) && fk_equal(c, v->prot_check, sizeof c);
}

fk_status_t fk_pass_set(fk_vault_t *v, const uint8_t salt[16], const uint8_t stretched[32],
                        const uint8_t *current, uint8_t prot_key[FK_KEY_LEN]) {
  uint8_t kek[FK_KEY_LEN], pk[FK_KEY_LEN], nonce[FK_NONCE_LEN], tag[FK_TAG_LEN], ct[FK_KEY_LEN], chk[8];
  if (v->pass_set && (!current || !fk_pass_key_ok(v, current))) return FK_ERR_LOCKED;
  bool ok = true;
  if (v->pass_set) memcpy(pk, current, FK_KEY_LEN);  // change: keep the key, rewrap it
  else ok = fk_random(pk, FK_KEY_LEN);
  ok = ok && fk_random(nonce, sizeof nonce) && key_check(pk, chk) &&
       fk_kdf(salt, 16, stretched, 32, "fpk passphrase v1", kek) &&
       fk_seal(kek, nonce, WRAP_AD, sizeof WRAP_AD, pk, FK_KEY_LEN, ct, tag);
  if (ok) {
    memcpy(v->pass_salt, salt, 16);
    memcpy(v->wrap_nonce, nonce, sizeof nonce);
    memcpy(v->wrap_tag, tag, sizeof tag);
    memcpy(v->wrap_ct, ct, sizeof ct);
    memcpy(v->prot_check, chk, sizeof chk);
    v->pass_set = 1;
    memmove(prot_key, pk, FK_KEY_LEN);
  }
  fk_wipe(kek, sizeof kek);
  fk_wipe(pk, sizeof pk);
  return ok ? FK_OK : FK_ERR_CRYPTO;
}

fk_status_t fk_pass_unlock(const fk_vault_t *v, const uint8_t stretched[32],
                           uint8_t prot_key[FK_KEY_LEN]) {
  uint8_t kek[FK_KEY_LEN];
  if (!v->pass_set) return FK_ERR_NOT_FOUND;
  bool ok = fk_kdf(v->pass_salt, 16, stretched, 32, "fpk passphrase v1", kek) &&
            fk_open(kek, v->wrap_nonce, WRAP_AD, sizeof WRAP_AD, v->wrap_ct,
                    FK_KEY_LEN, prot_key, v->wrap_tag);
  fk_wipe(kek, sizeof kek);
  return ok ? FK_OK : FK_ERR_PASSPHRASE;
}

static void clear_wrap(fk_vault_t *v) {
  v->pass_set = 0;
  fk_wipe(v->pass_salt, sizeof v->pass_salt);
  fk_wipe(v->wrap_nonce, sizeof v->wrap_nonce);
  fk_wipe(v->wrap_tag, sizeof v->wrap_tag);
  fk_wipe(v->wrap_ct, sizeof v->wrap_ct);
  fk_wipe(v->prot_check, sizeof v->prot_check);
}

fk_status_t fk_pass_remove(fk_vault_t *v) {
  for (int i = 0; i < FK_MAX_ENTRIES; i++)
    if (v->entries[i].used && (v->entries[i].flags & FK_ENTRY_PROTECTED)) return FK_ERR_IN_USE;
  clear_wrap(v);
  return FK_OK;
}

void fk_pass_forget(fk_vault_t *v) {
  for (uint8_t i = 0; i < FK_MAX_ENTRIES; i++)
    if (v->entries[i].used && (v->entries[i].flags & FK_ENTRY_PROTECTED)) fk_entry_delete(v, i);
  clear_wrap(v);
}

// --- entries --------------------------------------------------------------

bool fk_label_ok(const char *label, uint8_t len) {
  if (len == 0 || len > FK_LABEL_MAX) return false;
  const uint8_t *p = (const uint8_t *)label, *end = p + len;
  while (p < end) {
    uint32_t cp;
    if (!fk_utf8_next(&p, end, &cp) || cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return false;
  }
  return true;
}

// Binds a sealed secret to its position and protection level, so ciphertext
// cannot be moved to a different entry or relabelled as unprotected.
static void entry_ad(uint8_t idx, uint8_t flags, uint8_t ad[3]) {
  ad[0] = 'E';
  ad[1] = idx;
  ad[2] = flags & FK_ENTRY_PROTECTED;
}

fk_status_t fk_entry_put(fk_vault_t *v, uint8_t *idx, uint8_t flags, const char *label,
                         uint8_t label_len, const uint8_t *secret, uint8_t secret_len,
                         const uint8_t *prot_key) {
  if ((flags & ~FK_ENTRY_FLAGS) || !fk_label_ok(label, label_len)) return FK_ERR_ARG;
  uint8_t i = *idx;
  if (i == FK_NONE) {
    if (!secret) return FK_ERR_ARG;
    for (i = 0; i < FK_MAX_ENTRIES && v->entries[i].used; i++) {}
    if (i == FK_MAX_ENTRIES) return FK_ERR_FULL;
  } else if (i >= FK_MAX_ENTRIES || !v->entries[i].used) {
    return FK_ERR_NOT_FOUND;
  }
  fk_entry_t *e = &v->entries[i];

  if (secret) {
    if (secret_len == 0 || secret_len > FK_SECRET_MAX) return FK_ERR_ARG;
    const uint8_t *key = v->basic_key;
    if (flags & FK_ENTRY_PROTECTED) {
      if (!v->pass_set || !prot_key) return FK_ERR_LOCKED;
      key = prot_key;
    }
    uint8_t plain[1 + FK_SECRET_MAX] = {0}, ad[3];
    fk_entry_t n = {0};
    plain[0] = secret_len;
    memcpy(plain + 1, secret, secret_len);
    entry_ad(i, flags, ad);
    bool ok = fk_random(n.nonce, FK_NONCE_LEN) &&
              fk_seal(key, n.nonce, ad, sizeof ad, plain, sizeof plain, n.ct, n.tag);
    fk_wipe(plain, sizeof plain);
    if (!ok) return FK_ERR_CRYPTO;
    *e = n;
  } else if ((e->flags ^ flags) & FK_ENTRY_PROTECTED) {
    return FK_ERR_ARG;  // changing protection needs the secret again
  }
  e->used = 1;
  e->flags = flags;
  e->label_len = label_len;
  memset(e->label, 0, sizeof e->label);
  memcpy(e->label, label, label_len);
  *idx = i;
  return FK_OK;
}

fk_status_t fk_entry_read(const fk_vault_t *v, uint8_t idx, const uint8_t *prot_key,
                          uint8_t out[FK_SECRET_MAX], uint8_t *len) {
  if (idx >= FK_MAX_ENTRIES || !v->entries[idx].used) return FK_ERR_NOT_FOUND;
  const fk_entry_t *e = &v->entries[idx];
  const uint8_t *key = v->basic_key;
  if (e->flags & FK_ENTRY_PROTECTED) {
    if (!prot_key) return FK_ERR_LOCKED;
    key = prot_key;
  }
  uint8_t plain[1 + FK_SECRET_MAX], ad[3];
  entry_ad(idx, e->flags, ad);
  fk_status_t st = FK_ERR_CRYPTO;
  if (fk_open(key, e->nonce, ad, sizeof ad, e->ct, sizeof plain, plain, e->tag) &&
      plain[0] > 0 && plain[0] <= FK_SECRET_MAX) {
    *len = plain[0];
    memcpy(out, plain + 1, plain[0]);
    st = FK_OK;
  }
  fk_wipe(plain, sizeof plain);
  return st;
}

fk_status_t fk_entry_delete(fk_vault_t *v, uint8_t idx) {
  if (idx >= FK_MAX_ENTRIES || !v->entries[idx].used) return FK_ERR_NOT_FOUND;
  fk_wipe(&v->entries[idx], sizeof v->entries[idx]);
  for (int f = 0; f < FK_MAX_FINGERS; f++)
    for (int c = 0; c <= FK_CONTEXTS; c++)
      if (v->fingers[f].used && v->fingers[f].map[c] == idx) v->fingers[f].map[c] = FK_NONE;
  return FK_OK;
}

// --- fingers --------------------------------------------------------------

fk_status_t fk_finger_add(fk_vault_t *v, uint8_t slot, const char *label,
                          uint8_t label_len, uint8_t *idx) {
  if (!fk_label_ok(label, label_len)) return FK_ERR_ARG;
  if (fk_finger_by_slot(v, slot) >= 0) return FK_ERR_IN_USE;
  uint8_t i = 0;
  while (i < FK_MAX_FINGERS && v->fingers[i].used) i++;
  if (i == FK_MAX_FINGERS) return FK_ERR_FULL;
  fk_finger_t *f = &v->fingers[i];
  memset(f, 0, sizeof *f);
  memset(f->map, FK_NONE, sizeof f->map);
  f->used = 1;
  f->slot = slot;
  f->label_len = label_len;
  memcpy(f->label, label, label_len);
  *idx = i;
  return FK_OK;
}

fk_status_t fk_finger_put(fk_vault_t *v, uint8_t idx, const char *label, uint8_t label_len,
                          const uint8_t map[1 + FK_CONTEXTS]) {
  if (idx >= FK_MAX_FINGERS || !v->fingers[idx].used) return FK_ERR_NOT_FOUND;
  if (!fk_label_ok(label, label_len)) return FK_ERR_ARG;
  for (int c = 0; c <= FK_CONTEXTS; c++)
    if (map[c] != FK_NONE && (map[c] >= FK_MAX_ENTRIES || !v->entries[map[c]].used))
      return FK_ERR_ARG;
  fk_finger_t *f = &v->fingers[idx];
  f->label_len = label_len;
  memset(f->label, 0, sizeof f->label);
  memcpy(f->label, label, label_len);
  memcpy(f->map, map, sizeof f->map);
  return FK_OK;
}

fk_status_t fk_finger_delete(fk_vault_t *v, uint8_t idx) {
  if (idx >= FK_MAX_FINGERS || !v->fingers[idx].used) return FK_ERR_NOT_FOUND;
  fk_wipe(&v->fingers[idx], sizeof v->fingers[idx]);
  return FK_OK;
}

int fk_finger_by_slot(const fk_vault_t *v, uint16_t slot) {
  for (int i = 0; i < FK_MAX_FINGERS; i++)
    if (v->fingers[i].used && v->fingers[i].slot == slot) return i;
  return -1;
}

uint8_t fk_finger_count(const fk_vault_t *v) {
  uint8_t n = 0;
  for (int i = 0; i < FK_MAX_FINGERS; i++) n += v->fingers[i].used;
  return n;
}

int fk_hint_parse(const uint8_t *r, size_t len) {
  static const uint8_t zero[3] = {0};
  if (len != FK_HINT_LEN || r[0] != 'F' || r[1] != 'K' || r[2] != 2 || r[3] > FK_CONTEXTS ||
      r[4] > FK_FIELD_TEXT || memcmp(r + 5, zero, 3)) return -1;
  return FK_HINT(r[3], r[4]);
}

uint8_t fk_resolve(const fk_vault_t *v, uint8_t finger, int hint) {
  if (finger >= FK_MAX_FINGERS || !v->fingers[finger].used) return FK_NONE;
  const uint8_t *map = v->fingers[finger].map;
  if (!(v->options & FK_OPT_APP)) return map[0];

  int place = hint < 0 ? FK_LOCKED : hint & 0xFF, field = hint < 0 ? FK_FIELD_NONE : hint >> 8;
  if (place > FK_CONTEXTS) return FK_NONE;
  uint8_t e = place && map[place] != FK_NONE ? map[place] : map[0];
  if (e == FK_NONE) return FK_NONE;
  bool windows = v->entries[e].flags & FK_ENTRY_WINDOWS;

  // No app: either nobody has signed in since the PC started, or it was closed.
  if (hint < 0) return windows && (v->options & FK_OPT_SIGNIN) ? e : FK_NONE;
  if (place == FK_LOCKED) return windows || map[FK_LOCKED] == e ? e : FK_NONE;
  // The Windows password stays out of everything else unless a rule asks for it.
  if (windows && (!place || map[place] != e)) return FK_NONE;
  if (field == FK_FIELD_PASSWORD) return e;
  return field == FK_FIELD_TEXT && (v->entries[e].flags & FK_ENTRY_TEXT) ? e : FK_NONE;
}
