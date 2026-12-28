// Throws hostile reports and messages at the config interface. Run under
// AddressSanitizer; argv: seed seconds
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "sim_platform.h"

static uint64_t rng;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 16); }
bool fk_random(uint8_t *o, size_t n) { while (n--) *o++ = (uint8_t)rnd(); return true; }

static const char SECRET[] = "ZQXJKV-canary-47";
static unsigned long sent, leaks;
static void sink(const uint8_t *m, uint16_t n) {
  sent++;
  if (n > FK_TX_MAX) abort();
  for (int i = 0; i + 8 <= n; i++) if (!memcmp(m + i, SECRET, 8)) leaks++;
}

int main(int argc, char **argv) {
  static fk_session_t s; static plat_t p; static fk_vault_t v; static fk_rx_t rx;
  rng = 0x9E3779B97F4A7C15ull * (uint64_t)(argc > 1 ? atoi(argv[1]) : 1);
  time_t end = time(NULL) + (argc > 2 ? atoi(argv[2]) : 20);
  static const uint8_t ops[] = {1, 2, 0x10, 0x11, 0x20, 0x21, 0x22, 0x23, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x40, 0x41, 0x50, 0x51, 0x52};
  unsigned long msgs = 0, sessions = 0;
  p.on_send = sink;
  while (time(NULL) < end) {
    sim_init(&p.sensor); p.saved = 0;
    fk_platform_t io = plat_io(&p);
    fk_vault_init(&v);
    uint8_t e = FK_NONE;
    fk_entry_put(&v, &e, 0, "canary", 6, (const uint8_t *)SECRET, 16, NULL);
    fk_session_begin(&s, &io, &v, NULL);
    sessions++;
    for (int k = 0; k < 300; k++, msgs++) {
      p.press_button = rnd() % 2;
      p.sensor.auto_press = (int)(rnd() % 30);
      uint8_t m[FK_RX_MAX];
      uint16_t n = (uint16_t)(1 + rnd() % (rnd() % 4 ? 48 : FK_RX_MAX));
      for (int i = 0; i < n; i++) m[i] = (uint8_t)(rnd() % 3 ? rnd() % 26 : rnd());
      m[0] = rnd() % 16 ? ops[rnd() % sizeof ops] : (uint8_t)rnd();
      if (m[0] == 0x10 && n > 8 && rnd() % 4) {  // mostly well-formed entry
        uint8_t l = (uint8_t)(1 + rnd() % 4);
        m[1] = rnd() % 2 ? 255 : (uint8_t)(rnd() % 18); m[2] = rnd() % 8; m[3] = l;
        for (int i = 0; i < l; i++) m[4 + i] = (uint8_t)('a' + rnd() % 26);
        m[4 + l] = (uint8_t)(n - 5 - l > 0 ? n - 5 - l : 0);
        for (int i = 5 + l; i < n; i++) m[i] = (uint8_t)(' ' + rnd() % 95);
      }
      if (m[0] == 0x20 && rnd() % 2) { n = 5; m[1] = 3; m[2] = 'f'; m[3] = 'i'; m[4] = 'n'; }
      uint8_t *exact = malloc(n);  // exact size, so over-reads are caught
      memcpy(exact, m, n);
      fk_session_handle(&s, exact, n);
      free(exact);
      uint8_t r[64];
      for (int i = 0; i < 64; i++) r[i] = (uint8_t)rnd();
      if (rnd() % 2) { r[0] = 0x80; r[1] = (uint8_t)(rnd() % 64); r[3] &= 1; }
      if (fk_rx_push(&rx, r, rnd() % 66) == FK_RX_DONE) { fk_session_handle(&s, rx.buf, rx.want); fk_rx_reset(&rx); }
      if (s.vault.entries[0].used > 1) abort();
    }
    fk_session_end(&s);
  }
  printf("seed %s: %lu messages, %lu sessions, %lu replies, %lu leaks\n", argc > 1 ? argv[1] : "1", msgs, sessions, sent, leaks);
  return leaks != 0;
}
