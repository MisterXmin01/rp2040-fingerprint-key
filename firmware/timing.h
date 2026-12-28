// Timings and limits, the same on every board.
#pragma once

#define SENSOR_BAUD      57600
#define NOTEPAD_PAGE     1   // sensor notepad page that holds the key half

#define HOLD_CONFIG_MS   3000
#define HOLD_RESET_MS    10000
#define CONFIG_FINGER_MS 15000
#define CONFIRM_MS       30000
#define CONFIG_IDLE_MS   (10 * 60 * 1000)
#define ENROLL_MS        90000
#define PAIR_MS          120000
#define HINT_FRESH_MS    1500
#define WAKE_DELAY_MS    1000
#define BLINK_MS         250   // one on or off phase of a light signal

#define MAX_MISSES       5
#define LOCKOUT_MS       30000
#define LOCKOUT_MAX_MS   (10 * 60 * 1000)
