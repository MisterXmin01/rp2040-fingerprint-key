// Hardware services used by main.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "vault.h"
#include "zw111.h"

uint32_t now_ms(void);
void pump(void);                 // USB + watchdog; call in every wait loop
void pause_ms(uint32_t ms);      // sleeps while pumping

// button.c
bool boot_pressed(void);

// led.c: only blue and white, which look the same whatever the LED's colour order
typedef enum { LED_OFF, LED_BLUE, LED_BLUE_FAST, LED_WHITE_BLINK } led_t;
void led_init(void);
void led_set(led_t mode);
void led_task(void);

// entropy.c
void entropy_add(const uint8_t *data, size_t len);

// store.c: two flash sectors, newest valid one wins
typedef enum { STORE_EMPTY, STORE_OK, STORE_FOREIGN } store_state_t;
store_state_t store_load(const fk_hw_t *hw, fk_vault_t *v);
uint8_t store_bind_mode(void);   // 0 when empty
bool store_save(const fk_hw_t *hw, const fk_vault_t *v);
void store_erase(void);

// sensor_port.c
extern const zw_io_t sensor_io;
void sensor_port_init(void);
bool sensor_touched(void);

// usb.c
typedef enum { USB_TYPE, USB_TYPE_APP, USB_CONFIG } usb_mode_t;
void usb_start(usb_mode_t mode);
void usb_switch(usb_mode_t mode);
usb_mode_t usb_mode(void);
int  usb_hint(void);             // FK_HINT from the desktop app, or -1
bool usb_config_read(uint8_t report[64]);
bool usb_config_write(const uint8_t report[64]);

// typer.c
typedef enum { TYPED, TYPE_ABORTED, TYPE_NOT_CONNECTED, TYPE_BAD_CHAR } type_result_t;
type_result_t type_secret(uint8_t layout, uint8_t entry_flags,
                          const uint8_t *text, uint8_t len, int hint);
