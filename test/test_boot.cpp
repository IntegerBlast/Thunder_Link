// Simulation : interface + moteur Transient, avec un faux ecran.
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <deque>
#include "host.h"
#include "fakeflash.h"
#include "fakenet.h"
#include "fakeplayer.h"
#include "../src/engine/Engine.h"
#include "../src/engine/Output.h"
#include "../src/safety/Safety.h"
#include "../src/ui/UI.h"

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int64_t simUS = 1000000;
int64_t esp_timer_get_time() { return simUS; }
void simEnter() {}
void simExit() {}

struct P { int64_t rise; uint32_t on; };
struct Chan { bool busy, conn; int64_t end; void (*cb)(void*); void* arg; std::vector<P> seq, pin; };
static Chan ch[8];
void RMTOut::init(uint32_t c, int, bool, void (*cb)(void*), void* a) { ch[c] = {}; ch[c].cb = cb; ch[c].arg = a; }
void RMTOut::connect(uint32_t c) { ch[c].conn = true; }
int routedPin[8] = {18, 19, 21, 22, 23, 27, -1, -1};
void RMTOut::setPin(uint32_t c, int pin) { RMTOut::forceLow(c); routedPin[c] = pin; }
void RMTOut::forceLow(uint32_t c) { ch[c].conn = false; ch[c].seq.clear(); }
void RMTOut::start(uint32_t c, Sequence& s)
{
    int64_t t = simUS;
    for (uint32_t i = 0; i < s.halves; i++)
    {
        uint32_t h = (i & 1) ? s.words[i / 2] >> 16 : s.words[i / 2] & 0xffff;
        if (h & 0x8000) ch[c].seq.push_back({t, h & 0x7fff});
        t += h & 0x7fff;
    }
    ch[c].busy = true; ch[c].end = t;
}

struct FakeScreen : Port
{
    std::deque<std::pair<int64_t, uint8_t>> out;
    std::string line;
    std::vector<std::string> queued;
    int64_t bootEnd = 0, bootUS = 300000;
    bool booting = false, keep = false, supportsFast = true;
    int rest = 0, fills = 0;
    uint32_t sBaud = 115200, eBaud = 115200; // ecran, ESP32 : differents = octets perdus
    void setBaud(uint32_t b) override { eBaud = b; }
    void reply(std::initializer_list<int> l, int64_t t) { for (int b : l) out.push_back({t, (uint8_t) b}); }
    int read() override
    {
        tick();
        if (eBaud != sBaud) { while (!out.empty() && out.front().first <= simUS) out.pop_front(); return -1; }
        if (out.empty() || out.front().first > simUS) return -1;
        int b = out.front().second; out.pop_front(); return b;
    }
    void boot() { booting = true; bootEnd = simUS + bootUS; fills = 0; sBaud = 115200; }
    void tick()
    {
        if (booting && simUS >= bootEnd)
        {
            booting = false;
            reply({0, 0, 0, 255, 255, 255}, simUS);
            reply({0x88, 255, 255, 255}, simUS + 40000);
            auto q = queued; queued.clear();
            for (auto& c : q) if (!booting) exec(c);
        }
    }
    void exec(const std::string& c)
    {
        if (c == "rest") { rest++; boot(); }
        else if (c == "get dim") reply({0x71, 100, 0, 0, 0, 255, 255, 255}, simUS + 2000);
        else if (c.rfind("fill", 0) == 0) fills++;
        else if (c.rfind("baud=", 0) == 0) { uint32_t b = (uint32_t) atol(c.c_str() + 5); if (supportsFast || b == 115200) sBaud = b; }
    }
    void write(const uint8_t* d, size_t n) override
    {
        if (eBaud != sBaud) { line.clear(); return; } // illisible pour l'ecran
        for (size_t i = 0; i < n; i++)
        {
            line += (char) d[i];
            size_t l = line.size();
            if (l < 3 || line.substr(l - 3) != "\xff\xff\xff") continue;
            std::string c = line.substr(0, l - 3);
            line.clear();
            if (booting) { if (keep) queued.push_back(c); }
            else exec(c);
        }
    }
};

static FakeScreen* scr;
int main()
{
    Safety::init();
    for (uint32_t i = 0; i < COIL_COUNT; i++) { Output::all[i].init(i); Output::all[i].configure(CoilLimits()); }
    Qcw::init();
    Settings::init();
    Engine::init();
    printf("Demarrage de l'ecran : duree, commandes perdues ou gardees, mise sous tension simultanee\n");
    for (int64_t ms : {50, 300, 800, 1400, 1600, 2000, 3000, 5000})
        for (int keep = 0; keep < 2; keep++)
            for (int cold = 0; cold < 2; cold++)
            {
                FakeScreen f; scr = &f;
                f.bootUS = ms * 1000; f.keep = keep;
                if (cold) f.boot();
                UI ui;
                ui.begin(&f);
                int64_t end = simUS + 30000000, readyAt = 0, t0 = simUS;
                while (simUS < end)
                {
                    simUS += 1000;
                    ui.loop(simUS);
                    if (!readyAt && ui.screen.ready() && f.fills >= 10) readyAt = simUS - t0;
                }
                int restBefore = f.rest;
                end = simUS + 20000000;
                while (simUS < end) { simUS += 1000; ui.loop(simUS); }
                CHECK(ui.screen.ready() && f.fills >= 10, "%lld ms %s %s : jamais affiche, %d resets", (long long) ms, keep ? "gardees" : "perdues", cold ? "simultane" : "a chaud", f.rest);
                CHECK(f.rest == restBefore, "%lld ms : resets en boucle", (long long) ms);
                if (readyAt) CHECK(readyAt < 16000000, "%lld ms : affiche apres %lld ms", (long long) ms, (long long) readyAt / 1000);
            }
    printf("Vitesse de la liaison : 921600 une fois pret ; ecran reste rapide ; ecran qui ne suit pas\n");
    for (int k = 0; k < 3; k++)
    {
        FakeScreen f; scr = &f;
        f.bootUS = 800000;
        if (k == 1) f.sBaud = 921600;      // seul l'ESP32 a redemarre, l'ecran est reste rapide
        if (k == 2) f.supportsFast = false; // ecran (ou cablage) qui ne suit pas la vitesse rapide
        UI ui;
        ui.begin(&f);
        int64_t end = simUS + 40000000, readyAt = 0, t0 = simUS;
        while (simUS < end)
        {
            simUS += 1000;
            ui.loop(simUS);
            if (!readyAt && ui.screen.ready() && f.fills >= 10 && f.sBaud == f.eBaud) readyAt = simUS - t0;
        }
        CHECK(ui.screen.ready() && f.fills >= 10 && f.sBaud == f.eBaud, "cas %d : jamais affiche (ecran %u, ESP %u)", k, f.sBaud, f.eBaud);
        CHECK(k == 2 ? ui.screen.baud() == 115200 && ui.screen.fastGivenUp() : ui.screen.baud() == 921600, "cas %d : vitesse %u", k, ui.screen.baud());
        CHECK(readyAt && readyAt < (k == 2 ? 20000000 : 8000000), "cas %d : affiche apres %lld ms", k, (long long) readyAt / 1000);
        int r0 = f.rest; end = simUS + 20000000;
        while (simUS < end) { simUS += 1000; ui.loop(simUS); }
        CHECK(f.rest == r0 && ui.screen.ready(), "cas %d : redemarrages en boucle", k);
    }
    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
