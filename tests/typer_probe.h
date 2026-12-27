#pragma once
#include "platform.h"
void probe_reset(bool caps, int move_after);
type_result_t probe_type(uint8_t layout, uint8_t flags, const char *text, char *log);
