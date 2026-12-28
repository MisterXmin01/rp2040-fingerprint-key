#include "board.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "platform.h"

static void port_write(void *ctx, const uint8_t *d, size_t n) {
  (void)ctx;
  uart_write_blocking(uart0, d, n);
}
static int port_read(void *ctx) {
  (void)ctx;
  return uart_is_readable(uart0) ? uart_getc(uart0) : -1;
}
static uint32_t port_now(void *ctx) { (void)ctx; return now_ms(); }
static void port_idle(void *ctx) { (void)ctx; pump(); }
static bool port_touched(void *ctx) { (void)ctx; return sensor_touched(); }

const zw_io_t sensor_io = {port_write, port_read, port_now, port_idle, port_touched, 0};

void sensor_port_init(void) {
  uart_init(uart0, SENSOR_BAUD);
  gpio_set_function(PIN_SENSOR_TX, GPIO_FUNC_UART);
  gpio_set_function(PIN_SENSOR_RX, GPIO_FUNC_UART);
  gpio_pull_up(PIN_SENSOR_RX);
  gpio_init(PIN_SENSOR_TOUCH);
  gpio_set_dir(PIN_SENSOR_TOUCH, GPIO_IN);
  gpio_pull_down(PIN_SENSOR_TOUCH);  // a broken wire reads as "no finger"
}

bool sensor_touched(void) { return gpio_get(PIN_SENSOR_TOUCH); }
