#include "crypto.h"

#include <string.h>

#include "mbedtls/chachapoly.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#include "wipe.h"

void fk_wipe(void *p, size_t n) { mbedtls_platform_zeroize(p, n); }

int fk_equal(const void *a, const void *b, size_t n) {
  const volatile uint8_t *x = a, *y = b;
  uint8_t d = 0;
  for (size_t i = 0; i < n; i++) d |= (uint8_t)(x[i] ^ y[i]);
  return d == 0;
}

bool fk_kdf(const uint8_t *salt, size_t salt_len, const uint8_t *ikm,
            size_t ikm_len, const char *info, uint8_t out[FK_KEY_LEN]) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!md) return false;
  return mbedtls_hkdf(md, salt, salt_len, ikm, ikm_len, (const uint8_t *)info,
                      strlen(info), out, FK_KEY_LEN) == 0;
}

bool fk_seal(const uint8_t key[FK_KEY_LEN], const uint8_t nonce[FK_NONCE_LEN],
             const uint8_t *ad, size_t ad_len, const uint8_t *in, size_t len,
             uint8_t *out, uint8_t tag[FK_TAG_LEN]) {
  mbedtls_chachapoly_context c;
  mbedtls_chachapoly_init(&c);
  bool ok = mbedtls_chachapoly_setkey(&c, key) == 0 &&
            mbedtls_chachapoly_encrypt_and_tag(&c, len, nonce, ad, ad_len, in,
                                               out, tag) == 0;
  mbedtls_chachapoly_free(&c);
  if (!ok) fk_wipe(out, len);
  return ok;
}

bool fk_open(const uint8_t key[FK_KEY_LEN], const uint8_t nonce[FK_NONCE_LEN],
             const uint8_t *ad, size_t ad_len, const uint8_t *in, size_t len,
             uint8_t *out, const uint8_t tag[FK_TAG_LEN]) {
  mbedtls_chachapoly_context c;
  mbedtls_chachapoly_init(&c);
  bool ok = mbedtls_chachapoly_setkey(&c, key) == 0 &&
            mbedtls_chachapoly_auth_decrypt(&c, len, nonce, ad, ad_len, tag, in,
                                            out) == 0;
  mbedtls_chachapoly_free(&c);
  if (!ok) fk_wipe(out, len);
  return ok;
}
