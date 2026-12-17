/*
 * Bibliotheque de profils de bobine et profil actif de chaque sortie.
 * Utilise uniquement par la tache d'interface.
 */

#pragma once

#include <stdint.h>
#include "../Config.h"
#include "../engine/Limiter.h"
#include "../engine/Synth.h"

struct CoilProfile
{
    static constexpr uint32_t NAME_LEN   = 16;
    static constexpr uint32_t MAX_OFF_US = 60000;
    static constexpr uint32_t MAX_VOICES = 16;

    char     name[NAME_LEN + 1];
    uint8_t  maxVoices;
    uint16_t minOntimeUS;
    uint16_t maxOntimeUS;
    uint16_t minOfftimeUS;
    uint16_t maxDutyPerm;
    uint16_t channels;      // canaux MIDI, bit 0 = canal 1

    void setDefault(const char* n);
    void setName(const char* n);
    // nullptr si coherent, sinon l'explication a afficher.
    const char* problem() const;
    CoilLimits limits() const;
};

// Reglages propres a un morceau : piste -> canal, puis canal -> bobines (page CANAUX).
struct SongMap
{
    static constexpr uint8_t TRACKS = 16, KEEP = 0, MUTE = 17; // 1..16 : canal impose
    uint32_t key;          // Settings::songKey(nom), jamais 0
    uint8_t  matrix[16];
    uint8_t  tracks[TRACKS];
};

class Settings
{
public:
    static constexpr uint32_t MAX_SONGS = 64;
    static constexpr uint32_t MAX_PLAYLIST = 128; // 160 puis 144 avant : la fin sert aux enveloppes et au clavier pro
    static constexpr uint32_t MAX_PROFILES = 32;
    enum class Result { OK, ARMED, BUSY, IN_USE, FULL, INVALID, FLASH, SONGS_FULL };

    // Charge, verifie et applique. Faux si les valeurs par defaut sont utilisees.
    static bool init();

    static uint32_t count() { return d.count; }
    static const CoilProfile& profile(uint32_t i) { return d.profiles[i < d.count ? i : 0]; }
    static uint32_t active(uint32_t coil) { return d.active[coil]; }
    static uint32_t users(uint32_t profile); // bits des bobines

    // Tout ce qui ecrit exige que TOUTES les bobines soient desarmees.
    static Result save(int index, const CoilProfile& p, int* newIndex = nullptr); // -1 : ajouter
    static Result remove(uint32_t index);
    static Result select(uint32_t coil, uint32_t index);
    // Limites propres a une bobine : modifie son profil s'il n'est qu'a elle,
    // sinon lui en cree un. Les autres bobines ne changent jamais.
    static Result saveForCoil(uint32_t coil, const CoilProfile& p);

    static const MidiConfig& midi() { return d.midi; }
    static Result saveMidi(const MidiConfig& m);

    // Morceaux : nullptr si le morceau suit la page CANAUX.
    static uint32_t songKey(const char* name);
    static const SongMap* song(uint32_t key);
    static uint32_t songCount() { return d.songCount; }
    // matrix nullptr : retour au reglage general ; tracks nullptr : toutes les pistes gardent leur canal.
    static Result saveSong(uint32_t key, const uint8_t* matrix, const uint8_t* tracks = nullptr);

    // Playlist du lecteur : morceaux coches (cles songKey, sans ordre impose).
    static uint32_t playlistCount() { return d.plCount; }
    static const uint32_t* playlist() { return d.playlist; }
    static Result savePlaylist(const uint32_t* keys, uint32_t n);

    // Nom de chaque bobine ("Bobine 3" par defaut). nullptr ou "" : nom par defaut.
    static const char* coilName(uint32_t coil);
    static Result saveCoilName(uint32_t coil, const char* name);

    // Registre de chaque bobine (Regs::TOUS, GRAVE, MEDIUM, AIGU) : voir Regs dans engine/Synth.h.
    // Range dans la place du nom de la bobine 8, qui n'existe pas (format 8 inchange).
    static uint32_t coilReg(uint32_t coil);
    static void coilRegs(uint8_t* out) { for (uint32_t c = 0; c < COIL_COUNT; c++) out[c] = (uint8_t) coilReg(c); }
    static Result saveCoilReg(uint32_t coil, uint32_t reg);

    // Palette de couleurs de l'ecran (indice ; l'interface borne).
    static uint32_t theme() { return d.theme; }
    static Result saveTheme(uint32_t t);

    // Bobines en service : 4 ou 6 (les autres ne peuvent pas etre armees).
    static uint32_t coilCount() { return d.coils == 4 ? 4 : COIL_COUNT; }
    static Result saveCoilCount(uint32_t n);

    // Enveloppes PERSO et enveloppe par defaut des bobines.
    static const EnvLib& envLib() { return d.tail.envLib; }
    static Result saveEnvLib(const EnvLib& l);

    // Clavier du tableau MIDI pro : bobine imposee a chaque note (voir KeyMap).
    static const KeyMap& keys() { return d.tail.keys; }
    static Result saveKeys(const KeyMap& k);

    // Mode (PARAMETRES) : 0 tableau MIDI simple, 1 tableau MIDI pro, 2 QCW (bobine 2 sur
    // deux sorties, voir engine/Qcw.h).
    static constexpr uint32_t DASH_SIMPLE = 0, DASH_PRO = 1, DASH_QCW = 2;
    static uint32_t dashboard() { return d.tail.midiPro <= DASH_QCW ? d.tail.midiPro : DASH_SIMPLE; }
    static bool midiPro() { return d.tail.midiPro == DASH_PRO; }
    static bool qcw() { return d.tail.midiPro == DASH_QCW; }
    static Result saveDashboard(uint32_t mode);

    // Cablage : sortie physique (0..5) de chaque bobine.
    static uint32_t output(uint32_t coil) { return d.tail.outputs[0] ? d.tail.outputs[coil < COIL_COUNT ? coil : 0] - 1u : coil; }
    static void outputs(uint8_t* out) { for (uint32_t c = 0; c < COIL_COUNT; c++) out[c] = (uint8_t) output(c); }
    static Result saveOutputs(const uint8_t* out);

    static const char* text(Result r);

private:
    struct Data
    {
        uint32_t    version;
        uint32_t    count;
        uint8_t     active[8];
        CoilProfile profiles[MAX_PROFILES];
        MidiConfig  midi;
        uint32_t    songCount;
        SongMap     songs[MAX_SONGS];
        uint32_t    plCount;            // format 6
        uint32_t    playlist[MAX_PLAYLIST];
        // Les 32 dernieres places de l'ancienne playlist (format 8 inchange : la version
        // stable 1.7 et les versions a 144 places relisent ces reglages ; elles ignorent cette zone).
        struct Tail
        {
            KeyMap  keys;       // places 128..143 (titres 129 a 144 des versions a 144 places)
            // Places 144..159, comme dans les versions a 144 places :
            EnvLib  envLib;
            uint8_t midiPro;    // 0 tableau MIDI simple, 1 pro, 2 QCW (la 1.8.170 et avant : 2 = simple)
            uint8_t outputs[COIL_COUNT]; // sortie de chaque bobine + 1 ; tout a 0 : bobine n sur sortie n
            uint8_t keysMark;   // KEYS_MARK : keys est le clavier (sinon, des titres d'une ancienne playlist)
        };
        union
        {
            uint32_t plTail[160 - MAX_PLAYLIST];
            Tail     tail;
        };
        char        coilNames[8][CoilProfile::NAME_LEN + 1]; // "" : nom par defaut
                                                     // [REGS_SLOT] : registres (REGS_MARK puis 1 octet par bobine)
        uint32_t    theme;              // format 7
        uint32_t    coils;              // format 8 : 4 ou 6 (place restante : 4 octets)
    };
    static constexpr uint32_t VERSION = 8;
    static constexpr uint32_t REGS_SLOT = 7;
    static constexpr char     REGS_MARK = 1; // jamais un nom (caracteres imprimables seulement)
    static constexpr uint8_t  KEYS_MARK = 0x4B;
    static bool migrate();
    static void defaults();
    static bool valid();
    static bool apply(uint32_t coil);
    static Result ready();
    static Result commit(const Data& previous, uint32_t coils);
    static Data d;
    static Data previous; // copie de secours pendant une ecriture (une seule)
};
