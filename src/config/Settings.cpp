#include "Settings.h"
#include <stdio.h>
#include "Store.h"
#include "../engine/Output.h"
#include "../safety/Safety.h"
#include <stddef.h>
#include <string.h>

Settings::Data Settings::d;
// Trop grande pour la pile ; l'interface n'ecrit qu'une chose a la fois.
Settings::Data Settings::previous;

void CoilProfile::setName(const char* n)
{
    memset(name, 0, sizeof(name));
    for (uint32_t i = 0; i < NAME_LEN && n[i]; i++)
    {
        name[i] = n[i];
    }
}

void CoilProfile::setDefault(const char* n)
{
    memset((void*) this, 0, sizeof(*this));
    setName(n);
    maxVoices    = 4;
    minOntimeUS  = 0;
    maxOntimeUS  = 50;
    minOfftimeUS = 100;
    maxDutyPerm  = 20;
    channels     = 0xffff;
}

const char* CoilProfile::problem() const
{
    if (!name[0] || name[NAME_LEN])
    {
        return "Missing name";
    }
    for (uint32_t i = 0; i < NAME_LEN && name[i]; i++)
    {
        if (name[i] < 32 || name[i] > 126 || name[i] == '"' || name[i] == '\\')
        {
            return "Invalid name";
        }
    }
    if (maxOntimeUS < MIN_ONTIME_US || maxOntimeUS > HARD_MAX_ONTIME_US) return "Invalid max ontime";
    if (minOntimeUS > maxOntimeUS)                                       return "Min ontime > max ontime";
    if (minOfftimeUS < HARD_MIN_OFFTIME_US || minOfftimeUS > MAX_OFF_US) return "Invalid min offtime";
    if (maxDutyPerm < 1 || maxDutyPerm > HARD_MAX_DUTY_PERM)             return "Invalid max duty";
    if (maxVoices < 1 || maxVoices > MAX_VOICES)                         return "Invalid max voices";
    if (maxOntimeUS > maxDutyPerm * 100u)                                return "Ontime too long for this duty";
    return nullptr;
}

CoilLimits CoilProfile::limits() const
{
    CoilLimits l;
    l.minOntimeUS  = minOntimeUS;
    l.maxOntimeUS  = maxOntimeUS;
    l.minOfftimeUS = minOfftimeUS;
    l.maxDutyPerm  = maxDutyPerm;
    l.maxVoices    = maxVoices;
    l.channels     = channels;
    return l.sanitized();
}

void Settings::defaults()
{
    memset((void*) &d, 0, sizeof(d));
    d.version = VERSION;
    d.count   = 1;
    d.profiles[0].setDefault("Careful");
    d.coils = COIL_COUNT;
    d.midi.setDefault();
}

bool Settings::valid()
{
    // Reglages ecrits par une version a 160 places de playlist : la fin de la
    // playlist est coupee, la zone redevient celle des enveloppes de bobine (vides).
    static_assert(sizeof(Data::Tail) == sizeof(Data::plTail), "enveloppes PERSO et clavier");
    static_assert(offsetof(Data::Tail, envLib) == 64, "enveloppes, mode et cablage aux places 144..159, comme avant");
    if (d.plCount > 144 && d.plCount <= 160)
    {
        d.plCount = MAX_PLAYLIST;
        memset(d.plTail, 0, sizeof(d.plTail));
    }
    else if (d.plCount > MAX_PLAYLIST && d.plCount <= 144)
    {
        // Version a 144 places : ses derniers titres coches tombent, la place va au clavier.
        d.plCount = MAX_PLAYLIST;
        d.tail.keysMark = 0;
    }
    if (d.tail.keysMark != KEYS_MARK || !d.tail.keys.ok())
    {
        // Jamais ecrit, ou titres d'une ancienne playlist : clavier vide.
        d.tail.keysMark = KEYS_MARK;
        memset(&d.tail.keys, 0, sizeof(d.tail.keys));
    }
    if (!d.tail.envLib.ok())
    {
        memset(&d.tail.envLib, 0, sizeof(d.tail.envLib));
    }
    if (d.tail.midiPro > DASH_QCW)
    {
        d.tail.midiPro = 0;
    }
    {
        // Cablage : tout a 0 (par defaut) ou une permutation de 1..6 ; sinon par defaut.
        uint32_t seen = 0;
        bool zero = true, bad = false;
        for (uint8_t o : d.tail.outputs)
        {
            zero &= o == 0;
            bad |= o < 1 || o > COIL_COUNT || ((seen >> o) & 1);
            seen |= 1u << (o & 31);
        }
        if (!zero && bad) memset(d.tail.outputs, 0, sizeof(d.tail.outputs));
    }
    if (d.version != VERSION || d.count < 1 || d.count > MAX_PROFILES)
    {
        return false;
    }
    for (uint32_t i = 0; i < d.count; i++)
    {
        if (d.profiles[i].problem())
        {
            return false;
        }
    }
    if (!d.midi.ok() || d.songCount > MAX_SONGS)
    {
        return false;
    }
    for (uint32_t i = 0; i < d.songCount; i++)
    {
        if (!d.songs[i].key)
        {
            return false;
        }
        for (uint32_t j = 0; j < i; j++)
        {
            if (d.songs[j].key == d.songs[i].key) return false;
        }
        for (uint8_t m : d.songs[i].matrix)
        {
            if (m >> COIL_COUNT) return false;
        }
        for (uint8_t t : d.songs[i].tracks)
        {
            if (t > SongMap::MUTE) return false;
        }
    }
    if (d.plCount > MAX_PLAYLIST)
    {
        return false;
    }
    for (const auto& n : d.coilNames)
    {
        if (n[CoilProfile::NAME_LEN]) return false; // toujours termine
    }
    if (d.theme >= 16 || (d.coils != 4 && d.coils != COIL_COUNT))
    {
        return false;
    }
    for (uint32_t i = 0; i < d.plCount; i++)
    {
        if (!d.playlist[i]) return false;
        for (uint32_t j = 0; j < i; j++)
        {
            if (d.playlist[j] == d.playlist[i]) return false;
        }
    }
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (d.active[c] >= d.count)
        {
            return false;
        }
    }
    return true;
}

// Formats precedents : etape 3 (profils) et etape 4 (profils + MIDI). Les profils
// n'avaient pas de canaux : tous autorises. Format 3 : tout sauf les morceaux.
bool Settings::migrate()
{
    // Format 7 : tout sauf le nombre de bobines (debut identique).
    memset((void*) &d, 0, sizeof(d));
    if (Store::read(&d, offsetof(Data, coils)) && d.version == 7)
    {
        d.version = VERSION;
        d.coils = COIL_COUNT;
        if (valid())
        {
            return true;
        }
    }
    // Format 6 : tout sauf la palette (debut identique).
    memset((void*) &d, 0, sizeof(d));
    if (Store::read(&d, offsetof(Data, theme)) && d.version == 6)
    {
        d.version = VERSION;
        d.theme = 0;
        d.coils = COIL_COUNT;
        if (valid())
        {
            return true;
        }
    }
    // Format 5 : tout sauf la playlist (debut identique).
    memset((void*) &d, 0, sizeof(d));
    if (Store::read(&d, offsetof(Data, plCount)) && d.version == 5)
    {
        d.version = VERSION;
        d.plCount = 0;
        d.coils = COIL_COUNT;
        if (valid())
        {
            return true;
        }
    }
    memset((void*) &d, 0, sizeof(d));
    if (Store::read(&d, offsetof(Data, songCount)) && d.version == 3)
    {
        d.version = VERSION;
        d.songCount = 0;
        d.coils = COIL_COUNT;
        if (valid())
        {
            return true;
        }
    }
    // Format 4 : morceaux sans pistes (96 au plus) ; les 64 premiers sont gardes.
    {
        struct Song4 { uint32_t key; uint8_t matrix[16]; };
        struct V4 { uint8_t head[offsetof(Data, songCount)]; uint32_t songCount; Song4 songs[96]; };
        static V4 v;
        memset((void*) &v, 0, sizeof(v));
        if (Store::read(&v, sizeof(v)))
        {
            memset((void*) &d, 0, sizeof(d));
            memcpy((void*) &d, v.head, sizeof(v.head));
            if (d.version == 4 && v.songCount <= 96)
            {
                d.version = VERSION;
                d.coils = COIL_COUNT;
                d.songCount = v.songCount < MAX_SONGS ? v.songCount : MAX_SONGS;
                for (uint32_t i = 0; i < d.songCount; i++)
                {
                    d.songs[i].key = v.songs[i].key;
                    memcpy(d.songs[i].matrix, v.songs[i].matrix, 16);
                }
                if (valid())
                {
                    return true;
                }
            }
        }
        memset((void*) &d, 0, sizeof(d));
    }
    struct OldProfile
    {
        char     name[CoilProfile::NAME_LEN + 1];
        uint8_t  maxVoices;
        uint16_t minOntimeUS, maxOntimeUS, minOfftimeUS, maxDutyPerm;
    };
    struct Old
    {
        uint32_t   version, count;
        uint8_t    active[8];
        OldProfile profiles[MAX_PROFILES];
        MidiConfig midi;
    };
    static_assert(sizeof(OldProfile) == 26 && offsetof(Old, midi) == 848 && sizeof(Old) == 916, "format enregistre");
    static Old o;
    memset((void*) &o, 0, sizeof(o));
    if (Store::read(&o, offsetof(Old, midi)) && o.version == 1)
    {
        o.midi.setDefault();
    }
    else if (!(Store::read(&o, sizeof(o)) && o.version == 2))
    {
        return false;
    }
    if (o.count < 1 || o.count > MAX_PROFILES)
    {
        return false;
    }
    memset((void*) &d, 0, sizeof(d));
    d.version = VERSION;
    d.coils   = COIL_COUNT;
    d.count   = o.count;
    d.midi    = o.midi;
    memcpy(d.active, o.active, sizeof(d.active));
    for (uint32_t i = 0; i < o.count; i++)
    {
        const OldProfile& a = o.profiles[i];
        CoilProfile& b = d.profiles[i];
        memcpy(b.name, a.name, sizeof(b.name));
        b.maxVoices    = a.maxVoices;
        b.minOntimeUS  = a.minOntimeUS;
        b.maxOntimeUS  = a.maxOntimeUS;
        b.minOfftimeUS = a.minOfftimeUS;
        b.maxDutyPerm  = a.maxDutyPerm;
        b.channels     = 0xffff;
    }
    return valid();
}

bool Settings::init()
{
    static_assert(sizeof(Data) <= Store::MAX_SIZE, "reglages trop grands");
    static_assert(COIL_COUNT <= sizeof(Data::active), "");
    bool ok = Store::init() && Store::read(&d, sizeof(d)) && valid();
    if (!ok && Store::ready())
    {
        ok = migrate();
    }
    if (!ok)
    {
        defaults();
    }
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        apply(c);
    }
    return ok;
}

bool Settings::apply(uint32_t coil)
{
    return Output::all[coil].configure(d.profiles[d.active[coil]].limits());
}

uint32_t Settings::users(uint32_t profile)
{
    uint32_t m = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (d.active[c] == profile)
        {
            m |= 1u << c;
        }
    }
    return m;
}

Settings::Result Settings::ready()
{
    if (Safety::armedMask())
    {
        return Result::ARMED;
    }
    // Une sequence coupee se termine encore pendant quelques ms.
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (!Output::all[c].idle())
        {
            return Result::BUSY;
        }
    }
    return Result::OK;
}

// Enregistre puis applique. En cas d'echec, rien n'a change.
Settings::Result Settings::commit(const Data& previous, uint32_t coils)
{
    if (!Store::update(&d, sizeof(d)))
    {
        d = previous;
        return Result::FLASH;
    }
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if ((coils >> c) & 1)
        {
            apply(c);
        }
    }
    return Result::OK;
}

Settings::Result Settings::save(int index, const CoilProfile& p, int* newIndex)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (p.problem())
    {
        return Result::INVALID;
    }
    if (index < 0 && d.count >= MAX_PROFILES)
    {
        return Result::FULL;
    }
    if (index >= (int) d.count)
    {
        return Result::INVALID;
    }
    previous = d;
    uint32_t i = index < 0 ? d.count++ : (uint32_t) index;
    d.profiles[i] = p;
    if (newIndex)
    {
        *newIndex = (int) i;
    }
    return commit(previous, users(i));
}

Settings::Result Settings::remove(uint32_t index)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (index >= d.count || d.count <= 1)
    {
        return Result::INVALID;
    }
    if (users(index))
    {
        return Result::IN_USE;
    }
    previous = d;
    for (uint32_t i = index; i + 1 < d.count; i++)
    {
        d.profiles[i] = d.profiles[i + 1];
    }
    d.count--;
    memset((void*) &d.profiles[d.count], 0, sizeof(CoilProfile));
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (d.active[c] > index)
        {
            d.active[c]--;
        }
    }
    return commit(previous, 0);
}

Settings::Result Settings::select(uint32_t coil, uint32_t index)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (coil >= COIL_COUNT || index >= d.count)
    {
        return Result::INVALID;
    }
    previous = d;
    d.active[coil] = (uint8_t) index;
    return commit(previous, 1u << coil);
}

Settings::Result Settings::saveForCoil(uint32_t coil, const CoilProfile& p)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (coil >= COIL_COUNT || p.problem())
    {
        return Result::INVALID;
    }
    const uint32_t at = d.active[coil];
    const bool shared = users(at) != (1u << coil);
    if (shared && d.count >= MAX_PROFILES)
    {
        return Result::FULL;
    }
    previous = d;
    uint32_t i = shared ? d.count++ : at;
    d.profiles[i] = p;
    if (shared && !strcmp(p.name, previous.profiles[at].name))
    {
        char n[CoilProfile::NAME_LEN + 1] = "Coil 1";
        n[5] = (char) ('1' + coil);
        d.profiles[i].setName(n);
    }
    d.active[coil] = (uint8_t) i;
    return commit(previous, 1u << coil);
}

Settings::Result Settings::saveMidi(const MidiConfig& m)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (!m.ok())
    {
        return Result::INVALID;
    }
    previous = d;
    d.midi = m;
    return commit(previous, 0);
}

uint32_t Settings::songKey(const char* name)
{
    uint32_t h = 2166136261u;
    for (; *name; name++)
    {
        h = (h ^ (uint8_t) *name) * 16777619u;
    }
    return h ? h : 1;
}

const SongMap* Settings::song(uint32_t key)
{
    for (uint32_t i = 0; i < d.songCount; i++)
    {
        if (d.songs[i].key == key) return &d.songs[i];
    }
    return nullptr;
}

uint32_t Settings::coilReg(uint32_t coil)
{
    const char* r = d.coilNames[REGS_SLOT];
    if (coil >= COIL_COUNT || r[0] != REGS_MARK || (uint8_t) r[1 + coil] > Regs::AIGU)
    {
        return Regs::TOUS;
    }
    return (uint8_t) r[1 + coil];
}

Settings::Result Settings::saveCoilReg(uint32_t coil, uint32_t reg)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (coil >= COIL_COUNT || reg > Regs::AIGU)
    {
        return Result::INVALID;
    }
    previous = d;
    char* s = d.coilNames[REGS_SLOT];
    if (s[0] != REGS_MARK)
    {
        memset(s, 0, sizeof(d.coilNames[REGS_SLOT]));
        s[0] = REGS_MARK;
    }
    s[1 + coil] = (char) reg;
    return commit(previous, 0);
}

const char* Settings::coilName(uint32_t coil)
{
    static char def[8][12];
    coil = coil < COIL_COUNT ? coil : 0;
    if (d.coilNames[coil][0])
    {
        return d.coilNames[coil];
    }
    snprintf(def[coil], sizeof(def[coil]), "Coil %lu", (unsigned long) coil + 1);
    return def[coil];
}

Settings::Result Settings::saveCoilName(uint32_t coil, const char* name)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (coil >= COIL_COUNT || (name && strlen(name) > CoilProfile::NAME_LEN))
    {
        return Result::INVALID;
    }
    for (const char* c = name; c && *c; c++)
    {
        if ((uint8_t) *c < 32 || *c == '"' || *c == '\\') return Result::INVALID;
    }
    char def[12];
    snprintf(def, sizeof(def), "Coil %lu", (unsigned long) coil + 1);
    previous = d;
    memset(d.coilNames[coil], 0, sizeof(d.coilNames[coil]));
    if (name && name[0] && strcmp(name, def))
    {
        memcpy(d.coilNames[coil], name, strlen(name));
    }
    return commit(previous, 0);
}

Settings::Result Settings::saveCoilCount(uint32_t n)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (n != 4 && n != COIL_COUNT)
    {
        return Result::INVALID;
    }
    previous = d;
    d.coils = n;
    return commit(previous, 0);
}

Settings::Result Settings::saveEnvLib(const EnvLib& l)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (!l.ok())
    {
        return Result::INVALID;
    }
    previous = d;
    d.tail.envLib = l;
    return commit(previous, 0);
}

Settings::Result Settings::saveKeys(const KeyMap& k)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (!k.ok())
    {
        return Result::INVALID;
    }
    previous = d;
    d.tail.keysMark = KEYS_MARK;
    d.tail.keys = k;
    return commit(previous, 0);
}

Settings::Result Settings::saveOutputs(const uint8_t* out)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    uint32_t seen = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (out[c] >= COIL_COUNT || ((seen >> out[c]) & 1)) return Result::INVALID;
        seen |= 1u << out[c];
    }
    previous = d;
    for (uint32_t c = 0; c < COIL_COUNT; c++) d.tail.outputs[c] = (uint8_t) (out[c] + 1);
    return commit(previous, 0);
}

Settings::Result Settings::saveDashboard(uint32_t mode)
{
    if (mode > DASH_QCW)
    {
        return Result::INVALID;
    }
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    previous = d;
    d.tail.midiPro = (uint8_t) mode;
    return commit(previous, 0);
}

Settings::Result Settings::saveTheme(uint32_t t)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (t >= 16)
    {
        return Result::INVALID;
    }
    previous = d;
    d.theme = t;
    return commit(previous, 0);
}

Settings::Result Settings::savePlaylist(const uint32_t* keys, uint32_t n)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (n > MAX_PLAYLIST)
    {
        return Result::INVALID;
    }
    for (uint32_t i = 0; i < n; i++)
    {
        if (!keys[i]) return Result::INVALID;
        for (uint32_t j = 0; j < i; j++)
        {
            if (keys[j] == keys[i]) return Result::INVALID;
        }
    }
    previous = d;
    d.plCount = n;
    memset(d.playlist, 0, sizeof(d.playlist));
    memcpy(d.playlist, keys, n * sizeof(uint32_t));
    return commit(previous, 0);
}

Settings::Result Settings::saveSong(uint32_t key, const uint8_t* matrix, const uint8_t* tracks)
{
    Result r = ready();
    if (r != Result::OK)
    {
        return r;
    }
    if (!key)
    {
        return Result::INVALID;
    }
    for (uint32_t c = 0; matrix && c < 16; c++)
    {
        if (matrix[c] >> COIL_COUNT) return Result::INVALID;
    }
    for (uint32_t t = 0; tracks && t < SongMap::TRACKS; t++)
    {
        if (tracks[t] > SongMap::MUTE) return Result::INVALID;
    }
    previous = d;
    uint32_t i = 0;
    while (i < d.songCount && d.songs[i].key != key) i++;
    if (!matrix)
    {
        if (i == d.songCount)
        {
            return Result::OK; // deja au reglage general
        }
        d.songs[i] = d.songs[--d.songCount];
        memset((void*) &d.songs[d.songCount], 0, sizeof(SongMap));
    }
    else
    {
        if (i == d.songCount)
        {
            if (d.songCount >= MAX_SONGS) return Result::SONGS_FULL;
            d.songCount++;
        }
        d.songs[i].key = key;
        memcpy(d.songs[i].matrix, matrix, 16);
        if (tracks) memcpy(d.songs[i].tracks, tracks, SongMap::TRACKS);
        else memset(d.songs[i].tracks, 0, SongMap::TRACKS);
    }
    return commit(previous, 0);
}

const char* Settings::text(Result r)
{
    switch (r)
    {
        case Result::OK:      return "Saved";
        case Result::ARMED:   return "Disarm all coils";
        case Result::BUSY:    return "Try again";
        case Result::IN_USE:  return "Profile used by a coil";
        case Result::FULL:    return "32 profiles: list full";
        case Result::INVALID: return "Invalid value";
        case Result::SONGS_FULL: return "64 song settings: list full";
        default:              return "Saving failed";
    }
}
