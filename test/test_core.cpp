// Simulation : sorties, limites, securite. La broche simulee tient compte de
// forceLow/connect : c'est bien ce que verrait un oscilloscope.
#include <stdio.h>
#include <deque>
#include <vector>
#include "host.h"
#include "../src/engine/Output.h"
#include "../src/safety/Safety.h"
#include "../src/engine/Qcw.h"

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
    Qcw::init();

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

    printf("QCW : ontime et PWM du buck sur deux sorties (forme de Hammer)\n");
    {
        using F = Qcw::Fire;
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(30000);
        QcwParams p; p.onTimeUS = 14000; p.wick = 20; p.amplitude = 200; p.bps = 25;
        armAll();
        CHECK(Qcw::fire(p) == F::NOT_ARMED && Qcw::idle(), "hors mode QCW : pas de tir");
        CHECK(!Safety::setQcw(true) && !Safety::qcwMode(), "mode QCW refuse bobines armees");
        for (uint32_t i = 0; i < COIL_COUNT; i++) Safety::disarm(i);
        step(10000);
        CHECK(Safety::setQcw(true) && Safety::qcwMode(), "mode QCW");
        CHECK(Safety::arm(Qcw::BUCK_COIL) == Safety::ArmResult::UNUSED, "sortie du buck : jamais armee");
        CHECK(Qcw::fire(p) == F::NOT_ARMED, "QCW desarmee : pas de tir");
        CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK && !ch[Qcw::COIL].connected && !ch[Qcw::CH_ON].connected, "armee : broches a 0 jusqu'au tir");
        clearPins();
        const int64_t t0 = simUS;
        CHECK(Qcw::fire(p) == F::OK && !Qcw::idle(), "tir");
        CHECK(Qcw::fire(p) == F::BUSY, "pas de tir pendant un tir");
        step(30000);
        CHECK(Qcw::idle() && Qcw::shots() == 1, "fin du tir");
        auto& on = ch[Qcw::CH_ON].pin;
        auto& bk = ch[Qcw::CH_BUCK].pin;
        CHECK(on.size() == 1, "%zu", on.size());
        if (on.size() == 1)
        {
            CHECK(on[0].fall - on[0].rise == (int64_t) p.onUS() && p.onUS() == 14000, "ontime %lld", (long long) (on[0].fall - on[0].rise));
            CHECK(on[0].rise - t0 >= 1000 && on[0].rise - t0 <= 1003, "ontime 1 ms apres le debut : %lld", (long long) (on[0].rise - t0));
            // Buck : le niveau de Hammer, a 1 us pres en moyenne ; fini avant la fin de l'ontime.
            int64_t sum = 0, want = 0, longest = 0;
            for (auto& q : bk)
            {
                sum += q.fall - q.rise;
                longest = q.fall - q.rise > longest ? q.fall - q.rise : longest;
                CHECK(q.fall <= on[0].fall - 900 && q.rise >= t0, "buck hors du tir");
            }
            for (uint32_t t = 0; t < p.buckEndUS(); t += Qcw::PERIOD_US) want += p.level(t) * Qcw::PERIOD_US;
            CHECK(sum * 255 >= want - 255 && sum * 255 <= want + 255, "buck : %lld us haut, attendu %lld", (long long) sum, (long long) (want / 255));
            CHECK(longest <= 64, "PWM : haut %lld us d'affilee", (long long) longest);
            // Haut de la rampe : rapport cyclique proche de (WICK + AMPLITUDE) / 255 = 86 %.
            const int64_t a = t0 + 2000 + 10000 - 640;
            int64_t top = 0;
            for (auto& q : bk) if (q.rise >= a && q.rise < a + 640) top += q.fall - q.rise;
            CHECK(top * 255 >= (int64_t) 640 * 205 && top * 255 <= (int64_t) 640 * 225, "sommet : %lld us sur 640", (long long) top);
            printf("  ontime %lld us, buck %lld us haut (attendu %lld), sommet %lld %%\n", (long long) (on[0].fall - on[0].rise),
                   (long long) sum, (long long) (want / 255), (long long) (top * 100 / 640));
        }
        CHECK(Qcw::fire(p) == F::TOO_SOON, "moins de 40 ms apres le tir precedent");
        step(10000);
        CHECK(Qcw::fire(p) == F::OK, "40 ms apres : tir");
        step(40000);

        // Desarmement en plein tir : les deux broches tombent tout de suite, pas de reprise.
        clearPins();
        CHECK(Qcw::fire(p) == F::OK, "tir");
        step(5000);
        int64_t td = simUS;
        Safety::disarm(Qcw::COIL);
        CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::BUSY, "rearmement pendant la fin du tir");
        step(30000);
        CHECK(!on.empty() && on.back().fall <= td && !bk.empty() && bk.back().fall <= td, "desarmement : broches a 0");
        CHECK(Qcw::idle(), "tir abandonne");

        // Arret en plein tir.
        CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK, "rearmement");
        step(30000);
        clearPins();
        CHECK(Qcw::fire(p) == F::OK, "tir");
        step(7000);
        td = simUS;
        Safety::trip(Safety::INTERNAL);
        step(30000);
        CHECK(!on.empty() && on.back().fall <= td && !bk.empty() && bk.back().fall <= td && !Safety::isArmed(Qcw::COIL), "arret : broches a 0, desarmee");
        CHECK(Qcw::fire(p) == F::NOT_ARMED, "pas de tir apres un arret");
        CHECK(Safety::acknowledge(), "acquit");

        // DESCENTE : montee et descente se partagent l'ontime, qui ne change pas.
        {
            QcwParams q; q.onTimeUS = 14000;
            CHECK(q.rampUS() == 10000 && q.downUS() == 2000, "Hammer : descente = montee / 5");
            q.downPct = 100; q = q.sanitized();
            CHECK(q.rampUS() == 6000 && q.downUS() == 6000 && q.onUS() == 14000 && q.buckEndUS() == 14000, "descente = montee");
            q.downPct = 0; q = q.sanitized();
            CHECK(q.downPct == 5 && q.rampUS() + q.downUS() == 12000 && q.onUS() == 14000 && q.level(2000 + q.rampUS() + q.downUS()) == 0, "descente 5 %%");
            q.onTimeUS = 1; q = q.sanitized();
            CHECK(q.onTimeUS == QcwParams::MIN_ON_US && q.rampUS() > 0 && q.downUS() > 0, "ontime minimal");
            // Tir avec descente = montee : buck exact, fini avant l'ontime.
            QcwParams e = p; e.downPct = 100;
            CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK, "armement");
            step(50000);
            clearPins();
            const int64_t te = simUS;
            CHECK(Qcw::fire(e) == F::OK, "tir descente 100 %%");
            step(40000);
            int64_t sum = 0, want = 0;
            for (auto& q2 : ch[Qcw::CH_BUCK].pin) { sum += q2.fall - q2.rise; CHECK(q2.rise >= te && q2.fall <= te + 1000 + 14000, "buck hors du tir"); }
            for (uint32_t t = 0; t < e.buckEndUS(); t += Qcw::PERIOD_US) want += e.level(t) * Qcw::PERIOD_US;
            CHECK(ch[Qcw::CH_ON].pin.size() == 1 && ch[Qcw::CH_ON].pin[0].fall - ch[Qcw::CH_ON].pin[0].rise == 14000, "ontime inchange");
            CHECK(sum * 255 >= want - 255 && sum * 255 <= want + 255, "buck descente 100 %% : %lld us haut, attendu %lld", (long long) sum, (long long) (want / 255));
            Safety::disarm(Qcw::COIL);
            step(10000);
        }

        // Valeurs aberrantes : bornees par les plafonds QCW.
        QcwParams big; big.onTimeUS = 1000000; big.wick = 255; big.amplitude = 1000; big.bps = 1000; big.downPct = 1000;
        const QcwParams b = big.sanitized();
        CHECK(b.onTimeUS == QCW_MAX_ON_US && b.downPct == QcwParams::MAX_DOWN_PCT && b.wick == QCW_MAX_WICK && b.peak() == QCW_MAX_LEVEL && b.bps == 25 && b.onUS() == QCW_MAX_ON_US, "plafonds QCW");
        CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK, "armement");
        step(10000);
        clearPins();
        CHECK(Qcw::fire(big) == F::OK, "tir au maximum");
        step(60000);
        CHECK(on.size() == 1 && on[0].fall - on[0].rise == (int64_t) QCW_MAX_ON_US, "ontime au plafond");
        for (auto& q : bk) CHECK(q.fall - q.rise <= 64, "buck");
        Safety::disarm(Qcw::COIL);
        step(10000);

        // Cablage : les canaux QCW suivent les sorties des bobines 2 et 3 (sorties 2 et 3 par defaut).
        const uint8_t id[COIL_COUNT] = {0, 1, 2, 3, 4, 5}, sw[COIL_COUNT] = {3, 5, 2, 0, 4, 1};
        CHECK(Safety::route(sw) && routedPin[Qcw::CH_ON] == PIN_OUTPUTS[sw[Qcw::COIL]] && routedPin[Qcw::CH_BUCK] == PIN_OUTPUTS[sw[Qcw::BUCK_COIL]], "QCW : sorties choisies");
        CHECK(Safety::route(id) && Qcw::COIL == 1 && Qcw::BUCK_COIL == 2 && routedPin[Qcw::CH_ON] == PIN_OUTPUTS[1] && routedPin[Qcw::CH_BUCK] == PIN_OUTPUTS[2], "QCW : cablage par defaut");

        // Fin du buck jamais signalee (vu sur la carte le 2026-12-06) : le filet de securite
        // libere la QCW apres QCW_MAX_ON_US + RESCUE_US, broches a 0, et les tirs reprennent.
        {
            CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK, "armement");
            step(50000);
            void (*cbBuck)(void*) = ch[Qcw::CH_BUCK].cb;
            ch[Qcw::CH_BUCK].cb = [](void*) {};
            const uint32_t r0 = Qcw::rescues();
            CHECK(Qcw::fire(p) == F::OK, "tir");
            step(30000);
            Qcw::settle();
            CHECK(!Qcw::idle() && Qcw::rescues() == r0, "pas encore : tir cense durer");
            step(QCW_MAX_ON_US + Qcw::RESCUE_US);
            const int64_t tr = simUS;
            Qcw::settle();
            CHECK(Qcw::idle() && Qcw::rescues() == r0 + 1 && !ch[Qcw::CH_ON].connected && !ch[Qcw::CH_BUCK].connected, "filet : QCW liberee");
            ch[Qcw::CH_BUCK].cb = cbBuck;
            clearPins();
            CHECK(Qcw::fire(p) == F::OK, "tir apres le filet");
            step(40000);
            CHECK(ch[Qcw::CH_ON].pin.size() == 1 && ch[Qcw::CH_ON].pin[0].rise > tr && Qcw::idle(), "tir normal ensuite");
            Safety::disarm(Qcw::COIL);
            step(10000);
        }

        // Retour au mode normal : la bobine retrouve sa sortie, plus de tir QCW.
        CHECK(Safety::setQcw(false) && !Safety::qcwMode(), "sortie du mode QCW");
        CHECK(Safety::arm(Qcw::COIL) == Safety::ArmResult::OK && ch[Qcw::COIL].connected && Qcw::fire(p) == F::NOT_ARMED, "bobine normale");
        Safety::disarm(Qcw::COIL);
    }

    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
