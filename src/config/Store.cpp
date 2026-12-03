#include "Store.h"
#include <string.h>
#include "esp_partition.h"
#include "esp_rom_crc.h"

uint32_t Store::slots = 0, Store::current = NO_SLOT, Store::sequence = 0, Store::storedSize = 0;
static const esp_partition_t* part = nullptr;

bool Store::init()
{
    slots = 0;
    current = NO_SLOT;
    sequence = storedSize = 0;
    part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "synthcfg");
    if (!part || part->size / SLOT_SIZE < 2)
    {
        part = nullptr;
        return false;
    }
    slots = part->size / SLOT_SIZE;
    for (uint32_t i = 0; i < slots; i++)
    {
        Header h;
        if (check(i, h) && (current == NO_SLOT || h.sequence > sequence))
        {
            current    = i;
            sequence   = h.sequence;
            storedSize = h.size;
        }
    }
    return true;
}

bool Store::check(uint32_t slot, Header& h)
{
    uint32_t a = slot * SLOT_SIZE;
    if (esp_partition_read(part, a, &h, sizeof(h)) != ESP_OK || h.magic != MAGIC || h.size > MAX_SIZE)
    {
        return false;
    }
    a += sizeof(Header);
    uint8_t buf[128];
    uint32_t crc = 0;
    for (uint32_t done = 0; done < h.size; )
    {
        uint32_t n = h.size - done > sizeof(buf) ? sizeof(buf) : h.size - done;
        if (esp_partition_read(part, a + done, buf, n) != ESP_OK)
        {
            return false;
        }
        crc = esp_rom_crc32_le(crc, buf, n);
        done += n;
    }
    return crc == h.crc;
}

bool Store::read(void* data, uint32_t size)
{
    return part && current != NO_SLOT && storedSize == size
        && esp_partition_read(part, current * SLOT_SIZE + sizeof(Header), data, size) == ESP_OK;
}

bool Store::same(const void* data, uint32_t size)
{
    if (current == NO_SLOT || storedSize != size)
    {
        return false;
    }
    uint8_t buf[128];
    for (uint32_t done = 0; done < size; done += sizeof(buf))
    {
        uint32_t n = size - done > sizeof(buf) ? sizeof(buf) : size - done;
        if (esp_partition_read(part, current * SLOT_SIZE + sizeof(Header) + done, buf, n) != ESP_OK
            || memcmp(buf, (const uint8_t*) data + done, n))
        {
            return false;
        }
    }
    return true;
}

bool Store::update(const void* data, uint32_t size)
{
    if (!part || size > MAX_SIZE)
    {
        return false;
    }
    if (same(data, size))
    {
        return true;
    }
    uint32_t slot = (current == NO_SLOT) ? 0 : (current + 1) % slots;
    uint32_t a    = slot * SLOT_SIZE;
    Header h = {MAGIC, sequence + 1, size, esp_rom_crc32_le(0, (const uint8_t*) data, size)};
    // L'entete en dernier : il n'est valable que si tout le reste l'est.
    if (   esp_partition_erase_range(part, a, SLOT_SIZE) != ESP_OK
        || esp_partition_write(part, a + sizeof(Header), data, size) != ESP_OK
        || esp_partition_write(part, a, &h, sizeof(h)) != ESP_OK
        || !check(slot, h))
    {
        return false;
    }
    current    = slot;
    sequence   = h.sequence;
    storedSize = size;
    return true;
}
