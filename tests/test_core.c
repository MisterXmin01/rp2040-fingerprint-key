#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "keymap.h"
#include "sim_platform.h"
#include "firmware_probe.h"
#include "utf8.h"

static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

static bool random_fails;
bool fk_random(uint8_t *out, size_t len) {
  for (size_t i = 0; i < len; i++) out[i] = (uint8_t)(rand() >> 7);
  return !random_fails;
}

static bool contains(const void *hay, size_t n, const void *needle, size_t m) {
  for (size_t i = 0; i + m <= n; i++) if (!memcmp((const char *)hay + i, needle, m)) return true;
  return false;
}
static void hex(const char *s, uint8_t *o) { for (; *s; s += 2) { unsigned v; sscanf(s, "%2x", &v); *o++ = (uint8_t)v; } }

static void test_crypto(void) {
  // RFC 8439 section 2.8.2
  uint8_t key[32], nonce[12], ad[12], tag[16], want[16], out[114];
  const char *text = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
  hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f", key);
  hex("070000004041424344454647", nonce);
  hex("50515253c0c1c2c3c4c5c6c7", ad);
  hex("1ae10b594f09e26a7e902ecbd0600691", want);
  CHECK(fk_seal(key, nonce, ad, 12, (const uint8_t *)text, 114, out, tag));
  CHECK(!memcmp(tag, want, 16) && out[0] == 0xd3 && out[113] == 0x16);
  CHECK(fk_open(key, nonce, ad, 12, out, 114, out, tag) && !memcmp(out, text, 114));
  // RFC 5869 test case 1 (first 32 bytes)
  uint8_t ikm[22], salt[13], okm[32], w2[32];
  memset(ikm, 0x0b, 22);
  hex("000102030405060708090a0b0c", salt);
  hex("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf", w2);
  CHECK(fk_kdf(salt, 13, ikm, 22, "\xf0\xf1\xf2\xf3\xf4\xf5\xf6\xf7\xf8\xf9", okm) && !memcmp(okm, w2, 32));
}

static const char PW[] = "S3cret-P@ss!word";
static fk_status_t add(fk_vault_t *v, uint8_t *i, uint8_t fl, const char *label, const char *pw, const uint8_t *pk) {
  return fk_entry_put(v, i, fl, label, (uint8_t)strlen(label), (const uint8_t *)pw, pw ? (uint8_t)strlen(pw) : 0, pk);
}

static void test_vault(void) {
  static fk_vault_t v, o;
  static fk_slot_t s, t;
  fk_hw_t hw = {.bind_mode = FK_BIND_NOTEPAD};
  memset(hw.sensor_secret, 7, 32);
  memset(hw.sensor_serial, 8, 32);
  uint8_t a = FK_NONE, b = FK_NONE, f, out[FK_SECRET_MAX], len, pk[32], pk2[32], salt[16] = {1}, st[32] = {2}, st2[32] = {3};
  CHECK(fk_vault_init(&v));
  CHECK(add(&v, &a, FK_ENTRY_ENTER, "Windows", PW, NULL) == FK_OK && a == 0);
  CHECK(!contains(&v, sizeof v, PW, strlen(PW)));  // sealed even in the decrypted vault
  CHECK(fk_entry_read(&v, a, NULL, out, &len) == FK_OK && len == strlen(PW) && !memcmp(out, PW, len));

  CHECK(fk_slot_seal(&s, &v, 5, &hw));
  CHECK(!contains(&s, sizeof s, "Windows", 7) && !contains(&s, sizeof s, PW, 6));
  CHECK(fk_slot_open(&s, &hw, &o) && !memcmp(&o, &v, sizeof v));
  // another sensor, another board, a downgraded binding: none may open it
  fk_hw_t h = hw; h.sensor_secret[0] ^= 1; CHECK(!fk_slot_open(&s, &h, &o));
  h = hw; h.sensor_serial[31] ^= 1; CHECK(!fk_slot_open(&s, &h, &o));
  h = hw; h.board_id[3] ^= 1; CHECK(!fk_slot_open(&s, &h, &o));
  h = hw; h.bind_mode = FK_BIND_SERIAL; CHECK(!fk_slot_open(&s, &h, &o));
  t = s; t.bind_mode = FK_BIND_SERIAL; CHECK(!fk_slot_open(&t, &h, &o));
  // a vault written by firmware 0.1 opens and gets the default light settings
  fk_slot_seal_as(1, &t, &v, 5, &hw);
  CHECK(t.version == 1 && fk_slot_open(&t, &hw, &o) && !memcmp(&o, &v, sizeof v) && fk_light_ok(&o.light));
  t.version = 2; CHECK(!fk_slot_open(&t, &hw, &o));
  t = s; t.version = 3; CHECK(!fk_slot_open(&t, &hw, &o));
  int opened = 0;
  for (size_t bit = 0; bit < sizeof s * 8; bit += 13) {
    t = s;
    ((uint8_t *)&t)[bit / 8] ^= (uint8_t)(1u << (bit % 8));
    opened += fk_slot_open(&t, &hw, &o);
  }
  CHECK(opened == 0);  // any flipped bit is noticed
  t = s; fk_slot_seal(&s, &v, 6, &hw); CHECK(memcmp(s.dev_key, t.dev_key, 32));

  // ciphertext cannot be moved to another entry
  CHECK(add(&v, &b, 0, "Other", "other-password", NULL) == FK_OK && b == 1);
  o = v; memcpy(o.entries[1].ct, v.entries[0].ct, sizeof v.entries[0].ct);
  memcpy(o.entries[1].tag, v.entries[0].tag, 16); memcpy(o.entries[1].nonce, v.entries[0].nonce, 12);
  CHECK(fk_entry_read(&o, 1, NULL, out, &len) == FK_ERR_CRYPTO);
  // editing the label keeps the secret
  CHECK(add(&v, &b, FK_ENTRY_WINDOWS, "Renamed", NULL, NULL) == FK_OK);
  CHECK(fk_entry_read(&v, b, NULL, out, &len) == FK_OK && !memcmp(out, "other-password", 14));

  // passphrase
  uint8_t c = FK_NONE;
  CHECK(add(&v, &c, FK_ENTRY_PROTECTED, "Vault", PW, NULL) == FK_ERR_LOCKED);
  CHECK(fk_pass_set(&v, salt, st, NULL, pk) == FK_OK);
  CHECK(add(&v, &c, FK_ENTRY_PROTECTED, "Vault", PW, pk) == FK_OK);
  CHECK(fk_entry_read(&v, c, NULL, out, &len) == FK_ERR_LOCKED);
  CHECK(fk_pass_unlock(&v, st2, pk2) == FK_ERR_PASSPHRASE && !fk_pass_key_ok(&v, pk2));
  CHECK(fk_pass_unlock(&v, st, pk2) == FK_OK && fk_pass_key_ok(&v, pk2));
  CHECK(fk_entry_read(&v, c, pk2, out, &len) == FK_OK && !memcmp(out, PW, len));
  o = v; o.entries[c].flags &= (uint8_t)~FK_ENTRY_PROTECTED;  // stripping the flag does not help
  CHECK(fk_entry_read(&o, c, NULL, out, &len) == FK_ERR_CRYPTO);
  CHECK(add(&v, &c, 0, "Vault", NULL, pk) == FK_ERR_ARG);
  CHECK(fk_pass_set(&v, salt, st2, NULL, pk) == FK_ERR_LOCKED);
  uint8_t stale[32] = {9};
  CHECK(fk_pass_set(&v, salt, st2, stale, pk) == FK_ERR_LOCKED);  // stale key is refused
  CHECK(fk_pass_set(&v, salt, st2, pk2, pk) == FK_OK);            // change passphrase
  CHECK(fk_pass_unlock(&v, st, pk2) == FK_ERR_PASSPHRASE);
  CHECK(fk_entry_read(&v, c, pk, out, &len) == FK_OK);
  CHECK(fk_pass_remove(&v) == FK_ERR_IN_USE);
  fk_pass_forget(&v);
  CHECK(!v.pass_set && !v.entries[c].used && v.entries[a].used);

  // limits, labels, deletion
  CHECK(fk_finger_add(&v, 3, "Index", 5, &f) == FK_OK && fk_finger_add(&v, 3, "Dup", 3, &c) == FK_ERR_IN_USE);
  uint8_t map[9]; memset(map, FK_NONE, 9); map[0] = a; map[2] = b;
  CHECK(fk_finger_put(&v, f, "Index", 5, map) == FK_OK);
  map[3] = 15; CHECK(fk_finger_put(&v, f, "Index", 5, map) == FK_ERR_ARG);
  CHECK(fk_entry_delete(&v, b) == FK_OK && v.fingers[f].map[2] == FK_NONE && v.fingers[f].map[0] == a);
  CHECK(!fk_label_ok("a\nb", 3) && !fk_label_ok("\xC0\xAF", 2) && !fk_label_ok("", 0) && fk_label_ok("Büro", 5));
  uint8_t n = FK_NONE; int count = 1;
  while (n = FK_NONE, add(&v, &n, 0, "x", "y", NULL) == FK_OK) count++;
  CHECK(count == FK_MAX_ENTRIES);
  random_fails = true;  // without good randomness nothing may be written
  CHECK(add(&v, &a, 0, "x", "y", NULL) == FK_ERR_CRYPTO && !fk_slot_seal(&s, &v, 7, &hw));
  random_fails = false;
}

static void test_resolve(void) {
  static fk_vault_t v;
  fk_vault_init(&v);
  enum { PLAIN, WIN, USER, BW };
  const uint8_t flags[4] = {0, FK_ENTRY_WINDOWS, FK_ENTRY_TEXT, 0};
  uint8_t e[4], one, win, user, all;
  for (int i = 0; i < 4; i++) { e[i] = FK_NONE; add(&v, &e[i], flags[i], "e", "p", NULL); }
  fk_finger_add(&v, 0, "one", 3, &one); fk_finger_add(&v, 1, "win", 3, &win);
  fk_finger_add(&v, 2, "user", 4, &user); fk_finger_add(&v, 3, "all", 3, &all);
  v.fingers[one].map[0] = e[PLAIN]; v.fingers[win].map[0] = e[WIN]; v.fingers[user].map[0] = e[USER];
  v.fingers[all].map[0] = e[PLAIN]; v.fingers[all].map[1] = e[WIN]; v.fingers[all].map[2] = e[BW];
  const int pw = FK_HINT(0, FK_FIELD_PASSWORD), text = FK_HINT(0, FK_FIELD_TEXT), none = 0;
  const int locked = FK_HINT(FK_LOCKED, 0), bw = FK_HINT(2, FK_FIELD_PASSWORD), gone = -1;

  // Without the app: always the finger's own password.
  CHECK(fk_resolve(&v, one, gone) == e[PLAIN] && fk_resolve(&v, all, bw) == e[PLAIN] && fk_resolve(&v, win, none) == e[WIN]);

  v.options = FK_OPT_APP;
  CHECK(fk_resolve(&v, one, pw) == e[PLAIN] && fk_resolve(&v, one, FK_HINT(5, FK_FIELD_PASSWORD)) == e[PLAIN]);
  CHECK(fk_resolve(&v, one, none) == FK_NONE && fk_resolve(&v, one, text) == FK_NONE);      // not a password field
  CHECK(fk_resolve(&v, user, text) == e[USER] && fk_resolve(&v, user, none) == FK_NONE);    // user names go into text fields
  CHECK(fk_resolve(&v, all, pw) == e[PLAIN] && fk_resolve(&v, all, bw) == e[BW] && fk_resolve(&v, all, locked) == e[WIN]);
  CHECK(fk_resolve(&v, all, FK_HINT(2, FK_FIELD_TEXT)) == FK_NONE && fk_resolve(&v, all, FK_HINT(2, 0)) == FK_NONE);
  CHECK(fk_resolve(&v, one, locked) == FK_NONE && fk_resolve(&v, win, locked) == e[WIN]);
  CHECK(fk_resolve(&v, win, pw) == FK_NONE && fk_resolve(&v, win, bw) == FK_NONE);          // the Windows PIN never reaches a website
  v.fingers[win].map[3] = e[WIN];
  CHECK(fk_resolve(&v, win, FK_HINT(3, FK_FIELD_PASSWORD)) == e[WIN]);                      // unless a rule says so
  // App not running: silence, or only the Windows sign-in when that is allowed.
  for (uint8_t f = 0; f < 4; f++) CHECK(fk_resolve(&v, f, gone) == FK_NONE);
  v.options |= FK_OPT_SIGNIN;
  CHECK(fk_resolve(&v, win, gone) == e[WIN] && fk_resolve(&v, all, gone) == e[WIN] && fk_resolve(&v, one, gone) == FK_NONE);
  CHECK(fk_resolve(&v, 19, pw) == FK_NONE && fk_resolve(&v, 200, pw) == FK_NONE && fk_resolve(&v, all, FK_HINT(99, 1)) == FK_NONE);
}

static bool key_is(uint8_t l, uint32_t cp, uint8_t k, uint8_t m) {
  const fk_key_t *x = fk_key_for(l, cp);
  return x && x->key1 == k && x->mod1 == m && !x->key2;
}
static void test_keymap(void) {
  // Known positions, written down independently of the generator.
  CHECK(key_is(0, 'z', 0x1D, 0) && key_is(0, '@', 0x1F, 2) && key_is(0, '#', 0x20, 2) && key_is(0, '~', 0x35, 2));
  CHECK(key_is(1, '@', 0x34, 2) && key_is(1, '"', 0x1F, 2) && key_is(1, 0xA3, 0x20, 2));
  CHECK(key_is(2, 'z', 0x1C, 0) && key_is(2, 'Y', 0x1D, 2) && key_is(2, '@', 0x14, 0x40) && key_is(2, 0xDF, 0x2D, 0));
  CHECK(key_is(2, '/', 0x24, 2) && key_is(2, '-', 0x38, 0) && key_is(2, '{', 0x24, 0x40) && key_is(2, '\\', 0x2D, 0x40));
  CHECK(key_is(2, 0xFC, 0x2F, 0) && key_is(2, 0xD6, 0x33, 2) && key_is(2, '|', 0x64, 0x40) && key_is(2, 0x20AC, 0x08, 0x40));
  CHECK(key_is(3, '@', 0x1F, 0x40) && key_is(3, '$', 0x31, 0) && key_is(4, 'a', 0x14, 0) && key_is(4, '1', 0x1E, 2));
  const fk_key_t *caret = fk_key_for(2, '^');  // dead key on a German keyboard, then space
  CHECK(caret && caret->key1 == 0x35 && caret->mod1 == 0 && caret->key2 == 0x2C);
  CHECK(!fk_key_for(0, 0xFC) && !fk_key_for(99, 'a') && !fk_typeable(0, (const uint8_t *)"\xC3\xBC", 2));
  CHECK(!fk_typeable(0, (const uint8_t *)"a\n", 2) && !fk_typeable(0, (const uint8_t *)"\xFF", 1));
}

static void test_typer(void) {
  char got[64];
  probe_reset(false, -1);
  CHECK(probe_type(2, FK_ENTRY_ENTER, "Zy^@\xC3\x9F", got) == TYPED && !strcmp(got, "1C/02 1D/00 35/00 2C/00 14/40 2D/00 28/00 "));
  probe_reset(true, -1);  // Caps Lock is switched off first and restored afterwards
  CHECK(probe_type(0, 0, "aB", got) == TYPED && !strcmp(got, "39/00 04/00 05/02 39/00 "));
  probe_reset(false, -1);
  CHECK(probe_type(0, 0, "ab\xC3\xBC", got) == TYPE_BAD_CHAR && !strcmp(got, ""));  // all or nothing
  probe_reset(false, 3);  // focus moves away after three key presses
  CHECK(probe_type(0, FK_ENTRY_ENTER, "abcdef", got) == TYPE_ABORTED && !strcmp(got, "04/00 05/00 06/00 "));
  probe_reset(false, -1);
  CHECK(probe_type(0, FK_ENTRY_WINDOWS, "a", got) == TYPED && !strcmp(got, "2A/00 04/00 "));

  // The cable comes first. A password never continues on the other connection.
  probe_radio = true;
  CHECK(probe_type(0, 0, "a", got) == TYPED && !strcmp(got, "04/00 "));
  probe_cable = false;
  CHECK(probe_type(0, 0, "a", got) == TYPED && !strcmp(got, "b04/00 "));
  probe_reset(false, 1);
  CHECK(probe_type(0, 0, "abc", got) == TYPE_ABORTED && !strcmp(got, "b04/00 "));
  probe_reset(false, -1);
  probe_radio = false;
  CHECK(probe_type(0, 0, "a", got) == TYPE_NOT_CONNECTED && !strcmp(got, ""));
  CHECK(type_secret(LINK_BT, 0, 0, (const uint8_t *)"a", 1, -1) == TYPE_NOT_CONNECTED);
  probe_cable = true;
}

static void test_store(void) {
  static fk_vault_t v, o;
  fk_hw_t hw = {.bind_mode = FK_BIND_NOTEPAD, .board_id = "BOARD"}, other = hw;
  other.sensor_secret[0] ^= 1;
  memset(probe_flash, 0xFF, sizeof probe_flash);
  fk_vault_init(&v);
  CHECK(store_load(&hw, &o) == STORE_EMPTY && !store_bind_mode());
  for (int i = 1; i <= 5; i++) {
    v.layout = (uint8_t)i;
    CHECK(store_save(&hw, &v) && store_load(&hw, &o) == STORE_OK && o.layout == i);
  }
  CHECK(store_load(&other, &o) == STORE_FOREIGN);
  // Power fails after each step of saving: either the old or the new vault opens.
  static uint8_t before[3][FLASH_SECTOR];
  memcpy(before, probe_flash, sizeof before);
  for (int step = 0; step < 4; step++) {
    memcpy(probe_flash, before, sizeof before);
    v.layout = 6;
    probe_power = step;
    store_save(&hw, &v);
    probe_power = -1;
    CHECK(store_load(&hw, &o) == STORE_OK && o.layout == (step < 2 ? 5 : 6));
  }

  fk_bond_t b = {.addr_type = 1, .addr = "ADDR5", .ltk = "long-term-key-0", .has_irk = 1, .irk = "identity-key-00"}, r;
  CHECK(!store_bond_load(&hw, &r));
  CHECK(store_bond_save(&hw, &b) && store_bond_load(&hw, &r) && !memcmp(&b, &r, sizeof b));
  CHECK(!contains(probe_flash[SECTOR_BOND], FLASH_SECTOR, "long-term", 9) && !contains(probe_flash[SECTOR_BOND], FLASH_SECTOR, "identity", 8));
  CHECK(!store_bond_load(&other, &r) && !r.ltk[0]);  // another sensor
  for (size_t i = 0; i < sizeof(fk_bond_slot_t); i++) {  // every byte is protected
    probe_flash[SECTOR_BOND][i] ^= 1;
    if (store_bond_load(&hw, &r)) CHECK(false);
    probe_flash[SECTOR_BOND][i] ^= 1;
  }
  CHECK(store_bond_load(&hw, &r) && store_save(&hw, &v) && store_bond_load(&hw, &r));  // saving keeps it
  store_bond_erase();
  CHECK(!store_bond_load(&hw, &r) && store_load(&hw, &o) == STORE_OK);
  CHECK(store_bond_save(&hw, &b));
  store_erase();
  CHECK(!store_bond_load(&hw, &r) && store_load(&hw, &o) == STORE_EMPTY);
}

static void test_hint(void) {
  uint8_t h[9] = {'F', 'K', 2, 3, 1};
  CHECK(fk_hint_parse(h, 8) == FK_HINT(3, 1) && fk_hint_parse(h, 7) == -1 && fk_hint_parse(h, 9) == -1);
  for (int i = 0; i < 8; i++) { h[i] ^= 0x40; CHECK(fk_hint_parse(h, 8) == -1); h[i] ^= 0x40; }
}

static void test_proto(void) {
  static uint8_t msg[FK_TX_MAX], r[64];
  for (size_t i = 0; i < sizeof msg; i++) msg[i] = (uint8_t)(i * 7);
  int bad = 0;
  for (uint16_t n = 1; n <= FK_RX_MAX; n++) {
    fk_tx_t tx; fk_rx_t rx; fk_rx_result_t res = FK_RX_MORE;
    fk_tx_start(&tx, msg, n); fk_rx_reset(&rx);
    while (fk_tx_next(&tx, r)) res = fk_rx_push(&rx, r, 64);
    bad += res != FK_RX_DONE || rx.want != n || memcmp(rx.buf, msg, n);
  }
  CHECK(bad == 0);
  fk_rx_t rx; fk_rx_reset(&rx);
  uint8_t cont[64] = {1, 5}, big[64] = {0x80, 10, 0xFF, 0xFF}, over[64] = {0x80, 62, 2, 0};
  CHECK(fk_rx_push(&rx, cont, 64) == FK_RX_ERROR && fk_rx_push(&rx, big, 64) == FK_RX_ERROR);
  CHECK(fk_rx_push(&rx, over, 64) == FK_RX_ERROR && fk_rx_push(&rx, big, 2) == FK_RX_ERROR);
}

static int prompts;
static void prog(void *c, zw_stage_t s, uint8_t n, uint8_t t) { (void)c; (void)s; (void)n; (void)t; prompts++; }
static bool yes(void *c) { (void)c; return true; }

static void test_sensor(void) {
  static sim_t s;
  sim_init(&s);
  zw_io_t io = sim_io(&s);
  zw_params_t p; uint16_t slot, score; uint8_t b[32], n[32];
  CHECK(zw_probe(&io) == ZW_OK && zw_read_params(&io, &p) == ZW_OK && p.capacity == 40 && p.captures == 6);
  s.hello = 1; CHECK(zw_probe(&io) == ZW_OK); s.hello = 0;  // start-up noise is skipped
  memset(b, 0x5A, 32);
  CHECK(zw_notepad_write(&io, 1, b) == ZW_OK && zw_notepad_read(&io, 1, n) == ZW_OK && !memcmp(b, n, 32));
  zw_enroll_cb_t cb = {prog, NULL, NULL, NULL};
  s.auto_press = 11;
  CHECK(zw_enroll(&io, &p, 4, 60000, &cb) == ZW_OK && s.tmpl[4] == 11 && prompts == 11);
  CHECK(zw_enroll(&io, &p, 5, 60000, &cb) == ZW_DUPLICATE && !s.tmpl[5]);
  zw_enroll_cb_t stop = {prog, yes, NULL, NULL};
  s.auto_press = 0; s.finger = 0;
  CHECK(zw_enroll(&io, &p, 5, 60000, &stop) == ZW_E_CANCELLED);
  CHECK(zw_enroll(&io, &p, 5, 300, &cb) == ZW_E_USER_TIMEOUT);
  s.finger = 11; s.touch = 1;
  CHECK(zw_match(&io, 40, &slot, &score) == ZW_OK && slot == 4);
  s.touch = 0; CHECK(zw_match(&io, 40, &slot, &score) == ZW_E_NO_TOUCH);  // forged match
  s.touch = 1; s.finger = 12; CHECK(zw_match(&io, 40, &slot, &score) == ZW_NOT_FOUND);
  s.finger = 0; CHECK(zw_match(&io, 40, &slot, &score) == ZW_NO_FINGER);
  s.finger = 11;
  s.corrupt = 1; CHECK(zw_match(&io, 40, &slot, &score) == ZW_E_PROTOCOL); s.corrupt = 0;
  s.truncate = 1; CHECK(zw_match(&io, 40, &slot, &score) == ZW_E_TIMEOUT); s.truncate = 0;
  s.silent = 1; CHECK(zw_probe(&io) == ZW_E_TIMEOUT); s.silent = 0;
  s.search_all = 1;
  CHECK(zw_match(&io, 4, &slot, &score) == ZW_E_PROTOCOL);  // slot outside the searched range
  s.search_all = 0;
}

static uint8_t last[FK_TX_MAX], everything[200000];
static uint16_t last_len; static size_t every_len;
static void record(const uint8_t *m, uint16_t n) {
  if (m[0] < 0xE0) { memcpy(last, m, n); last_len = n; }
  if (every_len + n < sizeof everything) { memcpy(everything + every_len, m, n); every_len += n; }
}
static fk_session_t S;
static uint8_t req(const char *fmt, ...);
#include <stdarg.h>
// b = byte, s = length-prefixed string, x = 32 bytes, m = 9-byte map with [0] set
static uint8_t req(const char *fmt, ...) {
  uint8_t m[400]; uint16_t n = 0;
  va_list ap; va_start(ap, fmt);
  for (; *fmt; fmt++) {
    if (*fmt == 'b') m[n++] = (uint8_t)va_arg(ap, int);
    else if (*fmt == 's') { const char *s = va_arg(ap, const char *); size_t l = strlen(s); m[n++] = (uint8_t)l; memcpy(m + n, s, l); n = (uint16_t)(n + l); }
    else if (*fmt == 'x') { memset(m + n, va_arg(ap, int), 32); n += 32; }
    else if (*fmt == 'm') { memset(m + n, 0xFF, 9); m[n] = (uint8_t)va_arg(ap, int); n += 9; }
  }
  va_end(ap);
  fk_session_handle(&S, m, n);
  return last[1];
}

static void test_session(void) {
  static plat_t p; static fk_vault_t v;
  sim_init(&p.sensor); p.on_send = record;
  fk_platform_t io = plat_io(&p);
  fk_vault_init(&v); fk_session_begin(&S, &io, &v, NULL);
  CHECK(req("bbx", FK_OP_HELLO, 3, 0) == FK_OK && req("bbx", FK_OP_HELLO, 9, 0) == FK_ERR_ARG);
  CHECK(req("bbb", FK_OP_OPTIONS, 2, 0) == FK_ERR_ARG && req("bbbbbbb", FK_OP_OPTIONS, 2, 1, 1, 1, 4, 3) == FK_OK);
  CHECK(S.vault.light.color == 4 && S.vault.options == FK_OPT_APP);
  CHECK(req("bbbbbbb", FK_OP_OPTIONS, 2, 0, 3, 0, 1, 0) == FK_ERR_ARG && req("bbbbbbb", FK_OP_OPTIONS, 2, 0, 0, 0, 0, 0) == FK_ERR_ARG);
  CHECK(req("bbbss", FK_OP_ENTRY_PUT, 255, 1, "Windows", PW) == FK_OK && last[2] == 0);
  CHECK(req("bbbss", FK_OP_ENTRY_PUT, 255, 1, "Bad", "\xE4\xBD\xA0") == FK_ERR_UNTYPEABLE);
  CHECK(req("b", FK_OP_COMMIT) == FK_ERR_ARG);  // no finger yet: would lock the owner out
  p.sensor.auto_press = 21;
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "Index") == FK_OK && last[2] == 0 && p.sensor.tmpl[0] == 21);
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "Again") == FK_ERR_DUPLICATE);
  CHECK(req("bbsm", FK_OP_FINGER_PUT, 0, "Index", 0) == FK_OK && req("bbsm", FK_OP_FINGER_PUT, 0, "Index", 7) == FK_ERR_ARG);
  CHECK(req("b", FK_OP_COMMIT) == FK_ERR_TIMEOUT && !p.saved && S.dirty);  // no button, no write
  CHECK(req("b", FK_OP_BT_PAIR) == FK_ERR_SAVE_FIRST);
  p.press_button = 1;
  CHECK(req("b", FK_OP_COMMIT) == FK_OK && p.saved && !S.dirty);
  p.press_button = 0;
  CHECK(req("b", FK_OP_BT_PAIR) == FK_ERR_TIMEOUT && req("b", FK_OP_STATE) == FK_OK && last[28] == FK_BT_UNPAIRED);
  p.press_button = 1;
  CHECK(req("bb", FK_OP_BT_PAIR, 0) == FK_ERR_ARG && req("b", FK_OP_BT_PAIR) == FK_OK);
  CHECK(req("b", FK_OP_STATE) == FK_OK && last[28] == FK_BT_PAIRED);
  CHECK(req("b", FK_OP_BT_FORGET) == FK_OK && !p.bt);
  fk_platform_t wired = io; wired.bt_state = NULL; wired.bt_pair = wired.bt_forget = NULL;  // the RP2040
  S.io = wired;
  CHECK(req("b", FK_OP_BT_PAIR) == FK_ERR_ARG && req("b", FK_OP_BT_FORGET) == FK_ERR_ARG);
  CHECK(req("b", FK_OP_STATE) == FK_OK && last[28] == FK_BT_NONE);
  S.io = io;
  fk_hw_t hw = plat_hw(&p);
  static fk_vault_t o; uint8_t out[128], len;
  CHECK(fk_slot_open(&p.flash, &hw, &o) && fk_entry_read(&o, 0, NULL, out, &len) == FK_OK && !memcmp(out, PW, len));

  // passphrase through the protocol
  CHECK(req("bx", FK_OP_PASS_SET, 5) == FK_ERR_ARG);  // needs a fresh salt first
  CHECK(req("b", FK_OP_PASS_SALT) == FK_OK && last_len == 18 && req("bx", FK_OP_PASS_SET, 5) == FK_OK);
  CHECK(req("bbbss", FK_OP_ENTRY_PUT, 255, 4, "Bitwarden", "correct horse") == FK_OK);
  CHECK(req("b", FK_OP_COMMIT) == FK_OK && req("b", FK_OP_STATE) == FK_OK);

  // unsaved changes vanish: a finger enrolled without saving leaves the sensor
  p.sensor.auto_press = 22;
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "Thumb") == FK_OK && p.sensor.tmpl[1] == 22);
  CHECK(req("bb", FK_OP_FINGER_DELETE, 0) == FK_OK && p.sensor.tmpl[0] == 21);
  uint8_t pk[32]; memcpy(pk, S.prot_key, 32);
  fk_session_end(&S);
  CHECK(!p.sensor.tmpl[1] && p.sensor.tmpl[0] == 21);

  // a deleted finger can be enrolled again before saving, but only once
  static fk_vault_t before; before = v;
  static plat_t kept; kept = p;
  CHECK(fk_slot_open(&p.flash, &hw, &v));
  fk_session_begin(&S, &io, &v, NULL);
  p.sensor.auto_press = 21; p.press_button = 1;
  CHECK(req("bb", FK_OP_FINGER_DELETE, 0) == FK_OK && req("bs", FK_OP_FINGER_ENROLL, "New") == FK_OK);
  uint8_t last_new = last[2];
  CHECK(p.sensor.tmpl[0] == 21 && p.sensor.tmpl[1] == 21);  // the old one stays until saved
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "Again") == FK_ERR_DUPLICATE);
  CHECK(req("bb", FK_OP_FINGER_DELETE, last_new) == FK_OK && !p.sensor.tmpl[1]);
  p.sensor.search_all = 1;  // the same with a sensor that searches everything
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "New") == FK_OK && p.sensor.tmpl[1] == 21);
  p.sensor.search_all = 0;
  CHECK(req("b", FK_OP_COMMIT) == FK_OK && !p.sensor.tmpl[0] && p.sensor.tmpl[1] == 21);
  CHECK(req("bs", FK_OP_FINGER_ENROLL, "Again") == FK_ERR_DUPLICATE);
  fk_session_end(&S);
  p = kept; v = before;

  CHECK(fk_slot_open(&p.flash, &hw, &v));
  fk_session_begin(&S, &io, &v, NULL);
  CHECK(!S.unlocked && req("bbbss", FK_OP_ENTRY_PUT, 255, 4, "x", "y") == FK_ERR_LOCKED);
  CHECK(req("b", FK_OP_PASS_REMOVE) == FK_ERR_LOCKED);
  for (int i = 0; i < 4; i++) CHECK(req("bx", FK_OP_PASS_UNLOCK, 6) == FK_ERR_PASSPHRASE && !S.exit);
  CHECK(req("bx", FK_OP_PASS_UNLOCK, 6) == FK_ERR_PASSPHRASE && S.exit);  // fifth miss ends the session
  fk_session_begin(&S, &io, &v, pk); CHECK(S.unlocked);
  pk[0] ^= 1; fk_session_begin(&S, &io, &v, pk); CHECK(!S.unlocked);  // stale key is dropped
  CHECK(req("bx", FK_OP_PASS_UNLOCK, 5) == FK_OK);
  uint8_t um = FK_NONE; fk_entry_put(&S.vault, &um, 0, "de", 2, (const uint8_t *)"\xC3\xBC", 2, NULL);
  CHECK(req("bbbbbbb", FK_OP_OPTIONS, 0, 0, 0, 0, 1, 0) == FK_ERR_UNTYPEABLE && S.vault.layout == 2);
  CHECK(req("b", FK_OP_FACTORY_RESET) == FK_OK && S.exit && !p.saved && !p.sensor.tmpl[0]);
  CHECK(req("b", 0x5F) == FK_ERR_ARG && last_len == 2);

  // The central promise: nothing the device ever sent contains a password.
  CHECK(req("b", FK_OP_STATE) == FK_OK);
  printf("scanned %zu bytes of device output for passwords\n", every_len);
  CHECK(contains(everything, every_len, "Bitwarden", 9) || contains(everything, every_len, "Windows", 7));  // the scan works
  CHECK(!contains(everything, every_len, PW, 6));
  CHECK(!contains(everything, every_len, "correct", 7));
}

int main(void) {
  test_crypto(); test_vault(); test_resolve(); test_keymap(); test_typer(); test_store(); test_hint(); test_proto(); test_sensor(); test_session();
  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
