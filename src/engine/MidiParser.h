/*
 * Flux d'octets MIDI -> messages de canal. Un par entree.
 * Running status, messages temps reel intercales, sysex ignores (sauf la
 * demande d'etat F0 7D 01 F7).
 */

#pragma once

#include <stdint.h>

class MidiParser
{
public:
    struct Message { uint8_t status, d1, d2; };

    // Vrai si un message de canal est complet.
    bool feed(uint8_t b, Message& m)
    {
        if (b >= 0xf8)
        {
            // Temps reel : ne derange rien.
            if (b == 0xfe) sensing = true;
            if (b == 0xff) reset = true;
            return false;
        }
        if (b & 0x80)
        {
            if (b == 0xf7 && sysex && sysexLen == 2 && sysexBuf[0] == 0x7d && sysexBuf[1] == 0x01)
            {
                stateRequest = true;
            }
            sysex    = b == 0xf0;
            sysexLen = 0;
            count    = 0;
            status   = b < 0xf0 ? b : 0;
            return false;
        }
        if (sysex)
        {
            if (sysexLen < sizeof(sysexBuf)) sysexBuf[sysexLen] = b;
            if (sysexLen < 255) sysexLen++;
            return false;
        }
        if (!status)
        {
            return false; // donnee sans statut
        }
        data[count++] = b;
        uint8_t kind = status & 0xf0;
        if (count < ((kind == 0xc0 || kind == 0xd0) ? 1 : 2))
        {
            return false;
        }
        m = {status, data[0], count > 1 ? data[1] : (uint8_t) 0};
        count = 0;
        return true;
    }

    bool sensing = false, reset = false, stateRequest = false;
    int64_t lastUS = 0;

private:
    uint8_t status = 0, data[2] = {}, count = 0;
    bool    sysex = false;
    uint8_t sysexBuf[2] = {}, sysexLen = 0;
};
