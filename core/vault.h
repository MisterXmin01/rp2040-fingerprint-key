// The encrypted vault: what is stored, how it is sealed, and which password a
// finger is allowed to type. Portable C, no hardware access.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "crypto.h"
#include "fk_config.h"

#define FK_VAULT_VERSION 2           // version 1 still opens; it had no light settings
#define FK_VAULT_MAGIC   0x314B5046u  // "FPK1"

// Entry flags
#define FK_ENTRY_ENTER     0x01  // press Enter afterwards
#define FK_ENTRY_WINDOWS   0x02  // Windows sign-in: dismiss the lock screen picture first
#define FK_ENTRY_PROTECTED 0x04  // secret needs the vault passphrase
#define FK_ENTRY_TEXT      0x08  // may also go into fields not marked as password fields
#define FK_ENTRY_FLAGS     0x0F

// Vault options
#define FK_OPT_APP    0x01       // only type where the desktop app says it fits
#define FK_OPT_SIGNIN 0x02       // Windows sign-in may be typed while the app is not running
#define FK_OPT_FLAGS  0x03

// What the desktop app reports: a place (0 = none known, 1 = Windows is locked,
// 2..8 = set up by the user) and the kind of field that has the cursor.
#define FK_FIELD_NONE     0
#define FK_FIELD_PASSWORD 1
#define FK_FIELD_TEXT     2
#define FK_LOCKED         1
#define FK_HINT(place, field) ((place) | (field) << 8)
#define FK_HINT_LEN       8
// 'F' 'K' 2 place field 0 0 0. Returns FK_HINT, or -1 for anything else.
int fk_hint_parse(const uint8_t *report, size_t len);

// The sensor's light while nothing is happening.
enum { FK_LIGHT_OFF, FK_LIGHT_ALWAYS, FK_LIGHT_READY };  // READY: a password field is selected
enum { FK_LIGHT_STEADY, FK_LIGHT_BREATHE };
#define FK_LIGHT_SLEEPS 5        // never, 10 s, 1 min, 5 min, 30 min
typedef struct __attribute__((packed)) {
  uint8_t show, style;
  uint8_t color;                 // bit 0 blue, bit 1 green, bit 2 red
  uint8_t sleep;                 // go dark after this long: index into the list above
} fk_light_t;

typedef enum {
  FK_OK = 0,
  FK_ERR_ARG,          // malformed or out of range
  FK_ERR_FULL,         // no free slot
  FK_ERR_NOT_FOUND,
  FK_ERR_LOCKED,       // passphrase needed first
  FK_ERR_PASSPHRASE,   // wrong passphrase
  FK_ERR_CRYPTO,       // failed to seal, open, or gather randomness
  FK_ERR_UNTYPEABLE,   // a character does not exist on the chosen layout
  FK_ERR_SENSOR,
  FK_ERR_DUPLICATE,    // finger already enrolled
  FK_ERR_TIMEOUT,
  FK_ERR_CANCELLED,
  FK_ERR_FLASH,
  FK_ERR_IN_USE,
  FK_ERR_BUSY,
  FK_ERR_SAVE_FIRST,   // pairing needs a vault to belong to
  FK_ERR_BLUETOOTH,    // the computer gave up or did not meet the requirements
} fk_status_t;

typedef struct __attribute__((packed)) {
  uint8_t used;
  uint8_t flags;
  uint8_t label_len;
  char    label[FK_LABEL_MAX];
  uint8_t nonce[FK_NONCE_LEN];
  uint8_t tag[FK_TAG_LEN];
  uint8_t ct[1 + FK_SECRET_MAX];  // length byte + padding, so length is hidden
} fk_entry_t;

typedef struct __attribute__((packed)) {
  uint8_t used;
  uint8_t slot;                   // template number inside the sensor
  uint8_t label_len;
  char    label[FK_LABEL_MAX];
  // map[0] is the finger's normal password, map[1..8] the one for that place.
  uint8_t map[1 + FK_CONTEXTS];
} fk_finger_t;

typedef struct __attribute__((packed)) {
  uint8_t layout;
  uint8_t options;
  uint8_t basic_key[FK_KEY_LEN];
  uint8_t pass_set;
  uint8_t pass_salt[16];
  uint8_t wrap_nonce[FK_NONCE_LEN];
  uint8_t wrap_tag[FK_TAG_LEN];
  uint8_t wrap_ct[FK_KEY_LEN];
  uint8_t prot_check[8];          // recognises the right prot_key
  fk_entry_t  entries[FK_MAX_ENTRIES];
  fk_finger_t fingers[FK_MAX_FINGERS];
  fk_light_t  light;              // new in version 2
} fk_vault_t;

// One flash sector.
typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t  version;
  uint8_t  bind_mode;
  uint8_t  reserved[2];
  uint32_t seq;
  uint8_t  dev_key[FK_KEY_LEN];   // new random value on every save
  uint8_t  nonce[FK_NONCE_LEN];
  uint8_t  tag[FK_TAG_LEN];
  uint8_t  ct[sizeof(fk_vault_t)];
} fk_slot_t;

_Static_assert(sizeof(fk_slot_t) <= 4096, "vault must fit one flash sector");

// What ties the vault to this exact board and this exact sensor.
#define FK_BIND_NOTEPAD 1  // random secret in the sensor notepad + serials
#define FK_BIND_SERIAL  2  // serials only (sensor has no working notepad)
typedef struct {
  uint8_t bind_mode;
  uint8_t sensor_secret[32];
  uint8_t sensor_serial[32];
  uint8_t board_id[8];
} fk_hw_t;

bool fk_vault_init(fk_vault_t *v);
bool fk_slot_seal(fk_slot_t *s, const fk_vault_t *v, uint32_t seq, const fk_hw_t *hw);
// For the tests: writes the format of an older firmware.
bool fk_slot_seal_as(uint8_t version, fk_slot_t *s, const fk_vault_t *v, uint32_t seq, const fk_hw_t *hw);
bool fk_slot_open(const fk_slot_t *s, const fk_hw_t *hw, fk_vault_t *v);
bool fk_slot_plausible(const fk_slot_t *s);

// The one paired Bluetooth computer, sealed like the vault but separately,
// because pairing happens outside of "Save to device".
typedef struct __attribute__((packed)) {
  uint8_t addr_type, addr[6];
  uint8_t ltk[16];                // long-term key of the encrypted link
  uint8_t has_irk, irk[16];       // recognises computers that change their address
} fk_bond_t;
typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t  bind_mode;
  uint8_t  reserved[3];
  uint8_t  dev_key[FK_KEY_LEN];
  uint8_t  nonce[FK_NONCE_LEN];
  uint8_t  tag[FK_TAG_LEN];
  uint8_t  ct[sizeof(fk_bond_t)];
} fk_bond_slot_t;
bool fk_bond_seal(fk_bond_slot_t *s, const fk_bond_t *b, const fk_hw_t *hw);
bool fk_bond_open(const fk_bond_slot_t *s, const fk_hw_t *hw, fk_bond_t *b);

// Passphrase. `stretched` is PBKDF2 output computed by the config page.
fk_status_t fk_pass_set(fk_vault_t *v, const uint8_t salt[16],
                        const uint8_t stretched[32],
                        const uint8_t *current_prot_key, uint8_t prot_key[FK_KEY_LEN]);
fk_status_t fk_pass_unlock(const fk_vault_t *v, const uint8_t stretched[32],
                           uint8_t prot_key[FK_KEY_LEN]);
// True when this is the key protected entries of this vault are sealed with.
bool fk_pass_key_ok(const fk_vault_t *v, const uint8_t prot_key[FK_KEY_LEN]);
// Fails with FK_ERR_IN_USE while protected entries exist.
fk_status_t fk_pass_remove(fk_vault_t *v);
// Forgotten passphrase: drops every protected entry with it.
void fk_pass_forget(fk_vault_t *v);

// prot_key is NULL while the passphrase has not been entered.
// secret NULL keeps the stored secret (label/flag edit only).
fk_status_t fk_entry_put(fk_vault_t *v, uint8_t *idx, uint8_t flags,
                         const char *label, uint8_t label_len,
                         const uint8_t *secret, uint8_t secret_len,
                         const uint8_t *prot_key);
fk_status_t fk_entry_read(const fk_vault_t *v, uint8_t idx, const uint8_t *prot_key,
                          uint8_t out[FK_SECRET_MAX], uint8_t *len);
fk_status_t fk_entry_delete(fk_vault_t *v, uint8_t idx);

fk_status_t fk_finger_add(fk_vault_t *v, uint8_t slot, const char *label,
                          uint8_t label_len, uint8_t *idx);
fk_status_t fk_finger_put(fk_vault_t *v, uint8_t idx, const char *label,
                          uint8_t label_len, const uint8_t map[1 + FK_CONTEXTS]);
fk_status_t fk_finger_delete(fk_vault_t *v, uint8_t idx);
int fk_finger_by_slot(const fk_vault_t *v, uint16_t slot);
uint8_t fk_finger_count(const fk_vault_t *v);

bool fk_label_ok(const char *label, uint8_t len);
bool fk_light_ok(const fk_light_t *l);

// Which entry may this finger type right now? Returns FK_NONE to type nothing.
// hint is FK_HINT(place, field), or negative when the desktop app is not heard.
uint8_t fk_resolve(const fk_vault_t *v, uint8_t finger, int hint);
