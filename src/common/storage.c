#include "storage.h"

#include <string.h>

#include "engine.h"
#include "flash_window.h"
#include "work.h"

union work work;

uint32_t storage_crc32(uint32_t crc, const uint8_t *p, uint32_t n)
{
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

const char *storage_write_page(uint32_t address, const void *data, uint32_t n)
{
    if (n > FLASH_PAGE) return "too much for a page";
    work_taken();
    memset(work.page, 0xFF, FLASH_PAGE);
    if (n) memcpy(work.page, data, n);
    return engine_flash_write_page(address, work.page);
}

struct head {
    uint32_t magic;
    uint16_t version, length;
    uint32_t crc;
};
#define MAGIC 0x31544553u  /* "SET1" */

bool settings_load(void *data, uint16_t n, uint16_t version)
{
    const uint8_t *p = engine_flash_map(FLASH_SETTINGS_PAGE);
    struct head h;
    if (!p) return false;
    memcpy(&h, p, sizeof h);
    if (h.magic != MAGIC || h.version != version || h.length != n || h.crc != storage_crc32(0, p + sizeof h, n)) return false;
    memcpy(data, p + sizeof h, n);
    return true;
}

const char *settings_save(const void *data, uint16_t n, uint16_t version)
{
    struct head h = {MAGIC, version, n, storage_crc32(0, data, n)};
    if (n > SETTINGS_MAX) return "too much to keep";
    work_taken();
    memset(work.page, 0xFF, FLASH_PAGE);
    memcpy(work.page, &h, sizeof h);
    memcpy(work.page + sizeof h, data, n);
    return engine_flash_write_page(FLASH_SETTINGS_PAGE, work.page);
}
