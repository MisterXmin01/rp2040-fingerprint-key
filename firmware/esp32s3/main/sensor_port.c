#include "driver/gpio.h"
#include "driver/uart.h"
#include "platform.h"

#define PORT UART_NUM_1  // UART0 prints start-up messages from the chip's ROM

static void port_write(void *ctx, const uint8_t *d, size_t n) { (void)ctx; uart_write_bytes(PORT, d, n); }
static int port_read(void *ctx) {
  uint8_t b;
  (void)ctx;
  return uart_read_bytes(PORT, &b, 1, 0) == 1 ? b : -1;
}
static uint32_t port_now(void *ctx) { (void)ctx; return now_ms(); }
static void port_idle(void *ctx) { (void)ctx; pump(); }
static bool port_touched(void *ctx) { (void)ctx; return sensor_touched(); }

const zw_io_t sensor_io = {port_write, port_read, port_now, port_idle, port_touched, 0};

void sensor_port_init(void) {
  const uart_config_t c = {.baud_rate = SENSOR_BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                           .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT};
  ESP_ERROR_CHECK(uart_driver_install(PORT, 1024, 0, 0, NULL, 0));
  ESP_ERROR_CHECK(uart_param_config(PORT, &c));
  ESP_ERROR_CHECK(uart_set_pin(PORT, PIN_SENSOR_TX, PIN_SENSOR_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  gpio_pullup_en(PIN_SENSOR_RX);
  const gpio_config_t touch = {.pin_bit_mask = 1ull << PIN_SENSOR_TOUCH, .mode = GPIO_MODE_INPUT,
                               .pull_down_en = GPIO_PULLDOWN_ENABLE};  // a broken wire reads as "no finger"
  ESP_ERROR_CHECK(gpio_config(&touch));
}

bool sensor_touched(void) { return gpio_get_level(PIN_SENSOR_TOUCH); }
