#include "board.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "platform.h"
#include "ws2812.pio.h"

static led_t mode;
static uint32_t shown = ~0u;

void led_init(void) {
  uint off = pio_add_program(pio0, &ws2812_program);
  pio_sm_config c = ws2812_program_get_default_config(off);
  sm_config_set_sideset_pins(&c, PIN_LED);
  sm_config_set_out_shift(&c, false, true, 24);
  sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
  sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (800000.0f * 10));
  pio_gpio_init(pio0, PIN_LED);
  pio_sm_set_consecutive_pindirs(pio0, 0, PIN_LED, 1, true);
  pio_sm_init(pio0, 0, off, &c);
  pio_sm_set_enabled(pio0, 0, true);
  led_task();
}

void led_set(led_t m) { mode = m; led_task(); }

void led_task(void) {
  uint32_t t = now_ms(), c = 0;
  if (mode == LED_BLUE || (mode == LED_BLUE_FAST && t / 100 % 2)) c = 0x000018;
  if (mode == LED_WHITE_BLINK && t / 250 % 2) c = 0x181818;
  if (c == shown || pio_sm_is_tx_fifo_full(pio0, 0)) return;
  shown = c;
  pio_sm_put(pio0, 0, c << 8);
}
