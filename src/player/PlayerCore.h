/*
 * Lecture dans le temps, sans materiel. Deux cotes :
 *   - producteur (coeur 0, tache du lecteur) : lit le fichier un peu en avance
 *     et depose les messages dates dans une file ;
 *   - consommateur (coeur 1, boucle moteur) : rend chaque message a son heure.
 * Une seule tache de chaque cote ; file a indices atomiques.
 *
 * Pause, arret, fin, erreur : la file est videe et toutes les notes coupees
 * par le consommateur, qui ne rend jamais un message en avance.
 */

#pragma once

#include <atomic>
#include <initializer_list>
#include <stdint.h>
#include "Smf.h"

class PlayerCore
{
public:
    enum State : uint8_t { IDLE, PLAYING, PAUSED, ENDED, FAILED };
    static constexpr int64_t  LOOKAHEAD_US = 40000;
    static constexpr uint32_t QUEUE = 256;

    // --- producteur
    bool start(SmfSource* s, int64_t nowUS); // faux : fichier illisible (state FAILED)
    void pause(int64_t nowUS);
    void resume(int64_t nowUS);
    void stop();
    // Aller a une date du morceau (lecture ou pause) : notes coupees, programmes,
    // pitch bend et controleurs utiles remis comme a cette date. idle() est appele
    // de temps en temps pendant la relecture (laisser la main). Faux si impossible.
    bool seek(int64_t targetUS, int64_t nowUS, void (*idle)() = nullptr);
    void produce(int64_t nowUS);             // a appeler souvent (quelques ms)

    State state() const { return st; }
    // Piste -> canal : 0 garde le canal d'origine, 1..16 impose ce canal, MUTE la tait.
    static constexpr uint8_t MUTE = 17, MAP_TRACKS = 16;
    void setTrackMap(const uint8_t* m) { for (uint32_t i = 0; i < MAP_TRACKS; i++) trackMap[i] = m ? m[i] : 0; }
    int64_t positionUS(int64_t nowUS) const;
    int64_t durationUS() const { return lengthUS; }
    // Note la plus grave et la plus aigue du morceau (hors canal 10) ; 0, 0 : aucune.
    uint8_t noteLo() const { return lo; }
    uint8_t noteHi() const { return hi; }
    Smf::Error error() const { return smf.error(); }

    // --- consommateur. out(octet) pour chaque octet a rendre maintenant.
    template <class Out> void consume(int64_t nowUS, Out out)
    {
        uint32_t f = flushTo.load(std::memory_order_acquire);
        if (f != seenFlush)
        {
            seenFlush = f;
            tail.store(f, std::memory_order_release);
            for (uint8_t c = 0; c < 16; c++)
            {
                // Pedale relevee, toutes notes coupees, tous sons coupes.
                for (uint8_t cc : {64, 123, 120})
                {
                    out((uint8_t) (0xb0 | c));
                    out(cc);
                    out((uint8_t) 0);
                }
            }
        }
        uint32_t t = tail.load(std::memory_order_relaxed);
        uint32_t h = head.load(std::memory_order_acquire);
        while (t != h && q[t % QUEUE].us <= nowUS)
        {
            const Item& it = q[t % QUEUE];
            for (uint8_t i = 0; i < it.len; i++) out(it.b[i]);
            t++;
        }
        tail.store(t, std::memory_order_release);
    }
    bool drained() const { return tail.load(std::memory_order_acquire) == head.load(std::memory_order_acquire); }

private:
    struct Item { int64_t us; uint8_t b[3], len; };
    void flush();

    Smf smf;
    SmfSource* source = nullptr;
    State st = IDLE;
    int64_t startUS = 0, pausedAtUS = 0, lengthUS = 0;
    uint8_t lo = 0, hi = 0;
    bool pending = false, fileDone = false;
    Smf::Event next = {};

    volatile uint8_t trackMap[MAP_TRACKS] = {};
    Item q[QUEUE];
    Item saved[QUEUE];
    uint32_t savedCount = 0, savedNext = 0;
    std::atomic<uint32_t> head{0}, tail{0}, flushTo{0};
    uint32_t seenFlush = 0;
};
