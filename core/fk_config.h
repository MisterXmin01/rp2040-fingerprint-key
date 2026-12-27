// Shared limits. Changing any of these changes the vault layout: bump
// FK_VAULT_VERSION in vault.h when you do.
#pragma once

#define FK_VERSION_STRING "0.1.0"

#define FK_MAX_ENTRIES   16   // stored passwords
#define FK_MAX_FINGERS   20   // enrolled fingers
#define FK_LABEL_MAX     24   // bytes, UTF-8, not NUL terminated
#define FK_SECRET_MAX    128  // bytes, UTF-8
#define FK_CONTEXTS      8    // context ids 1..8; 0 means "not recognised"
#define FK_NONE          0xFF // "no entry"
