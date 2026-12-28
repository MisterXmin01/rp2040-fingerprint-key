// A Bluetooth Low Energy keyboard for exactly one paired computer.
//
// - Pairing works only in setup, and only after BOOT confirmed that the computer
//   shows the same number as the setup page. A computer that cannot show one
//   cannot pair.
// - Only LE Secure Connections with a 128-bit key. Older pairing is not compiled in.
// - Every part of the keyboard service needs that authenticated, encrypted link.
// - The keys are sealed like the vault (store.c). The Bluetooth stack's own
//   storage is not used, and it cannot add a computer by itself.
// - Without a paired computer the radio is off.
//
// The stack runs in its own task. It only sets the volatile variables below; the
// main program reads them and does everything else.
#include <string.h>

#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "platform.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "tusb.h"
#include "wipe.h"

#define NO_CONN      BLE_HS_CONN_HANDLE_NONE
#define UNPROVEN_MS  15000  // a connection that is not encrypted by then is dropped
#define KEY_SIZE     16

static volatile uint16_t conn = NO_CONN;
static volatile uint32_t conn_at;
static volatile bool secure;        // encrypted with the key of the paired computer
static volatile bool caps_lock;
static volatile int hint_now = -1;
static volatile uint32_t hint_at;

static bool running;
static uint8_t own_addr;
static fk_bond_t bond;              // the computer that may type, if has_bond
static volatile bool has_bond;

static volatile bool pairing;
static volatile pair_t stage;
static volatile uint32_t number;
static fk_bond_t fresh;             // filled in by the stack during pairing
static volatile uint8_t fresh_parts;  // 1 = our key, 2 = the computer's

// --- keys ---------------------------------------------------------------------

static int store_read(int type, const union ble_store_key *key, union ble_store_value *v) {
  if (type != BLE_STORE_OBJ_TYPE_OUR_SEC && type != BLE_STORE_OBJ_TYPE_PEER_SEC) return BLE_HS_ENOENT;
  // While pairing, no computer is known. That also ends an old pairing cleanly.
  if (pairing || !has_bond || key->sec.idx) return BLE_HS_ENOENT;
  struct ble_store_value_sec *s = &v->sec;
  memset(s, 0, sizeof *s);
  s->peer_addr.type = bond.addr_type;
  memcpy(s->peer_addr.val, bond.addr, 6);
  s->key_size = KEY_SIZE;
  memcpy(s->ltk, bond.ltk, sizeof s->ltk);
  s->ltk_present = s->authenticated = s->sc = 1;
  if (type == BLE_STORE_OBJ_TYPE_PEER_SEC && bond.has_irk) {
    memcpy(s->irk, bond.irk, sizeof s->irk);
    s->irk_present = 1;
  }
  return 0;
}

static int store_write(int type, const union ble_store_value *v) {
  if (type != BLE_STORE_OBJ_TYPE_OUR_SEC && type != BLE_STORE_OBJ_TYPE_PEER_SEC) return 0;
  const struct ble_store_value_sec *s = &v->sec;
  if (!pairing || !s->ltk_present || !s->authenticated || !s->sc || s->key_size != KEY_SIZE)
    return BLE_HS_EREJECT;
  if (type == BLE_STORE_OBJ_TYPE_OUR_SEC) {
    memcpy(fresh.ltk, s->ltk, sizeof fresh.ltk);
    fresh_parts |= 1;
  } else {
    fresh.addr_type = s->peer_addr.type;
    memcpy(fresh.addr, s->peer_addr.val, 6);
    fresh.has_irk = s->irk_present;
    if (s->irk_present) memcpy(fresh.irk, s->irk, sizeof fresh.irk);
    fresh_parts |= 2;
  }
  return 0;
}

static int store_delete(int type, const union ble_store_key *key) { (void)type; (void)key; return 0; }
static int store_status(struct ble_store_status_event *e, void *arg) { (void)e; (void)arg; return BLE_HS_EREJECT; }

// --- the keyboard service -------------------------------------------------------

enum { ID_KEYS = 1, ID_HINT = 2 };
static const uint8_t report_map[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(ID_KEYS)),
    // The same receive-only hint interface as on USB (rd_hint in usb.c).
    0x06, 0x00, 0xFF, 0x09, 0x02, 0xA1, 0x01, 0x85, ID_HINT, 0x09, 0x03, 0x15, 0x00,
    0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, FK_HINT_LEN, 0x91, 0x02, 0xC0};
static const uint8_t hid_info[] = {0x11, 0x01, 0x00, 0x02};  // HID 1.11, reconnects by itself
static const uint8_t pnp_id[] = {0x02, 0x09, 0x12, 0x02, 0x00, 0x00, 0x01};  // USB 1209:0002, version 1.0
static const uint8_t battery[] = {100};  // the profile asks for one; there is no battery
static const uint8_t zeros[8] = {0};
typedef struct { const uint8_t *data; uint8_t len; } blob_t;
static const blob_t b_map = {report_map, sizeof report_map}, b_info = {hid_info, sizeof hid_info},
                    b_pnp = {pnp_id, sizeof pnp_id}, b_battery = {battery, 1}, b_zeros = {zeros, 8},
                    b_led = {zeros, 1}, ref_keys = {(const uint8_t[]){ID_KEYS, 1}, 2},
                    ref_led = {(const uint8_t[]){ID_KEYS, 2}, 2}, ref_hint = {(const uint8_t[]){ID_HINT, 2}, 2};

static int on_read(uint16_t c, uint16_t h, struct ble_gatt_access_ctxt *a, void *arg) {
  (void)c; (void)h;
  const blob_t *b = arg;
  if (a->op != BLE_GATT_ACCESS_OP_READ_CHR && a->op != BLE_GATT_ACCESS_OP_READ_DSC) return BLE_ATT_ERR_UNLIKELY;
  return os_mbuf_append(a->om, b->data, b->len) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}
static int on_led(uint16_t c, uint16_t h, struct ble_gatt_access_ctxt *a, void *arg) {
  uint8_t v;
  if (a->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return on_read(c, h, a, arg);
  if (OS_MBUF_PKTLEN(a->om) != 1 || os_mbuf_copydata(a->om, 0, 1, &v)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  caps_lock = (v & KEYBOARD_LED_CAPSLOCK) != 0;
  return 0;
}
static int on_hint(uint16_t c, uint16_t h, struct ble_gatt_access_ctxt *a, void *arg) {
  uint8_t v[FK_HINT_LEN];
  if (a->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return on_read(c, h, a, arg);
  if (OS_MBUF_PKTLEN(a->om) != sizeof v || os_mbuf_copydata(a->om, 0, sizeof v, v)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  int hint = fk_hint_parse(v, sizeof v);
  if (hint >= 0) { hint_now = hint; hint_at = now_ms(); }
  return 0;
}
static int on_control(uint16_t c, uint16_t h, struct ble_gatt_access_ctxt *a, void *arg) {
  (void)c; (void)h; (void)a; (void)arg;
  return 0;  // suspend and resume mean nothing here
}

static uint16_t keys_handle;
#define READ   (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN)
#define SAFE_W (BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN)
#define WRITE  (BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | SAFE_W)
#define NOTIFY (BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC | BLE_GATT_CHR_F_NOTIFY_INDICATE_AUTHEN)
#define U16(x) BLE_UUID16_DECLARE(x)
#define REPORT_REF(which)                                                                      \
  (struct ble_gatt_dsc_def[]) {                                                                \
    {.uuid = U16(0x2908), .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC | BLE_ATT_F_READ_AUTHEN, \
     .min_key_size = KEY_SIZE, .access_cb = on_read, .arg = (void *)(which)}, {0}              \
  }
#define CHR(id, cb, a, f) .uuid = U16(id), .access_cb = cb, .arg = (void *)(a), .flags = (f), .min_key_size = KEY_SIZE

static const struct ble_gatt_svc_def services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U16(0x180A), .characteristics = (struct ble_gatt_chr_def[]){
        {.uuid = U16(0x2A50), .access_cb = on_read, .arg = (void *)&b_pnp, .flags = BLE_GATT_CHR_F_READ}, {0}}},
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U16(0x180F), .characteristics = (struct ble_gatt_chr_def[]){
        {CHR(0x2A19, on_read, &b_battery, READ | NOTIFY)}, {0}}},
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = U16(0x1812), .characteristics = (struct ble_gatt_chr_def[]){
        {CHR(0x2A4A, on_read, &b_info, READ)},
        {CHR(0x2A4B, on_read, &b_map, READ)},
        {CHR(0x2A4C, on_control, NULL, BLE_GATT_CHR_F_WRITE_NO_RSP | SAFE_W)},
        {CHR(0x2A4D, on_read, &b_zeros, READ | NOTIFY), .val_handle = &keys_handle, .descriptors = REPORT_REF(&ref_keys)},
        {CHR(0x2A4D, on_led, &b_led, READ | WRITE), .descriptors = REPORT_REF(&ref_led)},
        {CHR(0x2A4D, on_hint, &b_zeros, READ | WRITE), .descriptors = REPORT_REF(&ref_hint)}, {0}}},
    {0}};

// --- connection -----------------------------------------------------------------

static int on_gap(struct ble_gap_event *e, void *arg);

static void advertise(void) {
  static const ble_uuid16_t hid = BLE_UUID16_INIT(0x1812);
  const char *name = ble_svc_gap_device_name();
  if (!pairing && !has_bond) return;
  struct ble_hs_adv_fields f = {
      .flags = (uint8_t)((pairing ? BLE_HS_ADV_F_DISC_GEN : 0) | BLE_HS_ADV_F_BREDR_UNSUP),
      .uuids16 = &hid, .num_uuids16 = 1, .uuids16_is_complete = 1,
      .appearance = 0x03C1, .appearance_is_present = 1,
      .name = (const uint8_t *)name, .name_len = (uint8_t)strlen(name), .name_is_complete = 1};
  const struct ble_gap_adv_params p = {
      .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = pairing ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON,
      .itvl_min = BLE_GAP_ADV_ITVL_MS(30), .itvl_max = BLE_GAP_ADV_ITVL_MS(60)};
  if (ble_gap_adv_set_fields(&f) == 0) ble_gap_adv_start(own_addr, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
}

static void drop(uint16_t handle) { ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM); }

static void on_encrypted(uint16_t handle, int status) {
  struct ble_gap_conn_desc d;
  bool good = status == 0 && ble_gap_conn_find(handle, &d) == 0 && d.sec_state.encrypted &&
              d.sec_state.authenticated && d.sec_state.key_size == KEY_SIZE;
  if (pairing) {
    stage = good && stage == PAIR_COMPARE && fresh_parts == 3 ? PAIR_DONE : PAIR_FAILED;
    if (stage == PAIR_FAILED) drop(handle);
  } else if (good && has_bond) {
    // Short intervals, so that typing is quick.
    const struct ble_gap_upd_params fast = {.itvl_min = 6, .itvl_max = 12, .latency = 0, .supervision_timeout = 400};
    secure = true;
    ble_gap_update_params(handle, &fast);
  } else {
    drop(handle);
  }
}

static int on_gap(struct ble_gap_event *e, void *arg) {
  (void)arg;
  switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (e->connect.status) { advertise(); break; }
      secure = caps_lock = false;
      hint_now = -1;
      conn_at = now_ms();
      conn = e->connect.conn_handle;
      ble_gap_security_initiate(conn);  // some computers wait to be asked
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      secure = false;
      conn = NO_CONN;
      hint_now = -1;
      if (pairing && stage == PAIR_COMPARE) stage = PAIR_FAILED;
      advertise();
      break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
      advertise();
      break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
      if (pairing && stage == PAIR_WAITING && e->passkey.params.action == BLE_SM_IOACT_NUMCMP) {
        number = e->passkey.params.numcmp;
        stage = PAIR_COMPARE;
      } else {
        drop(e->passkey.conn_handle);
      }
      break;
    case BLE_GAP_EVENT_ENC_CHANGE:
      on_encrypted(e->enc_change.conn_handle, e->enc_change.status);
      break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
      return BLE_GAP_REPEAT_PAIRING_IGNORE;  // only possible outside of setup
    default:
      break;
  }
  return 0;
}

// --- radio ----------------------------------------------------------------------

static void on_sync(void) {
  if (ble_hs_util_ensure_addr(0) == 0 && ble_hs_id_infer_auto(0, &own_addr) == 0) advertise();
}
static void host_task(void *arg) {
  (void)arg;
  nimble_port_run();
  nimble_port_freertos_deinit();
}

static void radio_on(void) {
  if (running || nimble_port_init() != ESP_OK) return;
  ble_hs_cfg.sync_cb = on_sync;
  ble_hs_cfg.store_read_cb = store_read;
  ble_hs_cfg.store_write_cb = store_write;
  ble_hs_cfg.store_delete_cb = store_delete;
  ble_hs_cfg.store_status_cb = store_status;
  ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_YES_NO;
  ble_hs_cfg.sm_bonding = ble_hs_cfg.sm_mitm = ble_hs_cfg.sm_sc = ble_hs_cfg.sm_sc_only = 1;
  ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  if (ble_gatts_count_cfg(services) || ble_gatts_add_svcs(services)) abort();  // a programming error
  nimble_port_freertos_init(host_task);
  running = true;
}

static void radio_off(void) {
  if (!running) return;
  for (int i = 0; i < 3 && nimble_port_stop() != 0; i++) port_poll();
  if (nimble_port_deinit() != ESP_OK) abort();  // restarts, which also silences the radio
  running = secure = false;
  conn = NO_CONN;
  hint_now = -1;
}

void bt_use(const fk_bond_t *b) {
  if (b && running && !pairing && has_bond && fk_equal(b, &bond, sizeof bond)) return;
  radio_off();
  pairing = false;
  has_bond = b != NULL;
  if (b) bond = *b;
  else fk_wipe(&bond, sizeof bond);
  if (b) radio_on();
}

// Gets rid of connections that prove nothing, so that they cannot block the
// paired computer or another one that wants to pair.
static void check_connection(void) {
  uint16_t c = conn;
  if (c != NO_CONN && !secure && stage != PAIR_COMPARE && stage != PAIR_DONE && now_ms() - conn_at > UNPROVEN_MS) {
    conn_at = now_ms();
    drop(c);
  }
}

bool bt_connected(void) {
  if (!running) return false;
  check_connection();
  return secure && !pairing;
}

bool bt_caps_lock(void) { return caps_lock; }

int bt_hint(void) {
  int h = hint_now;
  return bt_connected() && now_ms() - hint_at <= HINT_FRESH_MS ? h : -1;
}

bool bt_send(uint8_t mod, uint8_t key) {
  uint8_t r[8] = {mod, 0, key};
  struct ble_gap_conn_desc d;
  uint32_t t0 = now_ms();
  for (;;) {
    if (!bt_connected()) return false;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(r, sizeof r);
    int rc = om ? ble_gatts_notify_custom(conn, keys_handle, om) : BLE_HS_ENOMEM;
    if (rc == 0) break;
    if (rc != BLE_HS_ENOMEM || now_ms() - t0 > 500) return false;
    pause_ms(5);
  }
  // One report per connection interval. Nothing piles up, so typing can stop at once.
  uint32_t ms = ble_gap_conn_find(conn, &d) == 0 ? d.conn_itvl * 5u / 4 + 1 : 30;
  pause_ms(ms < 10 ? 10 : ms > 100 ? 100 : ms);
  return bt_connected();
}

// --- pairing ----------------------------------------------------------------------

void bt_pair_begin(void) {
  radio_off();
  fk_wipe(&fresh, sizeof fresh);
  fresh_parts = 0;
  stage = PAIR_WAITING;
  pairing = true;
  radio_on();
}

pair_t bt_pair_state(uint32_t *n) {
  check_connection();
  *n = number;
  return running ? stage : PAIR_FAILED;
}

void bt_pair_accept(void) {
  struct ble_sm_io io = {.action = BLE_SM_IOACT_NUMCMP, .numcmp_accept = 1};
  if (stage == PAIR_COMPARE) ble_sm_inject_io(conn, &io);
}

bool bt_pair_end(fk_bond_t *out) {
  bool ok = running && stage == PAIR_DONE && fresh_parts == 3;
  if (ok) {
    bond = *out = fresh;
    has_bond = true;
    secure = conn != NO_CONN;
    pairing = false;
  } else {
    bt_use(NULL);
  }
  stage = PAIR_WAITING;
  fk_wipe(&fresh, sizeof fresh);
  return ok;
}
