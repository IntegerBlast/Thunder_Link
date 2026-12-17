#include "Engine.h"
#include "Output.h"
#include "../safety/Safety.h"
#include "freertos/FreeRTOS.h"
#include "esp_timer.h"

TransientParams Engine::shared[COIL_COUNT];
MidiConfig      Engine::sharedMidi;
bool            Engine::midiChanged = false;
volatile uint32_t Engine::sharedRegs = 0;
CoilEnvs        Engine::sharedCe = {};
bool            Engine::ceChanged = false;
KeyMap          Engine::sharedKeys = {};
bool            Engine::keysChanged = false;
static CoilEnvs ceLocal;
volatile uint32_t Engine::noteLevel[COIL_COUNT] = {};
volatile bool   Engine::runRequest = false;
QcwParams       Engine::sharedQcw, Engine::qcwLocal;
volatile bool   Engine::shotRequest = false;
int64_t         Engine::qcwNextUS = 0;
volatile Engine::Mode Engine::modeRequest = Engine::TRANSIENT;
TransientParams Engine::target[COIL_COUNT];
Synth      Engine::synth;
MidiParser Engine::parser[INPUTS];
bool     Engine::running = false;
Engine::Mode Engine::runningMode = Engine::TRANSIENT;
float    Engine::noteSlew[COIL_COUNT] = {};
Engine::Gen Engine::gen[COIL_COUNT];
int64_t  Engine::lastLoopUS = 0, Engine::nextUS = 0;
uint32_t Engine::lastArmed = 0;
int64_t  Engine::armedSinceUS[COIL_COUNT] = {};
volatile uint32_t Engine::voiceCount = 0, Engine::worstUS = 0, Engine::chanMask = 0;
volatile uint32_t Engine::byteCount[INPUTS] = {};
volatile bool Engine::stateRequest = false;

static portMUX_TYPE engineMux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t clampU(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

TransientParams TransientParams::sanitized() const
{
    TransientParams p;
    p.ontimeUS     = clampU(ontimeUS, 0, HARD_MAX_ONTIME_US);
    p.freqHz       = clampU(freqHz, MIN_FREQ, MAX_FREQ);
    p.burstCycles  = clampU(burstCycles, 0, MAX_CYCLES);
    p.burstPauseMS = clampU(burstPauseMS, 0, MAX_PAUSE);
    return p;
}

void Engine::setTransient(uint32_t coil, const TransientParams& p)
{
    if (coil >= COIL_COUNT)
    {
        return;
    }
    TransientParams s = p.sanitized();
    portENTER_CRITICAL_SAFE(&engineMux);
    shared[coil] = s;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setTransient(const TransientParams& p)
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        setTransient(c, p);
    }
}

void Engine::setMidi(const MidiConfig& c)
{
    if (!c.ok())
    {
        return;
    }
    portENTER_CRITICAL_SAFE(&engineMux);
    sharedMidi  = c;
    midiChanged = true;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setCoilEnvs(const CoilEnvs& c)
{
    if (!c.ok())
    {
        return;
    }
    portENTER_CRITICAL_SAFE(&engineMux);
    sharedCe  = c;
    ceChanged = true;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setKeys(const KeyMap& k)
{
    if (!k.ok())
    {
        return;
    }
    portENTER_CRITICAL_SAFE(&engineMux);
    sharedKeys  = k;
    keysChanged = true;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setRegs(const uint8_t* reg)
{
    portENTER_CRITICAL_SAFE(&engineMux);
    uint32_t w = sharedRegs;
    for (uint32_t c = 0; c < COIL_COUNT; c++) w = Regs::with(w, c, reg[c] <= Regs::AIGU ? reg[c] : Regs::TOUS);
    sharedRegs = w;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setSongRange(uint32_t lo, uint32_t hi)
{
    portENTER_CRITICAL_SAFE(&engineMux);
    sharedRegs = Regs::range(sharedRegs, hi > lo ? lo : 0, hi > lo ? hi : 0);
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setQcw(const QcwParams& p)
{
    QcwParams s = p.sanitized();
    portENTER_CRITICAL_SAFE(&engineMux);
    sharedQcw = s;
    portEXIT_CRITICAL_SAFE(&engineMux);
}

void Engine::setCoilNoteLevel(uint32_t coil, uint32_t pct)
{
    if (coil < COIL_COUNT)
    {
        noteLevel[coil] = pct > 100 ? 100 : pct;
    }
}

void Engine::setNoteLevel(uint32_t pct)
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        noteLevel[c] = pct > 100 ? 100 : pct;
    }
}

bool Engine::start(Mode m)
{
    if (Safety::tripCauses())
    {
        return false;
    }
    modeRequest = m;
    runRequest  = true;
    return true;
}

void Engine::stop() { runRequest = false; }

uint32_t Engine::allowedOntimeUS(const CoilLimits& l, uint32_t ontimeUS, uint32_t freqHz)
{
    // Sommes de 42 tranches de 2,5 ms = 105 ms : nombre d'impulsions possible
    // dans ce temps, arrondi au-dessus.
    uint32_t pulses = (freqHz * 105 + 999) / 1000 + 1;
    uint32_t max = l.maxDutyPerm * 100 / pulses;
    uint32_t on = ontimeUS;
    if (on > max)           on = max;
    if (on > l.maxOntimeUS) on = l.maxOntimeUS;
    return on;
}

void Engine::init()
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        shared[c] = target[c] = TransientParams();
        gen[c] = Gen();
    }
    sharedMidi.setDefault();
    synth.configure(sharedMidi);
    synth.reset();
    midiChanged = false;
    for (uint32_t c = 0; c < COIL_COUNT; c++) noteLevel[c] = 0;
    runRequest  = running = false;
    shotRequest = false;
    sharedQcw = qcwLocal = QcwParams();
    for (float& n : noteSlew) n = 0;
    lastLoopUS  = 0;
    lastArmed   = 0;
}

static float slew(float v, float t, float step)
{
    return v < t ? (v + step > t ? t : v + step) : (v - step < t ? t : v - step);
}

void Engine::midiByte(Input in, uint8_t b, int64_t nowUS)
{
    byteCount[in] = byteCount[in] + 1;
    MidiParser& p = parser[in];
    p.lastUS = nowUS;
    MidiParser::Message m;
    if (p.feed(b, m))
    {
        // A l'arret : controleurs et activite suivis, mais aucune note gardee.
        synth.message(m);
        if (!running || runningMode != MIDI)
        {
            synth.allOff();
        }
    }
    if (p.stateRequest)
    {
        p.stateRequest = false;
        stateRequest   = true;
    }
    if (p.reset)
    {
        p.reset = false;
        synth.reset();
    }
}

void Engine::loop(int64_t nowUS)
{
    Safety::engineAlive(nowUS);

    MidiConfig mc;
    bool changed = false;
    portENTER_CRITICAL_SAFE(&engineMux);
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        target[c] = shared[c];
    }
    qcwLocal = sharedQcw;
    if (midiChanged)
    {
        mc = sharedMidi;
        midiChanged = false;
        changed = true;
    }
    const bool ceNew = ceChanged;
    if (ceNew)
    {
        ceLocal = sharedCe;
        ceChanged = false;
    }
    if (keysChanged)
    {
        synth.setKeys(sharedKeys); // 64 octets, copies sous le verrou (pas de double en DRAM)
        keysChanged = false;
    }
    portEXIT_CRITICAL_SAFE(&engineMux);
    if (changed)
    {
        synth.configure(mc);
    }
    if (ceNew)
    {
        synth.setCoilEnvs(ceLocal);
    }
    synth.setRegs(sharedRegs);

    // Un arret annule aussi la lecture : rien ne repart apres l'acquit.
    if (Safety::tripCauses())
    {
        runRequest = false;
    }

    uint32_t armed = Safety::armedMask();
    synth.setArmed(armed);
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (((armed & ~lastArmed) >> c) & 1)
        {
            armedSinceUS[c] = nowUS;
        }
    }
    lastArmed = armed;
    if (Safety::qcwMode())
    {
        // La QCW ne recoit que ses tirs : ni Transient ni MIDI sur ses deux sorties.
        armed &= ~((1u << Qcw::COIL) | (1u << Qcw::BUCK_COIL));
    }

    Qcw::settle(); // filet de securite : tir jamais signale fini

    // Tir unique (bouton TIR) : en marche ou non. Qcw::fire refuse hors armement et
    // trop pres du tir precedent ; un tir refuse pour cette raison est retente.
    if (shotRequest)
    {
        Qcw::Fire f = Qcw::fire(qcwLocal);
        if (f != Qcw::Fire::BUSY && f != Qcw::Fire::TOO_SOON)
        {
            shotRequest = false;
        }
    }

    float dt = (nowUS - lastLoopUS) / 1e6f;
    lastLoopUS = nowUS;
    if (dt < 0 || dt > 0.05f)
    {
        dt = 0.05f;
    }

    // Active Sensing : emis puis plus rien = cable debranche.
    for (MidiParser& p : parser)
    {
        if (p.sensing && nowUS - p.lastUS > Synth::SENSING_US)
        {
            p.sensing = false;
            synth.releaseAll();
        }
    }

    const Mode want = modeRequest;
    if (!runRequest || (running && want != runningMode))
    {
        running  = false;
        for (float& n : noteSlew) n = 0;
        synth.allOff();
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            synth.silent(c);
        }
        voiceCount = 0;
        chanMask   = 0;
        if (!runRequest)
        {
            return;
        }
    }
    if (!running)
    {
        running     = true;
        runningMode = want;
        for (float& n : noteSlew) n = 0;
        nextUS      = nowUS + 1000;
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            gen[c].ontime = 0;
            gen[c].freq   = target[c].freqHz;
            gen[c].cycle  = 0;
            gen[c].nextUS = nextUS; // memes reglages : impulsions en phase
        }
        qcwNextUS = nowUS; // premier tir tout de suite
    }
    if (runningMode == QCW)
    {
        loopQcw(nowUS);
    }
    else if (runningMode == MIDI)
    {
        loopMidi(nowUS, armed, dt);
    }
    else
    {
        loopTransient(nowUS, armed, dt);
    }
    uint32_t spent = (uint32_t) (esp_timer_get_time() - nowUS);
    if (spent > worstUS)
    {
        worstUS = spent;
    }
}

void Engine::loopMidi(int64_t nowUS, uint32_t armed, float dt)
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        noteSlew[c] = slew(noteSlew[c], noteLevel[c], LEVEL_SLEW * dt);
    }
    // Apres un blocage : reprendre maintenant, sans rattraper.
    if (nextUS < nowUS)
    {
        nextUS = nowUS + 500;
    }
    static Synth::Pulse1 buf[Synth::MAX_PULSES];
    while (nextUS < nowUS + HORIZON_US)
    {
        synth.advance(nextUS);
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            if (!((armed >> c) & 1))
            {
                synth.notesOnly(c, Output::all[c].limits()); // affichage seulement
                continue;
            }
            int64_t since = nowUS - armedSinceUS[c];
            float fade = since < SOFT_START_US ? (float) since / SOFT_START_US : 1.0f;
            const CoilLimits& lim = Output::all[c].limits();
            uint32_t n = synth.pulses(c, lim, noteSlew[c] * lim.maxOntimeUS / 100.0f, fade, buf);
            for (uint32_t i = 0; i < n; i++)
            {
                Output::all[c].push({buf[i].startUS, buf[i].ontimeUS});
            }
        }
        nextUS += Synth::SLICE_US;
    }
    voiceCount = synth.activeVoices();
    chanMask   = synth.activeChannels();
}

// QCW : un tir toutes les 1/BPS s. Un tir refuse parce que le precedent (ou un TIR
// unique) est trop proche est retente a la boucle suivante.
void Engine::loopQcw(int64_t nowUS)
{
    if (nowUS < qcwNextUS)
    {
        return;
    }
    Qcw::Fire f = Qcw::fire(qcwLocal);
    if (f == Qcw::Fire::BUSY || f == Qcw::Fire::TOO_SOON)
    {
        return;
    }
    const int64_t period = 1000000 / (qcwLocal.bps ? qcwLocal.bps : 1);
    qcwNextUS += period;
    if (qcwNextUS < nowUS)
    {
        qcwNextUS = nowUS + (f == Qcw::Fire::OK ? period : 0); // apres un blocage : sans rattraper
    }
}

void Engine::loopTransient(int64_t nowUS, uint32_t armed, float dt)
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        Gen& g = gen[c];
        const TransientParams& t = target[c];
        g.ontime = slew(g.ontime, t.ontimeUS, ONTIME_SLEW * dt);
        g.freq   = slew(g.freq, t.freqHz, FREQ_SLEW * dt);
        if (g.freq < 1)
        {
            g.freq = 1;
        }
        // Apres un blocage : reprendre maintenant, sans rattraper.
        if (g.nextUS < nowUS)
        {
            g.nextUS = nowUS + 500;
        }
        while (g.nextUS < nowUS + HORIZON_US)
        {
            if (g.ontime >= MIN_ONTIME_US && ((armed >> c) & 1))
            {
                float on = g.ontime;
                int64_t since = nowUS - armedSinceUS[c];
                if (since < SOFT_START_US)
                {
                    on = on * since / SOFT_START_US;
                }
                uint32_t onUS = allowedOntimeUS(Output::all[c].limits(), (uint32_t) on, (uint32_t) g.freq + 1);
                if (onUS >= MIN_ONTIME_US)
                {
                    Output::all[c].push({g.nextUS, onUS});
                }
            }
            g.nextUS += (int64_t) (1e6f / g.freq + 0.5f);
            if (t.burstCycles && ++g.cycle >= t.burstCycles)
            {
                g.cycle = 0;
                g.nextUS += (int64_t) t.burstPauseMS * 1000;
            }
        }
    }
}
