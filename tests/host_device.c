// The real session code behind a pipe, for driving the setup page in a browser.
// Reads one 64-byte report per line as hex; "?" prints what was saved to flash.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim_platform.h"

bool fk_random(uint8_t *o, size_t n) { while (n--) *o++ = (uint8_t)(rand() >> 5); return true; }

static void send_msg(const uint8_t *m, uint16_t n) {
  fk_tx_t tx;
  uint8_t r[64];
  fk_tx_start(&tx, m, n);
  while (fk_tx_next(&tx, r)) {
    for (int i = 0; i < 64; i++) printf("%02x", r[i]);
    printf("\n");
  }
  fflush(stdout);
}

int main(void) {
  static fk_session_t s; static plat_t p; static fk_vault_t v; static fk_rx_t rx;
  char line[256];
  sim_init(&p.sensor);
  p.on_send = send_msg;
  p.press_button = 1;
  p.sensor.auto_press = 100;
  fk_platform_t io = plat_io(&p);
  fk_vault_init(&v);
  fk_session_begin(&s, &io, &v, NULL);
  while (fgets(line, sizeof line, stdin)) {
    if (line[0] == '?') {
      fk_hw_t hw = plat_hw(&p);
      uint8_t out[FK_SECRET_MAX], len;
      if (!p.saved || !fk_slot_open(&p.flash, &hw, &v)) printf("# nothing saved\n");
      else for (uint8_t i = 0; i < FK_MAX_ENTRIES; i++) {
        if (!v.entries[i].used) continue;
        fk_status_t st = fk_entry_read(&v, i, s.unlocked ? s.prot_key : NULL, out, &len);
        printf("# entry %d flags %d status %d secret %.*s\n", i, v.entries[i].flags, st, st ? 0 : len, out);
      }
      if (p.saved) printf("# layout %d finger0 types %d\n", v.layout, v.fingers[0].map[0]);
      printf("# end\n");
      fflush(stdout);
      continue;
    }
    uint8_t r[64];
    for (int i = 0; i < 64; i++) { unsigned x = 0; sscanf(line + 2 * i, "%2x", &x); r[i] = (uint8_t)x; }
    if (fk_rx_push(&rx, r, 64) != FK_RX_DONE) continue;
    if (rx.buf[0] == FK_OP_FINGER_ENROLL) p.sensor.auto_press++;  // a different finger each time
    fk_session_handle(&s, rx.buf, rx.want);
    fk_rx_reset(&rx);
  }
  return 0;
}
