#include "zw111.h"

#include <string.h>

#include "wipe.h"

#define PID_CMD 0x01
#define PID_ACK 0x07

enum {
  INS_GET_IMAGE = 0x01, INS_GEN_CHAR = 0x02, INS_SEARCH = 0x04, INS_REG_MODEL = 0x05,
  INS_STORE = 0x06, INS_DELETE = 0x0C, INS_EMPTY = 0x0D, INS_READ_PARAMS = 0x0F,
  INS_VERIFY_PWD = 0x13, INS_RANDOM = 0x14, INS_NOTE_WRITE = 0x18, INS_NOTE_READ = 0x19,
  INS_INDEX = 0x1F, INS_ENROLL_IMAGE = 0x29, INS_CHIP_SN = 0x34, INS_RING = 0x3C,
};

#define MAX_PARAMS 33

static uint16_t sum16(const uint8_t *p, size_t n) {
  uint16_t s = 0;
  while (n--) s = (uint16_t)(s + *p++);
  return s;
}

static bool get(const zw_io_t *io, uint8_t *out, uint32_t start, uint32_t timeout) {
  for (;;) {
    int c = io->read(io->ctx);
    if (c >= 0) { *out = (uint8_t)c; return true; }
    if (io->now_ms(io->ctx) - start >= timeout) return false;
    if (io->idle) io->idle(io->ctx);
  }
}

// Sends one command and reads its acknowledgement. The reply must carry exactly
// out_len bytes of data: anything else is treated as a fault, never padded.
static uint8_t exchange(const zw_io_t *io, uint8_t ins, const uint8_t *params, uint8_t n,
                        uint8_t *out, uint8_t out_len, uint32_t timeout) {
  uint8_t tx[9 + 1 + MAX_PARAMS + 2] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, PID_CMD};
  if (n > MAX_PARAMS) return ZW_E_PROTOCOL;
  tx[7] = 0;
  tx[8] = (uint8_t)(n + 3);
  tx[9] = ins;
  if (n) memcpy(tx + 10, params, n);
  uint16_t cs = sum16(tx + 6, 4u + n);
  tx[10 + n] = (uint8_t)(cs >> 8);
  tx[11 + n] = (uint8_t)cs;

  while (io->read(io->ctx) >= 0) {}  // drop late answers to earlier commands
  io->write(io->ctx, tx, 12u + n);
  fk_wipe(tx, sizeof tx);

  uint32_t t0 = io->now_ms(io->ctx);
  uint8_t b = 0, prev;
  do {  // find the EF 01 header; the module may still be sending its 0x55 hello
    prev = b;
    if (!get(io, &b, t0, timeout)) return ZW_E_TIMEOUT;
  } while (!(prev == 0xEF && b == 0x01));

  uint8_t h[7];  // address, packet id, length
  for (int i = 0; i < 7; i++) if (!get(io, &h[i], t0, timeout)) return ZW_E_TIMEOUT;
  uint16_t len = (uint16_t)(h[5] << 8 | h[6]);
  if (h[4] != PID_ACK || len < 3 || len > 1 + 32 + 2) return ZW_E_PROTOCOL;

  uint8_t body[1 + 32 + 2];
  for (int i = 0; i < len; i++) if (!get(io, &body[i], t0, timeout)) return ZW_E_TIMEOUT;
  cs = (uint16_t)(sum16(h + 4, 3) + sum16(body, len - 2u));
  uint8_t cc = body[0];
  if (cs != (uint16_t)(body[len - 2] << 8 | body[len - 1])) cc = ZW_E_PROTOCOL;
  else if (cc == ZW_OK && out_len) {
    if (len - 3 < out_len) cc = ZW_E_PROTOCOL;
    else memcpy(out, body + 1, out_len);
  }
  fk_wipe(body, sizeof body);
  return cc;
}

static uint8_t simple(const zw_io_t *io, uint8_t ins, uint32_t timeout) {
  return exchange(io, ins, NULL, 0, NULL, 0, timeout);
}

uint8_t zw_probe(const zw_io_t *io) {
  static const uint8_t pwd[4] = {0};
  return exchange(io, INS_VERIFY_PWD, pwd, 4, NULL, 0, 500);
}

uint8_t zw_read_params(const zw_io_t *io, zw_params_t *p) {
  uint8_t d[16];
  uint8_t cc = exchange(io, INS_READ_PARAMS, NULL, 0, d, sizeof d, 500);
  if (cc != ZW_OK) return cc;
  uint16_t times = (uint16_t)(d[0] << 8 | d[1]);
  p->capacity = (uint16_t)(d[4] << 8 | d[5]);
  if (p->capacity == 0) return ZW_E_PROTOCOL;
  if (p->capacity > 256) p->capacity = 256;  // slots are stored in one byte
  p->captures = (uint8_t)(times < 2 ? 2 : times > 6 ? 6 : times);
  return ZW_OK;
}

uint8_t zw_chip_serial(const zw_io_t *io, uint8_t out[32]) {
  static const uint8_t zero = 0;
  return exchange(io, INS_CHIP_SN, &zero, 1, out, 32, 1000);
}

uint8_t zw_random(const zw_io_t *io, uint8_t out[4]) {
  return exchange(io, INS_RANDOM, NULL, 0, out, 4, 500);
}

uint8_t zw_notepad_write(const zw_io_t *io, uint8_t page, const uint8_t data[32]) {
  uint8_t p[33];
  p[0] = page;
  memcpy(p + 1, data, 32);
  uint8_t cc = exchange(io, INS_NOTE_WRITE, p, sizeof p, NULL, 0, 2000);
  fk_wipe(p, sizeof p);
  return cc;
}

uint8_t zw_notepad_read(const zw_io_t *io, uint8_t page, uint8_t data[32]) {
  return exchange(io, INS_NOTE_READ, &page, 1, data, 32, 1000);
}

uint8_t zw_ring(const zw_io_t *io, zw_ring_t mode, zw_color_t color, uint8_t cycles) {
  uint8_t c = mode == ZW_RING_OFF ? 0 : (uint8_t)color;
  uint8_t p[4] = {(uint8_t)mode, c, c, cycles};
  return exchange(io, INS_RING, p, sizeof p, NULL, 0, 300);
}

static bool touching(const zw_io_t *io) { return !io->touched || io->touched(io->ctx); }

static uint8_t gen_char(const zw_io_t *io, uint8_t buffer) {
  return exchange(io, INS_GEN_CHAR, &buffer, 1, NULL, 0, 2000);
}

static uint8_t search(const zw_io_t *io, uint16_t first, uint16_t count, uint16_t *slot, uint16_t *score) {
  uint8_t p[5] = {1, (uint8_t)(first >> 8), (uint8_t)first, (uint8_t)(count >> 8), (uint8_t)count}, d[4];
  uint8_t cc = exchange(io, INS_SEARCH, p, sizeof p, d, sizeof d, 3000);
  if (cc != ZW_OK) return cc;
  *slot = (uint16_t)(d[0] << 8 | d[1]);
  *score = (uint16_t)(d[2] << 8 | d[3]);
  return *slot >= first && *slot < first + count ? ZW_OK : ZW_E_PROTOCOL;
}

static bool is_removed(const zw_enroll_cb_t *cb, uint16_t slot) {
  return cb->removed && slot < 256 && (cb->removed[slot >> 3] >> (slot & 7) & 1);
}

// One finger enrolled twice would make the choice of password ambiguous. A search
// reports one match only, so the slots about to be deleted are left out: they
// could hide a second match.
static uint8_t find_duplicate(const zw_io_t *io, uint16_t capacity, const zw_enroll_cb_t *cb) {
  uint16_t end, score;
  for (uint16_t first = 0; first < capacity; first = end) {
    for (end = first; end < capacity && !is_removed(cb, end); end++) {}
    if (end == first) { end++; continue; }
    uint16_t s = 0xFFFF;
    uint8_t cc = search(io, first, end - first, &s, &score);
    if (cc == ZW_E_PROTOCOL && is_removed(cb, s)) continue;  // sensor searched everything
    if (cc != ZW_NOT_FOUND) return cc;
  }
  return ZW_NOT_FOUND;
}

uint8_t zw_match(const zw_io_t *io, uint16_t capacity, uint16_t *slot, uint16_t *score) {
  // TOUCH_OUT is a second wire from the sensor. Requiring it before and after
  // the search means a fake "match" on the serial line alone is not enough.
  if (!touching(io)) return ZW_E_NO_TOUCH;
  uint8_t cc = simple(io, INS_GET_IMAGE, 1000);
  if (cc == ZW_OK) cc = gen_char(io, 1);
  if (cc == ZW_OK) cc = search(io, 0, capacity, slot, score);
  if (cc == ZW_OK && !touching(io)) return ZW_E_NO_TOUCH;
  return cc;
}

typedef struct { uint32_t start, timeout; const zw_enroll_cb_t *cb; } limit_t;

static uint8_t check(const zw_io_t *io, const limit_t *l) {
  if (l->cb->cancelled && l->cb->cancelled(l->cb->ctx)) return ZW_E_CANCELLED;
  if (io->now_ms(io->ctx) - l->start >= l->timeout) return ZW_E_USER_TIMEOUT;
  if (io->idle) io->idle(io->ctx);
  return ZW_OK;
}

static bool link_fault(uint8_t cc) { return cc == ZW_E_TIMEOUT || cc == ZW_E_PROTOCOL; }

uint8_t zw_enroll(const zw_io_t *io, const zw_params_t *p, uint16_t slot,
                  uint32_t timeout_ms, const zw_enroll_cb_t *cb) {
  limit_t lim = {io->now_ms(io->ctx), timeout_ms, cb};
  uint8_t cc;
  if (slot >= p->capacity) return ZW_E_PROTOCOL;

  for (uint8_t n = 1; n <= p->captures; n++) {
    zw_stage_t ask = ZW_STAGE_PLACE;
    for (;;) {  // until buffer n holds usable features
      cb->progress(cb->ctx, ask, n, p->captures);
      while ((cc = simple(io, INS_ENROLL_IMAGE, 1000)) != ZW_OK) {
        if (link_fault(cc)) return cc;
        if ((cc = check(io, &lim)) != ZW_OK) return cc;
      }
      cc = gen_char(io, n);
      if (cc == ZW_OK) break;
      if (link_fault(cc)) return cc;
      if ((cc = check(io, &lim)) != ZW_OK) return cc;
      ask = ZW_STAGE_RETRY;  // smudged or partial press
    }
    if (n == 1) {
      cc = find_duplicate(io, p->capacity, cb);
      if (cc == ZW_OK) return ZW_DUPLICATE;
      if (link_fault(cc)) return cc;
    }
    if (n < p->captures) {
      cb->progress(cb->ctx, ZW_STAGE_LIFT, n, p->captures);
      while ((cc = simple(io, INS_GET_IMAGE, 1000)) != ZW_NO_FINGER) {
        if (link_fault(cc)) return cc;
        if ((cc = check(io, &lim)) != ZW_OK) return cc;
      }
    }
  }
  if ((cc = simple(io, INS_REG_MODEL, 3000)) != ZW_OK) return cc;
  uint8_t st[3] = {1, (uint8_t)(slot >> 8), (uint8_t)slot};
  return exchange(io, INS_STORE, st, sizeof st, NULL, 0, 3000);
}

uint8_t zw_delete(const zw_io_t *io, uint16_t slot) {
  uint8_t p[4] = {(uint8_t)(slot >> 8), (uint8_t)slot, 0, 1};
  return exchange(io, INS_DELETE, p, sizeof p, NULL, 0, 3000);
}

uint8_t zw_delete_all(const zw_io_t *io) { return simple(io, INS_EMPTY, 5000); }

uint8_t zw_index(const zw_io_t *io, uint8_t used[32]) {
  uint8_t page = 0;
  return exchange(io, INS_INDEX, &page, 1, used, 32, 1000);
}
