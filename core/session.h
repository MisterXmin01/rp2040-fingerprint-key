// The configuration session: every command the config page can send.
//
// Design rule: no command returns a stored password. Passwords only travel from
// the page to the device. Nothing reaches flash until the BOOT button is pressed.
#pragma once
#include "proto.h"
#include "vault.h"
#include "zw111.h"

#define FK_PROTO_VERSION 3

enum {
  FK_OP_HELLO = 0x01, FK_OP_STATE = 0x02,
  FK_OP_ENTRY_PUT = 0x10, FK_OP_ENTRY_DELETE = 0x11,
  FK_OP_FINGER_ENROLL = 0x20, FK_OP_FINGER_PUT = 0x21, FK_OP_FINGER_DELETE = 0x22,
  FK_OP_CANCEL = 0x23,
  FK_OP_OPTIONS = 0x30, FK_OP_PASS_SALT = 0x31, FK_OP_PASS_SET = 0x32,
  FK_OP_PASS_UNLOCK = 0x33, FK_OP_PASS_REMOVE = 0x34, FK_OP_PASS_FORGET = 0x35,
  FK_OP_COMMIT = 0x40, FK_OP_EXIT = 0x41, FK_OP_FACTORY_RESET = 0x50,
  FK_OP_BT_PAIR = 0x51, FK_OP_BT_FORGET = 0x52,
  // All below 0x60, because an answer (op | 0x80) must not look like an event.
  // Unsolicited messages from the device
  FK_EV_ENROLL = 0xE0,  // stage, n, total
  FK_EV_BUTTON = 0xE1,  // waiting for the BOOT button; 0 = tap, 1 = hold
  FK_EV_PAIR = 0xE2,    // 0 = visible, waiting; 1 = compare the number that follows (u32 LE)
};
enum { FK_BT_NONE, FK_BT_UNPAIRED, FK_BT_PAIRED, FK_BT_CONNECTED };  // in the state message

typedef struct {
  void (*send)(void *ctx, const uint8_t *msg, uint16_t len);
  // Extra randomness from the page, mixed into the device's own.
  void (*add_entropy)(void *ctx, const uint8_t *data, size_t len);
  // Waits for the BOOT button, then writes the vault to flash.
  fk_status_t (*commit)(void *ctx, const fk_vault_t *v);
  // Waits for a long BOOT press, then erases everything.
  fk_status_t (*factory_reset)(void *ctx);
  // Enrols into a free sensor slot and reports which one.
  // removed: one bit per sensor slot that will be deleted when saving.
  fk_status_t (*enroll)(void *ctx, const uint8_t removed[32], uint8_t *slot);
  void (*delete_template)(void *ctx, uint8_t slot);
  // Bluetooth. All three are NULL on boards without it.
  uint8_t (*bt_state)(void *ctx);
  fk_status_t (*bt_pair)(void *ctx);    // stored at once, after BOOT was tapped
  fk_status_t (*bt_forget)(void *ctx);  // likewise
  uint8_t bind_mode;
  void *ctx;
} fk_platform_t;

typedef struct {
  fk_platform_t io;
  fk_vault_t vault;                // working copy, not saved until COMMIT
  uint8_t prot_key[FK_KEY_LEN];
  uint8_t salt[16];
  uint8_t added[32], removed[32];  // sensor slots to undo or delete later
  uint8_t bad_unlocks;
  bool unlocked, salt_ready, dirty, exit;
  uint8_t tx[FK_TX_MAX];           // responses only, never secrets
} fk_session_t;

// Takes over the vault and, when prot_key is not NULL, the unlocked key.
void fk_session_begin(fk_session_t *s, const fk_platform_t *io, const fk_vault_t *v,
                      const uint8_t *prot_key);
void fk_session_handle(fk_session_t *s, const uint8_t *msg, uint16_t len);
// Undoes unsaved enrolments. The caller wipes the struct afterwards.
void fk_session_end(fk_session_t *s);
