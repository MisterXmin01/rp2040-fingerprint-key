#pragma once
#include <stddef.h>

// Overwrites memory in a way the compiler may not optimise away.
void fk_wipe(void *p, size_t n);
// Constant-time comparison. Returns 1 when equal.
int fk_equal(const void *a, const void *b, size_t n);
