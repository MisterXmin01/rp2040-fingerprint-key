// Hardware services used by the shared code. Each board has a folder with its
// own port.c, flash.c, noise.c, button.c, led.c and sensor_port.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "board.h"
#include "timing.h"
#include "vault.h"
#include "zw111.h"

// main.c
void firmware_main(void);
void pump(void);                 // USB + watchdog; call in every wait loop
void pause_ms(uint32_t ms);      // sleeps while pumping

// port.c
void port_init(void);            // first call; starts an 8 second watchdog
void port_poll(void);            // feeds it
uint32_t now_ms(void);
void port_board_id(uint8_t id[8]);
void port_usb_power_up(void);    // before TinyUSB starts

// button.c
bool boot_pressed(void);

// led.c: only blue and white, which look the same whatever the LED's colour order
typedef enum { LED_OFF, LED_BLUE, LED_BLUE_FAST, LED_WHITE_BLINK } led_t;
void led_init(void);
void led_set(led_t mode);
void led_task(void);

// noise.c: 32 bytes hashed from the chip's noise source. False if it looks broken.
bool port_noise(uint8_t out[32]);
// entropy.c
void entropy_add(const uint8_t *data, size_t len);

// flash.c: sectors that a firmware update does not touch.
#define FLASH_SECTOR 4096
enum { SECTOR_VAULT_A, SECTOR_VAULT_B, SECTOR_BOND };
const void *flash_sector(int i);
void flash_erase(int i);
void flash_write(int i, const uint8_t data[FLASH_SECTOR]);

// store.c: two copies of the vault, newest valid one wins
typedef enum { STORE_EMPTY, STORE_OK, STORE_FOREIGN } store_state_t;
store_state_t store_load(const fk_hw_t *hw, fk_vault_t *v);
uint8_t store_bind_mode(void);   // 0 when empty
bool store_save(const fk_hw_t *hw, const fk_vault_t *v);
void store_erase(void);          // the Bluetooth pairing as well

// sensor_port.c
extern const zw_io_t sensor_io;
void sensor_port_init(void);
bool sensor_touched(void);

// usb.c
typedef enum { USB_TYPE, USB_TYPE_APP, USB_CONFIG } usb_mode_t;
void usb_start(usb_mode_t mode);
void usb_switch(usb_mode_t mode);
bool usb_connected(void);        // a PC that is awake, and we are its keyboard
bool usb_send(uint8_t mod, uint8_t key);
bool usb_caps_lock(void);
int  usb_hint(void);             // FK_HINT from the desktop app, or -1
bool usb_config_read(uint8_t report[64]);
bool usb_config_write(const uint8_t report[64]);

// bt.c: a Bluetooth keyboard for exactly one paired computer
#if FK_BLUETOOTH
void bt_use(const fk_bond_t *bond);  // NULL switches the radio off
bool bt_connected(void);             // the paired computer, over an encrypted link
bool bt_send(uint8_t mod, uint8_t key);
bool bt_caps_lock(void);
int  bt_hint(void);

typedef enum { PAIR_WAITING, PAIR_COMPARE, PAIR_DONE, PAIR_FAILED } pair_t;
void bt_pair_begin(void);            // visible to every computer nearby
pair_t bt_pair_state(uint32_t *number);
void bt_pair_accept(void);           // the numbers are the same
bool bt_pair_end(fk_bond_t *bond);   // true if paired; otherwise the radio is off

bool store_bond_load(const fk_hw_t *hw, fk_bond_t *bond);
bool store_bond_save(const fk_hw_t *hw, const fk_bond_t *bond);
void store_bond_erase(void);
#else
static inline bool bt_connected(void) { return false; }
static inline bool bt_send(uint8_t mod, uint8_t key) { (void)mod; (void)key; return false; }
static inline bool bt_caps_lock(void) { return false; }
static inline int bt_hint(void) { return -1; }
#endif

// typer.c: the cable wins. Bluetooth is used only while no PC is on the cable.
typedef enum { LINK_NONE, LINK_USB, LINK_BT } link_t;
link_t link_now(void);
int link_hint(link_t link);
typedef enum { TYPED, TYPE_ABORTED, TYPE_NOT_CONNECTED, TYPE_BAD_CHAR } type_result_t;
type_result_t type_secret(link_t link, uint8_t layout, uint8_t entry_flags,
                          const uint8_t *text, uint8_t len, int hint);
