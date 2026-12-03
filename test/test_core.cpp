// Simulation : sorties, limites, securite. La broche simulee tient compte de
// forceLow/connect : c'est bien ce que verrait un oscilloscope.
#include <stdio.h>
#include <deque>
#include <vector>
#include "host.h"
#include "../src/engine/Output.h"
#include "../src/safety/Safety.h"

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int64_t simUS = 5000000000LL; // > 2^32
static uint32_t rng = 1;
static uint32_t rnd(uint32_t n) { rng = rng * 1664525 + 1013904223; return (rng >> 8) % n; }
static int sub;
int64_t esp_timer_get_time() { if (++sub >= 6) { sub = 0; simUS++; } return simUS; }

struct Pulsed { int64_t rise, fall; };
struct Chan { bool busy, connected; int64_t end; std::vector<Pulsed> seq; std::vector<Pulsed> pin; void (*cb)(void*); void* arg; };
static Chan ch[8];
static int latency = 0, crit = 0;
static bool inISR = false;

void RMTOut::init(uint32_t c, int, bool, void (*cb)(void*), void* a) { ch[c] = {}; ch[c].cb = cb; ch[c].arg = a; }
void RMTOut::connect(uint32_t c) { CHECK(!ch[c].busy, "reconnexion pendant une sequence"); ch[c].connected = true; }
int routedPin[8] = {18, 19, 21, 22, 23, 27, -1, -1};
void RMTOut::setPin(uint32_t c, int pin) { RMTOut::forceLow(c); routedPin[c] = pin; }
void RMTOut::forceLow(uint32_t c)
{
    for (auto& p : ch[c].seq)
        if (ch[c].connected && p.rise < simUS) ch[c].pin.push_back({p.rise, p.fall < simUS ? p.fall : simUS});
    ch[c].seq.clear();
    ch[c].connected = false;
}
void RMTOut::start(uint32_t c, Sequence& s)
{
    CHECK(!ch[c].busy, "RMT relance");
    int64_t t = simUS + 1;
    ch[c].seq.clear();
    for (uint32_t i = 0; i < s.halves; i++)
    {
        uint32_t h = (i & 1) ? s.words[i / 2] >> 16 : s.words[i / 2] & 0xffff;
        CHECK(h & 0x7fff, "duree nulle");
        if (h & 0x8000) ch[c].seq.push_back({t, t + (h & 0x7fff)});
        t += h & 0x7fff;
    }
    ch[c].busy = true;
    ch[c].end = t;
    if (latency) ch[c].end += rnd(latency);
}
static void isrs()
{
    if (inISR || crit) return;
    inISR = true;
    for (auto& c : ch)
        if (c.busy && c.end <= simUS)
        {
            c.busy = false;
            if (c.connected) c.pin.insert(c.pin.end(), c.seq.begin(), c.seq.end());
            c.seq.clear();
            c.cb(c.arg);
        }
    inISR = false;
}
void simEnter() { crit++; }
void simExit() { crit--; }

static bool estop = true, screen = true, engine = true;
static void step(int64_t us)
{
    for (int64_t i = 0; i < us; i++)
    {
        simUS++;
        isrs();
        if (simUS % 1000 == 0)
        {
            if (screen) Safety::screenAlive(simUS);
            if (engine) Safety::engineAlive(simUS);
            Safety::tick(simUS, estop);
        }
    }
}
static void clearPins() { for (auto& c : ch) c.pin.clear(); }
static void armAll()
{
    step(5000);
    CHECK(Safety::acknowledge(), "acquit, conditions %x", Safety::activeConditions());
    for (uint32_t i = 0; i < COIL_COUNT; i++) CHECK(Safety::arm(i) == Safety::ArmResult::OK, "armement %u", i);
}
static void feed(int64_t until, int density)
{
    static int64_t next[COIL_COUNT];
    while (simUS < until)
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            if (next[c] < simUS) next[c] = simUS;
            while (next[c] < simUS + 5000 && Output::all[c].space() > 2)
            {
                Output::all[c].push({next[c], 1 + rnd(1500)});
                next[c] += rnd(density);
            }
        }
        step(200);
    }
}
static void verify(uint32_t c, const CoilLimits& l)
{
    auto& p = ch[c].pin;
    int64_t worst = 0;
    const int64_t W = 100000;
    size_t a = 0;
    int64_t sum = 0;
    for (size_t i = 0; i < p.size(); i++)
    {
        CHECK(p[i].fall - p[i].rise <= l.maxOntimeUS, "bobine %u ontime %lld", c, (long long) (p[i].fall - p[i].rise));
        if (i) CHECK(p[i].rise - p[i - 1].fall >= l.minOfftimeUS, "bobine %u offtime %lld", c, (long long) (p[i].rise - p[i - 1].fall));
        sum += p[i].fall - p[i].rise;
        while (p[a].fall <= p[i].fall - W) { sum -= p[a].fall - p[a].rise; a++; }
        int64_t partial = p[i].fall - W - p[a].rise; // partie hors fenetre
        int64_t in = sum - (partial > 0 ? partial : 0);
        if (in > worst) worst = in;
    }
    int64_t bound = l.maxDutyPerm * W / 1000; // strict, aucune reserve
    CHECK(worst <= bound, "bobine %u : %lld us sur 100 ms, borne %lld", c, (long long) worst, (long long) bound);
    Output::Stats s = Output::all[c].stats();
    printf("  bobine %u : %zu impulsions, pire 100 ms %.1f %% (limite %.1f %%), refus retard/off/duty %u/%u/%u\n", c, p.size(), worst / 1000.0, l.maxDutyPerm / 10.0, s.droppedLate, s.droppedOff, s.droppedDuty);
}

int main()
{
    Safety::init();
    for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].init(i);

    printf("Demarrage : rien ne peut tirer\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++)
    {
        CHECK(Output::all[i].configure(CoilLimits()), "config");
        CHECK(Safety::arm(i) == Safety::ArmResult::NOT_READY, "arme sans verification");
        CHECK(!Output::all[i].push({simUS + 100, 5}), "impulsion acceptee");
    }
    step(20000);
    for (auto& c : ch) CHECK(c.pin.empty(), "impulsion");

    printf("Plafonds absolus\n");
    CoilLimits crazy; crazy.maxOntimeUS = 1000000; crazy.minOfftimeUS = 0; crazy.maxDutyPerm = 1000;
    CHECK(Output::all[0].configure(crazy), "config");
    CHECK(Output::all[0].limits().maxOntimeUS == HARD_MAX_ONTIME_US && Output::all[0].limits().minOfftimeUS == HARD_MIN_OFFTIME_US && Output::all[0].limits().maxDutyPerm == HARD_MAX_DUTY_PERM, "plafonds");

    printf("Precision (1 kHz, 50 us)\n");
    CoilLimits l; l.maxOntimeUS = 100; l.minOfftimeUS = 50; l.maxDutyPerm = 100;
    for (uint32_t i = 0; i < COIL_COUNT; i++) CHECK(Output::all[i].configure(l), "config");
    armAll();
    CHECK(!Output::all[0].configure(l), "profil modifie bobine armee");
    latency = 6;
    int64_t t0 = simUS + 10000;
    for (int k = 0; k < 2000; k++) { while (!Output::all[0].space() || t0 + k * 1000 > simUS + 5000) step(200); Output::all[0].push({t0 + k * 1000, 50}); }
    step(20000);
    CHECK(ch[0].pin.size() == 2000, "%zu", ch[0].pin.size());
    int64_t dev = 0;
    for (size_t k = 0; k < ch[0].pin.size(); k++)
    {
        int64_t d = ch[0].pin[k].rise - (t0 + (int64_t) k * 1000);
        if (d < 0) d = -d;
        if (d > dev) dev = d;
        CHECK(ch[0].pin[k].fall - ch[0].pin[k].rise == 50, "ontime");
    }
    CHECK(dev <= 10, "%lld", (long long) dev);
    printf("  ecart maximal %lld us\n", (long long) dev);

    printf("Cablage des sorties : permutation seulement, bobines desarmees\n");
    {
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(10000);
        const uint8_t id[COIL_COUNT] = {0, 1, 2, 3, 4, 5}, sw[COIL_COUNT] = {1, 0, 2, 3, 4, 5};
        const uint8_t dup[COIL_COUNT] = {0, 0, 2, 3, 4, 5}, out[COIL_COUNT] = {0, 1, 2, 3, 4, 9};
        CHECK(!Safety::route(dup) && !Safety::route(out) && Safety::outputOf(0) == 0, "refus : deux bobines sur une sortie, sortie inexistante");
        CHECK(Safety::route(sw) && Safety::outputOf(0) == 1 && Safety::outputOf(1) == 0 && routedPin[0] == PIN_OUTPUTS[1] && routedPin[1] == PIN_OUTPUTS[0], "echange des sorties 1 et 2");
        armAll();
        CHECK(!Safety::route(id) && Safety::outputOf(0) == 1 && routedPin[0] == PIN_OUTPUTS[1], "refus : bobine armee");
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(10000);
        CHECK(Safety::route(id) && routedPin[0] == PIN_OUTPUTS[0] && routedPin[1] == PIN_OUTPUTS[1], "retour au cablage par defaut");
    }

    printf("Ontime minimum : plus court, pas d'impulsion\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
    step(10000);
    { CoilLimits m = l; m.minOntimeUS = 20; CHECK(Output::all[0].configure(m), "config"); }
    armAll(); clearPins();
    for (int k = 0; k < 10; k++) { Output::all[0].push({simUS + 2000, 19}); Output::all[0].push({simUS + 4000, 20}); step(10000); }
    CHECK(ch[0].pin.size() == 10, "%zu", ch[0].pin.size());
    for (auto& q : ch[0].pin) CHECK(q.fall - q.rise == 20, "%lld", (long long) (q.fall - q.rise));

    printf("Valeurs aberrantes : ontime enorme, nul, dates en desordre\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
    step(10000);
    { CoilLimits m; m.maxOntimeUS = 300; m.minOfftimeUS = 100; m.maxDutyPerm = 200; CHECK(Output::all[0].configure(m), "config");
      armAll(); clearPins();
      const uint32_t crazy[] = {0xffffffffu, 0x80000000u, 0x7fffffffu, 65535, 32768, 1001, 0, 1};
      int64_t t = simUS + 3000;
      for (uint32_t v : crazy) { Output::all[0].push({t, v}); t += 2000; }
      Output::all[0].push({simUS - 500000, 0xffffffffu}); // tres en retard
      Output::all[0].push({simUS + 1000, 0xffffffffu});    // avant la precedente
      step(40000);
      CHECK(!ch[0].pin.empty(), "rien n'est sorti");
      for (auto& q : ch[0].pin) CHECK(q.fall - q.rise <= 300, "ontime %lld", (long long) (q.fall - q.rise));
      for (size_t k = 1; k < ch[0].pin.size(); k++) CHECK(ch[0].pin[k].rise - ch[0].pin[k - 1].fall >= 100, "offtime"); }

    printf("Charge aleatoire, interruptions retardees\n");
    for (int lat : {1, 20, 200})
    {
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(10000);
        CoilLimits r[COIL_COUNT];
        for (uint32_t i = 0; i < COIL_COUNT; i++)
        {
            r[i].maxOntimeUS = 10 + rnd(990); r[i].minOfftimeUS = 10 + rnd(300); r[i].maxDutyPerm = 5 + rnd(195);
            CHECK(Output::all[i].configure(r[i]), "config");
        }
        clearPins(); armAll(); latency = lat;
        feed(simUS + 2000000, 1200);
        step(300000); // moteur fige, interruptions vivantes
        feed(simUS + 500000, 200);
        for (uint32_t i = 0; i < COIL_COUNT; i++) verify(i, r[i]);
    }

    printf("Chaque cause d'arret coupe, desarme et exige un acquit\n");
    latency = 5;
    for (int cause = 0; cause < 6; cause++)
    {
        step(10000);
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(5000);
        for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].configure(l);
        armAll(); clearPins();
        feed(simUS + 50000, 800);
        int64_t t = simUS, allowed = 1;
        switch (cause)
        {
            case 0: estop = false; allowed = 4000; break;
            case 1: screen = false; allowed = SCREEN_TIMEOUT_US + 2000; break;
            case 2: engine = false; allowed = ENGINE_TIMEOUT_US + 2000; break;
            case 3: Safety::trip(Safety::SCREEN_STOP); break;
            case 4: Safety::trip(Safety::WEB_STOP); break;
            case 5: Safety::trip(Safety::INTERNAL); break;
        }
        feed(simUS + 900000, 800);
        CHECK(Safety::armedMask() == 0, "cause %d : arme", cause);
        CHECK(Safety::tripCauses() != 0, "cause %d : non memorisee", cause);
        for (uint32_t i = 0; i < COIL_COUNT; i++)
        {
            CHECK(ch[i].pin.size() > 3, "cause %d : ne jouait pas", cause);
            if (!ch[i].pin.empty()) CHECK(ch[i].pin.back().fall <= t + allowed, "cause %d : tire encore %lld us apres", cause, (long long) (ch[i].pin.back().fall - t));
            CHECK(Safety::arm(i) != Safety::ArmResult::OK, "cause %d : rearme sans acquit", cause);
        }
        if (cause < 3) CHECK(!Safety::acknowledge(), "cause %d : acquit alors que la cause est presente", cause);
        estop = screen = engine = true;
        step(10000);
        CHECK(Safety::armedMask() == 0, "rearmement automatique");
    }

    printf("Parasite court sur l'E-stop : pas d'arret ; bobine seule desarmee\n");
    for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].configure(l);
    armAll();
    estop = false; step(1500); estop = true; step(5000);
    CHECK(Safety::armedMask() == 63, "%x", Safety::armedMask());
    Safety::disarm(2);
    clearPins(); feed(simUS + 100000, 800);
    CHECK(ch[2].pin.empty(), "bobine 3 tire desarmee");
    CHECK(!ch[1].pin.empty(), "bobine 2 muette");

    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
