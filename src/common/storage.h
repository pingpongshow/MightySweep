/* What is kept over power-off besides the calibrations: one page of settings, with a checksum. */
#ifndef STORAGE_H
#define STORAGE_H
#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_MAX 1024
uint32_t storage_crc32(uint32_t crc, const uint8_t *p, uint32_t n);
/* A flash page written with n bytes of data and the rest left empty. NULL, or why not. */
const char *storage_write_page(uint32_t address, const void *data, uint32_t n);
bool settings_load(void *data, uint16_t n, uint16_t version);
const char *settings_save(const void *data, uint16_t n, uint16_t version);
#endif
