// Waveshare ESP32-S3-Zero and Seeed XIAO ESP32-S3, with the same firmware.
#pragma once

// On the S3-Zero these are the pins next to 3V3, in the same places as on the
// RP2040-Zero. On the XIAO they are labelled D0, D1 and D2.
#define PIN_SENSOR_RX    1   // <- sensor TX
#define PIN_SENSOR_TX    2   // -> sensor RX
#define PIN_SENSOR_TOUCH 3   // <- sensor TOUCH_OUT, high while touched
#define PIN_LED          21  // S3-Zero: WS2812. XIAO: plain LED, on while low
#define PIN_BOOT         0

#define FK_BLUETOOTH     1
#define USB_POWER_MA     250
#define USB_WAIT_MS      1   // gives the other tasks time inside pump()
