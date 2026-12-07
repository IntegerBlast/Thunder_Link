/*
 * Armement, arrets et surveillances.
 *
 * Une cause d'arret coupe les broches, desarme TOUTES les bobines et reste
 * memorisee. Il faut ensuite : cause disparue -> acquit local -> armement.
 */

#pragma once

#include <stdint.h>
#include <atomic>
#include "../Config.h"
#include "../hal/RMTOut.h"

class Safety
{
public:
    enum Cause : uint32_t
    {
        ESTOP       = 1 << 0,  // bouton ou fil coupe
        SCREEN_LOST = 1 << 1,
        SCREEN_STOP = 1 << 2,  // E-stop tactile
        WEB_STOP    = 1 << 3,
        ENGINE      = 1 << 4,  // moteur bloque
        INTERNAL    = 1 << 5,
    };

    enum class ArmResult { OK, TRIPPED, BUSY, NOT_READY, UNUSED };

    static void init();

    // Toutes les ms, hors de la boucle moteur. estopClosed : niveau haut.
    static void tick(int64_t nowUS, bool estopClosed);

    // Appelable de partout, y compris sous interruption.
    static void trip(uint32_t cause);

    static void screenAlive(int64_t nowUS) { screenUS.store((uint32_t) nowUS); screenSeen.store(true); }
    static void engineAlive(int64_t nowUS) { engineUS.store((uint32_t) nowUS); engineSeen.store(true); }

    // Interface locale (ecran) uniquement, jamais depuis la page web.
    static bool acknowledge();
    static ArmResult arm(uint32_t coil);
    static void disarm(uint32_t coil);
    // Sortie physique (0..COIL_COUNT-1) de chaque bobine : une permutation, toutes
    // bobines desarmees ; sinon rien ne change (false).
    static bool route(const uint8_t* output);
    static uint32_t outputOf(uint32_t coil) { return coil < COIL_COUNT ? outputs[coil] : coil; }
    // Bobines en service (bits) ; les autres sont desarmees et ne peuvent pas l'etre.
    static void setUsable(uint32_t mask);
    static uint32_t usableMask() { return usable; }

    // Mode QCW (bobine 2 : ontime, sortie de la bobine 3 : buck ; voir engine/Qcw.h).
    // Seulement toutes bobines desarmees ; sinon rien ne change (false).
    static bool setQcw(bool on);
    static inline __attribute__((always_inline)) bool qcwMode() { return qcw; }
    // Relie les deux broches QCW a leurs canaux et lance les deux sequences, seulement
    // en mode QCW, bobine 2 armee, sans arret memorise : verifie sous le verrou des
    // arrets, rien ne peut passer entre la verification et le depart.
    static bool startQcw(RMTOut::Sequence& on, RMTOut::Sequence& buck);

    static inline __attribute__((always_inline)) bool isArmed(uint32_t coil)
    {
        return (armed >> coil) & 1;
    }
    static uint32_t armedMask()  { return armed; }
    static uint32_t tripCauses() { return tripped; }
    // Causes encore presentes : empechent l'acquit.
    static uint32_t activeConditions() { return conditions; }

private:
    static uint8_t outputs[COIL_COUNT];
    // volatile et non atomic : lus dans l'interruption, modifies sous verrou.
    static volatile uint32_t armed;
    static volatile uint32_t usable;
    static volatile uint32_t tripped;
    static volatile uint32_t conditions;
    static volatile bool qcw;
    // 32 bits (us, modulo) : lecture/ecriture indivisibles entre coeurs.
    static std::atomic<uint32_t> screenUS, engineUS;
    static std::atomic<bool> screenSeen, engineSeen;
    static uint32_t estopOpenMS;
    static bool estopOk;
};
