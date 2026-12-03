/*
 * MIDIDecoder.h
 *
 * ESP32 only. Decodes a 8N1 serial signal based on the timestamps of its edges.
 * No hardware dependencies.
 */

#ifndef MIDIDECODER_H_
#define MIDIDECODER_H_


#include <stdint.h>
#include <stdbool.h>


template <uint32_t TICKS_PER_BIT_NUM>
class MIDIDecoder
{
public:
    /*
     * To be called for every edge. level is the level AFTER the edge.
     * Returns true if a byte has been completed; stored in data.
     */
    inline __attribute__((always_inline)) bool edge(uint32_t timeTicks, bool level, uint8_t& data)
    {
        bool done = false;
        if (active)
        {
            done = fill(timeTicks - startTicks, !level, data);
        }
        if (!active && !level)
        {
            // Start bit
            active     = true;
            bits       = 0;
            shift      = 0;
            startTicks = timeTicks;
        }
        return done;
    };

    /*
     * To be called when there has been no edge for more than one byte. The
     * line must be idle (=high) then.
     */
    inline __attribute__((always_inline)) bool timeout(uint8_t& data)
    {
        if (!active)
        {
            return false;
        }
        return fill(10 * TICKS_PER_BIT_NUM, true, data);
    };

    inline __attribute__((always_inline)) bool isActive()
    {
        return active;
    };

private:
    // All bits until the given time since the start have the given level.
    inline __attribute__((always_inline)) bool fill(uint32_t ticks, bool level, uint8_t& data)
    {
        // Calculated from the start of the byte, hence errors don't add up.
        uint32_t end = (ticks > 10 * TICKS_PER_BIT_NUM) ? 10 : (ticks + TICKS_PER_BIT_NUM / 2) / TICKS_PER_BIT_NUM;
        while (bits < end)
        {
            // bit 0: start, 1-8: data, 9: stop
            if (bits >= 1 && bits <= 8 && level)
            {
                shift |= 1u << (bits - 1);
            }
            bits++;
            if (bits == 1 && level)
            {
                // Glitch, no valid start bit.
                active = false;
                return false;
            }
            if (bits == 10)
            {
                active = false;
                if (level)
                {
                    data = shift;
                    return true;
                }
                // Framing error (no stop bit), ignore.
                return false;
            }
        }
        return false;
    };

    uint32_t startTicks = 0;
    uint32_t shift = 0;
    uint32_t bits = 0;
    bool active = false;
};

#endif /* MIDIDECODER_H_ */
