/*
 * Limites d'une bobine et budget de duty (entiers uniquement : utilise dans
 * l'interruption de sortie).
 */

#pragma once

#include <stdint.h>
#include "../Config.h"

#define V2_INLINE inline __attribute__((always_inline))

struct CoilLimits
{
    uint32_t minOntimeUS  = 0;   // plus court : pas d'impulsion
    uint32_t maxOntimeUS  = 10;
    uint32_t minOfftimeUS = 50;
    uint32_t maxDutyPerm  = 10;
    uint32_t maxVoices    = 4;   // MIDI
    uint32_t channels     = 0xffff; // canaux MIDI autorises

    // Ramene tout sous les plafonds absolus.
    CoilLimits sanitized() const
    {
        CoilLimits l = *this;
        if (l.maxOntimeUS  > HARD_MAX_ONTIME_US)  l.maxOntimeUS  = HARD_MAX_ONTIME_US;
        if (l.minOfftimeUS < HARD_MIN_OFFTIME_US) l.minOfftimeUS = HARD_MIN_OFFTIME_US;
        if (l.maxDutyPerm  > HARD_MAX_DUTY_PERM)  l.maxDutyPerm  = HARD_MAX_DUTY_PERM;
        // Une impulsion plus longue que le budget de 100 ms ne passerait jamais.
        if (l.maxOntimeUS > l.maxDutyPerm * 100)  l.maxOntimeUS  = l.maxDutyPerm * 100;
        if (l.maxVoices > 16)                     l.maxVoices    = 16;
        if (l.minOntimeUS > l.maxOntimeUS)        l.minOntimeUS  = l.maxOntimeUS;
        return l;
    }
};

/*
 * Fenetre glissante stricte : sur N'IMPORTE QUELLE duree de 100 ms, l'ontime
 * total ne depasse pas maxDuty * 100 ms.
 *
 * Decoupee en tranches de 2,5 ms. 100 ms touchent au plus 41 tranches, plus la
 * fin d'une impulsion commencee juste avant : 42 tranches sont sommees. Prix a
 * payer : en continu, environ 95 % de la limite.
 */
class DutyBudget
{
public:
    static constexpr uint32_t WINDOW_US = 100000;
    static constexpr uint32_t SLOT_US   = 2500;
    static constexpr uint32_t SLOTS     = WINDOW_US / SLOT_US + 2;

    void configure(const CoilLimits& l, int64_t nowUS)
    {
        budgetUS = l.maxDutyPerm * (WINDOW_US / 1000);
        for (uint32_t i = 0; i < SLOTS; i++)
        {
            slots[i] = 0;
        }
        sum       = 0;
        index     = 0;
        slotEndUS = nowUS + SLOT_US;
    }

    V2_INLINE bool take(int64_t atUS, uint32_t ontimeUS)
    {
        // Pas de division 64 bits sous interruption.
        uint32_t steps = 0;
        while (atUS >= slotEndUS)
        {
            if (++steps > SLOTS)
            {
                // Silence plus long que la fenetre : tout est deja vide.
                slotEndUS = atUS + SLOT_US;
                break;
            }
            index = (index + 1 == SLOTS) ? 0 : index + 1;
            sum -= slots[index];
            slots[index] = 0;
            slotEndUS += SLOT_US;
        }
        if (sum + ontimeUS > budgetUS)
        {
            return false;
        }
        slots[index] += ontimeUS;
        sum += ontimeUS;
        return true;
    }

private:
    uint32_t budgetUS = 0;
    uint32_t sum      = 0;
    uint32_t index    = 0;
    int64_t  slotEndUS = 0;
    uint32_t slots[SLOTS] = {};
};
