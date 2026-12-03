/*
 * Une sortie. Recoit des impulsions datees, dans l'ordre, un peu en avance.
 *
 * L'interruption (fin de chaque sequence RMT) est le dernier controle avant la
 * broche : ontime, offtime, duty et armement y sont verifies pour chaque
 * impulsion, quel que soit ce que le reste du programme a demande.
 */

#pragma once

#include <stdint.h>
#include "../Config.h"
#include "../hal/RMTOut.h"
#include "Limiter.h"

struct Pulse
{
    int64_t  startUS;
    uint32_t ontimeUS;
};

class Output
{
public:
    struct Stats
    {
        uint32_t fired       = 0;
        uint32_t droppedLate = 0;
        uint32_t droppedOff  = 0;
        uint32_t droppedDuty = 0;
        uint32_t ontimeSumUS = 0;
    };

    void init(uint32_t channel);

    // Uniquement bobine desarmee et au repos. Remet le budget a zero.
    bool configure(const CoilLimits& limits);

    // Refuse si la file est pleine ou la bobine desarmee.
    bool push(const Pulse& p);

    bool idle() const { return !running; }
    uint32_t level() const { return (writeIndex + SIZE - readIndex) % SIZE; }
    uint32_t space() const { return SIZE - 1 - level(); }
    const CoilLimits& limits() const { return lim; }
    Stats stats() const;

    static Output all[COIL_COUNT];

private:
    static void ISR(void* arg);
    void serve();

    static constexpr uint32_t SIZE = 256;
    // Attente maximale par sequence : borne le temps de retour au repos.
    static constexpr uint32_t MAX_WAIT_US = 2000;
    // Une impulsion plus en retard que cela n'a plus de sens musical.
    static constexpr int64_t  MAX_LATE_US = 1000;
    // Delai entre le calcul et le demarrage reel du RMT.
    static constexpr int64_t  LEAD_US = 2;

    uint32_t   channel = 0;
    CoilLimits lim;
    DutyBudget budget;

    Pulse queue[SIZE] = {};
    volatile uint32_t readIndex = 0, writeIndex = 0;
    volatile bool running = false;
    // Instant au plus tard duquel la derniere impulsion est terminee.
    int64_t lastEndUS = -1000000;
    Stats   st;
    RMTOut::Sequence seq;
};
