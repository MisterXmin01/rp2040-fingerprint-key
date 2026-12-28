#include "driver/gpio.h"
#include "platform.h"

bool boot_pressed(void) {
  static bool ready;
  if (!ready) {
    const gpio_config_t c = {.pin_bit_mask = 1ull << PIN_BOOT, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    ready = gpio_config(&c) == ESP_OK;
  }
  return !gpio_get_level(PIN_BOOT);
}
