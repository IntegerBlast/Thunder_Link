/*
 * Pont entre le serveur web et l'interface, sans dependance reseau.
 *
 * Le web lit une copie de l'etat et depose des reglages ; c'est la tache
 * d'interface qui les applique, avec les memes bornes qu'a l'ecran. Il n'existe
 * AUCUNE commande pour armer, acquitter ou lancer.
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include "../Config.h"

struct WebCommand
{
    enum Type : uint8_t { TRANSIENT, NOTE, STOP_RUN,
                          // Morceaux : lecture (jamais de lancement du mode MIDI ni d'armement)
                          PLAY, PAUSE, RESUME, STOP_SONG,
                          // ... et reglages d'un morceau choisi (comme l'appui long a l'ecran)
                          SONG_SEL, SONG_TRACK, SONG_CELL, SONG_SAVE, SONG_GENERAL,
                          SEEK /* aller a value secondes dans le morceau */ } type;
    int8_t   coil;   // -1 : toutes ; SONG_CELL : bobine
    uint8_t  field;  // 0 ontime, 1 frequence, 2 cycles, 3 pause ; SONG_TRACK : piste ; SONG_CELL : canal
    uint32_t value;
};

struct WebState
{
    uint32_t uptimeS, armed, trips, conditions, voices, bytesUSB, bytesDIN, noteOntime;
    uint8_t  running, mode;
    uint8_t  coils;                  // bobines en service (4 ou 6) : les suivantes ne sont pas envoyees
    struct Coil
    {
        char     profile[17];
        uint32_t maxOntime, maxDuty, duty, notes;
        uint32_t p[4];
    } coil[COIL_COUNT];
    struct Song
    {
        uint8_t  state;             // Player::State
        int16_t  current;           // -1 : aucun
        uint32_t posS, durS;
        uint16_t count, memory;     // titres (les premiers en memoire)
        char     title[49];
        char     problem[48];
        int16_t  sel;               // morceau choisi pour ses reglages, -1 : aucun
        uint8_t  ready, own, dirty, tracks;
        struct Track { char name[17]; uint32_t notes; uint16_t chans; uint8_t map; } track[16];
        uint8_t  matrix[16];
        char     msg[48];
    } song;
};

class WebBridge
{
public:
    static constexpr size_t JSON_MAX = 4096;
    // Chaine JSON sure, tout en ASCII : UTF-8 -> \uXXXX, octets invalides -> '?',
    // guillemets, antislash, < > & et controles echappes. Lit au plus maxIn octets.
    // Faux si le resultat ne tient pas dans n.
    static bool jsonString(const char* in, size_t maxIn, char* out, size_t n);

    // --- web
    // Corps de formulaire : "cmd=transient&coil=0&field=1&value=100"
    static bool parse(const char* body, size_t n, WebCommand& c);
    static bool post(const WebCommand& c);
    static size_t json(const WebState& s, char* out, size_t n);
    static void getState(WebState& s);

    // --- interface
    static bool take(WebCommand& c);
    static void setState(const WebState& s);

private:
    static constexpr uint32_t QUEUE = 16;
    static WebCommand queue[QUEUE];
    static uint32_t head, tail;
    static WebState state;
};
