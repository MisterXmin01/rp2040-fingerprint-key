#include <string.h>

#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_mac.h"
#include "esp_private/usb_phy.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "platform.h"
#include "tusb.h"

void app_main(void) { firmware_main(); }

void port_init(void) { ESP_ERROR_CHECK(esp_task_wdt_add(NULL)); }  // 8 s, see sdkconfig.defaults
uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

void port_poll(void) {
  esp_task_wdt_reset();
  if (!tud_inited()) vTaskDelay(1);  // later, waiting for USB events does this
}

// The Bluetooth address and the chip's serial number. Neither is secret.
void port_board_id(uint8_t out[8]) {
  uint8_t id[6 + 16] = {0}, h[32];
  esp_efuse_mac_get_default(id);
  esp_efuse_read_field_blob(ESP_EFUSE_OPTIONAL_UNIQUE_ID, id + 6, 128);
  mbedtls_sha256(id, sizeof id, h, 0);
  memcpy(out, h, 8);
}

// Hands the USB connector from the debug port to the keyboard.
void port_usb_power_up(void) {
  static usb_phy_handle_t phy;
  const usb_phy_config_t c = {.controller = USB_PHY_CTRL_OTG, .target = USB_PHY_TARGET_INT,
                              .otg_mode = USB_OTG_MODE_DEVICE, .otg_speed = USB_PHY_SPEED_FULL};
  ESP_ERROR_CHECK(usb_new_phy(&c, &phy));
}
