/*
 * RMTOut.h
 *
 * ESP32 only. Minimal, interrupt (IRAM) safe access to the RMT transmitters.
 *
 * One transmission is a short sequence of levels/durations (1us resolution).
 * It is generated entirely in hardware and ALWAYS ends with the idle level. No
 * matter what the software does (crash, flash write, blocked interrupts,...):
 * a pulse cannot last longer than what has been written to the RMT memory.
 */

#ifndef RMTOUT_H_
#define RMTOUT_H_


#include <stdint.h>
#include <stdbool.h>


class RMTOut
{
public:
    static constexpr uint32_t CHANNELS  = 8;
    // Max. number of levels per transmission (64 words, 2 levels each, some
    // of it needed for the end marker)
    static constexpr uint32_t MAX_HALVES = 126;
    // Max. duration of a single level (15 bit)
    static constexpr uint32_t MAX_DURATION_US = 32767;

    // Configure channel. Pin is at idleLevel until start is called.
    static void init(uint32_t channel, int pin, bool idleLevel, void (*doneISR)(void*), void* arg);

    // One transmission. Built with add(), then started with start().
    struct Sequence
    {
        uint32_t words[64];
        uint32_t halves;
    };
    static inline __attribute__((always_inline)) void clear(Sequence& s)
    {
        s.halves = 0;
    };
    static inline __attribute__((always_inline)) void add(Sequence& s, bool level, uint32_t durationUS)
    {
        while (durationUS && s.halves < MAX_HALVES)
        {
            uint32_t d = (durationUS > MAX_DURATION_US) ? MAX_DURATION_US : durationUS;
            durationUS -= d;
            uint32_t half = d | (level ? 0x8000u : 0u);
            uint32_t i = s.halves >> 1;
            if (s.halves & 1)
            {
                s.words[i] |= half << 16;
            }
            else
            {
                // The zero duration of the upper half is the end marker (if
                // no other level follows).
                s.words[i] = half;
            }
            s.halves++;
        }
    };
    static void start(uint32_t channel, Sequence& s);

    // Pin low, independent of the RMT. IRAM/interrupt safe. A sequence that is
    // already running continues without any effect on the pin.
    static void forceLow(uint32_t channel);
    // Pin back to the RMT. The channel must be idle.
    static void connect(uint32_t channel);
    // Broche d'un canal (canal non relie au RMT : appeler seulement desarme). La broche
    // quittee et la nouvelle restent en GPIO a 0 jusqu'a connect().
    static void setPin(uint32_t channel, int pin);

private:
    static void isr(void* arg);
    static void (*callbacks[CHANNELS])(void*);
    static void* args[CHANNELS];
    static int8_t pins[CHANNELS];
    static bool idleLevels[CHANNELS];
};

#endif /* RMTOUT_H_ */
