// The chip's own generator. It only produces real noise while the radio or the
// analogue source below is running, so one of them always is.
#include "bootloader_random.h"
#include "esp_bt.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "platform.h"
#include "wipe.h"

bool port_noise(uint8_t out[32]) {
  static uint32_t counter;
  static uint32_t raw[256];
  bool radio = esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED;
  if (!radio) bootloader_random_enable();
  esp_fill_random(raw, sizeof raw);
  if (!radio) bootloader_random_disable();

  // Stuck or badly biased: must stop key creation.
  uint32_t ones = 0, repeats = 0;
  for (size_t i = 0; i < 256; i++) {
    ones += (uint32_t)__builtin_popcountl(raw[i]);
    if (i && raw[i] == raw[i - 1]) repeats++;
  }
  bool ok = ones > 3600 && ones < 4592 && repeats == 0;

  uint64_t extra[2] = {(uint64_t)esp_timer_get_time(), ++counter};
  mbedtls_sha256_context h;
  mbedtls_sha256_init(&h);
  ok = ok && !mbedtls_sha256_starts(&h, 0) && !mbedtls_sha256_update(&h, (uint8_t *)raw, sizeof raw) &&
       !mbedtls_sha256_update(&h, (uint8_t *)extra, sizeof extra) && !mbedtls_sha256_finish(&h, out);
  mbedtls_sha256_free(&h);
  fk_wipe(raw, sizeof raw);
  if (!ok) fk_wipe(out, 32);
  return ok;
}
