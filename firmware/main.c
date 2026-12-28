#include <string.h>

#include "platform.h"
#include "session.h"
#include "tusb.h"
#include "wipe.h"

static zw_params_t sensor;
static bool sensor_ok;
static uint8_t prot_key[FK_KEY_LEN];  // in RAM only, until power is lost
static bool unlocked;
static uint8_t misses;
static uint32_t locked_from, locked_for;

void pump(void) {
  port_poll();
  if (tud_inited()) tud_task_ext(USB_WAIT_MS, false);
  led_task();
}

void pause_ms(uint32_t ms) {
  uint32_t t0 = now_ms();
  while (now_ms() - t0 < ms) pump();
}

static void ring(zw_ring_t mode, zw_color_t color, uint8_t cycles) {
  if (sensor_ok) zw_ring(&sensor_io, mode, color, cycles);
}
static void ring_off(void) { ring(ZW_RING_OFF, ZW_BLUE, 0); }

// Left alone, the sensor falls back to its own breathing light. So blinks are
// timed here, and the idle light is always set explicitly.
static fk_light_t light;
static bool app_mode;
static uint32_t lit_at, blink_at;
static uint8_t blink_left;
static zw_color_t blink_color;
static int ring_shown = -1;

static void blink_step(void) {
  if (!blink_left || now_ms() - blink_at < BLINK_MS) return;
  blink_at = now_ms();
  ring(blink_left & 1 ? ZW_RING_OFF : ZW_RING_ON, blink_color, 0);
  blink_left--;
  ring_shown = -1;
}

static void blink(zw_color_t color, uint8_t times) {
  blink_color = color;
  blink_left = (uint8_t)(2 * times);
  blink_at = now_ms() - BLINK_MS;
  blink_step();
}

static void idle_light(void) {
  static const uint32_t sleeps[FK_LIGHT_SLEEPS] = {0, 10, 60, 300, 1800};
  static bool was_ready;
  if (!sensor_ok || blink_left) return;
  int h = app_mode ? link_hint(link_now()) : -1;
  bool ready = h >= 0 && ((h & 0xFF) == FK_LOCKED || h >> 8 == FK_FIELD_PASSWORD);
  if (ready && !was_ready) lit_at = now_ms();
  was_ready = ready;
  bool on = light.show == FK_LIGHT_ALWAYS || (light.show == FK_LIGHT_READY && ready);
  if ((tud_suspended() && !bt_connected()) || (light.sleep && now_ms() - lit_at >= sleeps[light.sleep] * 1000)) on = false;
  int want = on ? light.style << 4 | light.color : 0;
  if (want == ring_shown) return;
  if (!on) ring_off();
  else ring(light.style == FK_LIGHT_BREATHE ? ZW_RING_BREATHE : ZW_RING_ON, light.color, 0);
  ring_shown = want;
}

static bool sensor_start(void) {
  sensor_ok = zw_probe(&sensor_io) == ZW_OK && zw_read_params(&sensor_io, &sensor) == ZW_OK;
  led_set(sensor_ok ? LED_OFF : LED_BLUE_FAST);
  ring_shown = -1;
  return sensor_ok;
}

// --- hardware binding -------------------------------------------------------

static bool read_hw(fk_hw_t *hw, uint8_t bind_mode) {
  memset(hw, 0, sizeof *hw);
  port_board_id(hw->board_id);
  hw->bind_mode = bind_mode;
  if (zw_chip_serial(&sensor_io, hw->sensor_serial) != ZW_OK) return false;
  return bind_mode != FK_BIND_NOTEPAD ||
         zw_notepad_read(&sensor_io, NOTEPAD_PAGE, hw->sensor_secret) == ZW_OK;
}

// Writes a fresh random key half into the sensor and reads it back.
static bool new_sensor_secret(void) {
  uint8_t a[32], b[32];
  bool ok = fk_random(a, 32) && zw_notepad_write(&sensor_io, NOTEPAD_PAGE, a) == ZW_OK &&
            zw_notepad_read(&sensor_io, NOTEPAD_PAGE, b) == ZW_OK && fk_equal(a, b, 32);
  fk_wipe(a, 32);
  fk_wipe(b, 32);
  return ok;
}

// Opens the saved vault. The sensor has to supply its half of the key each time.
static store_state_t load(fk_vault_t *v) {
  uint8_t mode = store_bind_mode();
  if (!mode) return STORE_EMPTY;
  fk_hw_t hw;
  store_state_t st = read_hw(&hw, mode) ? store_load(&hw, v) : STORE_FOREIGN;
  fk_wipe(&hw, sizeof hw);
  return st;
}

// --- typing -----------------------------------------------------------------

static bool locked_out(void) { return locked_for && now_ms() - locked_from < locked_for; }

static void miss(void) {
  blink(ZW_RED, 2);
  if (++misses < MAX_MISSES) return;
  misses = 0;
  locked_from = now_ms();
  locked_for = locked_for ? locked_for * 2 : LOCKOUT_MS;
  if (locked_for > LOCKOUT_MAX_MS) locked_for = LOCKOUT_MAX_MS;
}

// Returns the finger index, or -1. Counts misses.
static int identify(const fk_vault_t *v) {
  uint16_t slot, score;
  uint8_t cc = zw_match(&sensor_io, sensor.capacity, &slot, &score);
  int f = cc == ZW_OK ? fk_finger_by_slot(v, slot) : -1;
  if (f >= 0) {
    misses = 0;
    locked_for = 0;
    return f;
  }
  // Only a clean read that matched nobody counts against the limit.
  if (cc == ZW_OK || cc == ZW_NOT_FOUND || cc == ZW_DB_EMPTY) miss();
  else if (cc == ZW_E_TIMEOUT) sensor_start();
  else blink(ZW_YELLOW, 1);  // smudged or lifted too early
  return -1;
}

static void touch(void) {
  static fk_vault_t v;
  uint8_t secret[FK_SECRET_MAX], len = 0;
  if (locked_out()) { blink(ZW_RED, 3); return; }
  store_state_t st = load(&v);
  if (st == STORE_FOREIGN) blink(ZW_RED, 5);
  if (st == STORE_OK) {
    int f = identify(&v);
    link_t link = link_now();
    if (f >= 0 && link == LINK_NONE && tud_suspended()) {
      tud_remote_wakeup();  // wake the PC; touch again to type
      blink(ZW_BLUE, 1);
    } else if (f >= 0) {
      int hint = (v.options & FK_OPT_APP) ? link_hint(link) : -1;
      uint8_t e = fk_resolve(&v, (uint8_t)f, hint);
      fk_status_t rs = e == FK_NONE ? FK_ERR_NOT_FOUND
                                    : fk_entry_read(&v, e, unlocked ? prot_key : NULL, secret, &len);
      if (rs == FK_OK) {
        type_result_t t = type_secret(link, v.layout, v.entries[e].flags, secret, len, hint);
        blink(t == TYPED ? ZW_GREEN : ZW_YELLOW, t == TYPED ? 1 : 3);
      } else if (rs == FK_ERR_LOCKED) {
        blink(ZW_PURPLE, 3);
      } else {
        blink(ZW_YELLOW, 2);
      }
    }
  }
  fk_wipe(secret, sizeof secret);
  fk_wipe(&v, sizeof v);
}

// --- configuration ------------------------------------------------------------

static fk_session_t session;
static fk_rx_t rx;
static bool cancel_seen, first_setup;

static void cfg_send(void *ctx, const uint8_t *msg, uint16_t len) {
  (void)ctx;
  fk_tx_t tx;
  uint8_t r[FK_REPORT_LEN];
  fk_tx_start(&tx, msg, len);
  while (fk_tx_next(&tx, r))
    if (!usb_config_write(r)) return;
}

static void cfg_entropy(void *ctx, const uint8_t *d, size_t n) { (void)ctx; entropy_add(d, n); }

// While the device waits for the user, the only accepted command is CANCEL.
static bool cfg_cancelled(void *ctx) {
  (void)ctx;
  uint8_t r[FK_REPORT_LEN];
  while (usb_config_read(r)) {
    if (fk_rx_push(&rx, r, sizeof r) != FK_RX_DONE) continue;
    if (rx.want == 1 && rx.buf[0] == FK_OP_CANCEL) cancel_seen = true;
    fk_rx_reset(&rx);
  }
  return cancel_seen || !tud_mounted();
}

// still: optional, ends the wait with FK_ERR_BLUETOOTH once it returns false.
static fk_status_t wait_button(uint32_t hold_ms, bool (*still)(void)) {
  uint8_t ev[2] = {FK_EV_BUTTON, hold_ms ? 1 : 0};
  uint32_t t0 = now_ms(), down = 0;
  bool released = false, was = false;
  fk_status_t st = FK_ERR_TIMEOUT;
  cancel_seen = false;
  led_set(LED_WHITE_BLINK);
  ring(ZW_RING_FLASH, hold_ms ? ZW_RED : ZW_WHITE, 0);
  cfg_send(NULL, ev, sizeof ev);
  while (now_ms() - t0 < CONFIRM_MS) {
    pause_ms(20);
    if (cfg_cancelled(NULL)) { st = FK_ERR_CANCELLED; break; }
    if (still && !still()) { st = FK_ERR_BLUETOOTH; break; }
    bool on = boot_pressed();
    if (!on && !was) released = true;  // ignore a button that was already held
    if (on && !was) down = now_ms();
    if (released && ((hold_ms && on && was && now_ms() - down >= hold_ms) ||
                     (!hold_ms && !on && was))) { st = FK_OK; break; }
    was = on;
  }
  led_set(LED_BLUE);
  ring(ZW_RING_ON, ZW_CYAN, 0);
  return st;
}

static fk_status_t cfg_commit(void *ctx, const fk_vault_t *v) {
  (void)ctx;
  fk_status_t st = wait_button(0, NULL);
  if (st != FK_OK) return st;
  if (first_setup && session.io.bind_mode == FK_BIND_NOTEPAD && !new_sensor_secret())
    return FK_ERR_SENSOR;
  fk_hw_t hw;
  st = !read_hw(&hw, session.io.bind_mode) ? FK_ERR_SENSOR
       : store_save(&hw, v)               ? FK_OK
                                          : FK_ERR_FLASH;
  fk_wipe(&hw, sizeof hw);
#if FK_BLUETOOTH
  if (st == FK_OK && first_setup) store_bond_erase();  // nothing from an earlier owner
#endif
  if (st == FK_OK) first_setup = false;
  return st;
}

static void wipe_everything(void) {
  store_erase();  // the passwords first
#if FK_BLUETOOTH
  bt_use(NULL);
#endif
  fk_wipe(prot_key, sizeof prot_key);
  unlocked = false;
  if (sensor_ok) {
    zw_delete_all(&sensor_io);
    new_sensor_secret();
  }
}

static fk_status_t cfg_reset(void *ctx) {
  (void)ctx;
  fk_status_t st = wait_button(5000, NULL);
  if (st == FK_OK) wipe_everything();
  return st;
}

#if FK_BLUETOOTH
// Goes on air if a computer is paired, and stays silent otherwise.
static void bt_resume(void) {
  fk_hw_t hw;
  fk_bond_t bond;
  uint8_t bind = store_bind_mode();
  bool ok = bind && read_hw(&hw, bind) && store_bond_load(&hw, &bond);
  bt_use(ok ? &bond : NULL);
  fk_wipe(&hw, sizeof hw);
  fk_wipe(&bond, sizeof bond);
}

static uint8_t cfg_bt_state(void *ctx) {
  (void)ctx;
  fk_hw_t hw;
  fk_bond_t bond;
  if (bt_connected()) return FK_BT_CONNECTED;
  uint8_t bind = first_setup ? 0 : store_bind_mode();
  bool ok = bind && read_hw(&hw, bind) && store_bond_load(&hw, &bond);
  fk_wipe(&hw, sizeof hw);
  fk_wipe(&bond, sizeof bond);
  return ok ? FK_BT_PAIRED : FK_BT_UNPAIRED;
}

static bool comparing(void) { uint32_t n; return bt_pair_state(&n) == PAIR_COMPARE; }

// Both sides show the same number, and BOOT confirms it. A computer that cannot
// show a number cannot pair, so nobody can slip in between.
static fk_status_t cfg_bt_pair(void *ctx) {
  (void)ctx;
  if (first_setup || !store_bind_mode()) return FK_ERR_SAVE_FIRST;
  uint8_t ev[6] = {FK_EV_PAIR, 0};
  uint32_t number, t0 = now_ms();
  fk_status_t st = FK_ERR_TIMEOUT;
  cancel_seen = false;
  cfg_send(NULL, ev, 2);
  ring(ZW_RING_BREATHE, ZW_BLUE, 0);
  bt_pair_begin();
  for (bool accepted = false; now_ms() - t0 < PAIR_MS;) {
    pause_ms(20);
    if (cfg_cancelled(NULL)) { st = FK_ERR_CANCELLED; break; }
    pair_t p = bt_pair_state(&number);
    if (p == PAIR_DONE && accepted) { st = FK_OK; break; }
    if (p == PAIR_FAILED || p == PAIR_DONE) { st = FK_ERR_BLUETOOTH; break; }
    if (p != PAIR_COMPARE || accepted) continue;
    ev[1] = 1;
    for (int i = 0; i < 4; i++) ev[2 + i] = (uint8_t)(number >> 8 * i);
    cfg_send(NULL, ev, sizeof ev);
    st = wait_button(0, comparing);
    if (st != FK_OK) break;
    st = FK_ERR_TIMEOUT;
    accepted = true;
    bt_pair_accept();
  }
  fk_bond_t bond;
  bool paired = bt_pair_end(&bond);
  if (st == FK_OK) {
    fk_hw_t hw;
    st = !paired ? FK_ERR_BLUETOOTH
         : !read_hw(&hw, store_bind_mode()) ? FK_ERR_SENSOR
         : store_bond_save(&hw, &bond) ? FK_OK : FK_ERR_FLASH;
    fk_wipe(&hw, sizeof hw);
  }
  fk_wipe(&bond, sizeof bond);
  if (st != FK_OK) bt_resume();  // an earlier pairing stays valid
  ring(ZW_RING_ON, ZW_CYAN, 0);
  return st;
}

static fk_status_t cfg_bt_forget(void *ctx) {
  (void)ctx;
  fk_status_t st = wait_button(0, NULL);
  if (st != FK_OK) return st;
  bt_use(NULL);
  store_bond_erase();
  return FK_OK;
}
#endif

static void enroll_progress(void *ctx, zw_stage_t stage, uint8_t n, uint8_t total) {
  (void)ctx;
  uint8_t ev[4] = {FK_EV_ENROLL, (uint8_t)stage, n, total};
  if (stage == ZW_STAGE_LIFT) ring(ZW_RING_ON, ZW_GREEN, 0);
  else ring(ZW_RING_BREATHE, stage == ZW_STAGE_RETRY ? ZW_YELLOW : ZW_BLUE, 0);
  cfg_send(NULL, ev, sizeof ev);
}

static fk_status_t cfg_enroll(void *ctx, const uint8_t removed[32], uint8_t *slot) {
  (void)ctx;
  uint8_t used[32];
  if (zw_index(&sensor_io, used) != ZW_OK) return FK_ERR_SENSOR;
  uint16_t s = 0;
  while (s < sensor.capacity && (used[s >> 3] >> (s & 7) & 1)) s++;
  if (s == sensor.capacity) return FK_ERR_FULL;
  const zw_enroll_cb_t cb = {enroll_progress, cfg_cancelled, NULL, removed};
  cancel_seen = false;
  uint8_t cc = zw_enroll(&sensor_io, &sensor, s, ENROLL_MS, &cb);
  ring(ZW_RING_ON, ZW_CYAN, 0);
  *slot = (uint8_t)s;
  switch (cc) {
    case ZW_OK: return FK_OK;
    case ZW_DUPLICATE: return FK_ERR_DUPLICATE;
    case ZW_E_CANCELLED: return FK_ERR_CANCELLED;
    case ZW_E_USER_TIMEOUT: return FK_ERR_TIMEOUT;
    default: return FK_ERR_SENSOR;
  }
}

static void cfg_delete(void *ctx, uint8_t slot) { (void)ctx; zw_delete(&sensor_io, slot); }

// Removes templates the vault does not know, such as unsaved ones left behind
// when the cable was pulled.
static void drop_orphans(const fk_vault_t *v) {
  uint8_t used[32];
  if (zw_index(&sensor_io, used) != ZW_OK) return;
  for (uint16_t s = 0; s < sensor.capacity; s++)
    if ((used[s >> 3] >> (s & 7) & 1) && fk_finger_by_slot(v, s) < 0) zw_delete(&sensor_io, s);
}

static usb_mode_t typing_mode(void) {
  static fk_vault_t v;
  memset(&light, 0, sizeof light);  // dark
  app_mode = false;
  if (sensor_ok && load(&v) == STORE_OK) {
    light = v.light;
    app_mode = v.options & FK_OPT_APP;
  }
  lit_at = now_ms();
  if (sensor_ok && unlocked && !fk_pass_key_ok(&v, prot_key)) {
    fk_wipe(prot_key, sizeof prot_key);
    unlocked = false;
  }
  fk_wipe(&v, sizeof v);
#if FK_BLUETOOTH
  bt_resume();
#endif
  return app_mode ? USB_TYPE_APP : USB_TYPE;
}

static void run_config(const fk_vault_t *v) {
  uint8_t r[FK_REPORT_LEN];
  uint32_t last = now_ms(), held = 0;
  const fk_platform_t io = {
      .send = cfg_send, .add_entropy = cfg_entropy, .commit = cfg_commit,
      .factory_reset = cfg_reset, .enroll = cfg_enroll, .delete_template = cfg_delete,
#if FK_BLUETOOTH
      .bt_state = cfg_bt_state, .bt_pair = cfg_bt_pair, .bt_forget = cfg_bt_forget,
#endif
      .bind_mode = first_setup ? (new_sensor_secret() ? FK_BIND_NOTEPAD : FK_BIND_SERIAL)
                               : store_bind_mode()};
  fk_session_begin(&session, &io, v, unlocked ? prot_key : NULL);
  fk_rx_reset(&rx);
  led_set(LED_BLUE);
  ring(ZW_RING_ON, ZW_CYAN, 0);
  while (boot_pressed()) pause_ms(20);
  usb_switch(USB_CONFIG);

  while (!session.exit && now_ms() - last < CONFIG_IDLE_MS) {
    pump();
    while (usb_config_read(r)) {
      fk_rx_result_t res = fk_rx_push(&rx, r, sizeof r);
      if (res == FK_RX_DONE) {
        fk_session_handle(&session, rx.buf, rx.want);
        fk_rx_reset(&rx);
        last = now_ms();
      }
    }
    if (!boot_pressed()) held = 0;
    else if (!held) held = now_ms();
    else if (now_ms() - held >= HOLD_CONFIG_MS) break;  // leave without saving
    pause_ms(5);
  }
  pause_ms(100);  // let the last answer reach the page
  fk_session_end(&session);
  if (session.unlocked) memcpy(prot_key, session.prot_key, sizeof prot_key);
  else fk_wipe(prot_key, sizeof prot_key);
  unlocked = session.unlocked;
  fk_wipe(r, sizeof r);
  fk_rx_reset(&rx);
  fk_wipe(&session, sizeof session);
  ring_shown = -1;
  ring_off();
  led_set(LED_OFF);
  usb_switch(typing_mode());
  while (boot_pressed()) pause_ms(20);
}

// BOOT was held. Requires an enrolled finger unless nothing is stored yet.
static void request_config(void) {
  static fk_vault_t v;
  store_state_t st = sensor_ok ? load(&v) : STORE_FOREIGN;
  if (st == STORE_EMPTY && sensor_ok) {
    first_setup = true;
    if (zw_delete_all(&sensor_io) == ZW_OK && fk_vault_init(&v)) run_config(&v);
    fk_wipe(&v, sizeof v);
    return;
  }
  first_setup = false;
  ring(ZW_RING_BREATHE, st == STORE_OK ? ZW_PURPLE : ZW_RED, 0);
  led_set(LED_BLUE);
  while (boot_pressed()) pause_ms(20);

  uint32_t t0 = now_ms(), held = 0;
  bool wipe = false, blinked = false;
  while (now_ms() - t0 < CONFIG_FINGER_MS || held) {
    pause_ms(20);
    blink_step();
    if (blinked && !blink_left && !locked_out()) {
      ring(ZW_RING_BREATHE, ZW_PURPLE, 0);
      blinked = false;
    }
    if (!boot_pressed()) held = 0;
    else if (!held) held = now_ms();
    else if (now_ms() - held >= HOLD_RESET_MS) { wipe = true; break; }
    if (st == STORE_OK && !held && !locked_out() && sensor_touched()) {
      if (identify(&v) >= 0) {
        drop_orphans(&v);
        run_config(&v);
        break;
      }
      blinked = true;
      while (sensor_touched()) { pause_ms(20); blink_step(); }
    }
  }
  fk_wipe(&v, sizeof v);
  if (wipe) {
    led_set(LED_WHITE_BLINK);
    wipe_everything();
    blink(ZW_WHITE, 3);
    while (boot_pressed()) { pause_ms(20); blink_step(); }
    usb_switch(typing_mode());
  }
  if (sensor_ok) led_set(LED_OFF);
  ring_shown = -1;
}

void firmware_main(void) {
  port_init();
  led_init();
  sensor_port_init();
  pause_ms(250);  // the sensor needs 200 ms after power-up
  for (int i = 0; i < 3 && !sensor_start(); i++) pause_ms(100);
  usb_start(typing_mode());
  blink(ZW_BLUE, 1);

  uint32_t held = 0, retry = now_ms(), touch_at = 0;
  bool handled = false;
  for (;;) {
    pause_ms(10);
    blink_step();
    idle_light();
    if (!boot_pressed()) held = 0;
    else if (!held) held = now_ms();
    else if (now_ms() - held >= HOLD_CONFIG_MS) {
      request_config();
      held = 0;
      handled = true;  // the finger that opened setup must lift first
    }
    if (!sensor_ok) {
      // The settings are in the vault, which cannot be opened without the sensor.
      if (now_ms() - retry > 2000) {
        if (sensor_start()) usb_switch(typing_mode());
        retry = now_ms();
      }
      continue;
    }
    if (!sensor_touched()) { handled = false; touch_at = 0; continue; }
    if (!touch_at) touch_at = now_ms();
    if (!handled && now_ms() - touch_at >= 60) {
      blink_left = 0;
      ring_shown = -1;  // reading a finger may change the light
      touch();
      handled = true;
      lit_at = now_ms();
    }
  }
}
