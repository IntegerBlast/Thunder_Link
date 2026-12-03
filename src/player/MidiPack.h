/*
 * Fichiers MIDI ranges dans la memoire flash (partition "midi"), fabriques par
 * tools/midi_memoire.py. Format (petit-boutiste) :
 *   "IMID", version u16 = 1, nombre u16,
 *   nombre x { nom[52] UTF-8 termine par 0, debut u32, longueur u32, reserve u32 }
 *   puis les fichiers (debut : depuis le debut de la partition).
 * Sans dependance materielle : lecture par une source abstraite.
 */

#pragma once

#include <stdint.h>
#include <string.h>
#include "Smf.h"

// Le nom reste dans le paquet (lu en place) : nameAt = position du nom, termine par 0.
struct PackEntry
{
    uint32_t nameAt, start, length;
};

class MidiPack
{
public:
    static constexpr uint32_t ENTRY = 64, NAME = 52, MAX = 200;

    // Lit l'index ; garde seulement les entrees coherentes. Renvoie leur nombre.
    static uint32_t read(SmfSource& s, PackEntry* out, uint32_t max)
    {
        uint8_t h[8];
        uint32_t size = s.size();
        if (size < 8 || s.read(0, h, 8) != 8 || memcmp(h, "IMID", 4) || (h[4] | h[5] << 8) != 1)
        {
            return 0;
        }
        uint32_t n = h[6] | h[7] << 8, k = 0;
        if (n > MAX || 8 + n * ENTRY > size)
        {
            return 0;
        }
        for (uint32_t i = 0; i < n && k < max; i++)
        {
            uint8_t e[ENTRY];
            if (s.read(8 + i * ENTRY, e, ENTRY) != (int) ENTRY)
            {
                break;
            }
            uint32_t start = le(e + NAME), len = le(e + NAME + 4);
            size_t nl = strnlen((const char*) e, NAME);
            if (nl == 0 || nl > 48 || len < 14 || start < 8 + n * ENTRY || start > size || len > size - start)
            {
                continue; // entree abimee : ignoree
            }
            out[k].nameAt = 8 + i * ENTRY;
            out[k].start = start;
            out[k].length = len;
            k++;
        }
        return k;
    }

private:
    static uint32_t le(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
};

// Un fichier du paquet vu comme une source a part entiere.
class SubSource : public SmfSource
{
public:
    SmfSource* base = nullptr;
    uint32_t start = 0, length = 0;
    int read(uint32_t pos, uint8_t* buf, uint32_t n) override
    {
        if (pos >= length) return 0;
        if (n > length - pos) n = length - pos;
        return base->read(start + pos, buf, n);
    }
    uint32_t size() override { return length; }
};
