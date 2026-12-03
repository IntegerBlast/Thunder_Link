// Flash simulee : une ecriture ne peut que passer des bits a 0.
#pragma once
#include <string.h>
#include "host.h"
static uint8_t flash[65536];
static int flashFailAfter = -1; // coupure de courant : nombre d'operations
static bool flashMissing = false;
static bool (*flashGuard)() = nullptr;
static bool flashViolation = false;
static esp_partition_t flashPart = {65536};
const esp_partition_t* esp_partition_find_first(int, int, const char*) { return flashMissing ? nullptr : &flashPart; }
esp_err_t esp_partition_read(const esp_partition_t*, size_t a, void* d, size_t n) { memcpy(d, flash + a, n); return 0; }
static bool flashFails()
{
    if (flashGuard && !flashGuard()) flashViolation = true;
    return flashFailAfter >= 0 && flashFailAfter-- == 0;
}
esp_err_t esp_partition_write(const esp_partition_t*, size_t a, const void* d, size_t n)
{
    bool fail = flashFails();
    size_t m = fail ? n / 2 : n; // ecriture partielle
    for (size_t i = 0; i < m; i++) flash[a + i] &= ((const uint8_t*) d)[i];
    return fail ? -1 : 0;
}
esp_err_t esp_partition_erase_range(const esp_partition_t*, size_t a, size_t n)
{
    if (flashFails()) { memset(flash + a, 0xff, n / 2); return -1; }
    memset(flash + a, 0xff, n);
    return 0;
}
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* d, uint32_t n)
{
    crc = ~crc;
    while (n--) { crc ^= *d++; for (int k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xedb88320 : crc >> 1; }
    return ~crc;
}
