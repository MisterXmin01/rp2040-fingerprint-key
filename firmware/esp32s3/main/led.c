#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_flash.h"
#include "platform.h"

static led_t mode;
static uint32_t shown = ~0u;
static rmt_channel_handle_t rmt;  // NULL: a plain LED
static rmt_encoder_handle_t encoder;

void led_init(void) {
  // The S3-Zero has 4 MB of flash and a colour LED, the XIAO 8 MB and a plain one.
  uint32_t size = 0;
  if (esp_flash_get_physical_size(NULL, &size) == ESP_OK && size == 4u << 20) {
    const rmt_tx_channel_config_t c = {.gpio_num = PIN_LED, .clk_src = RMT_CLK_SRC_DEFAULT,
                                       .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 1};
    const rmt_bytes_encoder_config_t e = {
        .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9},
        .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3},
        .flags.msb_first = 1};
    if (rmt_new_tx_channel(&c, &rmt) != ESP_OK || rmt_new_bytes_encoder(&e, &encoder) != ESP_OK ||
        rmt_enable(rmt) != ESP_OK) rmt = NULL;
  } else {
    const gpio_config_t c = {.pin_bit_mask = 1ull << PIN_LED, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&c);
  }
  led_task();
}

void led_set(led_t m) { mode = m; led_task(); }

void led_task(void) {
  static uint8_t grb[3];
  uint32_t t = now_ms(), c = 0;
  if (mode == LED_BLUE || (mode == LED_BLUE_FAST && t / 100 % 2)) c = 0x000018;
  if (mode == LED_WHITE_BLINK && t / 250 % 2) c = 0x181818;
  if (c == shown) return;
  if (!rmt) gpio_set_level(PIN_LED, !c);
  else {
    if (rmt_tx_wait_all_done(rmt, 0) != ESP_OK) return;
    const rmt_transmit_config_t once = {0};
    for (int i = 0; i < 3; i++) grb[i] = (uint8_t)(c >> (16 - 8 * i));
    if (rmt_transmit(rmt, encoder, grb, sizeof grb, &once) != ESP_OK) return;
  }
  shown = c;
}
