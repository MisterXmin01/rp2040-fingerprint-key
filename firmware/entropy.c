// Random numbers.
//
// The RP2040 has no certified random generator. Every request is therefore
// reseeded from 32768 samples of the free-running ring oscillator, and the pool
// also takes in the SDK's own generator, the sensor's generator and 32 bytes
// from the browser's crypto.getRandomValues(). An attacker would have to
// predict all of them.
#include "crypto.h"
#include "hardware/structs/rosc.h"
#include "hardware/timer.h"
#include "mbedtls/hmac_drbg.h"
#include "mbedtls/sha256.h"
#include "pico/rand.h"
#include "platform.h"
#include "wipe.h"

static mbedtls_hmac_drbg_context drbg;
static bool ready;

static int gather(void *unused, unsigned char *out, size_t len) {
  (void)unused;
  static uint32_t counter;
  while (len) {
    mbedtls_sha256_context h;
    uint8_t digest[32];
    uint32_t ones = 0, run = 0, longest = 0, last = 2;
    mbedtls_sha256_init(&h);
    if (mbedtls_sha256_starts(&h, 0)) return MBEDTLS_ERR_HMAC_DRBG_ENTROPY_SOURCE_FAILED;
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
    mbedtls_sha256_finish(&h, digest);
    mbedtls_sha256_free(&h);
    pump();
    // Health check: a stuck or badly biased oscillator must stop key creation.
    if (ones < 8192 || ones > 24576 || longest > 256) {
      fk_wipe(digest, sizeof digest);
      return MBEDTLS_ERR_HMAC_DRBG_ENTROPY_SOURCE_FAILED;
    }
    size_t n = len < sizeof digest ? len : sizeof digest;
    for (size_t i = 0; i < n; i++) out[i] = digest[i];
    fk_wipe(digest, sizeof digest);
    out += n;
    len -= n;
  }
  return 0;
}

static bool start(void) {
  if (ready) return true;
  static const uint8_t name[] = "fingerprint key";
  mbedtls_hmac_drbg_init(&drbg);
  ready = mbedtls_hmac_drbg_seed(&drbg, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                                 gather, NULL, name, sizeof name) == 0;
  if (ready) mbedtls_hmac_drbg_set_prediction_resistance(&drbg, MBEDTLS_HMAC_DRBG_PR_ON);
  else mbedtls_hmac_drbg_free(&drbg);
  return ready;
}

void entropy_add(const uint8_t *data, size_t len) {
  if (start()) mbedtls_hmac_drbg_update(&drbg, data, len);
}

bool fk_random(uint8_t *out, size_t len) {
  if (start() && mbedtls_hmac_drbg_random(&drbg, out, len) == 0) return true;
  fk_wipe(out, len);
  return false;
}
