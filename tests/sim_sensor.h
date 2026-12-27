// A simulated ZW111 speaking the EF01 protocol from Hi-Link's manual.
#pragma once
#include <stdlib.h>
#include <string.h>

#include "zw111.h"

typedef struct {
  int search_all;          // ignores the range of a search
  int tmpl[40];            // which person-finger each slot holds, 0 = empty
  int buf[8], image;
  int finger;              // finger on the sensor now, 0 = none
  int touch;               // TOUCH_OUT level
  uint8_t note[16][32], serial[32];
  int no_notepad;          // module without notepad support
  int corrupt, truncate, silent, hello;  // fault injection
  int auto_press;          // presses and lifts this finger by itself
  int lifted;
  uint8_t out[256];
  size_t rd, wr;
  uint32_t ms;
  int captures;
} sim_t;

static void sim_init(sim_t *s) {
  memset(s, 0, sizeof *s);
  s->captures = 6;
  for (int i = 0; i < 32; i++) s->serial[i] = (uint8_t)(0xA0 + i);
}

static void sim_reply(sim_t *s, uint8_t cc, const uint8_t *d, size_t n) {
  if (s->silent) return;
  uint8_t p[64] = {0xEF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 7, 0, (uint8_t)(n + 3), cc};
  if (n) memcpy(p + 10, d, n);
  uint16_t cs = 0;
  for (size_t i = 6; i < 10 + n; i++) cs = (uint16_t)(cs + p[i]);
  if (s->corrupt) cs ^= 1;
  p[10 + n] = (uint8_t)(cs >> 8);
  p[11 + n] = (uint8_t)cs;
  size_t len = 12 + n;
  if (s->truncate) len -= 3;
  s->rd = s->wr = 0;
  if (s->hello) { s->out[s->wr++] = 0x55; s->out[s->wr++] = 0xEF; }
  memcpy(s->out + s->wr, p, len);
  s->wr += len;
}

static void sim_write(void *ctx, const uint8_t *p, size_t len) {
  sim_t *s = ctx;
  uint16_t cs = 0;
  for (size_t i = 6; i < len - 2; i++) cs = (uint16_t)(cs + p[i]);
  if (len < 12 || p[0] != 0xEF || p[1] != 1 || p[6] != 1 || (size_t)(p[7] << 8 | p[8]) != len - 9 ||
      cs != (p[len - 2] << 8 | p[len - 1])) { sim_reply(s, 1, NULL, 0); return; }
  const uint8_t *a = p + 10;
  int slot;
  switch (p[9]) {
    case 0x01: case 0x29:
      if (s->auto_press && p[9] == 0x29) { s->finger = s->auto_press; }
      else if (s->auto_press && s->lifted++ % 2) { s->finger = 0; }
      s->image = s->finger;
      sim_reply(s, s->finger ? 0 : 2, NULL, 0);
      break;
    case 0x02: s->buf[a[0] & 7] = s->image; sim_reply(s, s->image ? 0 : 0x15, NULL, 0); break;
    case 0x04: {
      int first = s->search_all ? 0 : a[1] << 8 | a[2], end = s->search_all ? 40 : first + (a[3] << 8 | a[4]);
      for (slot = first; slot < 40 && slot < end; slot++)
        if (s->tmpl[slot] && s->tmpl[slot] == s->buf[1]) {
          uint8_t d[4] = {0, (uint8_t)slot, 0, 99};
          sim_reply(s, 0, d, 4);
          return;
        }
      uint8_t z[4] = {0};
      sim_reply(s, 9, z, 4);
      break;
    }
    case 0x05: {
      int ok = 1;
      for (int i = 2; i <= s->captures; i++) ok &= s->buf[i] == s->buf[1];
      sim_reply(s, ok ? 0 : 0x0A, NULL, 0);
      break;
    }
    case 0x06:
      slot = a[1] << 8 | a[2];
      if (slot < 40) s->tmpl[slot] = s->buf[1];
      sim_reply(s, slot < 40 ? 0 : 0x0B, NULL, 0);
      break;
    case 0x0C: slot = a[0] << 8 | a[1]; if (slot < 40) s->tmpl[slot] = 0; sim_reply(s, 0, NULL, 0); break;
    case 0x0D: memset(s->tmpl, 0, sizeof s->tmpl); sim_reply(s, 0, NULL, 0); break;
    case 0x0F: {
      uint8_t d[16] = {0, (uint8_t)s->captures, 2, 0, 0, 40, 0, 18, 0xFF, 0xFF, 0xFF, 0xFF, 0, 2, 0, 6};
      sim_reply(s, 0, d, 16);
      break;
    }
    case 0x13: case 0x3C: sim_reply(s, 0, NULL, 0); break;
    case 0x18: if (!s->no_notepad) memcpy(s->note[a[0] & 15], a + 1, 32); sim_reply(s, 0, NULL, 0); break;
    case 0x19: sim_reply(s, 0, s->note[a[0] & 15], 32); break;
    case 0x1F: {
      uint8_t d[32] = {0};
      for (int i = 0; i < 40; i++) if (s->tmpl[i]) d[i >> 3] |= (uint8_t)(1 << (i & 7));
      sim_reply(s, 0, d, 32);
      break;
    }
    case 0x34: sim_reply(s, 0, s->serial, 32); break;
    default: sim_reply(s, 1, NULL, 0);
  }
}
static int sim_read(void *ctx) { sim_t *s = ctx; return s->rd < s->wr ? s->out[s->rd++] : -1; }
static uint32_t sim_now(void *ctx) { return ((sim_t *)ctx)->ms; }
static void sim_idle(void *ctx) { ((sim_t *)ctx)->ms += 5; }
static bool sim_touch(void *ctx) { return ((sim_t *)ctx)->touch != 0; }

static zw_io_t sim_io(sim_t *s) {
  zw_io_t io = {sim_write, sim_read, sim_now, sim_idle, sim_touch, s};
  return io;
}
