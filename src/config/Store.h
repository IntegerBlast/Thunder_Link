/*
 * Enregistrement en flash (partition "synthcfg"). Chaque ecriture va dans
 * l'emplacement suivant ; le precedent reste intact : une coupure de courant
 * pendant l'ecriture ne perd rien.
 *
 * L'effacement bloque brievement les deux coeurs : uniquement bobines desarmees.
 */

#pragma once

#include <stdint.h>

class Store
{
public:
    static constexpr uint32_t SLOT_SIZE = 4096;
    static constexpr uint32_t MAX_SIZE  = SLOT_SIZE - 16;

    static bool init();
    static bool ready() { return slots >= 2; }
    static bool read(void* data, uint32_t size);
    // N'ecrit que si quelque chose a change.
    static bool update(const void* data, uint32_t size);

private:
    struct Header { uint32_t magic, sequence, size, crc; };
    static constexpr uint32_t MAGIC   = 0x32564649; // "IFV2"
    static constexpr uint32_t NO_SLOT = 0xffffffff;
    static bool check(uint32_t slot, Header& h);
    static bool same(const void* data, uint32_t size);

    static uint32_t slots, current, sequence, storedSize;
};
