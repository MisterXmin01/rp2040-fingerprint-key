// Waveshare RP2040-Zero.
#pragma once

// GP28/GP29 are UART0 and sit next to 3V3 and GND on the board edge.
#define PIN_SENSOR_TX    28  // -> sensor RX
#define PIN_SENSOR_RX    29  // <- sensor TX
#define PIN_SENSOR_TOUCH 27  // <- sensor TOUCH_OUT, high while touched
#define PIN_LED          16  // on-board WS2812

#define FK_BLUETOOTH     0
#define USB_POWER_MA     150
#define USB_WAIT_MS      0   // no operating system: never wait inside pump()
