/*
 * Moteur : transforme reglages et MIDI en impulsions datees. Tourne seul sur le
 * coeur 1 ; l'interface ne fait que deposer des reglages.
 */

#pragma once

#include <stdint.h>
#include "../Config.h"
#include "Limiter.h"
#include "Synth.h"
#include "Qcw.h"

struct TransientParams
{
    uint32_t ontimeUS     = 0;
    uint32_t freqHz       = 100;
    uint32_t burstCycles  = 0;     // 0 = continu
    uint32_t burstPauseMS = 100;

    static constexpr uint32_t MIN_FREQ = 1, MAX_FREQ = 1000;
    static constexpr uint32_t MAX_CYCLES = 250, MAX_PAUSE = 1000;
    TransientParams sanitized() const;
};

class Engine
{
public:
    enum Mode : uint8_t { TRANSIENT, MIDI, QCW }; // QCW : tirs a la cadence choisie (mode QCW)
    enum Input : uint8_t { USB, DIN, SDCARD, INPUTS }; // SDCARD : lecteur de fichiers

    // --- cote interface (n'importe quel coeur)
    static void setTransient(uint32_t coil, const TransientParams& p);
    static void setTransient(const TransientParams& p); // toutes
    static void setMidi(const MidiConfig& c);
    // Niveau des notes MIDI, en % de l'ontime max de CHAQUE bobine (0..100).
    static void setNoteLevel(uint32_t pct);                 // toutes les bobines
    static void setCoilNoteLevel(uint32_t coil, uint32_t pct); // une bobine (tableau pro, individuel)
    // Enveloppes personnelles des bobines (effet immediat, y compris sur les notes qui sonnent).
    static void setCoilEnvs(const CoilEnvs& c);
    // Registres des bobines (Regs::TOUS..AIGU) ; etendue du morceau joue par le lecteur (0, 0 : aucun).
    static void setRegs(const uint8_t* reg);
    static void setSongRange(uint32_t lo, uint32_t hi);
    // Etendue du morceau en lecture (lo == hi == 0 : aucun).
    static void songRange(uint32_t& lo, uint32_t& hi) { const uint32_t w = sharedRegs; lo = Regs::lo(w); hi = Regs::hi(w); }
    // Clavier du tableau pro : bobine imposee a chaque note (voir KeyMap ; tout a 0 : aucune).
    static void setKeys(const KeyMap& k);
    // QCW : reglages du tir (bornes), et un tir unique (bobine 2 armee, mode QCW).
    static void setQcw(const QcwParams& p);
    static void qcwShot() { shotRequest = true; }
    // Refuse si un arret est memorise. Changer de mode coupe l'ancien.
    static bool start(Mode m);
    static void stop();
    static bool isRunning() { return runRequest; }
    static bool isRunning(Mode m) { return runRequest && modeRequest == m; }
    static Mode mode() { return modeRequest; }
    static uint32_t noteCount(uint32_t channel) { return synth.noteCount[channel & 15]; }
    static uint32_t voices() { return voiceCount; }
    static uint32_t activeChannels() { return chanMask; }
    static uint32_t coilNotes(uint32_t c) { return synth.coilNotes[c < COIL_COUNT ? c : 0]; }
    static uint32_t coilHz(uint32_t c) { return synth.coilHz[c < COIL_COUNT ? c : 0]; }
    static uint32_t bytes(Input i) { return byteCount[i]; }
    static uint32_t worstLoopUS() { return worstUS; }
    static bool takeStateRequest() { bool r = stateRequest; stateRequest = false; return r; }

    // --- cote moteur
    static void init();
    static void midiByte(Input in, uint8_t b, int64_t nowUS);
    static void loop(int64_t nowUS); // environ toutes les ms

    // Ontime que les limites autorisent en continu a cette frequence. Reste un
    // peu sous le budget strict de Output pour que celui-ci ne perce pas le
    // signal de trous irreguliers.
    static uint32_t allowedOntimeUS(const CoilLimits& l, uint32_t ontimeUS, uint32_t freqHz);

private:
    static void loopTransient(int64_t nowUS, uint32_t armed, float dt);
    static void loopMidi(int64_t nowUS, uint32_t armed, float dt);
    static void loopQcw(int64_t nowUS);

    static constexpr int64_t HORIZON_US    = 6000;
    static constexpr int64_t SOFT_START_US = 200000;
    static constexpr float   ONTIME_SLEW   = 500.0f;  // us par s
    static constexpr float   LEVEL_SLEW    = 50.0f;   // % par s (niveau MIDI)
    static constexpr float   FREQ_SLEW     = 1000.0f; // Hz par s

    static TransientParams shared[COIL_COUNT];
    static MidiConfig      sharedMidi;
    static bool            midiChanged;
    static volatile uint32_t sharedRegs; // voir Regs (un mot : lu d'un coup par le moteur)
    static CoilEnvs        sharedCe;
    static KeyMap          sharedKeys;
    static bool            keysChanged;
    static bool            ceChanged;
    static volatile uint32_t noteLevel[COIL_COUNT];
    static volatile bool   runRequest;
    static QcwParams       sharedQcw, qcwLocal;
    static volatile bool   shotRequest;
    static int64_t         qcwNextUS;
    static volatile Mode   modeRequest;

    static TransientParams target[COIL_COUNT];
    static Synth   synth;
    static MidiParser parser[INPUTS];
    static bool    running;
    static Mode    runningMode;
    static float   noteSlew[COIL_COUNT];     // niveau MIDI (%) de chaque bobine, monte en douceur
    static int64_t lastLoopUS, nextUS;       // nextUS : prochaine tranche MIDI
    struct Gen { float ontime = 0, freq = 100; int64_t nextUS = 0; uint32_t cycle = 0; };
    static Gen     gen[COIL_COUNT];          // un generateur par bobine
    static uint32_t lastArmed;
    static int64_t armedSinceUS[COIL_COUNT];
    static volatile uint32_t voiceCount, worstUS, chanMask;
    static volatile uint32_t byteCount[INPUTS];
    static volatile bool stateRequest;
};
