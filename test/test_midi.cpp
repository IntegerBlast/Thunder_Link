// Simulation : MIDI -> broches.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <vector>
#include "host.h"
#include "../src/engine/Engine.h"
#include "../src/engine/Output.h"
#include "../src/safety/Safety.h"

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int64_t simUS = 1000000;
int64_t esp_timer_get_time() { return simUS; }
void simEnter() {}
void simExit() {}
static uint32_t rng = 3;
static uint32_t rnd(uint32_t n) { rng = rng * 1664525 + 1013904223; return (rng >> 8) % n; }

struct P { int64_t rise, fall; };
struct Chan { bool busy, conn; int64_t end; void (*cb)(void*); void* arg; std::vector<P> seq, pin; };
static Chan ch[8];
void RMTOut::init(uint32_t c, int, bool, void (*cb)(void*), void* a) { ch[c] = {}; ch[c].cb = cb; ch[c].arg = a; }
void RMTOut::connect(uint32_t c) { ch[c].conn = true; }
int routedPin[8] = {18, 19, 21, 22, 23, 27, -1, -1};
void RMTOut::setPin(uint32_t c, int pin) { RMTOut::forceLow(c); routedPin[c] = pin; }
void RMTOut::forceLow(uint32_t c)
{
    for (auto& p : ch[c].seq) if (ch[c].conn && p.rise < simUS) ch[c].pin.push_back({p.rise, p.fall < simUS ? p.fall : simUS});
    ch[c].seq.clear(); ch[c].conn = false;
}
void RMTOut::start(uint32_t c, Sequence& s)
{
    int64_t t = simUS + 1;
    ch[c].seq.clear();
    for (uint32_t i = 0; i < s.halves; i++)
    {
        uint32_t h = (i & 1) ? s.words[i / 2] >> 16 : s.words[i / 2] & 0xffff;
        if (h & 0x8000) ch[c].seq.push_back({t, t + (h & 0x7fff)});
        t += h & 0x7fff;
    }
    ch[c].busy = true; ch[c].end = t;
}
static void run(int64_t us)
{
    int64_t end = simUS + us;
    while (simUS < end)
    {
        simUS++;
        for (auto& c : ch) if (c.busy && c.end <= simUS) { c.busy = false; if (c.conn) c.pin.insert(c.pin.end(), c.seq.begin(), c.seq.end()); c.seq.clear(); c.cb(c.arg); }
        if (simUS % 1000 == 0) { Safety::screenAlive(simUS); Safety::tick(simUS, true); Engine::loop(simUS); }
    }
}
static void midi(std::initializer_list<int> l, Engine::Input in = Engine::USB) { for (int b : l) Engine::midiByte(in, (uint8_t) b, simUS); }
static void clearPins() { for (auto& c : ch) c.pin.clear(); }
static double duty(uint32_t c, int64_t us) { int64_t s = 0; for (auto& p : ch[c].pin) s += p.fall - p.rise; return (double) s / us; }
static double freqOf(uint32_t c) { auto& p = ch[c].pin; return p.size() < 2 ? 0 : 1e6 * (p.size() - 1) / (p.back().rise - p.front().rise); }
static void silence(const char* what, int64_t settle = 8000)
{
    run(settle); clearPins(); run(100000);
    for (uint32_t c = 0; c < COIL_COUNT; c++) CHECK(ch[c].pin.empty(), "%s : bobine %u, %zu impulsions", what, c, ch[c].pin.size());
}
static void arm(uint32_t mask)
{
    run(10000); Safety::acknowledge();
    for (uint32_t c = 0; c < COIL_COUNT; c++) if ((mask >> c) & 1) CHECK(Safety::arm(c) == Safety::ArmResult::OK, "armement %u", c);
}
static void verify(const CoilLimits& l, uint32_t c)
{
    auto& p = ch[c].pin;
    int64_t sum = 0, worst = 0; size_t a = 0;
    for (size_t i = 0; i < p.size(); i++)
    {
        CHECK(p[i].fall - p[i].rise <= l.maxOntimeUS, "ontime %lld", (long long) (p[i].fall - p[i].rise));
        if (i) CHECK(p[i].rise - p[i - 1].fall >= l.minOfftimeUS, "offtime %lld", (long long) (p[i].rise - p[i - 1].fall));
        sum += p[i].fall - p[i].rise;
        while (p[a].fall <= p[i].fall - 100000) { sum -= p[a].fall - p[a].rise; a++; }
        if (sum > worst) worst = sum;
    }
    CHECK(worst <= l.maxDutyPerm * 100, "duty %lld", (long long) worst);
}

int main()
{
    printf("Analyse du flux\n");
    {
        MidiParser p; MidiParser::Message m; int n = 0;
        auto feed = [&](std::initializer_list<int> l) { n = 0; for (int b : l) n += p.feed((uint8_t) b, m); return n; };
        CHECK(feed({60, 100}) == 0, "sans statut");
        CHECK(feed({0x90, 60, 100, 62, 101, 64, 102}) == 3 && m.d1 == 64 && m.d2 == 102, "running status");
        CHECK(feed({0x91, 0xf8, 60, 0xfe, 100}) == 1 && m.status == 0x91 && m.d1 == 60 && m.d2 == 100 && p.sensing, "temps reel intercale");
        CHECK(feed({0xf0, 1, 2, 0x90, 60, 100}) == 1, "sysex interrompu");
        CHECK(feed({0xf0, 0x7d, 1, 0xf7, 60, 100}) == 0 && p.stateRequest, "demande d'etat");
        p.stateRequest = false;
        CHECK(feed({0xf0, 0x7d, 1, 5, 0xf7}) == 0 && !p.stateRequest, "autre sysex");
        CHECK(feed({0xf2, 1, 2, 3}) == 0, "message systeme");
        CHECK(feed({0xc3, 5, 6, 0xd0, 7}) == 3, "un octet de donnee");
    }

    Safety::init();
    CoilLimits l; l.maxOntimeUS = 100; l.minOfftimeUS = 60; l.maxDutyPerm = 100; l.maxVoices = 8;
    for (uint32_t i = 0; i < COIL_COUNT; i++) { Output::all[i].init(i); CHECK(Output::all[i].configure(l), "config"); }
    Engine::init();
    MidiConfig cfg; cfg.setDefault(); cfg.envMode = 1; // orgue
    CHECK(cfg.ok(), "defaut");
    Engine::setMidi(cfg);

    printf("Rien sans Lancer, ni a ontime 0, ni desarme\n");
    arm(63);
    Engine::setNoteLevel(80);
    midi({0x90, 69, 127}); silence("pas lance");
    CHECK(Engine::noteCount(0) == 1, "activite");
    Engine::setNoteLevel(0);
    CHECK(Engine::start(Engine::MIDI), "start");
    run(5000); midi({0x90, 69, 127}); silence("ontime 0");
    CHECK(Engine::coilNotes(0) != Synth::NO_NOTES && (Engine::coilNotes(0) & 0xff) == 69 && Engine::coilHz(0) == 440,
          "ontime 0 : note et frequence affichees (%06x, %u Hz)", (unsigned) Engine::coilNotes(0), (unsigned) Engine::coilHz(0));
    midi({0x80, 69, 0}); run(100000);
    Engine::setNoteLevel(80); run(400000);

    printf("Hauteur des notes\n");
    for (int note : {36, 45, 57, 69, 81, 93})
    {
        midi({0x90, note, 127, 0xb0, 7, 127}); run(60000); clearPins(); run(500000);
        double want = 440 * pow(2, (note - 69) / 12.0);
        CHECK(fabs(freqOf(0) - want) < want * 0.003, "note %d : %.2f au lieu de %.2f", note, freqOf(0), want);
        for (auto& p : ch[0].pin) CHECK(p.fall - p.rise <= 80, "ontime");
        midi({0x80, note, 0}); silence("note off", 60000);
    }
    printf("Niveau en %% du maximum de chaque bobine\n");
    {
        CoilLimits h = l; h.maxOntimeUS = 50;
        Safety::disarm(1); run(20000);
        CHECK(Output::all[1].configure(h), "config 50");
        arm(2);
        midi({0x90, 69, 127, 0xb0, 7, 127}); run(60000); clearPins(); run(400000);
        uint32_t w0 = 0, w1 = 0;
        for (auto& p : ch[0].pin) if (p.fall - p.rise > w0) w0 = p.fall - p.rise;
        for (auto& p : ch[1].pin) if (p.fall - p.rise > w1) w1 = p.fall - p.rise;
        CHECK(w0 >= 70 && w0 <= 80 && w1 >= 35 && w1 <= 40 && (w0 > 2 * w1 ? w0 - 2 * w1 : 2 * w1 - w0) <= 4, "80 %% : %u us (max 100) et %u us (max 50)", w0, w1);
        midi({0x80, 69, 0}); silence("note off", 60000);
        Safety::disarm(1); run(20000); Output::all[1].configure(l); arm(2);
    }
    printf("  la 440 : ");
    midi({0x90, 69, 127}); run(60000); clearPins(); run(1000000); printf("%.2f Hz, duty %.2f %%\n", freqOf(0), duty(0, 1000000) * 100);

    printf("Pitch bend, plage RPN, modulation\n");
    midi({0xe0, 127, 127}); run(20000); clearPins(); run(500000);
    CHECK(fabs(freqOf(0) - 493.9) < 2, "%.2f", freqOf(0));
    midi({0xb0, 101, 0, 100, 0, 6, 12}); run(20000); clearPins(); run(500000);
    CHECK(fabs(freqOf(0) - 880) < 5, "%.2f", freqOf(0));
    midi({0xe0, 0, 64, 0xb0, 1, 127}); run(20000); clearPins(); run(1000000);
    CHECK(fabs(freqOf(0) - 440) < 3, "%.2f", freqOf(0));
    midi({0xb0, 121, 0, 0x80, 69, 0}); silence("note off", 60000);

    printf("Volume, velocite\n");
    auto level = [&](int vel, int vol, int expr) { midi({0xb0, 7, vol, 11, expr, 0x90, 60, vel}); run(60000); clearPins(); run(200000); double d = duty(0, 200000); midi({0x80, 60, 0}); run(60000); return d; };
    double full = level(127, 127, 127);
    CHECK(fabs(level(64, 127, 127) / full - 0.5) < 0.06 && fabs(level(127, 64, 127) / full - 0.5) < 0.06 && fabs(level(127, 127, 64) / full - 0.5) < 0.06, "proportions");
    midi({0xb0, 7, 127, 11, 127});

    printf("Sustain\n");
    midi({0xb0, 64, 127, 0x90, 60, 100, 0x80, 60, 0}); run(50000); clearPins(); run(100000);
    CHECK(!ch[0].pin.empty(), "pedale sans effet");
    midi({0xb0, 64, 0}); silence("pedale relachee", 60000);

    printf("Matrice canaux/bobines\n");
    for (int c = 0; c < 16; c++) cfg.matrix[c] = 0;
    cfg.matrix[2] = 0b000010; cfg.matrix[5] = 0b100001;
    Engine::setMidi(cfg); run(5000);
    midi({0x92, 60, 127, 0x95, 72, 127, 0x90, 40, 127}); run(60000); clearPins(); run(300000);
    CHECK(fabs(freqOf(1) - 261.6) < 1 && fabs(freqOf(0) - 523.2) < 2 && fabs(freqOf(5) - 523.2) < 2, "%.1f %.1f %.1f", freqOf(1), freqOf(0), freqOf(5));
    CHECK(ch[2].pin.empty() && ch[3].pin.empty() && ch[4].pin.empty(), "bobine non assignee");
    midi({0x82, 60, 0, 0x85, 72, 0, 0x80, 40, 0}); silence("off", 60000);
    for (int c = 0; c < 16; c++) cfg.matrix[c] = 63;
    Engine::setMidi(cfg); run(5000);

    printf("Registres : accords repartis du grave a l'aigu\n");
    {
        for (int c = 0; c < 16; c++) cfg.matrix[c] = 0;
        cfg.matrix[0] = 0b000111; // canal 1 -> bobines 1, 2, 3
        Engine::setMidi(cfg);
        const uint8_t reg[COIL_COUNT] = {Regs::GRAVE, Regs::MEDIUM, Regs::AIGU, 0, 0, 0};
        Engine::setRegs(reg);
        Engine::setSongRange(45, 84); // A2..C6 : grave < A#3 (58), aigu >= C5 (72)
        run(5000);
        midi({0x90, 48, 127, 0x90, 64, 127, 0x90, 76, 127}); run(60000); clearPins(); run(300000);
        CHECK(fabs(freqOf(0) - 130.8) < 1 && fabs(freqOf(1) - 329.6) < 2 && fabs(freqOf(2) - 659.3) < 3,
              "grave %.1f medium %.1f aigu %.1f", freqOf(0), freqOf(1), freqOf(2));
        CHECK(ch[3].pin.empty() && ch[4].pin.empty() && ch[5].pin.empty(), "bobine hors du canal");
        midi({0x80, 48, 0, 0x80, 64, 0, 0x80, 76, 0}); silence("off", 60000);
        // Deux graves : toutes deux sur la bobine grave, les autres se taisent.
        midi({0x90, 48, 127, 0x90, 52, 127}); run(60000); clearPins(); run(300000);
        CHECK(!ch[0].pin.empty() && ch[1].pin.empty() && ch[2].pin.empty(), "graves : %zu %zu %zu", ch[0].pin.size(), ch[1].pin.size(), ch[2].pin.size());
        midi({0x80, 48, 0, 0x80, 52, 0}); silence("off", 60000);
        // Deux bobines graves : elles se partagent les notes graves.
        { const uint8_t r2[COIL_COUNT] = {Regs::GRAVE, Regs::GRAVE, Regs::AIGU, 0, 0, 0}; Engine::setRegs(r2); run(5000); }
        midi({0x90, 48, 127, 0x90, 52, 127}); run(60000); clearPins(); run(300000);
        CHECK(!ch[0].pin.empty() && !ch[1].pin.empty() && ch[2].pin.empty(), "partage : %zu %zu %zu", ch[0].pin.size(), ch[1].pin.size(), ch[2].pin.size());
        midi({0x80, 48, 0, 0x80, 52, 0}); silence("off", 60000);
        // Bobine grave desarmee : ses notes vont a une bobine armee (registre le plus proche).
        Safety::disarm(0); run(300000);
        midi({0x90, 48, 127}); run(60000); clearPins(); run(300000);
        CHECK(!ch[1].pin.empty() || !ch[2].pin.empty(), "note perdue sur une bobine desarmee");
        midi({0x80, 48, 0}); silence("off", 60000);
        arm(1); run(300000);
        // Tout a TOUS : comme avant, chaque bobine du canal joue la note.
        { const uint8_t r0[COIL_COUNT] = {}; Engine::setRegs(r0); Engine::setSongRange(0, 0); run(5000); }
        midi({0x90, 69, 127}); run(60000); clearPins(); run(300000);
        CHECK(fabs(freqOf(0) - 440) < 2 && fabs(freqOf(1) - 440) < 2 && fabs(freqOf(2) - 440) < 2, "unisson %.1f %.1f %.1f", freqOf(0), freqOf(1), freqOf(2));
        midi({0x80, 69, 0}); silence("off", 60000);
        for (int c = 0; c < 16; c++) cfg.matrix[c] = 63;
        Engine::setMidi(cfg); run(5000);
    }

    printf("Clavier pro : bobine imposee a une note\n");
    {
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        run(10000); arm(63); run(300000);
        KeyMap k = {};
        k.set(69, 3); // A4 -> bobine 3
        k.set(57, 6); // A3 -> bobine 6
        CHECK(k.coil(69) == 3 && k.coil(57) == 6 && k.coil(68) == 0 && k.coil(70) == 0 && k.count() == 2 && k.ok(), "KeyMap");
        Engine::setKeys(k); run(5000);
        // Canal 1 -> toutes les bobines : A4 sur la bobine 3 seule ; C4 (non imposee) partout.
        midi({0x90, 69, 127}); run(60000); clearPins(); run(300000);
        CHECK(fabs(freqOf(2) - 440) < 2 && ch[0].pin.empty() && ch[1].pin.empty() && ch[5].pin.empty(), "imposee %.1f, bobine 1 : %zu", freqOf(2), ch[0].pin.size());
        midi({0x90, 60, 127}); run(60000); clearPins(); run(300000);
        CHECK(fabs(freqOf(0) - 261.6) < 2 && fabs(freqOf(5) - 261.6) < 2 && fabs(freqOf(2) - 701.6) < 4, "C4 partout : %.1f %.1f, bobine 3 : %.1f", freqOf(0), freqOf(5), freqOf(2));
        midi({0x80, 69, 0, 0x80, 60, 0}); silence("off", 60000);
        // Canal 2 -> bobine 1 seulement : A3 va quand meme a la bobine 6. Canal 3 coupe : rien.
        cfg.matrix[1] = 0b000001; cfg.matrix[2] = 0; Engine::setMidi(cfg); run(5000);
        midi({0x91, 57, 127}); run(60000); clearPins(); run(300000);
        CHECK(!ch[5].pin.empty() && ch[0].pin.empty(), "hors des bobines du canal : %zu %zu", ch[5].pin.size(), ch[0].pin.size());
        midi({0x81, 57, 0}); silence("off", 60000);
        midi({0x92, 57, 127}); run(60000); silence("canal coupe", 0); midi({0x82, 57, 0}); run(60000);
        // Bobine imposee desarmee : la note se tait (pas de report sur une autre bobine).
        Safety::disarm(5); run(300000);
        midi({0x90, 57, 127}); run(60000); silence("bobine imposee desarmee", 0);
        midi({0x80, 57, 0}); run(60000);
        arm(1u << 5); run(300000);
        // Percussions (canal 10) : pas concernees.
        midi({0x99, 57, 127}); run(30000); clearPins(); run(100000);
        CHECK(!ch[0].pin.empty() && !ch[5].pin.empty(), "percussions : %zu %zu", ch[0].pin.size(), ch[5].pin.size());
        midi({0x89, 57, 0}); silence("off", 400000);
        Engine::setKeys(KeyMap{});
        for (int c = 0; c < 16; c++) cfg.matrix[c] = 63;
        Engine::setMidi(cfg); run(5000);
    }

    printf("Canaux du profil : filtre par bobine\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
    run(10000);
    { CoilLimits k = l; k.channels = 1 << 4; Output::all[0].configure(k); k.channels = 0; Output::all[1].configure(k); }
    arm(63); run(300000);
    midi({0x90, 57, 127, 0x94, 69, 127}); run(60000); clearPins(); run(300000);
    CHECK(fabs(freqOf(0) - 440) < 2, "bobine 1 : %.1f", freqOf(0));
    CHECK(ch[1].pin.empty(), "bobine 2 sans canal joue");
    CHECK(ch[2].pin.size() > ch[0].pin.size(), "bobine 3");
    midi({0x80, 57, 0, 0x84, 69, 0}); silence("off", 60000);
    for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
    run(10000);
    for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].configure(l);
    arm(63); run(300000);

    printf("Accord : somme des notes, limite de duty sans trous irreguliers\n");
    midi({0x90, 48, 127, 52, 127, 55, 127}); run(60000); clearPins(); run(1000000);
    CHECK(abs((int) ch[0].pin.size() - (131 + 165 + 196)) < 25, "%zu", ch[0].pin.size());
    midi({0xb0, 123, 0}); silence("notes off", 60000);
    for (int k = 0; k < 8; k++) midi({0x90, 80 + k, 127});
    run(60000); clearPins(); uint32_t dropped = Output::all[0].stats().droppedDuty; run(1000000);
    CHECK(duty(0, 1000000) <= 0.1 && duty(0, 1000000) > 0.05, "%.3f", duty(0, 1000000));
    CHECK(Output::all[0].stats().droppedDuty == dropped, "%u impulsions refusees", Output::all[0].stats().droppedDuty - dropped);
    verify(l, 0);
    midi({0xb0, 120, 0}); silence("sons coupes");

    printf("Voix max par bobine : les plus recentes\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
    run(10000);
    CoilLimits two = l; two.maxVoices = 1; Output::all[0].configure(two);
    arm(63);
    run(300000);
    midi({0x90, 45, 127}); run(30000); midi({0x90, 57, 127}); run(60000); clearPins(); run(500000);
    CHECK(fabs(freqOf(0) - 220) < 2, "%.1f", freqOf(0));
    CHECK(ch[1].pin.size() > ch[0].pin.size(), "bobine 2");
    midi({0x80, 57, 0}); run(60000); clearPins(); run(500000);
    CHECK(fabs(freqOf(0) - 110) < 1, "%.1f", freqOf(0));
    midi({0xb0, 123, 0}); silence("off", 60000);

    printf("Enveloppes\n");
    cfg.envMode = 2; cfg.env[1] = {0, 400, 0, 0}; Engine::setMidi(cfg); run(5000);
    midi({0x90, 69, 127}); run(10000); clearPins(); run(100000); double d1 = duty(1, 100000); run(150000); clearPins(); run(100000); double d2 = duty(1, 100000);
    CHECK(d1 > 2 * d2 && d2 > 0, "%f %f", d1, d2);
    silence("decroissance finie", 200000);
    CHECK(Engine::voices() == 0, "%u", Engine::voices());
    cfg.envMode = 3; cfg.env[2] = {500, 0, 100, 0, 500}; Engine::setMidi(cfg); run(5000);
    midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d1 = duty(1, 50000); run(600000); clearPins(); run(50000); d2 = duty(1, 50000);
    CHECK(d2 > 3 * d1, "attaque %f %f", d1, d2);
    midi({0x80, 69, 0}); run(250000); clearPins(); run(50000); d1 = duty(1, 50000);
    CHECK(d1 > 0 && d1 < 0.8 * d2, "relachement %f", d1);
    silence("relachement fini", 400000);
    // Amount : 0 % = note neutre (pleine tout de suite, coupee au relachement) ; 50 % = moitie neutre.
    cfg.env[2] = {500, 0, 100, 100, 500}; Engine::setMidi(cfg); run(5000);
    midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d1 = duty(1, 50000);
    CHECK(d1 > 0.9 * d2, "amount 0 : pleine d'emblee %f %f", d1, d2);
    midi({0x80, 69, 0}); run(30000);
    CHECK(Engine::voices() == 0, "amount 0 : coupee au relachement (%u voix)", Engine::voices());
    silence("neutre", 100000);
    cfg.env[2] = {500, 0, 100, 50, 500}; Engine::setMidi(cfg); run(5000);
    midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d1 = duty(1, 50000);
    CHECK(d1 > 0.35 * d2 && d1 < 0.8 * d2, "amount 50 : moitie au debut %f %f", d1, d2);
    run(600000); // fin de l'attaque : niveau 1
    midi({0x80, 69, 0}); run(250000); clearPins(); run(50000); double d3 = duty(1, 50000);
    CHECK(d3 > 0 && Engine::voices() == 1, "amount 50 : la part filtree continue %f voix %u (avant %f)", d3, Engine::voices(), d1);
    silence("amount 50 fini", 500000);
    { Envelope e = {0, 0, 50, 0, 0}; CHECK(e.shape(1, false) == 1 && e.shape(0.5f, true) == 0.5f, "forme 100 %%");
      e.neutralPct = 100; CHECK(e.shape(0, false) == 1 && e.shape(1, true) == 0, "forme neutre");
      e.neutralPct = 101; CHECK(!e.ok(), "neutre > 100 refuse"); }
    // Enveloppe personnelle d'une bobine : elle seule change, y compris sur la note qui sonne.
    cfg.envMode = 3; cfg.env[2] = {0, 0, 100, 0, 0}; Engine::setMidi(cfg); run(5000);
    midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d1 = duty(1, 50000); double o1 = duty(0, 50000);
    { CoilEnvs ce = {}; ce.mask = 2; ce.env[1] = {0, 300, 0, 0, 0};
      Engine::setCoilEnvs(ce); run(400000); clearPins(); run(50000); d2 = duty(1, 50000); double o2 = duty(0, 50000);
      CHECK(d1 > 0 && d2 < 0.2 * d1 && o2 > 0.8 * o1, "bobine 2 seule : %f -> %f (bobine 1 %f -> %f)", d1, d2, o1, o2);
      ce.env[1] = {0, 0, 100, 0, 300}; Engine::setCoilEnvs(ce); run(100000);
      clearPins(); run(50000); d2 = duty(1, 50000);
      CHECK(d2 > 0.8 * d1, "maintien remonte a 100 %% : %f", d2);
      midi({0x80, 69, 0}); run(100000); clearPins(); run(50000); d3 = duty(1, 50000); o2 = duty(0, 50000);
      CHECK(d3 > 0 && o2 == 0, "relachement : la bobine 2 suit son release (%f), la bobine 1 est coupee (%f)", d3, o2);
      silence("release de la bobine 2", 400000);
      CoilEnvs bad = ce; bad.env[1].sustainPct = 200; Engine::setCoilEnvs(bad);
      midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d3 = duty(1, 50000);
      CHECK(d3 > 0.8 * d1, "enveloppe invalide ignoree %f", d3);
      bad.mask = 1u << COIL_COUNT; bad.env[1].sustainPct = 0; Engine::setCoilEnvs(bad); run(100000); clearPins(); run(50000);
      CHECK(duty(1, 50000) > 0.8 * d1, "masque invalide ignore");
      midi({0x80, 69, 0}); silence("note", 400000);
      ce.mask = 0; Engine::setCoilEnvs(ce); run(5000); }
    // Ontime par bobine : la bobine 2 a 0 %, la bobine 1 continue ; puis toutes de nouveau.
    midi({0x90, 69, 127}); run(20000); clearPins(); run(50000); d1 = duty(0, 50000); d2 = duty(1, 50000);
    Engine::setCoilNoteLevel(1, 0); run(3000000); clearPins(); run(50000);
    { double e0 = duty(0, 50000), e1 = duty(1, 50000);
      CHECK(d2 > 0 && e1 == 0 && e0 > 0.8 * d1, "ontime par bobine : %f %f -> %f %f", d1, d2, e0, e1); }
    Engine::setCoilNoteLevel(1, 500); Engine::setNoteLevel(80); run(3000000); clearPins(); run(50000);
    CHECK(duty(1, 50000) > 0.8 * d2, "toutes de nouveau %f", duty(1, 50000));
    midi({0x80, 69, 0}); silence("ontime par bobine", 400000);
    cfg.setDefault(); Engine::setMidi(cfg); run(5000);
    midi({0xc0, 0, 0x90, 69, 127}); run(3000000); clearPins(); run(50000);
    CHECK(ch[1].pin.empty(), "piano (auto) ne s'eteint pas");
    midi({0xc0, 16, 0x90, 69, 127}); run(3000000); clearPins(); run(50000);
    CHECK(!ch[1].pin.empty(), "orgue (auto) s'eteint");
    midi({0x80, 69, 0}); run(60000);
    cfg.envMode = 1; Engine::setMidi(cfg); run(5000);

    printf("Percussions : finissent seules, meme sans note off\n");
    for (int n = 27; n < 88; n++)
    {
        midi({0x99, n, 127}); run(20000); clearPins(); run(10000);
        CHECK(!ch[1].pin.empty() || n == 42 || n == 44, "note %d muette", n);
        run(300000);
        CHECK(Engine::voices() == 0, "note %d sans fin", n);
    }
    silence("percussions");

    printf("Notes sans fin : cable arrache, Active Sensing, duree maximale\n");
    midi({0xfe, 0x90, 60, 127}); run(100000); midi({0xfe}); run(200000);
    CHECK(Engine::voices() == 1, "coupe trop tot");
    silence("active sensing", 500000);
    midi({0x90, 60, 127}, Engine::DIN); run(15000000);
    CHECK(Engine::voices() == 1, "coupe trop tot");
    silence("20 s", 6000000);

    printf("Arrets : STOP, changement de mode, arret\n");
    midi({0x90, 60, 127}); run(50000);
    TransientParams tp; tp.ontimeUS = 0; Engine::setTransient(tp);
    Engine::start(Engine::TRANSIENT); silence("changement de mode");
    Engine::start(Engine::MIDI); silence("l'ancienne note revient");
    run(400000);
    midi({0x90, 60, 127}); run(50000); Engine::stop(); silence("arret");
    midi({0x90, 62, 127}); Engine::start(Engine::MIDI); silence("note recue a l'arret");
    run(400000);
    midi({0x90, 60, 127}); run(50000); Safety::trip(Safety::SCREEN_STOP); silence("STOP", 10);
    CHECK(!Engine::start(Engine::MIDI), "relance sans acquit");
    run(5000); arm(63); silence("acquit");
    Engine::start(Engine::MIDI); silence("relance");

    printf("Flux aleatoire et garbage : limites toujours tenues\n");
    // Tours 4 et 5 : en plus, enveloppes systeme, PERSO / live (Amount compris) et ontime par
    // bobine changes au hasard pendant le jeu, valeurs invalides ou hors bornes comprises.
    auto rndEnv = [&](bool sane) { Envelope e = {(uint16_t) rnd(sane ? 5001 : 6000), (uint16_t) rnd(sane ? 10001 : 12000), (uint8_t) rnd(sane ? 101 : 130), (uint8_t) rnd(sane ? 101 : 130), (uint16_t) rnd(sane ? 5001 : 6000)}; return e; };
    for (int round = 0; round < 5; round++)
    {
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        run(10000);
        CoilLimits r[COIL_COUNT];
        for (uint32_t i = 0; i < COIL_COUNT; i++)
        {
            r[i].maxOntimeUS = 10 + rnd(400); r[i].minOntimeUS = rnd(10); r[i].minOfftimeUS = 10 + rnd(200); r[i].maxDutyPerm = 5 + rnd(150); r[i].maxVoices = 1 + rnd(16);
            r[i] = r[i].sanitized();
            CHECK(Output::all[i].configure(r[i]), "config");
        }
        arm(63); Engine::setNoteLevel(100); clearPins();
        cfg.envMode = 0; Engine::setMidi(cfg);
        for (int k = 0; k < 3000; k++)
        {
            int c = rnd(16);
            switch (rnd(round == 2 ? 9 : 8))
            {
                case 0: case 1: case 2: case 3: midi({0x90 + c, (int) rnd(128), (int) rnd(128)}); break;
                case 4: midi({0x80 + c, (int) rnd(128), 0}); break;
                case 5: midi({0xe0 + c, (int) rnd(128), (int) rnd(128)}); break;
                case 6: midi({0xb0 + c, (int) rnd(120), (int) rnd(128)}); break;
                case 7: midi({0xc0 + c, (int) rnd(128)}); break;
                case 8: for (int q = 0; q < 8; q++) midi({(int) rnd(256)}, rnd(2) ? Engine::USB : Engine::DIN); break;
            }
            if (round >= 3 && !rnd(40))
            {
                switch (rnd(4))
                {
                    case 0: { CoilEnvs ce = {}; ce.mask = rnd(4) ? rnd(64) : rnd(1u << 30); for (Envelope& e : ce.env) e = rndEnv(rnd(4) != 0); Engine::setCoilEnvs(ce); break; }
                    case 1: Engine::setCoilNoteLevel(rnd(COIL_COUNT + 2), rnd(4) ? rnd(101) : rnd(100000)); break;
                    case 2: Engine::setNoteLevel(rnd(4) ? rnd(101) : 0xffffffffu); break;
                    case 3: { MidiConfig m = cfg; for (Envelope& e : m.env) e = rndEnv(rnd(3) != 0); m.envMode = (uint8_t) rnd(8); Engine::setMidi(m); break; }
                }
            }
            run(rnd(3000));
        }
        for (uint32_t i = 0; i < COIL_COUNT; i++) { CHECK(round >= 3 || ch[i].pin.size() > 200, "%zu", ch[i].pin.size()); /* tours 4-5 : ontime au hasard, parfois 0 % */ verify(r[i], i); }
        { int64_t longest = 0; for (uint32_t i = 0; i < COIL_COUNT; i++) for (auto& q : ch[i].pin) longest = q.fall - q.rise > longest ? q.fall - q.rise : longest;
          CHECK(longest <= (int64_t) HARD_MAX_ONTIME_US, "plafond absolu %lld", (long long) longest);
          printf("  tour %d : %zu impulsions bobine 1, la plus longue %lld us\n", round + 1, ch[0].pin.size(), (long long) longest); }
        if (round >= 3) { CoilEnvs none = {}; Engine::setCoilEnvs(none); Engine::setNoteLevel(100); Engine::setMidi(cfg); }
        for (int c = 0; c < 16; c++) midi({0xb0 + c, 64, 0, 0xb0 + c, 120, 0});
        silence("tout coupe");
    }
    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
