#include "esp_partition.h"
#include "platform.h"

// A copy of what the flash chip holds, read again after every change. So checking
// what was saved checks the chip itself and not a cache. It is as encrypted here
// as it is there. An error restarts the device: a vault that cannot be read must
// never look like an empty one.
static uint8_t copy[3][FLASH_SECTOR] __attribute__((aligned(4)));
static const esp_partition_t *part;

static void read_back(int i) {
  ESP_ERROR_CHECK(esp_partition_read(part, (size_t)i * FLASH_SECTOR, copy[i], FLASH_SECTOR));
}

static void open_partition(void) {
  if (part) return;
  part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "vault");
  if (!part) abort();
  for (int i = 0; i < 3; i++) read_back(i);
}

const void *flash_sector(int i) { open_partition(); return copy[i]; }

void flash_erase(int i) {
  open_partition();
  (void)esp_partition_erase_range(part, (size_t)i * FLASH_SECTOR, FLASH_SECTOR);  // store.c notices failures
  read_back(i);
}

void flash_write(int i, const uint8_t data[FLASH_SECTOR]) {
  open_partition();
  (void)esp_partition_write(part, (size_t)i * FLASH_SECTOR, data, FLASH_SECTOR);
  read_back(i);
}
