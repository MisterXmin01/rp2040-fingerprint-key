// Thin wrappers around mbedTLS. No primitives are implemented here.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FK_KEY_LEN   32
#define FK_NONCE_LEN 12
#define FK_TAG_LEN   16

// HKDF-SHA256.
bool fk_kdf(const uint8_t *salt, size_t salt_len,
            const uint8_t *ikm, size_t ikm_len,
            const char *info, uint8_t out[FK_KEY_LEN]);

// ChaCha20-Poly1305 (RFC 8439). in and out may be the same buffer.
bool fk_seal(const uint8_t key[FK_KEY_LEN], const uint8_t nonce[FK_NONCE_LEN],
             const uint8_t *ad, size_t ad_len,
             const uint8_t *in, size_t len, uint8_t *out,
             uint8_t tag[FK_TAG_LEN]);
// Returns false, with out wiped, when anything has been tampered with.
bool fk_open(const uint8_t key[FK_KEY_LEN], const uint8_t nonce[FK_NONCE_LEN],
             const uint8_t *ad, size_t ad_len,
             const uint8_t *in, size_t len, uint8_t *out,
             const uint8_t tag[FK_TAG_LEN]);

// Random source, provided by the platform. Must fail rather than return weak
// output: every caller treats false as "do not write anything".
bool fk_random(uint8_t *out, size_t len);
