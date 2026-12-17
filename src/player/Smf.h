/*
 * Lecture des fichiers MIDI standard (.mid), formats 0 et 1, sans charger le
 * fichier en memoire : chaque piste a son curseur et un petit tampon. Sans
 * dependance materielle (source abstraite), donc teste sur PC.
 *
 * Tout fichier, meme abime, se termine en un nombre fini d'appels a next().
 */

#pragma once

#include <stdint.h>
#include <stddef.h>

class SmfSource
{
public:
    // Lit au plus n octets a partir de pos ; renvoie le nombre lu, < 0 si erreur.
    virtual int read(uint32_t pos, uint8_t* buf, uint32_t n) = 0;
    virtual uint32_t size() = 0;
};

class Smf
{
public:
    static constexpr uint32_t MAX_TRACKS = 32;
    static constexpr int64_t  MAX_US     = 24LL * 3600 * 1000000; // au-dela : fin

    struct Event
    {
        int64_t us;      // depuis le debut du morceau
        uint8_t b[3];    // message de canal complet
        uint8_t len;     // 2 ou 3
        uint8_t track;   // piste d'origine (0..MAX_TRACKS-1)
    };

    // Ce que contient une piste : nom (meta 03), notes, canaux utilises.
    struct TrackInfo
    {
        char     name[17];
        uint32_t notes;
        uint16_t chans;
    };

    enum Error : uint8_t { NONE, READ, NOT_MIDI, FORMAT, NO_TRACK };

    // Vrai si l'en-tete est lisible ; les pistes abimees s'arretent seules.
    bool open(SmfSource* s);
    // Prochain message de canal, dans l'ordre du temps. Faux a la fin.
    bool next(Event& e);
    // Duree totale (relit le fichier dans une copie ; ne change pas la position).
    // lo, hi : note la plus grave et la plus aigue (hors canal 10) ; 0, 0 si aucune note.
    int64_t duration(uint8_t* lo = nullptr, uint8_t* hi = nullptr) const;

    Error error() const { return err; }
    uint32_t format() const { return fmt; }
    uint32_t tracks() const { return trackCount; }
    // Notes par canal sur tout le morceau (relit le fichier dans une copie).
    void channelNotes(uint32_t notes[16]) const;
    // Pistes du morceau (au plus max) ; renvoie leur nombre.
    uint32_t trackInfo(TrackInfo* out, uint32_t max) const;
    // Nom (meta 03) d'une piste deja lu.
    const char* trackName(uint32_t i) const { return i < trackCount ? track[i].name : ""; }

private:
    struct Track
    {
        uint32_t pos = 0, end = 0;
        uint64_t tick = 0;       // date de l'evenement en attente
        uint8_t  running = 0;
        char     name[17] = {};
        bool     done = true;
        uint8_t  cache[64];
        uint32_t cacheAt = 0, cacheLen = 0;
    };

    bool byte(Track& t, uint8_t& b);
    bool varlen(Track& t, uint32_t& v);
    int64_t timeAt(uint64_t tick) const;
    void finish(Track& t) { t.done = true; }

    SmfSource* src = nullptr;
    Track    track[MAX_TRACKS];
    uint32_t trackCount = 0, fmt = 0;
    // Temps : us = baseUS + (tick - baseTick) * num / den
    uint64_t baseTick = 0;
    int64_t  baseUS = 0;
    uint64_t num = 500000, den = 96;
    bool     smpte = false;
    Error    err = NONE;
};

// Analyse des pistes par petits morceaux : peut avancer pendant une lecture
// sans priver la file du lecteur. Meme resultat que Smf::trackInfo.
class TrackScan
{
public:
    // Faux : fichier illisible (count() = 0).
    bool start(SmfSource* s, Smf::TrackInfo* out, uint32_t max);
    // Au plus budget messages ; vrai quand c'est fini.
    bool step(uint32_t budget);
    uint32_t count() const { return n; }

private:
    Smf smf;
    Smf::TrackInfo* out = nullptr;
    uint32_t n = 0, seen = 0;
    bool finished = true;
};
