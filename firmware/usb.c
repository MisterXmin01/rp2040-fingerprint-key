// USB identity and traffic.
//
// USB_TYPE        one boot keyboard, nothing else
// USB_TYPE_APP    the same keyboard + a receive-only 8-byte hint interface
// USB_CONFIG      config interface + read-only drive, and no keyboard
//
// The three have different product IDs because Windows remembers the layout of a
// device per ID. The keyboard and the config interface never exist together.
#include <string.h>

#include "disk_image.h"
#include "platform.h"
#include "tusb.h"
#include "wipe.h"

#ifndef FK_USB_VID
#define FK_USB_VID 0x1209  // pid.codes, test range: see docs/BUILDING.md
#define FK_USB_PID 0x0001
#endif

static usb_mode_t mode;

// --- descriptors ----------------------------------------------------------

static const tusb_desc_device_t *device_descriptor(void) {
  static tusb_desc_device_t d = {
      .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
      .bcdUSB = 0x0200, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
      .idVendor = FK_USB_VID, .bcdDevice = 0x0100,
      .iManufacturer = 1, .iProduct = 2, .bNumConfigurations = 1};
  d.idProduct = (uint16_t)(FK_USB_PID + mode);
  return &d;
}
uint8_t const *tud_descriptor_device_cb(void) { return (const uint8_t *)device_descriptor(); }

static const uint8_t rd_keyboard[] = {TUD_HID_REPORT_DESC_KEYBOARD()};
static const uint8_t rd_config[] = {TUD_HID_REPORT_DESC_GENERIC_INOUT(64)};
// Output only: this interface cannot send anything to the PC.
static const uint8_t rd_hint[] = {
    0x06, 0x00, 0xFF, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x03, 0x15, 0x00,
    0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x08, 0x91, 0x02, 0xC0};

#define KBD_LEN  (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)
#define HINT_LEN (TUD_CONFIG_DESC_LEN + 2 * TUD_HID_DESC_LEN)
#define CFG_LEN  (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN + TUD_MSC_DESC_LEN)

static const uint8_t cd_type[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, KBD_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, USB_POWER_MA),
    TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof rd_keyboard, 0x81, 8, 4)};
static const uint8_t cd_hints[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, HINT_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, USB_POWER_MA),
    TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof rd_keyboard, 0x81, 8, 4),
    TUD_HID_DESCRIPTOR(1, 0, HID_ITF_PROTOCOL_NONE, sizeof rd_hint, 0x82, 8, 10)};
static const uint8_t cd_config[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CFG_LEN, 0, USB_POWER_MA),
    TUD_HID_INOUT_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof rd_config, 0x01, 0x81, 64, 1),
    TUD_MSC_DESCRIPTOR(1, 0, 0x02, 0x82, 64)};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return mode == USB_CONFIG ? cd_config : mode == USB_TYPE_APP ? cd_hints : cd_type;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t itf) {
  if (mode == USB_CONFIG) return rd_config;
  return itf == 0 ? rd_keyboard : rd_hint;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  static uint16_t out[33];
  const char *s;
  if (index == 0) {
    out[0] = (TUSB_DESC_STRING << 8) | 4;
    out[1] = 0x0409;
    return out;
  }
  if (index == 1) s = "Fingerprint Key";
  else if (index == 2) s = mode == USB_CONFIG ? "Fingerprint Key (setup)" : "Fingerprint Key";
  else return NULL;
  size_t n = strlen(s);
  for (size_t i = 0; i < n; i++) out[1 + i] = (uint8_t)s[i];
  out[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
  return out;
}

// --- start and switch -----------------------------------------------------

#define QUEUE 8
static uint8_t rx_q[QUEUE][64];
static volatile uint8_t rx_head, rx_tail;
static int hint_now;
static uint32_t hint_at;
static bool hint_seen;

static void reset_buffers(void) {
  fk_wipe(rx_q, sizeof rx_q);
  rx_head = rx_tail = 0;
  hint_seen = false;
}

void usb_start(usb_mode_t m) {
  mode = m;
  port_usb_power_up();
  tusb_init();
}

void usb_switch(usb_mode_t m) {
  if (m == mode) return;
  tud_disconnect();
  pause_ms(600);  // long enough for Windows to notice the unplug
  reset_buffers();
  mode = m;
  tud_connect();
}

// --- HID ------------------------------------------------------------------

uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                               uint8_t *buf, uint16_t len) {
  (void)itf; (void)id; (void)type; (void)buf; (void)len;
  return 0;
}

static bool caps_lock;
bool usb_caps_lock(void) { return caps_lock; }

void tud_hid_set_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                           uint8_t const *buf, uint16_t len) {
  (void)id; (void)type;
  if (mode == USB_CONFIG) {
    uint8_t next = (uint8_t)((rx_head + 1) % QUEUE);
    if (len != 64 || next == rx_tail) return;  // the framing layer detects the gap
    memcpy(rx_q[rx_head], buf, 64);
    rx_head = next;
  } else if (itf == 0) {
    if (len >= 1) caps_lock = (buf[0] & KEYBOARD_LED_CAPSLOCK) != 0;
  } else if (mode == USB_TYPE_APP) {
    int hint = fk_hint_parse(buf, len);
    if (hint >= 0) {
      hint_now = hint;
      hint_at = now_ms();
      hint_seen = true;
    }
  }
}

bool usb_connected(void) { return mode != USB_CONFIG && tud_mounted() && !tud_suspended(); }

bool usb_send(uint8_t mod, uint8_t key) {
  uint8_t keys[6] = {key};
  uint32_t t0 = now_ms();
  if (mode == USB_CONFIG) return false;
  while (!tud_hid_n_ready(0)) {
    if (!tud_mounted() || now_ms() - t0 > 500) return false;
    pump();
  }
  if (!tud_hid_n_keyboard_report(0, 0, mod, keys)) return false;
  pause_ms(10);
  return true;
}

int usb_hint(void) {
  if (mode != USB_TYPE_APP || !hint_seen || now_ms() - hint_at > HINT_FRESH_MS) return -1;
  return hint_now;
}

bool usb_config_read(uint8_t r[64]) {
  if (rx_head == rx_tail) return false;
  memcpy(r, rx_q[rx_tail], 64);
  fk_wipe(rx_q[rx_tail], 64);
  rx_tail = (uint8_t)((rx_tail + 1) % QUEUE);
  return true;
}

bool usb_config_write(const uint8_t r[64]) {
  uint32_t t0 = now_ms();
  while (!tud_hid_n_ready(0)) {
    if (!tud_mounted() || now_ms() - t0 > 1000) return false;
    pump();
  }
  return tud_hid_n_report(0, 0, r, 64);
}

// --- config drive (read-only) ----------------------------------------------

bool tud_msc_test_unit_ready_cb(uint8_t lun) { (void)lun; return mode == USB_CONFIG; }

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vid[8], uint8_t pid[16], uint8_t rev[4]) {
  (void)lun;
  memcpy(vid, "FPKey   ", 8);
  memcpy(pid, "Setup page      ", 16);
  memcpy(rev, "1.0 ", 4);
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *blocks, uint16_t *size) {
  (void)lun;
  *blocks = DISK_SECTORS;
  *size = 512;
}

bool tud_msc_is_writable_cb(uint8_t lun) { (void)lun; return false; }

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void *buf, uint32_t n) {
  (void)lun;
  if (lba >= DISK_SECTORS || offset > 512) return -1;
  uint32_t pos = lba * 512 + offset;
  if (n > DISK_SECTORS * 512u - pos) n = DISK_SECTORS * 512u - pos;
  uint32_t have = pos < sizeof disk_image ? sizeof disk_image - pos : 0;
  if (have > n) have = n;
  memcpy(buf, disk_image + pos, have);
  memset((uint8_t *)buf + have, 0, n - have);
  return (int32_t)n;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t off, uint8_t *buf, uint32_t n) {
  (void)lba; (void)off; (void)buf; (void)n;
  tud_msc_set_sense(lun, SCSI_SENSE_DATA_PROTECT, 0x27, 0x00);  // write protected
  return -1;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const cmd[16], void *buf, uint16_t n) {
  (void)cmd; (void)buf; (void)n;
  tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
  return -1;
}
