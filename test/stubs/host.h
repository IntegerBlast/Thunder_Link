// Remplacements PC des fonctions ESP-IDF utilisees par le code portable.
#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int esp_err_t;
#define ESP_OK 0
enum { ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY };
struct esp_partition_t { uint32_t size; };
const esp_partition_t* esp_partition_find_first(int, int, const char*);
esp_err_t esp_partition_read(const esp_partition_t*, size_t, void*, size_t);
esp_err_t esp_partition_write(const esp_partition_t*, size_t, const void*, size_t);
esp_err_t esp_partition_erase_range(const esp_partition_t*, size_t, size_t);
uint32_t esp_rom_crc32_le(uint32_t, const uint8_t*, uint32_t);
#define IRAM_ATTR
int64_t esp_timer_get_time();
struct portMUX_TYPE { int depth; };
#define portMUX_INITIALIZER_UNLOCKED {0}
void simEnter();
void simExit();
#define portENTER_CRITICAL(m) ((void) (m), simEnter())
#define portEXIT_CRITICAL(m) ((void) (m), simExit())
#define portENTER_CRITICAL_ISR(m) ((void) (m), simEnter())
#define portEXIT_CRITICAL_ISR(m) ((void) (m), simExit())
#define portENTER_CRITICAL_SAFE(m) ((void) (m), simEnter())
#define portEXIT_CRITICAL_SAFE(m) ((void) (m), simExit())
