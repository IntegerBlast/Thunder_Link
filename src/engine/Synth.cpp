#include "Synth.h"
#include <math.h>
#include <string.h>

void MidiConfig::setDefault()
{
    static const Envelope E[ENVELOPES] = {
        {5, 0, 100, 0, 20},       // ORGUE
        {3, 2500, 0, 0, 150},     // PIANO
        {600, 500, 80, 0, 600},   // PAD
        {2, 180, 0, 0, 40},       // STACCATO
        {4, 900, 35, 0, 80},      // BASSE
        {40, 200, 85, 0, 250},    // LEGATO
    };
    memset((void*) this, 0, sizeof(*this));
    memcpy(env, E, sizeof(env));
    memset(matrix, (1 << COIL_COUNT) - 1, sizeof(matrix));
}

bool MidiConfig::ok() const
{
    for (const Envelope& e : env)
    {
        if (!e.ok()) return false;
    }
    for (uint8_t m : matrix)
    {
        if (m >> COIL_COUNT) return false;
    }
    return envMode <= ENVELOPES;
}

bool EnvLib::ok() const
{
    if (magic != MAGIC)
    {
        // Zone vide (ou ancienne disposition 1.8.130) : seule la zone toute a zero est acceptee.
        static const EnvLib EMPTY = {};
        return !memcmp(this, &EMPTY, sizeof(EMPTY));
    }
    if (used >> USER)
    {
        return false;
    }
    for (uint8_t u : use)
    {
        if (u > USER || (u && !((used >> (u - 1)) & 1))) return false;
    }
    for (const Envelope& e : user)
    {
        if (!e.ok()) return false;
    }
    return true;
}

const char* MidiConfig::envName(uint32_t i)
{
    static const char* const N[] = {"ORGAN", "PIANO", "PAD", "STACCATO", "BASS", "LEGATO"};
    return i < ENVELOPES ? N[i] : "?";
}

void Synth::reset()
{
    allOff();
    liveLo = 127;
    liveHi = 0;
    for (Channel& c : ch)
    {
        c = Channel();
    }
}

void Synth::allOff()
{
    for (Voice& x : v)
    {
        x.stage = OFF;
        x.n = 0;
    }
}

void Synth::releaseAll()
{
    for (Channel& c : ch)
    {
        c.sustain = false;
    }
    for (Voice& x : v)
    {
        if (x.stage != OFF) release(x);
    }
}

uint32_t Synth::activeVoices() const
{
    uint32_t n = 0;
    for (const Voice& x : v)
    {
        n += x.stage != OFF;
    }
    return n;
}

uint32_t Synth::activeChannels() const
{
    uint32_t m = 0;
    for (const Voice& x : v)
    {
        if (x.stage != OFF) m |= 1u << (x.chan & 15);
    }
    return m;
}

uint8_t Synth::pickEnvelope(uint8_t p) const
{
    if (cfg.envMode)
    {
        return cfg.envMode - 1;
    }
    if (p < 8)              return 1; // pianos
    if (p < 16)             return 3; // percussions accordees
    if (p < 24)             return 0; // orgues
    if (p < 32)             return 1; // guitares
    if (p < 40)             return 4; // basses
    if (p < 56)             return 2; // cordes, choeurs
    if (p < 80)             return 5; // cuivres, vents
    if (p < 88)             return 0; // leads
    if (p < 104)            return 2; // nappes, effets
    return 1;
}

void Synth::release(Voice& x)
{
    x.held  = false;
    // Les percussions finissent seules.
    if (x.kind == TONE && x.stage != RELEASE)
    {
        x.stage = RELEASE;
        if (x.es != OFF) x.es = RELEASE;
        for (Stage& s : x.cs)
        {
            if (s != OFF) s = RELEASE;
        }
    }
}

Synth::Voice& Synth::allocate()
{
    Voice* best = nullptr;
    for (Voice& x : v)
    {
        if (x.stage == OFF) return x;
        // Sinon : la plus ancienne, en preferant celles deja relachees.
        if (!best)
        {
            best = &x;
            continue;
        }
        bool xr = x.stage == RELEASE, br = best->stage == RELEASE;
        if ((xr && !br) || (xr == br && (int32_t) (x.order - best->order) < 0))
        {
            best = &x;
        }
    }
    return *best;
}

// Bobines d'une note quand son canal va a plusieurs bobines dont une au moins a un registre :
// la note va a une bobine de son registre (ou du registre le plus proche, ou une bobine TOUS),
// la moins occupee, puis celle qui a le moins joue. Sinon 0xff : toutes les bobines du canal.
uint8_t Synth::route(uint8_t c, uint8_t note, bool& pinned)
{
    // Note imposee sur le clavier du tableau pro : sa bobine, armee ou non (desarmee : silence).
    pinned = false;
    if (c != DRUM_CHAN && cfg.matrix[c])
    {
        if (const uint32_t k = keys.coil(note))
        {
            pinned = true;
            return (uint8_t) (1u << (k - 1));
        }
    }
    // Bobines du canal qui jouent vraiment (armees) ; aucune armee : toutes (rien ne sonne de toute facon).
    const uint32_t base = (cfg.matrix[c] & armed) ? (cfg.matrix[c] & armed) : cfg.matrix[c];
    if (c == DRUM_CHAN || !(base & (base - 1)))
    {
        return 0xff; // percussions, ou 0 / 1 bobine
    }
    bool has[4] = {};
    for (uint32_t k = 0; k < COIL_COUNT; k++)
    {
        if ((base >> k) & 1) has[Regs::of(regs, k)] = true;
    }
    if (!has[Regs::GRAVE] && !has[Regs::MEDIUM] && !has[Regs::AIGU])
    {
        return 0xff;
    }
    // Etendue : celle du morceau (lecteur), sinon les notes entendues en direct (au moins 2 octaves),
    // sinon C2..B5.
    int lo = (int) Regs::lo(regs), hi = (int) Regs::hi(regs);
    if (hi <= lo)
    {
        lo = liveHi >= liveLo + 24 ? liveLo : 36;
        hi = liveHi >= liveLo + 24 ? liveHi : 83;
    }
    const int span = hi - lo + 1;
    auto cut = [&](int num, int den) { return lo + (2 * span * num + den) / (2 * den); }; // arrondi
    int low, high;
    if (has[Regs::MEDIUM])
    {
        const int parts = (has[Regs::GRAVE] ? 1 : 0) + 1 + (has[Regs::AIGU] ? 1 : 0);
        low  = has[Regs::GRAVE] ? cut(1, parts) : lo;
        high = has[Regs::AIGU] ? cut(parts - 1, parts) : hi + 1;
    }
    else
    {
        const int split = cut(1, 2);
        low  = split - 1;
        high = split + 1;
    }
    const int band = note < low ? 0 : (note >= high ? 2 : 1);
    uint8_t busy[COIL_COUNT] = {};
    for (const Voice& x : v)
    {
        if (x.stage == OFF || x.stage == RELEASE || x.chan == DRUM_CHAN) continue;
        const uint32_t m = coilsOf(x);
        for (uint32_t k = 0; k < COIL_COUNT; k++) busy[k] += (m >> k) & 1;
    }
    int best = -1, bd = 0, bb = 0, bu = 0;
    for (uint32_t k = 0; k < COIL_COUNT; k++)
    {
        if (!((base >> k) & 1)) continue;
        const int r = (int) Regs::of(regs, k);
        const int d = r == (int) Regs::TOUS ? 0 : (r - 1 > band ? r - 1 - band : band - (r - 1));
        if (best < 0 || d < bd || (d == bd && (busy[k] < bb || (busy[k] == bb && used[k] < bu))))
        {
            best = (int) k; bd = d; bb = busy[k]; bu = used[k];
        }
    }
    if (++used[best] == 0xffff)
    {
        for (uint16_t& u : used) u /= 2;
    }
    return (uint8_t) (1u << best);
}

void Synth::noteOn(uint8_t c, uint8_t note, uint8_t vel)
{
    noteCount[c] = noteCount[c] + 1;
    if (c != DRUM_CHAN)
    {
        if (note < liveLo) liveLo = note;
        if (note > liveHi) liveHi = note;
    }
    bool pinned = false;
    const uint8_t coils = route(c, note, pinned);
    Voice* p = nullptr;
    for (Voice& x : v)
    {
        if (x.stage != OFF && x.chan == c && x.note == note)
        {
            p = &x;
            break;
        }
    }
    bool fresh = !p;
    if (!p)
    {
        p = &allocate();
        fresh = true;
    }
    Voice& x = *p;
    if (fresh)
    {
        x = Voice();
    }
    x.stage   = ATTACK;
    x.es      = ATTACK;
    for (Stage& s : x.cs) s = ATTACK;
    x.held    = false;
    x.chan    = c;
    x.note    = note;
    x.vel     = vel / 127.0f;
    x.env     = pickEnvelope(ch[c].program);
    x.startUS = 0; // fixe a la premiere tranche
    x.order   = ++order;
    x.kind    = TONE;
    x.coils   = coils;
    x.pinned  = pinned;
    if (c == DRUM_CHAN)
    {
        x.level = 1;
        x.nextUS = 0;
        switch (note)
        {
            case 35: case 36:
                x.kind = SWEEP; x.f0 = 160; x.f1 = 45; x.lifeMS = 110; break;
            case 41: case 43: case 45: case 47: case 48: case 50:
                x.kind = SWEEP; x.f0 = 120.0f + (note - 41) * 22; x.f1 = x.f0 * 0.5f; x.lifeMS = 180; break;
            case 38: case 39: case 40:
                x.kind = NOISE; x.f0 = 150; x.f1 = 420; x.lifeMS = 130; break;
            case 42: case 44:
                x.kind = NOISE; x.f0 = 450; x.f1 = 900; x.lifeMS = 35; break;
            case 46: case 49: case 51: case 52: case 53: case 55: case 57: case 59:
                x.kind = NOISE; x.f0 = 400; x.f1 = 900; x.lifeMS = 260; break;
            default:
                x.kind = NOISE; x.f0 = 250; x.f1 = 600; x.lifeMS = 70; break;
        }
    }
}

void Synth::noteOff(uint8_t c, uint8_t note)
{
    for (Voice& x : v)
    {
        if (x.stage != OFF && x.stage != RELEASE && x.chan == c && x.note == note)
        {
            if (ch[c].sustain)
            {
                x.held = true;
            }
            else
            {
                release(x);
            }
        }
    }
}

void Synth::control(uint8_t c, uint8_t cc, uint8_t val)
{
    Channel& k = ch[c];
    switch (cc)
    {
        case 1:   k.modulation = val / 127.0f; break;
        case 7:   k.volume = val / 127.0f; break;
        case 11:  k.expression = val / 127.0f; break;
        case 6:
            if (k.rpnMSB == 0 && k.rpnLSB == 0) k.bendRange = val > 24 ? 24 : val;
            break;
        case 98: case 99: k.rpnMSB = k.rpnLSB = 127; break;
        case 100: k.rpnLSB = val; break;
        case 101: k.rpnMSB = val; break;
        case 64:
            k.sustain = val >= 64;
            if (!k.sustain)
            {
                for (Voice& x : v)
                {
                    if (x.stage != OFF && x.held && x.chan == c) release(x);
                }
            }
            break;
        case 120: // tous sons coupes
            for (Voice& x : v)
            {
                if (x.chan == c)
                {
                    x.stage = OFF;
                    x.n = 0;
                }
            }
            break;
        case 121: // controleurs par defaut
        {
            uint8_t p = k.program;
            float vol = k.volume;
            k = Channel();
            k.program = p;
            k.volume  = vol;
            for (Voice& x : v)
            {
                if (x.stage != OFF && x.held && x.chan == c) release(x);
            }
            break;
        }
        case 123: case 124: case 125: case 126: case 127:
            for (Voice& x : v)
            {
                if (x.stage != OFF && x.chan == c) release(x);
            }
            break;
        default: break;
    }
}

void Synth::message(const MidiParser::Message& m)
{
    uint8_t c = m.status & 15;
    switch (m.status & 0xf0)
    {
        case 0x80: noteOff(c, m.d1); break;
        case 0x90: m.d2 ? noteOn(c, m.d1, m.d2) : noteOff(c, m.d1); break;
        case 0xb0: control(c, m.d1, m.d2); break;
        case 0xc0: ch[c].program = m.d1; break;
        case 0xe0: ch[c].bend = ((m.d2 << 7 | m.d1) - 8192) / 8192.0f; break;
        default: break;
    }
}

void Synth::advance(int64_t t0)
{
    const float dt = SLICE_US / 1000.0f; // ms
    const float lfo = sinf(6.2831853f * 5.0f * (float) (t0 % 1000000) / 1e6f);
    for (Voice& x : v)
    {
        x.n = 0;
        if (x.stage == OFF)
        {
            continue;
        }
        if (!x.startUS)
        {
            x.startUS = t0;
            if (x.nextUS < t0) x.nextUS = t0;
        }
        const float age = (t0 - x.startUS) / 1000.0f;
        const Channel& k = ch[x.chan];

        float shape;
        if (x.kind == TONE)
        {
            if (t0 - x.startUS > MAX_NOTE_US)
            {
                release(x);
            }
            const float gain = x.vel * k.volume * k.expression;
            shape = stepEnv(envelope(x), x.es, x.level, dt);
            bool alive = x.es != OFF;
            // Bobines a enveloppe personnelle qui recoivent ce canal : chacune son niveau.
            const uint32_t mine = ce.mask & coilsOf(x);
            for (uint32_t c = 0; c < COIL_COUNT; c++)
            {
                if ((mine >> c) & 1)
                {
                    x.ca[c] = stepEnv(ce.env[c], x.cs[c], x.cl[c], dt, true) * gain;
                    alive |= x.cs[c] != OFF;
                }
                else
                {
                    x.ca[c] = 0;
                }
            }
            if (!alive)
            {
                x.stage = OFF;
                continue;
            }
            float pitch = x.note + k.bend * k.bendRange + k.modulation * 0.5f * lfo;
            x.freq = 440.0f * exp2f((pitch - 69.0f) / 12.0f);
        }
        else
        {
            float p = age / x.lifeMS;
            if (p >= 1)
            {
                x.stage = OFF;
                continue;
            }
            x.level = 1 - p;
            x.freq  = x.kind == SWEEP ? x.f0 * powf(x.f1 / x.f0, p) : (x.f0 + x.f1) * 0.5f;
            shape   = x.level;
        }
        x.amp = shape * x.vel * k.volume * k.expression;
        if (x.kind != TONE)
        {
            for (float& a : x.ca) a = x.amp; // percussions : pas d'enveloppe
        }
        if (x.freq > MAX_FREQ || x.freq < 8)
        {
            x.nextUS = t0 + SLICE_US;
            continue;
        }
        if (x.nextUS < t0)
        {
            x.nextUS = t0;
        }
        while (x.nextUS < t0 + SLICE_US && x.n < 5)
        {
            x.at[x.n++] = x.nextUS;
            float f = x.freq;
            if (x.kind == NOISE)
            {
                f = x.f0 + rnd((uint32_t) (x.f1 - x.f0) + 1);
            }
            x.nextUS += (int64_t) (1e6f / f + 0.5f);
        }
    }
}

float Synth::stepEnv(const Envelope& e, Stage& st, float& lv, float dt, bool keep)
{
    const float sus = e.sustainPct / 100.0f;
    switch (st)
    {
        case ATTACK:
            lv += e.attackMS ? dt / e.attackMS : 1;
            if (lv >= 1) { lv = 1; st = DECAY; }
            break;
        case DECAY:
            lv -= e.decayMS ? (1 - sus) * dt / e.decayMS : 1;
            if (lv <= sus) { lv = sus; st = SUSTAIN; }
            break;
        case SUSTAIN:
            // Enveloppe changee en direct : le niveau rejoint le nouveau maintien.
            if (lv > sus)
            {
                lv -= e.decayMS ? (1 - sus) * dt / e.decayMS : 1;
                if (lv < sus) lv = sus;
            }
            else if (lv < sus)
            {
                lv += e.attackMS ? dt / e.attackMS : 1;
                if (lv > sus) lv = sus;
            }
            break;
        case RELEASE:
            lv -= e.releaseMS ? dt / e.releaseMS : 1;
            break;
        default:
            return 0;
    }
    if (((st == SUSTAIN && !keep) || st == RELEASE) && lv <= 0)
    {
        st = OFF;
        lv = 0;
        return 0;
    }
    // Amount : melange de note neutre et de note filtree par l'enveloppe.
    const float sh = e.shape(lv, st == RELEASE);
    if (st == RELEASE && sh <= 0)
    {
        st = OFF; // note neutre : s'arrete au relachement
        return 0;
    }
    return sh;
}

void Synth::notesOnly(uint32_t coil, const CoilLimits& l)
{
    // Les trois plus recentes, comme pulses().
    const Voice* top[3] = {};
    for (const Voice& x : v)
    {
        if (x.stage == OFF || !((coilsOf(x) >> coil) & 1) || !((l.channels >> x.chan) & 1) || ampFor(x, coil) <= 0 || x.freq > MAX_FREQ)
        {
            continue;
        }
        const Voice* c = &x;
        for (int i = 0; i < 3 && c; i++)
        {
            if (!top[i] || (int32_t) (top[i]->order - c->order) < 0)
            {
                const Voice* t = top[i];
                top[i] = c;
                c = t;
            }
        }
    }
    uint32_t notes = NO_NOTES;
    for (int i = 0; i < 3 && top[i]; i++)
    {
        uint32_t id = top[i]->kind == TONE ? top[i]->note & 127 : 0x80;
        notes = (notes & ~(0xffu << (8 * i))) | id << (8 * i);
    }
    coilHz[coil] = top[0] ? (uint32_t) (top[0]->freq + 0.5f) : 0;
    coilNotes[coil] = notes;
}

uint32_t Synth::pulses(uint32_t coil, const CoilLimits& l, float noteOntimeUS, float fade, Pulse1* out)
{
    // Voix de cette bobine, les plus recentes d'abord.
    const Voice* sel[VOICES];
    uint32_t n = 0;
    for (const Voice& x : v)
    {
        if (x.stage == OFF || !((coilsOf(x) >> coil) & 1) || !((l.channels >> x.chan) & 1) || ampFor(x, coil) <= 0)
        {
            continue;
        }
        uint32_t i = n++;
        while (i && (int32_t) (sel[i - 1]->order - x.order) < 0)
        {
            sel[i] = sel[i - 1];
            i--;
        }
        sel[i] = &x;
    }
    if (n > l.maxVoices)
    {
        n = l.maxVoices;
    }

    const float top = noteOntimeUS < l.maxOntimeUS ? noteOntimeUS : (float) l.maxOntimeUS;
    const float low = l.minOntimeUS < top ? (float) l.minOntimeUS : top;
    if (!n)
    {
        silent(coil);
        return 0;
    }
    if (top < MIN_ONTIME_US)
    {
        notesOnly(coil, l); // ontime a 0 : notes et frequence affichees, comme bobine desarmee
        return 0;
    }
    float on[VOICES], sum = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        on[i] = (low + ampFor(*sel[i], coil) * (top - low)) * fade;
        sum  += on[i] * sel[i]->freq / 1000.0f; // pour mille
    }
    const float budget = l.maxDutyPerm * DUTY_MARGIN;
    const float scale  = sum > budget ? budget / sum : 1;

    uint32_t k = 0, shown = 0, notes = NO_NOTES, hz = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        // Calcul flottant aberrant (NaN, negatif, enorme) : jamais converti tel quel.
        float f = on[i] * scale;
        if (!(f >= 0))
        {
            continue;
        }
        if (f > top) f = top;
        uint32_t o = (uint32_t) f;
        if (o < MIN_ONTIME_US || o < l.minOntimeUS)
        {
            continue;
        }
        if (shown < 3 && sel[i]->freq <= MAX_FREQ)
        {
            uint32_t id = sel[i]->kind == TONE ? sel[i]->note & 127 : 0x80;
            notes = (notes & ~(0xffu << (8 * shown))) | id << (8 * shown);
            if (!shown) hz = (uint32_t) (sel[i]->freq + 0.5f);
            shown++;
        }
        for (uint32_t j = 0; j < sel[i]->n && k < MAX_PULSES; j++)
        {
            uint32_t a = k++;
            while (a && out[a - 1].startUS > sel[i]->at[j])
            {
                out[a] = out[a - 1];
                a--;
            }
            out[a] = {sel[i]->at[j], o};
        }
    }
    coilHz[coil] = hz;
    coilNotes[coil] = notes;
    return k;
}
