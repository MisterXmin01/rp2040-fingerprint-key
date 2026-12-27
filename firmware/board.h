// Pins and timings for the Waveshare RP2040-Zero.
#pragma once

// GP28/GP29 are UART0 and sit next to 3V3 and GND on the board edge.
#define PIN_SENSOR_TX    28  // -> sensor RX
#define PIN_SENSOR_RX    29  // <- sensor TX
#define PIN_SENSOR_TOUCH 27  // <- sensor TOUCH_OUT, high while touched
#define PIN_LED          16  // on-board WS2812

#define SENSOR_BAUD      57600
#define NOTEPAD_PAGE     1   // sensor notepad page that holds the key half

#define HOLD_CONFIG_MS   3000
#define HOLD_RESET_MS    10000
#define CONFIG_FINGER_MS 15000
#define CONFIRM_MS       30000
#define CONFIG_IDLE_MS   (10 * 60 * 1000)
#define ENROLL_MS        90000
#define HINT_FRESH_MS    1500
#define WAKE_DELAY_MS    1000
#define BLINK_MS         250   // one on or off phase of a light signal

#define MAX_MISSES       5
#define LOCKOUT_MS       30000
#define LOCKOUT_MAX_MS   (10 * 60 * 1000)
