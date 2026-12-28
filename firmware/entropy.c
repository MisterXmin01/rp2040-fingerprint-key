// Random numbers.
//
// Neither chip has a certified random generator. Every request is therefore
// reseeded from the chip's noise source (noise.c), and the pool also takes in the
// sensor's generator and 32 bytes from the browser's crypto.getRandomValues().
// An attacker would have to predict all of them.
#include <string.h>

#include "crypto.h"
#include "mbedtls/hmac_drbg.h"
#include "platform.h"
#include "wipe.h"

static mbedtls_hmac_drbg_context drbg;
static bool ready;

static int gather(void *unused, unsigned char *out, size_t len) {
  (void)unused;
  while (len) {
    uint8_t block[32];
    if (!port_noise(block)) return MBEDTLS_ERR_HMAC_DRBG_ENTROPY_SOURCE_FAILED;
    pump();
    size_t n = len < sizeof block ? len : sizeof block;
    memcpy(out, block, n);
    fk_wipe(block, sizeof block);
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
