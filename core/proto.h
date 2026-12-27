// Splits messages into 64-byte HID reports and joins them again.
//
//   byte 0      bit 7 = first report of a message, bits 0-6 = sequence number
//   byte 1      number of data bytes in this report (1..62)
//   byte 2..    data; the first report starts with the total length, u16 LE
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FK_REPORT_LEN 64
#define FK_RX_MAX     320   // largest message the PC may send
#define FK_TX_MAX     1600  // largest message the device sends

typedef struct {
  uint8_t  buf[FK_RX_MAX];
  uint16_t have, want;
  uint8_t  seq;
  bool     active;
} fk_rx_t;

typedef enum { FK_RX_MORE, FK_RX_DONE, FK_RX_ERROR } fk_rx_result_t;

void fk_rx_reset(fk_rx_t *rx);
// On FK_RX_DONE, rx->buf holds rx->want bytes. Call fk_rx_reset afterwards.
fk_rx_result_t fk_rx_push(fk_rx_t *rx, const uint8_t *report, size_t len);

typedef struct { const uint8_t *msg; uint16_t len, pos; uint8_t seq; bool started; } fk_tx_t;
void fk_tx_start(fk_tx_t *tx, const uint8_t *msg, uint16_t len);
// Fills one report. Returns false when the message is complete.
bool fk_tx_next(fk_tx_t *tx, uint8_t report[FK_REPORT_LEN]);
