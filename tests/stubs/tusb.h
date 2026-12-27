// Just enough of TinyUSB to run typer.c on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define HID_KEY_BACKSPACE 0x2A
#define HID_KEY_CAPS_LOCK 0x39
#define HID_KEY_ENTER 0x28
bool tud_hid_n_ready(uint8_t itf);
bool tud_hid_n_keyboard_report(uint8_t itf, uint8_t id, uint8_t mod, const uint8_t keys[6]);
bool tud_mounted(void);
bool tud_suspended(void);
