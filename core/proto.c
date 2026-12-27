#include "proto.h"

#include <string.h>

#include "wipe.h"

void fk_rx_reset(fk_rx_t *rx) { fk_wipe(rx, sizeof *rx); }

static fk_rx_result_t fail(fk_rx_t *rx) {
  fk_rx_reset(rx);
  return FK_RX_ERROR;
}

fk_rx_result_t fk_rx_push(fk_rx_t *rx, const uint8_t *r, size_t len) {
  if (len < 3 || len > FK_REPORT_LEN) return fail(rx);
  uint8_t n = r[1];
  const uint8_t *data = r + 2;
  if (n == 0 || n > len - 2) return fail(rx);

  if (r[0] & 0x80) {
    fk_rx_reset(rx);
    if (n < 3 || (r[0] & 0x7F) != 0) return fail(rx);
    rx->want = (uint16_t)(data[0] | data[1] << 8);
    if (rx->want == 0 || rx->want > FK_RX_MAX) return fail(rx);
    rx->active = true;
    data += 2;
    n -= 2;
  } else {
    if (!rx->active || (r[0] & 0x7F) != rx->seq) return fail(rx);
  }
  if (n > rx->want - rx->have) return fail(rx);
  memcpy(rx->buf + rx->have, data, n);
  rx->have = (uint16_t)(rx->have + n);
  rx->seq = (uint8_t)((rx->seq + 1) & 0x7F);
  if (rx->have < rx->want) return FK_RX_MORE;
  rx->active = false;
  return FK_RX_DONE;
}

void fk_tx_start(fk_tx_t *tx, const uint8_t *msg, uint16_t len) {
  *tx = (fk_tx_t){.msg = msg, .len = len};
}

bool fk_tx_next(fk_tx_t *tx, uint8_t r[FK_REPORT_LEN]) {
  if (tx->started && tx->pos >= tx->len) return false;
  memset(r, 0, FK_REPORT_LEN);
  uint8_t off = 2;
  r[0] = tx->seq;
  if (!tx->started) {
    r[0] |= 0x80;
    r[2] = (uint8_t)tx->len;
    r[3] = (uint8_t)(tx->len >> 8);
    off = 4;
    tx->started = true;
  }
  uint16_t n = (uint16_t)(tx->len - tx->pos);
  if (n > FK_REPORT_LEN - off) n = (uint16_t)(FK_REPORT_LEN - off);
  memcpy(r + off, tx->msg + tx->pos, n);
  tx->pos = (uint16_t)(tx->pos + n);
  r[1] = (uint8_t)(n + off - 2);
  tx->seq = (uint8_t)((tx->seq + 1) & 0x7F);
  return true;
}
