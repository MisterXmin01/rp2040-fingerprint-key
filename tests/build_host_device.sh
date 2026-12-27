#!/bin/sh
# Builds the host-side device used by tests/page.mjs. Usage: build_host_device.sh OUTPUT
set -eu
cd "$(dirname "$0")/.."
TLS=${MBEDTLS_DIR:-${PICO_SDK_PATH:?set PICO_SDK_PATH}/lib/mbedtls}
ROOT=$(cygpath -m "$PWD" 2>/dev/null || pwd)
L="$TLS/library"
${CC:-gcc} -std=gnu11 -O1 -Wall -Icore -Itests -I"$TLS/include" \
  "-DMBEDTLS_CONFIG_FILE=\"$ROOT/firmware/mbedtls_config.h\"" \
  tests/host_device.c core/*.c "$L/chacha20.c" "$L/poly1305.c" "$L/chachapoly.c" "$L/hkdf.c" \
  "$L/md.c" "$L/sha256.c" "$L/platform_util.c" "$L/platform.c" "$L/constant_time.c" -o "$1"
