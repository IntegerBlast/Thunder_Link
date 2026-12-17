/*
 * Synthese MIDI : voix, enveloppes, percussions -> impulsions par bobine.
 * Coeur 1 uniquement, sans dependance materielle.
 */

#pragma once

#include <stdint.h>
#include "../Config.h"
#include "Limiter.h"
#include "MidiParser.h"

struct Envelope
{
    uint16_t attackMS, decayMS;
    uint8_t  sustainPct;
    // Part de note neutre (0 a 100 %) : Amount = 100 - neutralPct. 0 = enveloppe entiere.
    // Occupe l'ancien octet haut du maintien (toujours 0 avant) : reglages anciens = Amount 100 %.
    uint8_t  neutralPct;
    uint16_t releaseMS;
    static constexpr uint32_t MAX_ATTACK = 5000, MAX_DECAY = 10000, MAX_RELEASE = 5000;
    bool ok() const { return attackMS <= MAX_ATTACK && decayMS <= MAX_DECAY && sustainPct <= 100 && neutralPct <= 100 && releaseMS <= MAX_RELEASE; }
    uint32_t amountPct() const { return 100u - neutralPct; }
    // Niveau de sortie (0..1) : touche tenue = neutre + enveloppe ; relachee = la part filtree seule.
    float shape(float level, bool released) const
    {
        const float a = (100 - neutralPct) / 100.0f;
        return released ? a * level : (1 - a) + a * level;
    }
};
static_assert(sizeof(Envelope) == 8, "format enregistre des enveloppes");

struct MidiConfig
{
    static constexpr uint32_t ENVELOPES = 6;
    static constexpr uint8_t  ENV_AUTO  = 0; // selon le numero de programme General MIDI
    Envelope env[ENVELOPES];
    uint8_t  matrix[16];  // canal -> bits des bobines
    uint8_t  envMode;     // 0 : auto, 1..ENVELOPES : toujours celle-ci
    uint8_t  reserved;

    void setDefault();
    bool ok() const;
    static const char* envName(uint32_t i);
};

// Registre de chaque bobine : quand un canal va a plusieurs bobines et que l'une d'elles a un
// registre, chaque note va a UNE bobine de son registre (grave, medium, aigu) au lieu de toutes.
// Frontieres : de la note la plus grave a la plus aigue du morceau (lecteur), coupe en parts
// egales, une par registre present parmi les bobines du canal.
// Mot de 32 bits (passe d'un coeur a l'autre d'un coup) :
//   bits 0..11  : registre des bobines, 2 bits chacune (0 tous, 1 grave, 2 medium, 3 aigu)
//   bits 12..18 : note la plus grave du morceau, bits 19..25 : la plus aigue (les deux a 0 : MIDI en direct)
namespace Regs
{
    static constexpr uint32_t TOUS = 0, GRAVE = 1, MEDIUM = 2, AIGU = 3;
    static constexpr uint32_t COIL_BITS = (1u << (2 * COIL_COUNT)) - 1;
    inline uint32_t of(uint32_t word, uint32_t coil) { return (word >> (2 * coil)) & 3; }
    inline uint32_t with(uint32_t word, uint32_t coil, uint32_t r) { return (word & ~(3u << (2 * coil))) | ((r & 3) << (2 * coil)); }
    inline uint32_t range(uint32_t word, uint32_t lo, uint32_t hi) { return (word & COIL_BITS) | ((lo & 127) << 12) | ((hi & 127) << 19); }
    inline uint32_t lo(uint32_t word) { return (word >> 12) & 127; }
    inline uint32_t hi(uint32_t word) { return (word >> 19) & 127; }
}

// Clavier du tableau MIDI pro : bobine imposee a chaque note, 4 bits par note (64 octets).
// 0 : repartition habituelle (canaux, registres) ; k (1..COIL_COUNT) : la note va a la bobine k
// seule, quelles que soient les bobines de son canal. Ni le canal 10 (percussions) ni un canal
// coupe (aucune bobine) ne sont concernes ; le profil de la bobine filtre toujours ses canaux.
struct KeyMap
{
    static constexpr uint32_t NOTES = 128;
    uint8_t nib[NOTES / 2];
    uint32_t coil(uint32_t note) const { return note < NOTES ? (nib[note >> 1] >> ((note & 1) * 4)) & 15 : 0; }
    void set(uint32_t note, uint32_t c)
    {
        if (note >= NOTES || c > COIL_COUNT) return;
        const uint32_t s = (note & 1) * 4;
        nib[note >> 1] = (uint8_t) ((nib[note >> 1] & ~(15u << s)) | (c << s));
    }
    uint32_t count() const { uint32_t n = 0; for (uint32_t k = 0; k < NOTES; k++) n += coil(k) != 0; return n; }
    bool ok() const { for (uint32_t k = 0; k < NOTES; k++) if (coil(k) > COIL_COUNT) return false; return true; }
};
static_assert(sizeof(KeyMap) == 64, "format enregistre du clavier");

// Enveloppes personnelles des bobines : bit c de mask => la bobine c joue ses notes
// (hors percussions) avec env[c] au lieu de l'enveloppe systeme.
struct CoilEnvs
{
    uint32_t mask;
    Envelope env[COIL_COUNT];
    bool ok() const
    {
        if (mask >> COIL_COUNT) return false;
        for (const Envelope& e : env)
        {
            if (!e.ok()) return false;
        }
        return true;
    }
};

// Enveloppes enregistrees par l'utilisateur (PERSO 1..6) et enveloppe par defaut de
// chaque bobine. 56 octets, dans la fin de l'ancienne playlist.
struct EnvLib
{
    static constexpr uint32_t USER  = 6;
    static constexpr uint8_t  MAGIC = 0xE7;
    uint8_t  use[COIL_COUNT]; // 0 : enveloppe systeme ; k : PERSO k
    uint8_t  used;            // bit k-1 : PERSO k existe
    uint8_t  magic;           // MAGIC ; zone toute a zero : vide
    Envelope user[USER];
    bool ok() const;
};

class Synth
{
public:
    static constexpr uint32_t VOICES      = 32;
    static constexpr uint32_t DRUM_CHAN   = 9; // canal 10
    static constexpr int64_t  SLICE_US    = 1000;
    // Securite : une note sans fin (cable arrache) s'eteint seule.
    static constexpr int64_t  MAX_NOTE_US = 20000000;
    static constexpr int64_t  SENSING_US  = 400000;
    static constexpr float    MAX_FREQ    = 4200.0f;
    // Marge sous le duty strict de Output (fenetre de 105 ms).
    static constexpr float    DUTY_MARGIN = 0.88f;
    static constexpr uint32_t MAX_PULSES  = 96;

    struct Pulse1 { int64_t startUS; uint32_t ontimeUS; };

    void reset();
    void allOff();     // immediat
    void releaseAll(); // relachement normal
    void message(const MidiParser::Message& m);
    void configure(const MidiConfig& c) { cfg = c; }
    void setRegs(uint32_t word) { regs = word; } // voir Regs
    void setArmed(uint32_t mask) { armed = mask; } // la repartition par registre ne choisit que des bobines armees
    void setKeys(const KeyMap& k) { keys = k; }    // notes imposees (voir KeyMap)
    void setCoilEnvs(const CoilEnvs& c) { ce = c; }

    // Fait avancer les voix d'une tranche de 1 ms commencant a t0.
    void advance(int64_t t0);
    // Impulsions de cette tranche pour une bobine, triees.
    uint32_t pulses(uint32_t coil, const CoilLimits& l, float noteOntimeUS, float fade, Pulse1* out);

    uint32_t activeVoices() const;
    uint32_t activeChannels() const; // bit c : une note sonne sur le canal c
    volatile uint32_t noteCount[16] = {}; // activite, pour l'ecran
    // Trois notes les plus recentes de chaque bobine, un octet chacune :
    // 0xff = aucune, bit 7 = percussion.
    static constexpr uint32_t NO_NOTES = 0xffffff;
    volatile uint32_t coilNotes[COIL_COUNT] = {NO_NOTES, NO_NOTES, NO_NOTES, NO_NOTES, NO_NOTES, NO_NOTES};
    // Frequence (Hz, pitch bend compris) de la note la plus recente de chaque bobine ; 0 : rien.
    volatile uint32_t coilHz[COIL_COUNT] = {};
    void silent(uint32_t coil) { coilNotes[coil] = NO_NOTES; coilHz[coil] = 0; }
    // Bobine desarmee : notes qu'elle jouerait, pour l'affichage seulement (aucune impulsion).
    void notesOnly(uint32_t coil, const CoilLimits& l);

private:
    enum Kind : uint8_t { TONE, SWEEP, NOISE };
    enum Stage : uint8_t { OFF, ATTACK, DECAY, SUSTAIN, RELEASE };
    struct Voice
    {
        Stage   stage = OFF;
        Kind    kind = TONE;
        uint8_t chan = 0, note = 0;
        bool    held = false;   // relachee, tenue par la pedale
        uint8_t env = 0;
        Stage   es = OFF;               // enveloppe systeme
        Stage   cs[COIL_COUNT] = {};    // enveloppes personnelles des bobines
        uint8_t coils = 0xff;           // bobines choisies par registre (0xff : toutes celles du canal)
        bool    pinned = false;         // note imposee (KeyMap) : coils est la bobine, hors canaux
        float   cl[COIL_COUNT] = {};
        float   ca[COIL_COUNT] = {};
        float   vel = 0, level = 0, amp = 0, freq = 0;
        float   f0 = 0, f1 = 0, lifeMS = 0;
        int64_t startUS = 0, nextUS = 0;
        uint32_t order = 0;
        // Impulsions de la tranche en cours (communes a toutes les bobines)
        uint8_t n = 0;
        int64_t at[5];
    };
    struct Channel
    {
        float   volume = 100 / 127.0f, expression = 1, bend = 0, bendRange = 2, modulation = 0;
        uint8_t program = 0;
        bool    sustain = false;
        uint8_t rpnMSB = 127, rpnLSB = 127;
    };

    void noteOn(uint8_t ch, uint8_t note, uint8_t vel);
    void noteOff(uint8_t ch, uint8_t note);
    void release(Voice& v);
    void control(uint8_t ch, uint8_t cc, uint8_t val);
    Voice& allocate();
    const Envelope& envelope(const Voice& v) const { return cfg.env[v.env < MidiConfig::ENVELOPES ? v.env : 0]; }
    float ampFor(const Voice& x, uint32_t coil) const { return (ce.mask >> coil) & 1 ? x.ca[coil] : x.amp; }
    // Avance une enveloppe d'une tranche ; forme (Amount compris), 0 et st = OFF une fois finie.
    // keep : touche tenue, l'enveloppe ne finit pas au maintien nul (un fader remonte la rend audible).
    static float stepEnv(const Envelope& e, Stage& st, float& lv, float dt, bool keep = false);
    uint8_t pickEnvelope(uint8_t program) const;
    uint8_t route(uint8_t ch, uint8_t note, bool& pinned); // bobines de cette note (voir Regs, KeyMap)
    // Bobines qui jouent une voix : celles de son canal choisies par registre, ou la bobine imposee.
    uint32_t coilsOf(const Voice& x) const { return x.pinned ? (cfg.matrix[x.chan] ? x.coils : 0u) : cfg.matrix[x.chan] & x.coils; }
    uint32_t rnd(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }

    MidiConfig cfg;
    CoilEnvs   ce = {};
    Voice    v[VOICES];
    Channel  ch[16];
    uint32_t order = 0, seed = 12345;
    uint32_t regs = 0, armed = 0;             // voir Regs ; bobines armees
    KeyMap   keys = {};                       // notes imposees
    uint8_t  liveLo = 127, liveHi = 0;        // MIDI en direct : notes entendues depuis reset()
    uint16_t used[COIL_COUNT] = {};           // notes donnees a chaque bobine (partage a egalite)
};
