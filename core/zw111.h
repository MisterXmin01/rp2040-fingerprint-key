// Driver for the Hi-Link ZW111 fingerprint module (EF01 UART protocol).
// All I/O goes through zw_io_t, so the same code runs against a simulated
// sensor in the tests.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  void (*write)(void *ctx, const uint8_t *data, size_t len);
  // Next received byte, or -1 when none is waiting. Must not block.
  int (*read)(void *ctx);
  uint32_t (*now_ms)(void *ctx);
  // Called while waiting: keeps USB and the watchdog alive.
  void (*idle)(void *ctx);
  // Optional. False when the TOUCH_OUT line says nothing touches the sensor.
  bool (*touched)(void *ctx);
  void *ctx;
} zw_io_t;

// Confirmation codes used by callers; ZW_E_* are generated locally.
#define ZW_OK             0x00
#define ZW_NO_FINGER      0x02
#define ZW_NOT_FOUND      0x09
#define ZW_MERGE_FAILED   0x0A
#define ZW_DB_EMPTY       0x24
#define ZW_DUPLICATE      0x27
#define ZW_E_CANCELLED    0xFB
#define ZW_E_USER_TIMEOUT 0xFC
#define ZW_E_NO_TOUCH     0xFD  // match reported without a finger on the sensor
#define ZW_E_PROTOCOL     0xFE
#define ZW_E_TIMEOUT      0xFF

typedef struct {
  uint16_t capacity;
  uint8_t captures;  // presses needed for one enrolment
} zw_params_t;

typedef enum { ZW_RING_BREATHE = 1, ZW_RING_FLASH = 2, ZW_RING_ON = 3, ZW_RING_OFF = 4 } zw_ring_t;
typedef enum { ZW_BLUE = 1, ZW_GREEN = 2, ZW_CYAN = 3, ZW_RED = 4, ZW_PURPLE = 5, ZW_YELLOW = 6, ZW_WHITE = 7 } zw_color_t;

typedef enum { ZW_STAGE_PLACE, ZW_STAGE_LIFT, ZW_STAGE_RETRY } zw_stage_t;
typedef struct {
  // Called when the user has to do something. n counts from 1.
  void (*progress)(void *ctx, zw_stage_t stage, uint8_t n, uint8_t total);
  bool (*cancelled)(void *ctx);
  void *ctx;
  // Optional: one bit per slot that is about to be deleted. A finger found only
  // there may be enrolled again.
  const uint8_t *removed;
} zw_enroll_cb_t;

uint8_t zw_probe(const zw_io_t *io);
uint8_t zw_read_params(const zw_io_t *io, zw_params_t *p);
uint8_t zw_chip_serial(const zw_io_t *io, uint8_t out[32]);
uint8_t zw_random(const zw_io_t *io, uint8_t out[4]);
uint8_t zw_notepad_write(const zw_io_t *io, uint8_t page, const uint8_t data[32]);
uint8_t zw_notepad_read(const zw_io_t *io, uint8_t page, uint8_t data[32]);
uint8_t zw_ring(const zw_io_t *io, zw_ring_t mode, zw_color_t color, uint8_t cycles);

uint8_t zw_match(const zw_io_t *io, uint16_t capacity, uint16_t *slot, uint16_t *score);
uint8_t zw_enroll(const zw_io_t *io, const zw_params_t *p, uint16_t slot,
                  uint32_t timeout_ms, const zw_enroll_cb_t *cb);
uint8_t zw_delete(const zw_io_t *io, uint16_t slot);
uint8_t zw_delete_all(const zw_io_t *io);
// used[] gets one bit per template slot 0..255, least significant bit first.
uint8_t zw_index(const zw_io_t *io, uint8_t used[32]);
