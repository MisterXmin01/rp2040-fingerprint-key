// Runs the shared firmware code (typer.c, store.c) on a PC.
#pragma once
#include "platform.h"
extern bool probe_cable, probe_radio;  // what is connected
extern uint8_t probe_flash[3][FLASH_SECTOR];
extern int probe_power;                // flash operations left until the power fails
void probe_reset(bool caps, int move_after);
// A key press over Bluetooth is logged with "b" in front.
type_result_t probe_type(uint8_t layout, uint8_t flags, const char *text, char *log);
