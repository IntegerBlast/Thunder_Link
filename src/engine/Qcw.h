/*
 * QCW : une bobine sur deux sorties (PARAMETRES > TABLEAU : QCW).
 *
 *   sortie de la bobine 2 (sortie 2 par defaut) : ontime (validation du driver, ex. UD2.7)
 *   sortie de la bobine 3 (sortie 3 par defaut) : PWM du buck, 31,25 kHz, rapport cyclique = niveau / 255
 *                           (consigne de rampe, filtree cote buck)
 *
 * Forme du tir et valeurs : generateur de rampe de Finn Hammer (voir Config.h).
 *
 * Deux canaux RMT a part (6 et 7), relies aux deux broches seulement au depart
 * d'un tir, bobine 2 armee. L'ontime est une seule sequence finie (au plus
 * QCW_MAX_ON_US). Le PWM part par morceaux d'environ 2 ms, remis par
 * l'interruption de fin de morceau tant que la bobine est armee : si le
 * programme s'arrete, le buck retombe a 0 au plus tard a la fin du morceau.
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include "../Config.h"
#include "../hal/RMTOut.h"

struct QcwParams
{
    uint32_t onTimeUS  = 14000; // ontime du tir = duree du buck (WICK + montee + descente)
    uint32_t wick      = 1;     // niveau du buck avant la rampe (sur 255)
    uint32_t amplitude = 0;     // ajoute pendant la rampe (sur 255) : 0 au depart
    uint32_t bps       = 1;     // tirs par seconde (mode en marche)
    uint32_t downPct   = 20;    // duree de la descente en % de la montee (Hammer : 20)

    static constexpr uint32_t MIN_ON_US = 3000, ON_STEP_US = 200;
    static constexpr uint32_t MIN_DOWN_PCT = 5, MAX_DOWN_PCT = 100, DOWN_STEP_PCT = 5;
    static constexpr uint32_t MIN_WICK = 1, MIN_BPS = 1, MAX_BPS = 1000000 / QCW_MIN_PERIOD_US;
    // Instants du tir (Hammer), en us depuis son debut.
    static constexpr uint32_t WICK_US = 2000, ON_DELAY_US = 1000, ON_TAIL_US = 1000;

    QcwParams sanitized() const;
    // Montee et descente se partagent onTimeUS - WICK_US selon downPct.
    // Toujours integrees : appelees sous interruption (level, fillBuck en IRAM).
    inline __attribute__((always_inline)) uint32_t rampUS() const { return (onTimeUS - WICK_US) * 100 / (100 + downPct); }
    inline __attribute__((always_inline)) uint32_t downUS() const { return onTimeUS - WICK_US - rampUS(); }
    inline __attribute__((always_inline)) uint32_t buckEndUS() const { return WICK_US + rampUS() + downUS(); }
    uint32_t onUS() const { return buckEndUS() + ON_TAIL_US - ON_DELAY_US; }
    uint32_t peak() const { return wick + amplitude; }

    // Niveau du buck (0..255) a l'instant t du tir. Utilise sous interruption.
    inline __attribute__((always_inline)) uint32_t level(uint32_t t) const
    {
        if (t < WICK_US) return wick;
        t -= WICK_US;
        const uint32_t r = rampUS();
        if (t < r) return wick + amplitude * t / r;
        t -= r;
        const uint32_t d = downUS();
        if (d && t < d) return peak() * (d - t) / d;
        return 0;
    }
};

class Qcw
{
public:
    static constexpr uint32_t COIL = 1;       // bobine 2, sa sortie : ontime
    static constexpr uint32_t BUCK_COIL = 2;  // bobine 3,  // sa sortie : PWM du buck (bobine hors service en QCW)
    static constexpr uint32_t CH_ON = 6, CH_BUCK = 7;
    static constexpr uint32_t PERIOD_US = 32; // PWM du buck : 31,25 kHz (Hammer : 31,37 kHz)

    // Apres Output::init. Broches tenues a 0.
    static void init();

    enum class Fire { OK, NOT_ARMED, BUSY, TOO_SOON };
    // Un tir maintenant. Refuse hors mode QCW, bobine 2 desarmee, tir en cours ou
    // moins de QCW_MIN_PERIOD_US apres le precedent.
    static Fire fire(const QcwParams& p);

    static bool idle() { return !onBusy && !buckBusy; }
    static uint32_t shots() { return shotCount; }
    static uint32_t onSumUS() { return onSum; } // ontime cumule (modulo 2^32)
    // Tirs liberes par le filet de securite (fin du RMT jamais signalee).
    static uint32_t rescues() { return rescueCount; }
    // A chaque tour du moteur : un tir encore "en cours" bien apres sa fin possible
    // (QCW_MAX_ON_US + RESCUE_US) est arrete (broches a 0, canaux stoppes) et libere.
    static constexpr uint32_t RESCUE_US = 20000;
    static void settle();

private:
    static void isrOn(void* arg);
    static void isrBuck(void* arg);
    static uint32_t fillBuck();

    static QcwParams cur;
    static uint32_t pos, acc, endUS;
    static int64_t startUS;
    static volatile bool onBusy, buckBusy;
    static volatile uint32_t shotCount, onSum, rescueCount;
    // Morceau du buck : au plus BUCK_HALVES moities, la marque de fin n'est jamais dans le
    // dernier mot de la memoire du canal.
    static constexpr uint32_t BUCK_HALVES = RMTOut::MAX_HALVES - 4;
    // Morceau du PWM du buck : sur le tas (memoire interne), la DRAM statique est pleine.
    static RMTOut::Sequence* seqBuck;
};
