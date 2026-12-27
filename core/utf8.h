#pragma once
#include <stdbool.h>
#include <stdint.h>

// Strict decoder: rejects overlong forms, surrogates and truncated sequences.
bool fk_utf8_next(const uint8_t **p, const uint8_t *end, uint32_t *cp);
