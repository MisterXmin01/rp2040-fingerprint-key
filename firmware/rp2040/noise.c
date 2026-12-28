// 32768 samples of the free-running ring oscillator, mixed with the SDK's generator.
#include "hardware/structs/rosc.h"
#include "hardware/timer.h"
#include "mbedtls/sha256.h"
#include "pico/rand.h"
#include "pico/stdlib.h"
#include "platform.h"
#include "wipe.h"

bool port_noise(uint8_t out[32]) {
  static uint32_t counter;
  mbedtls_sha256_context h;
  uint32_t ones = 0, run = 0, longest = 0, last = 2;
  mbedtls_sha256_init(&h);
  if (mbedtls_sha256_starts(&h, 0)) return false;
  for (int block = 0; block < 64; block++) {
    uint8_t buf[64 + 12];
    for (int i = 0; i < 64; i++) {
      uint8_t b = 0;
      for (int k = 0; k < 8; k++) {
        uint32_t bit = rosc_hw->randombit & 1;
        b = (uint8_t)(b << 1 | bit);
        ones += bit;
        run = bit == last ? run + 1 : 1;
        last = bit;
        if (run > longest) longest = run;
        busy_wait_us_32(1);
      }
      buf[i] = b;
    }
    uint32_t extra[3] = {time_us_32(), get_rand_32(), ++counter};
    for (int i = 0; i < 12; i++) buf[64 + i] = ((uint8_t *)extra)[i];
    mbedtls_sha256_update(&h, buf, sizeof buf);
    fk_wipe(buf, sizeof buf);
  }
  mbedtls_sha256_finish(&h, out);
  mbedtls_sha256_free(&h);
  // A stuck or badly biased oscillator must stop key creation.
  if (ones >= 8192 && ones <= 24576 && longest <= 256) return true;
  fk_wipe(out, 32);
  return false;
}
