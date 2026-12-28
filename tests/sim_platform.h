// Runs the real session code on a PC with a simulated sensor and button.
#pragma once
#include <stdio.h>

#include "proto.h"
#include "session.h"
#include "sim_sensor.h"

typedef struct {
  sim_t sensor;
  fk_slot_t flash;
  int saved, press_button, resets, bt;
  uint32_t seq;
  void (*on_send)(const uint8_t *msg, uint16_t len);
} plat_t;

static fk_hw_t plat_hw(plat_t *p) {
  fk_hw_t hw = {.bind_mode = FK_BIND_NOTEPAD};
  memcpy(hw.sensor_secret, p->sensor.note[1], 32);
  memcpy(hw.sensor_serial, p->sensor.serial, 32);
  memcpy(hw.board_id, "BOARD-ID", 8);
  return hw;
}
static void plat_send(void *c, const uint8_t *m, uint16_t n) { ((plat_t *)c)->on_send(m, n); }
static void plat_entropy(void *c, const uint8_t *d, size_t n) { (void)c; (void)d; (void)n; }
static fk_status_t plat_commit(void *c, const fk_vault_t *v) {
  plat_t *p = c;
  uint8_t ev[2] = {FK_EV_BUTTON, 0};
  p->on_send(ev, 2);
  if (!p->press_button) return FK_ERR_TIMEOUT;
  if (!p->saved && !fk_random(p->sensor.note[1], 32)) return FK_ERR_CRYPTO;
  fk_hw_t hw = plat_hw(p);
  if (!fk_slot_seal(&p->flash, v, ++p->seq, &hw)) return FK_ERR_FLASH;
  p->saved = 1;
  return FK_OK;
}
static fk_status_t plat_reset(void *c) {
  plat_t *p = c;
  if (!p->press_button) return FK_ERR_TIMEOUT;
  memset(&p->flash, 0xFF, sizeof p->flash);
  memset(p->sensor.tmpl, 0, sizeof p->sensor.tmpl);
  p->saved = 0;
  p->resets++;
  return FK_OK;
}
static void plat_progress(void *c, zw_stage_t st, uint8_t n, uint8_t total) {
  uint8_t ev[4] = {FK_EV_ENROLL, (uint8_t)st, n, total};
  ((plat_t *)c)->on_send(ev, 4);
}
static fk_status_t plat_enroll(void *c, const uint8_t removed[32], uint8_t *slot) {
  plat_t *p = c;
  zw_io_t io = sim_io(&p->sensor);
  zw_params_t prm;
  if (zw_read_params(&io, &prm) != ZW_OK) return FK_ERR_SENSOR;
  uint8_t s = 0;
  while (s < 40 && p->sensor.tmpl[s]) s++;
  if (s == 40) return FK_ERR_FULL;
  zw_enroll_cb_t cb = {plat_progress, NULL, p, removed};
  uint8_t cc = zw_enroll(&io, &prm, s, 60000, &cb);
  *slot = s;
  return cc == ZW_OK ? FK_OK : cc == ZW_DUPLICATE ? FK_ERR_DUPLICATE
         : cc == ZW_E_USER_TIMEOUT ? FK_ERR_TIMEOUT : FK_ERR_SENSOR;
}
static void plat_delete(void *c, uint8_t s) { ((plat_t *)c)->sensor.tmpl[s % 40] = 0; }

static uint8_t plat_bt_state(void *c) { return ((plat_t *)c)->bt ? FK_BT_PAIRED : FK_BT_UNPAIRED; }
static fk_status_t plat_bt_pair(void *c) {
  plat_t *p = c;
  uint8_t ev[6] = {FK_EV_PAIR, 0};
  if (!p->saved) return FK_ERR_SAVE_FIRST;
  p->on_send(ev, 2);
  ev[1] = 1; ev[2] = 0x39; ev[3] = 0x30;  // 012 345
  p->on_send(ev, 6);
  if (!p->press_button) return FK_ERR_TIMEOUT;
  p->bt = 1;
  return FK_OK;
}
static fk_status_t plat_bt_forget(void *c) {
  plat_t *p = c;
  if (!p->press_button) return FK_ERR_TIMEOUT;
  p->bt = 0;
  return FK_OK;
}

static fk_platform_t plat_io(plat_t *p) {
  fk_platform_t io = {.send = plat_send, .add_entropy = plat_entropy, .commit = plat_commit,
                      .factory_reset = plat_reset, .enroll = plat_enroll, .delete_template = plat_delete,
                      .bt_state = plat_bt_state, .bt_pair = plat_bt_pair, .bt_forget = plat_bt_forget,
                      .bind_mode = FK_BIND_NOTEPAD, .ctx = p};
  return io;
}
