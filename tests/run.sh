#!/bin/sh
# Builds and runs the core tests. Usage: tests/run.sh [fuzz seconds]
# Needs gcc or clang, and MBEDTLS_DIR or PICO_SDK_PATH.
set -eu
cd "$(dirname "$0")/.."
TLS=${MBEDTLS_DIR:-${PICO_SDK_PATH:?set PICO_SDK_PATH}/lib/mbedtls}
OUT=${OUT:-build-tests}
CC=${CC:-gcc}
SAN=${SAN--fsanitize=address,undefined -fno-sanitize-recover=all}
mkdir -p "$OUT"
FLAGS="-std=gnu11 -O1 -g -Wall -Wextra -Icore -Itests -I$TLS/include -DMBEDTLS_CONFIG_FILE=\"$PWD/firmware/mbedtls_config.h\" $SAN"
CORE="core/crypto.c core/vault.c core/utf8.c core/keymap.c core/zw111.c core/proto.c core/session.c"
pids=
for f in chacha20 poly1305 chachapoly hkdf md sha256 hmac_drbg platform_util constant_time; do
  $CC $FLAGS -c "$TLS/library/$f.c" -o "$OUT/$f.o" & pids="$pids $!"
done
for p in $pids; do wait "$p"; done
$CC $FLAGS -Itests/stubs -Ifirmware tests/test_core.c tests/firmware_probe.c firmware/typer.c firmware/store.c $CORE "$OUT"/*.o -o "$OUT/test_core" & a=$!
$CC $FLAGS tests/fuzz_session.c $CORE "$OUT"/*.o -o "$OUT/fuzz" & b=$!
wait $a; wait $b
"$OUT/test_core"
pids=
for seed in 1 2 3 4; do "$OUT/fuzz" $seed "${1:-20}" & pids="$pids $!"; done
for p in $pids; do wait "$p"; done
