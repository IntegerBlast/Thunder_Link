/*
 * Entree MIDI DIN (31250 bauds) : la capture MCPWM date chaque front, les 3 UART
 * etant pris ou reserves. Lue par le moteur.
 */

#pragma once

#include <stdint.h>
#include "Buffer.h"
#include "MIDIDecoder.h"

class MidiIn
{
public:
    static bool init(int rxPin);
    // Fin du dernier octet (aucun front ne la signale).
    static void poll();
    static int read() { return rx.level() ? rx.read() : -1; }
    static void onEdge(uint32_t ticks, bool level);

private:
    static constexpr uint32_t TICKS_PER_BIT = 80000000 / 31250;
    static Buffer<uint8_t, 256> rx;
    static MIDIDecoder<TICKS_PER_BIT> decoder;
    static volatile uint32_t lastEdgeUS;
};
