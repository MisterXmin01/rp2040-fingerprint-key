#include <string.h>

#include "hardware/watchdog.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "platform.h"

int main(void) { firmware_main(); }

void port_init(void) { watchdog_enable(8000, true); }
void port_poll(void) { watchdog_update(); }
uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }
void port_usb_power_up(void) {}

void port_board_id(uint8_t out[8]) {
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  memcpy(out, id.id, 8);
}
