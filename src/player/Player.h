/*
 * Lecteur de fichiers MIDI : en memoire flash (partition "midi", tools/midi_memoire.py)
 * et sur carte microSD (module SPI, broches de Config.h).
 * L'interface depose des demandes ; une tache du coeur 0 lit la carte ; la
 * boucle moteur (coeur 1) appelle drain() qui rend les messages a leur heure,
 * comme une troisieme entree MIDI. Les notes ne sonnent que mode MIDI lance et
 * bobine armee ; si le mode MIDI s'arrete (STOP, arret...), la lecture se met
 * en pause : rien ne repart seul.
 */

#pragma once

#include <stdint.h>
#include "Smf.h"

class Player
{
public:
    enum Card  : uint8_t { NO_CARD, SCANNING, READY };
    enum State : uint8_t { IDLE, PLAYING, PAUSED, ENDED, FAILED };
    static constexpr uint32_t MAX_SD = 100, NAME_LEN = 48;

    static void begin();
    static void requestScan();
    static void play(uint32_t index);
    static void pause();
    static void resume();
    static void stop();
    static void seek(uint32_t seconds); // aller a cette date (lecture ou pause)
    // Canaux utilises par un morceau (analyse en tache de fond).
    static void requestInfo(uint32_t index);
    static bool infoReady(uint32_t index);
    static uint32_t infoTracks();
    static const Smf::TrackInfo& infoTrack(uint32_t i);
    // Piste -> canal du morceau en lecture (voir SongMap) ; nullptr : canaux d'origine.
    static void setTrackMap(const uint8_t* map16);

    static Card card();
    static uint32_t count();         // memoire puis carte
    static uint32_t memory();        // les premiers : en memoire
    static const char* name(uint32_t i);
    static State state();
    static int current();            // -1 : aucun
    static uint32_t positionS();
    static uint32_t durationS();
    static const char* problem();    // "" si rien

    static void drain(int64_t nowUS); // coeur 1, boucle moteur
};
