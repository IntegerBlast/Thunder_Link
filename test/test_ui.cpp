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
    std::deque<std::pair<int64_t, uint8_t>> out; // date, octet
    std::string line;
    int64_t busyUS = 0;
    bool dead = false, badCmd = false;
    uint32_t sBaud = 115200, eBaud = 115200;
    void setBaud(uint32_t b) override { eBaud = b; }
    int fx = 0, fy = 0, rest = 0, maxPacket = 0, pending = 0;
    std::vector<std::string> log;
    void reply(std::initializer_list<int> l, int64_t t) { for (int b : l) out.push_back({t, (uint8_t) b}); }
    int read() override
    {
        if (!dead && eBaud != sBaud) { while (!out.empty() && out.front().first <= simUS) out.pop_front(); return -1; }
        if (dead || out.empty() || out.front().first > simUS) return -1;
        int b = out.front().second; out.pop_front(); return b;
    }
    void val(int v) { reply({0x71, v & 255, v >> 8, 0, 0, 255, 255, 255}, busyUS); }
    void write(const uint8_t* d, size_t n) override
    {
        if (dead) return;
        if (eBaud != sBaud) { line.clear(); return; }
        pending += (int) n;
        for (size_t i = 0; i < n; i++)
        {
            line += (char) d[i];
            size_t l = line.size();
            if (l < 3 || line.substr(l - 3) != "\xff\xff\xff") continue;
            std::string c = line.substr(0, l - 3);
            line.clear();
            if (busyUS < simUS) busyUS = simUS;
            busyUS += (int64_t) (c.size() + 3) * 10000000 / sBaud + 500; // liaison + dessin
            log.push_back(c);
            if (c.size() > 130) { badCmd = true; printf("  trop long : %s\n", c.c_str()); }
            if (c.rfind("baud=", 0) == 0) sBaud = (uint32_t) atol(c.c_str() + 5);
            else if (c == "rest") { sBaud = 115200; rest++; reply({0, 0, 0, 255, 255, 255, 0x88, 255, 255, 255}, busyUS + 300000); }
            else if (c == "get tch0") val(fx);
            else if (c == "get tch1") val(fy);
            else if (c == "get dim") { val(100); if (pending > maxPacket) maxPacket = pending; pending = 0; }
            else if (c.rfind("xstr", 0) == 0) checkText(c);
            else if (c.rfind("fill", 0) == 0) { int x, y, w, h, k; if (sscanf(c.c_str(), "fill %d,%d,%d,%d,%d", &x, &y, &w, &h, &k) != 5 || x < 0 || y < 0 || w < 1 || h < 1 || x + w > 800 || y + h > 480) { badCmd = true; printf("  hors ecran : %s\n", c.c_str()); } }
        }
    }
    // Ce que l'ecran reel ferait du texte : codage de la police, largeur, hauteur.
    void checkText(const std::string& c)
    {
        int x, y, w, h, f, n = 0, q = 0;
        for (char k : c) q += k == '"';
        if (q != 2 || sscanf(c.c_str(), "xstr %d,%d,%d,%d,%d,%n", &x, &y, &w, &h, &f, &n) != 5 || f < 0 || f > 2 || x < 0 || y < 0 || x + w > 800 || y + h > 480) { badCmd = true; printf("  texte invalide : %s\n", c.c_str()); return; }
        std::string t = c.substr(c.find('"') + 1);
        t.pop_back();
        int width = 0;
        unsigned prev = 0;
        for (size_t i = 0; i < t.size(); )
        {
            unsigned ch = (unsigned char) t[i++];
            if (FONT_UTF8[f] && ch >= 0x80)
            {
                bool ok = (ch & 0xe0) == 0xc0 && i < t.size() && ((unsigned char) t[i] & 0xc0) == 0x80;
                if (!ok) { badCmd = true; printf("  UTF-8 casse : %s\n", c.c_str()); return; }
                ch = (ch & 0x1f) << 6 | ((unsigned char) t[i++] & 0x3f);
            }
            if (ch < 0x20 || ch > 0xfe || !FONT_WIDTH[f][ch - 0x20]) { badCmd = true; printf("  caractere absent %x : %s\n", ch, c.c_str()); return; }
            width += FONT_WIDTH[f][ch - 0x20];
            // Double codage : un "A" tilde/circonflexe suivi d'un octet de suite.
            if ((prev == 0xc3 || prev == 0xc2) && ch >= 0x80 && ch < 0xc0) { badCmd = true; printf("  double codage : %s\n", c.c_str()); }
            prev = ch;
        }
        if (width > w || FONT_HEIGHT[f] > h) { badCmd = true; printf("  deborde (%d>%d, %d>%d) : %s\n", width, w, FONT_HEIGHT[f], h, c.c_str()); }
    }
    // Coordonnees logiques de l'interface -> ecran (mise a l'echelle).
    void touch(int x, int y, bool down)
    {
        if (y < Screen::BAR_Y) x = Screen::sx(x);
        fx = down ? x : 0; fy = down ? y : 0;
        int64_t t = busyUS > simUS ? busyUS : simUS;
        reply({0x67, x >> 8, x & 255, y >> 8, y & 255, down, 255, 255, 255}, t);
    }
    bool has(const std::string& s) { for (auto& c : log) if (c.find(s) != std::string::npos) return true; return false; }
};

static FakeScreen scr;
static UI ui;
static bool estop = true;
static void run(int64_t us)
{
    int64_t end = simUS + us;
    while (simUS < end)
    {
        simUS += 10;
        for (auto& c : ch) if (c.busy && c.end <= simUS) { c.busy = false; if (c.conn) c.pin.insert(c.pin.end(), c.seq.begin(), c.seq.end()); c.seq.clear(); c.cb(c.arg); }
        if (simUS % 1000 == 0) { Safety::tick(simUS, estop); Engine::loop(simUS); ui.loop(simUS); }
    }
}
static int cx(UI::Rect r) { return r.x + r.w / 2; }
static int cy(UI::Rect r) { return r.y + r.h / 2; }
static void tap(UI::Rect r) { scr.touch(cx(r), cy(r), true); run(60000); scr.touch(cx(r), cy(r), false); run(60000); }
// Ancien menu (0 TRANSIENT, 1 MIDI, 2 BOBINES, 3 PROFILS, 4 WI-FI, 5 LECTEUR) par les tuiles
// de l'accueil et la page PARAMETRES. Revient d'abord a l'accueil.
// Lecture / pause : accueil = tuile ETAT, ailleurs le bouton habituel.
static void tapRun() { tap(ui.currentPage() == UI::MENU ? UI::homeRect(4) : UI::runRect()); }

static void goHome() { for (int n = 0; n < 6 && ui.currentPage() != UI::MENU; n++) { tap(UI::backRect()); run(400000); } }
static void goMenu(int i)
{
    goHome();
    if (i == 0 || i == 1) { tap(UI::homeRect(i)); return; }
    if (i == 5) { tap(UI::homeRect(2)); return; }
    tap(UI::homeRect(3)); run(500000);
    tap(UI::setupRect(i - 2));
}

static void holdArm(int c)
{
    UI::Rect r = ui.coilBox(c);
    scr.touch(cx(r), cy(r), true); run(1100000); scr.touch(cx(r), cy(r), false); run(100000);
}
static void type(const char* str, bool num)
{
    for (; *str; str++)
    {
        char want = *str;
        if (want == ' ') { tap(UI::spaceRect()); continue; }
        const char* const* rows = UI::keyRows(num);
        bool done = false;
        for (int r = 0; r < UI::KEYROWS && !done; r++)
            for (int c = 0; rows[r][c] && !done; c++)
                if (rows[r][c] == want) { tap(UI::keyRect(num, r, c)); done = true; }
        CHECK(done, "touche %c absente", want);
    }
}
static void setField(int f, const char* v, bool num) { tap(UI::fieldRect(f)); run(700000); type(v, num); tap(UI::okRect()); run(400000); }
static void clearPins() { for (auto& c : ch) c.pin.clear(); }

int main()
{
    Safety::init();
    memset(flash, 0xff, sizeof(flash));
    flashGuard = [] { return Safety::armedMask() == 0; };
    for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].init(i);
    Qcw::init();
    Settings::init();
    { CoilProfile q; q.setDefault("Essai"); q.maxOntimeUS = 100; q.maxDutyPerm = 50; CHECK(Settings::save(0, q) == Settings::Result::OK, "profil"); }
    Engine::init();
    ui.begin(&scr);

    printf("Demarrage, menu\n");
    run(3000000);
    CHECK(ui.screen.ready(), "ecran");
    CHECK(scr.has("TRANSIENT") && scr.has("EMERGENCY") && scr.has("\"6\"") && scr.has(SIGNATURE_TEXT) && scr.has("Thunder Link " FW_BASE "."), "dessin incomplet");
    CHECK(ESTOP_FITTED || scr.has("E-STOP D"), "avertissement E-stop absent");
    size_t n = scr.log.size();
    run(1000000);
    CHECK(scr.log.size() - n < 12, "redessine sans raison : %zu commandes/s", scr.log.size() - n);

    CHECK(ui.screen.baud() == 921600 && scr.sBaud == 921600, "liaison rapide %u %u", ui.screen.baud(), scr.sBaud);
    printf("Armement : appui court refuse, appui long accepte\n");
    tap(ui.coilBox(0));
    CHECK(!Safety::armedMask(), "arme par un appui court");
    scr.touch(cx(ui.coilBox(0)), cy(ui.coilBox(0)), true); run(650000);
    scr.touch(cx(ui.coilBox(0)), cy(ui.coilBox(0)), false); run(200000);
    CHECK(!Safety::armedMask(), "arme en moins de 800 ms");
    holdArm(0);
    CHECK(Safety::armedMask() == 1, "%x", Safety::armedMask());
    // relachement perdu pendant un maintien : ne doit pas armer
    scr.touch(cx(ui.coilBox(1)), cy(ui.coilBox(1)), true); run(300000);
    scr.fx = scr.fy = 0; run(1500000);
    CHECK(Safety::armedMask() == 1, "arme sans doigt");
    // doigt sorti de la carte
    scr.touch(cx(ui.coilBox(1)), cy(ui.coilBox(1)), true); run(300000);
    scr.fx = Screen::sx(20); scr.fy = 430; run(1500000); scr.touch(20, 430, false); run(100000);
    CHECK(Safety::armedMask() == 1, "arme hors de la carte");

    printf("Rien ne tire avant Lancer ; ontime 0 au depart\n");
    clearPins(); run(500000);
    CHECK(ch[0].pin.empty(), "tire");
    tapRun(); run(500000);
    CHECK(Engine::isRunning() && ch[0].pin.empty(), "ontime non nul au depart");

    printf("Reglages : curseur, boutons\n");
    goMenu(0); run(500000);
    CHECK(ui.currentPage() == UI::TRANSIENT && scr.has("CYCLES"), "page");
    UI::Rect k = UI::trackRect(0);
    scr.touch(k.x + 5, cy(k), true); run(50000);
    for (int x = 5; x <= k.w / 2; x += 5) { scr.fx = Screen::sx(k.x + x); run(20000); }
    run(100000); // le doigt s arrete avant de se lever
    scr.touch(k.x + k.w / 2, cy(k), false); run(100000);
    CHECK(ui.params().ontimeUS >= 48 && ui.params().ontimeUS <= 52, "%u", ui.params().ontimeUS);
    // Relachement perdu pendant un glissement : la valeur ne bouge plus
    uint32_t before = ui.params().freqHz;
    scr.touch(UI::trackRect(1).x + 130, cy(UI::trackRect(1)), true); run(200000);
    uint32_t dragged = ui.params().freqHz;
    CHECK(dragged != before, "%u", dragged);
    scr.fx = scr.fy = 0; run(300000);
    CHECK(ui.params().freqHz == dragged, "relachement perdu : %u -> %u", dragged, ui.params().freqHz);
    while (ui.params().freqHz > 100) { size_t n0 = ui.params().freqHz; tap(UI::minusRect(1)); if (ui.params().freqHz == n0) break; }
    while (ui.params().freqHz < 100) { size_t n0 = ui.params().freqHz; tap(UI::plusRect(1)); if (ui.params().freqHz == n0) break; }
    CHECK(ui.params().freqHz == 100, "%u", ui.params().freqHz);
    uint32_t v = ui.params().ontimeUS;
    tap(UI::plusRect(0)); tap(UI::plusRect(0)); tap(UI::minusRect(0));
    CHECK(ui.params().ontimeUS == v + 1, "%u", ui.params().ontimeUS);
    run(1000000); clearPins(); run(1000000);
    CHECK(ch[0].pin.size() >= 99 && ch[0].pin.size() <= 101, "%zu", ch[0].pin.size());
    CHECK(ch[0].pin.back().on == v + 1, "%u", ch[0].pin.back().on);
    CHECK(ch[1].pin.empty(), "bobine desarmee tire");
    int64_t worst = 0;
    for (size_t i = 1; i < ch[0].pin.size(); i++) { int64_t d = llabs(ch[0].pin[i].rise - ch[0].pin[i - 1].rise - 10000); if (d > worst) worst = d; }
    CHECK(worst <= 20, "gigue %lld", (long long) worst);

    printf("Limite de duty : ontime reduit, sans trous\n");
    TransientParams q = ui.params(); q.freqHz = 900; q.ontimeUS = 100;
    Engine::setTransient(q); run(2000000); clearPins(); run(1000000);
    uint64_t sum = 0; for (auto& x : ch[0].pin) sum += x.on;
    CHECK(sum <= 50000 && sum > 40000, "%llu", (unsigned long long) sum);
    CHECK(ch[0].pin.size() >= 898 && ch[0].pin.size() <= 902, "trous : %zu", ch[0].pin.size());
    printf("  900 Hz : duty %.2f %% pour une limite de 5 %%\n", sum / 10000.0);

    printf("Bursts : 10 cycles, 200 ms de pause\n");
    q.freqHz = 100; q.burstCycles = 10; q.burstPauseMS = 200;
    Engine::setTransient(q); run(3000000); clearPins(); run(3000000);
    int gaps = 0, inside = 0; bool wrong = false;
    for (size_t i = 1; i < ch[0].pin.size(); i++)
    {
        int64_t d = ch[0].pin[i].rise - ch[0].pin[i - 1].rise;
        if (d > 100000) { if (gaps && inside != 9) wrong = true; gaps++; inside = 0; } else inside++;
    }
    CHECK(gaps == 10 || gaps == 9, "%d", gaps);
    CHECK(!wrong, "cycles");

    printf("STOP (page web), pendant un glissement aussi\n");
    scr.touch(k.x + 50, cy(k), true); run(40000);
    int64_t t = simUS;
    Safety::trip(Safety::WEB_STOP); Engine::stop(); run(200000);
    CHECK(!Safety::armedMask() && !Engine::isRunning(), "pas arrete");
    for (auto& c : ch) if (!c.pin.empty()) CHECK(c.pin.back().rise < t + 60000, "tire %lld us apres", (long long) (c.pin.back().rise - t));
    scr.touch(720, 200, false); run(100000);
    tapRun();
    CHECK(!Engine::isRunning(), "relance sans acquit");
    goHome();
    holdArm(0);
    CHECK(!Safety::armedMask(), "arme sans acquit");
    run(3000000);
    tap(UI::ackRect());
    CHECK(!Safety::tripCauses(), "acquit");
    run(500000);
    CHECK(!Engine::isRunning() && !Safety::armedMask(), "reparti tout seul");

    printf("E-stop physique\n");
    holdArm(2);
    CHECK(Safety::armedMask() == 4, "%x", Safety::armedMask());
    estop = false; run(20000);
    CHECK(!Safety::armedMask(), "arme");
    tap(UI::ackRect());
    CHECK(Safety::tripCauses(), "acquitte E-stop ouvert");
    estop = true; run(3000000); tap(UI::ackRect());
    CHECK(!Safety::tripCauses(), "acquit");

    printf("Ecran debranche puis rebranche\n");
    holdArm(3); tapRun();
    CHECK(Safety::armedMask() == 8 && Engine::isRunning(), "%x", Safety::armedMask());
    scr.dead = true; run(1200000);
    CHECK(!Safety::armedMask() && !Engine::isRunning(), "continue sans ecran");
    run(5000000);
    scr.dead = false; scr.sBaud = 115200; scr.line.clear(); scr.out.clear(); scr.log.clear(); scr.pending = 0; scr.fx = scr.fy = 0;
    run(5000000);
    CHECK(ui.screen.ready() && scr.has(SIGNATURE_TEXT) && scr.has("Thunder Link " FW_BASE "."), "pas redessine");
    CHECK(!Safety::armedMask(), "rearme");

    printf("Page Bobines, retour\n");
    goMenu(2); run(500000);
    CHECK(ui.currentPage() == UI::COILS && scr.has("OFFTIME") && scr.has("Coil 6"), "table");
    // Alerte « Desarmer toutes les bobines » : la toucher desarme tout.
    { uint32_t before = Safety::tripCauses(); if (before) { Safety::acknowledge(); run(300000); }
      goHome(); holdArm(0); holdArm(2); goMenu(2); run(800000);
      CHECK(Safety::armedMask() == 5, "armees %x", Safety::armedMask());
      tap(UI::coilCountRect()); run(300000);
      CHECK(strstr(ui.message(), "Disarm") && strstr(ui.message(), "TAP HERE"), "alerte : %s", ui.message());
      run(3000000); CHECK(ui.message()[0], "alerte encore la apres 3 s");
      tap(UI::ackRect()); run(300000);
      CHECK(!Safety::armedMask() && !strcmp(ui.message(), "Coils disarmed"), "desarme par l'alerte (%x, %s)", Safety::armedMask(), ui.message());
      tap(UI::ackRect()); run(300000); CHECK(!Safety::armedMask(), "");
      // Registre : TOUS -> GRAVE -> MEDIUM -> AIGU -> TOUS, enregistre ; refuse bobine armee.
      CHECK(Settings::coilReg(1) == Regs::TOUS, "registre de depart %u", Settings::coilReg(1));
      tap(UI::coilRegRect(1)); run(600000);
      CHECK(Settings::coilReg(1) == Regs::GRAVE && scr.has("LOW"), "grave : %u", Settings::coilReg(1));
      tap(UI::coilRegRect(1)); run(600000);
      CHECK(Settings::coilReg(1) == Regs::MEDIUM && scr.has("MID"), "medium : %u", Settings::coilReg(1));
      CHECK(ui.currentPage() == UI::COILS, "reste sur BOBINES");
      CHECK(Safety::arm(0) == Safety::ArmResult::OK, "armer 1"); run(300000);
      tap(UI::coilRegRect(1)); run(600000);
      CHECK(Settings::coilReg(1) == Regs::MEDIUM && strstr(ui.message(), "Disarm"), "armee : %u %s", Settings::coilReg(1), ui.message());
      Safety::disarm(0); run(300000); tap(UI::ackRect()); run(300000);
      tap(UI::coilRegRect(1)); run(600000); tap(UI::coilRegRect(1)); run(600000);
      CHECK(Settings::coilReg(1) == Regs::TOUS && Settings::coilReg(0) == Regs::TOUS, "retour a TOUS : %u", Settings::coilReg(1));
      if (before) Safety::trip(before); run(300000); }
    // 4 ou 6 bobines : deux appuis, bobines desarmees ; 5 et 6 ne s'arment plus, ni a l'ecran ni ailleurs.
    { uint32_t before = Safety::tripCauses(); if (before) { Safety::acknowledge(); run(300000); }
      CHECK(scr.has("COILS IN USE: 6") && UI::coilsShown() == 6, "bouton 6");
      tap(UI::coilCountRect()); run(300000);
      CHECK(UI::coilsShown() == 6, "un seul appui : rien");
      tap(UI::coilCountRect()); run(1200000);
      CHECK(UI::coilsShown() == 4 && Settings::coilCount() == 4 && scr.has("COILS IN USE: 4"), "4 bobines");
      CHECK(Safety::arm(4) == Safety::ArmResult::UNUSED && Safety::arm(5) == Safety::ArmResult::UNUSED && !Safety::armedMask(), "5 et 6 hors service");
      UI::Rect h3 = UI::homeCoilRect(3);
      CHECK(h3.x + h3.w <= 658 && h3.w > 140, "4 bobines sur toute la largeur %d %d", h3.x, h3.w);
      { WebState w; run(1000000); WebBridge::getState(w); static char js[WebBridge::JSON_MAX]; WebBridge::json(w, js, sizeof(js));
        int names = 0; for (const char* q = js; (q = strstr(q, "\"name\":")); q++) names++;
        CHECK(w.coils == 4 && names == 4, "page web : %d bobines", names); }
      goHome(); run(1500000);
      holdArm(3); CHECK(Safety::isArmed(3), "bobine 4 armee");
      Safety::disarm(3); run(300000);
      goMenu(2); run(800000);
      holdArm(0); // pas de rangee de bobines ici : rien
      CHECK(Settings::init() && Settings::coilCount() == 4, "garde au redemarrage");
      tap(UI::coilCountRect()); tap(UI::coilCountRect()); run(1200000);
      CHECK(UI::coilsShown() == 6 && Settings::coilCount() == 6 && Safety::usableMask() == 63, "retour a 6");
      if (before) Safety::trip(before); run(300000); }
    // Nommer une bobine : toucher son nom, taper, valider. Vide : nom par defaut.
    tap(UI::coilNameRect(2)); run(800000);
    CHECK(ui.currentPage() == UI::KEYS && scr.has("COIL NAME") && scr.has("Coil 3"), "clavier du nom");
    tap(UI::eraseRect()); for (int k = 0; k < 10; k++) tap(UI::eraseRect());
    type("TOUR", false); tap(UI::okRect()); run(800000);
    CHECK(ui.currentPage() == UI::COILS && !strcmp(Settings::coilName(2), "TOUR") && scr.has("\"TOUR\""), "nommee : %s", Settings::coilName(2));
    { WebState w; run(1000000); WebBridge::getState(w); CHECK(!strcmp(w.coil[2].profile, "TOUR"), "nom sur le web : %s", w.coil[2].profile); }
    tap(UI::coilNameRect(2)); run(600000); for (int k = 0; k < 10; k++) tap(UI::eraseRect());
    tap(UI::okRect()); run(800000);
    CHECK(ui.currentPage() == UI::COILS && !strcmp(Settings::coilName(2), "Coil 3"), "vide : nom par defaut");
    tap(UI::coilNameRect(1)); run(600000); tap(UI::backRect()); run(600000);
    CHECK(ui.currentPage() == UI::COILS && !strcmp(Settings::coilName(1), "Coil 2"), "annuler");
    // Sortie cablee : colonne SORTIE, choix ; sortie deja prise : les deux bobines echangent.
    { CHECK(scr.has("OUTPUT"), "colonne sortie");
      tap(UI::coilOutRect(1)); run(900000);
      CHECK(ui.currentPage() == UI::OUTPICK && scr.has("OUTPUT: Coil 2") && scr.has("GPIO23"), "page sortie");
      tap(UI::outPickRect(4)); run(900000);
      CHECK(ui.currentPage() == UI::COILS && Safety::outputOf(1) == 4 && Safety::outputOf(4) == 1 && Settings::output(1) == 4 && Settings::output(4) == 1, "bobine 2 sur la sortie 5, echange");
      CHECK(routedPin[1] == PIN_OUTPUTS[4] && routedPin[4] == PIN_OUTPUTS[1] && strstr(ui.message(), "output 5"), "broches : %d %d (%s)", routedPin[1], routedPin[4], ui.message());
      tap(UI::coilOutRect(1)); run(900000); tap(UI::outPickRect(1)); run(900000);
      CHECK(Safety::outputOf(1) == 1 && Safety::outputOf(4) == 4 && Settings::output(1) == 1 && routedPin[1] == PIN_OUTPUTS[1], "retour"); }
    // La rangee de bobines n'existe pas ici : un appui long n'y arme rien.
    uint32_t armedBefore = Safety::armedMask();
    holdArm(0);
    CHECK(Safety::armedMask() == armedBefore, "arme par une zone invisible");
    CHECK(ui.currentPage() == UI::KEYS && scr.has("COIL NAME"), "le debut de la ligne ouvre le nom");
    tap(UI::backRect()); run(500000);
    CHECK(ui.currentPage() == UI::COILS, "retour du choix");
    tap(UI::backRect()); run(500000);
    CHECK(ui.currentPage() == UI::SETUP && scr.has("PROFILES") && scr.has("WI-FI"), "retour : PARAMETRES");
    // Aide : cablage et manuel, pages qui tiennent a l'ecran.
    { uint32_t cb = ui.screen.clipped, ov = ui.screen.overflow;
      CHECK(scr.has("WIRING") || scr.has("WIRING") || UI::docCount(0) == 6, "");
      for (int kind = 0; kind < 2; kind++)
      { tap(UI::setupRect(4 + kind)); run(1500000);
        CHECK(ui.currentPage() == UI::DOC && ui.docKind() == kind && ui.docSheet() == 0, "aide %d", kind);
        for (int pg = 1; pg < UI::docCount(kind); pg++) { tap(UI::nextRect()); run(1500000); }
        CHECK(ui.docSheet() == UI::docCount(kind) - 1, "derniere page %d", ui.docSheet());
        tap(UI::nextRect()); run(300000); CHECK(ui.docSheet() == UI::docCount(kind) - 1, "pas au-dela");
        tap(UI::prevRect()); run(800000); CHECK(ui.docSheet() == UI::docCount(kind) - 2, "precedente");
        tap(UI::backRect()); run(800000); CHECK(ui.currentPage() == UI::SETUP, "retour"); }
      for (int pg = 0; pg < UI::docCount(1); pg++) CHECK(UI::manualLines(pg) <= UI::DOC_LINES, "manuel page %d : %d lignes", pg + 1, UI::manualLines(pg));
      CHECK(ui.screen.clipped == cb && ui.screen.overflow == ov, "aide : %u textes coupes, %u perdus", ui.screen.clipped - cb, ui.screen.overflow - ov);
      CHECK(scr.has("GPIO34") && scr.has("GPIO17 (TX)") && scr.has("Player"), "contenu"); }
    // Couleurs : palettes, effet immediat, enregistree seule ; la bobine armee reste verte.
    CHECK(scr.has("COLORS"), "bouton couleurs");
    tap(UI::setupRect(3)); run(1500000);
    CHECK(ui.currentPage() == UI::THEME && scr.has("RADIOACTIVE") && scr.has("AMBER") && UI::themeCount() >= 5 && ui.themeIndex() == 0, "page couleurs");
    { size_t k0 = scr.log.size();
      tap(UI::themeRect(2)); run(600000);
      bool redrawn = false; for (size_t k = k0; k < scr.log.size(); k++) redrawn |= scr.log[k].find("STEEL") != std::string::npos;
      CHECK(ui.themeIndex() == 2 && redrawn, "palette choisie, page redessinee");
      CHECK(Settings::theme() == 0, "pas encore ecrite"); run(1500000);
      CHECK(Settings::theme() == 2, "enregistree seule %u", Settings::theme()); }
    tap(UI::backRect()); run(800000); CHECK(ui.currentPage() == UI::SETUP, "retour parametres");
    tap(UI::backRect()); run(800000);
    { uint32_t before = Safety::tripCauses(); if (before) { Safety::acknowledge(); run(300000); }
      holdArm(5); run(600000);
      char want[48]; snprintf(want, sizeof(want), ",%u,1,1,1,\"6\"", (unsigned) ((0x66 >> 3) << 11 | (0xFF >> 2) << 5 | (0x00 >> 3)));
      CHECK(Safety::isArmed(5) && scr.has(want), "armee : vert quelle que soit la palette (%s)", want);
      Safety::disarm(5); run(300000);
      if (before) Safety::trip(before); run(300000); }
    goMenu(2); tap(UI::backRect()); run(600000); tap(UI::setupRect(3)); run(1200000); tap(UI::themeRect(0)); run(3500000);
    CHECK(ui.themeIndex() == 0 && Settings::theme() == 0, "retour a RADIOACTIF");
    tap(UI::backRect()); run(500000);
    tap(UI::backRect()); run(500000);
    CHECK(ui.currentPage() == UI::MENU && scr.has("SETTINGS") && scr.has("/6\""), "retour");
    { bool r0 = Engine::isRunning();
      tap(UI::homeRect(4)); run(300000); CHECK(Safety::tripCauses() ? !Engine::isRunning() && scr.has("ACKNOWLEDGE") : Engine::isRunning() != r0, "tuile ETAT : marche / arret %d %d trip %x %s", r0, Engine::isRunning(), Safety::tripCauses(), "");
      tap(UI::homeRect(4)); run(300000); CHECK((Safety::tripCauses() ? !Engine::isRunning() : Engine::isRunning() == r0) && ui.currentPage() == UI::MENU, "tuile ETAT : retour"); }
    // Tuile ETAT : une jauge qui bouge ne redessine pas le reste de la tuile (pas de clignotement).
    { uint32_t before = Safety::tripCauses(); if (before) { Safety::acknowledge(); run(300000); }
      run(600000); size_t k0 = scr.log.size();
      auto since = [&](const char* t) { for (size_t k = k0; k < scr.log.size(); k++) if (scr.log[k].find(t) != std::string::npos) return true; return false; };
      holdArm(4); run(600000);
      CHECK(Safety::isArmed(4) && since("/6\"") && !since("\"arm") && !since("\"charge\""), "jauge seule redessinee");
      Safety::disarm(4); run(300000);
      if (before) Safety::trip(before); run(300000); }
    // Tuile ARRET D'URGENCE : coupe, desarme, exige l'acquit.
    { CHECK(scr.has("EMERGENCY"), "tuile arret d'urgence");
      uint32_t before = Safety::tripCauses(); if (before) { Safety::acknowledge(); run(300000); }
      holdArm(2); tapRun(); run(300000);
      CHECK(Safety::isArmed(2) && Engine::isRunning(), "pret");
      tap(UI::homeRect(5)); run(100000);
      CHECK(!Engine::isRunning() && !Safety::armedMask() && (Safety::tripCauses() & Safety::SCREEN_STOP), "arret d'urgence tactile %x", Safety::tripCauses());
      tapRun(); run(200000); CHECK(!Engine::isRunning(), "relance refusee avant acquit");
      run(600000); CHECK(scr.has("SCREEN STOP") || scr.has("ACKNOWLEDGE"), "message");
      Safety::acknowledge(); run(300000);
      if (before) Safety::trip(before); run(300000); // etat d'avant pour la suite
    }

    printf("Profils : creer, saisir, enregistrer\n");
    for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
    if (Engine::isRunning()) tapRun();
    run(3000000);
    if (Safety::tripCauses()) tap(UI::ackRect());
    goMenu(3); run(800000);
    { size_t k0 = scr.log.size(); tap(UI::backRect()); run(600000); goMenu(3); run(1200000);
      bool arrows = false; for (size_t k = k0; k < scr.log.size(); k++) arrows |= scr.log[k].find("\"<\"") != std::string::npos;
      CHECK(Settings::count() <= 6 && !arrows, "fleches inutiles affichees (%u profils)", Settings::count());
      int top = 0; tap(UI::nextRect()); run(300000); CHECK(ui.currentPage() == UI::LIST, "zone vide : rien"); (void) top; }
    CHECK(ui.currentPage() == UI::LIST && scr.has("Essai"), "liste");
    tap(UI::newRect()); run(800000);
    CHECK(ui.currentPage() == UI::EDIT, "fiche");
    setField(0, "BOBINE 2", false);
    CHECK(!strcmp(ui.draft().name, "BOBINE 2"), "%s", ui.draft().name);
    setField(2, "240", true); setField(3, "300", true); setField(4, "7.5", true); setField(5, "8", true); setField(1, "15", true);
    CHECK(ui.draft().maxOntimeUS == 240 && ui.draft().minOfftimeUS == 300 && ui.draft().maxDutyPerm == 75 && ui.draft().maxVoices == 8 && ui.draft().minOntimeUS == 15, "valeurs");

    printf("Canaux du profil\n");
    tap(UI::fieldRect(UI::FIELD_CHANNELS)); run(900000);
    CHECK(ui.currentPage() == UI::CHANS, "page");
    tap(UI::chanRect(9)); CHECK(ui.draft().channels == (0xffff & ~(1 << 9)), "%x", ui.draft().channels);
    tap(UI::noneRect()); CHECK(!ui.draft().channels, "aucun");
    tap(UI::chanRect(0)); tap(UI::chanRect(1)); tap(UI::chanRect(2)); tap(UI::chanRect(9));
    tap(UI::backRect()); run(800000);
    CHECK(ui.currentPage() == UI::EDIT && ui.draft().channels == 0x207 && scr.has("1-3 10"), "%x", ui.draft().channels);

    printf("Saisies refusees\n");
    const char* refused[][2] = {{"2", "1001"}, {"2", "0"}, {"3", "5"}, {"4", "20.1"}, {"4", "1.23"}, {"4", "1..2"}, {"4", "."}, {"5", "17"}, {"5", "0"}, {"2", "1.5"}, {"2", "999999"}};
    for (auto& w : refused)
    {
        CoilProfile before = ui.draft();
        tap(UI::fieldRect(atoi(w[0]))); run(700000); type(w[1], true); tap(UI::okRect()); run(200000);
        CHECK(ui.currentPage() == UI::KEYS, "accepte %s", w[1]);
        tap(UI::backRect()); run(600000);
        CHECK(ui.currentPage() == UI::EDIT && !memcmp(&before, &ui.draft(), sizeof(before)), "modifie par %s", w[1]);
    }
    tap(UI::fieldRect(0)); run(700000);
    for (int k2 = 0; k2 < 20; k2++) tap(UI::eraseRect());
    tap(UI::spaceRect()); tap(UI::okRect()); run(200000);
    CHECK(ui.currentPage() == UI::KEYS, "nom vide accepte");
    tap(UI::shiftRect()); type("ABCDEFGHIJKLMNOPQRSTUVWX", false);
    CHECK(strlen(ui.keyed()) == CoilProfile::NAME_LEN, "%s", ui.keyed());
    tap(UI::backRect()); run(600000);

    tap(UI::saveRect()); run(600000);
    CHECK(ui.currentPage() == UI::LIST && Settings::count() == 2, "enregistrement : %s", ui.message());
    CHECK(Settings::init() && Settings::count() == 2 && Settings::profile(1).maxOntimeUS == 240, "relecture");
    CHECK(Settings::profile(1).channels == 0x207, "canaux non enregistres");

    printf("Quitter sans enregistrer : confirmation\n");
    tap(UI::listRect(1)); run(800000);
    setField(2, "200", true);
    tap(UI::backRect()); run(300000);
    CHECK(ui.currentPage() == UI::EDIT, "quitte sans confirmer");
    run(3000000); tap(UI::backRect()); run(300000);
    CHECK(ui.currentPage() == UI::EDIT, "confirmation trop tardive acceptee");
    tap(UI::backRect()); run(800000);
    CHECK(ui.currentPage() == UI::LIST && Settings::profile(1).maxOntimeUS == 240, "abandon");

    printf("Choisir un profil ; refus si une bobine est armee\n");
    goHome();
    holdArm(5);
    CHECK(Safety::armedMask() == 32, "%x", Safety::armedMask());
    goMenu(2); run(600000); tap(UI::tableName(2)); run(500000);
    CHECK(ui.currentPage() == UI::COILS, "choix ouvert bobine armee");
    goHome(); tap(ui.coilBox(5)); run(300000);
    CHECK(!Safety::armedMask(), "desarmement");
    goMenu(2); run(600000); tap(UI::tableName(2)); run(800000);
    CHECK(ui.currentPage() == UI::LIST, "choix");
    tap(UI::listRect(1)); run(600000);
    CHECK(ui.currentPage() == UI::COILS && Settings::active(1) == 1 && Output::all[1].limits().maxOntimeUS == 240, "selection : %s", ui.message());

    printf("Modifier un profil bobine armee : refus ; puis applique\n");
    goHome(); holdArm(0);
    goMenu(3); run(600000); tap(UI::listRect(1)); run(600000); setField(2, "150", true);
    tap(UI::saveRect()); run(400000);
    CHECK(ui.currentPage() == UI::EDIT && Output::all[1].limits().maxOntimeUS == 240, "enregistre bobine armee");
    Safety::disarm(0); run(100000);
    tap(UI::saveRect()); run(600000);
    CHECK(ui.currentPage() == UI::LIST && Output::all[1].limits().maxOntimeUS == 150, "pas applique : %s", ui.message());

    printf("Dupliquer, supprimer\n");
    tap(UI::listRect(1)); run(800000); tap(UI::dupRect()); run(200000); tap(UI::saveRect()); run(800000);
    CHECK(Settings::count() == 3 && !strcmp(Settings::profile(2).name, "BOBINE 2 +"), "%s", Settings::profile(2).name);
    tap(UI::listRect(1)); run(800000); tap(UI::delRect()); run(100000); tap(UI::delRect()); run(400000);
    CHECK(Settings::count() == 3, "profil utilise supprime");
    tap(UI::backRect()); run(800000); tap(UI::listRect(2)); run(800000); tap(UI::delRect()); run(200000);
    CHECK(Settings::count() == 3, "supprime sans confirmer");
    tap(UI::delRect()); run(800000);
    CHECK(Settings::count() == 2 && ui.currentPage() == UI::LIST, "suppression : %s", ui.message());

    printf("Page Bobines : limites d'une seule bobine\n");
    tap(UI::backRect()); run(600000);
    goMenu(2); run(600000);
    UI::Rect row = UI::tableRect(4); row.x = 440; row.w = 100;
    uint32_t others = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++) if (c != 3) others += Output::all[c].limits().maxOntimeUS;
    uint32_t nb = Settings::count();
    tap(row); run(800000);
    CHECK(ui.currentPage() == UI::EDIT && ui.editedCoil() == 3, "fiche bobine 4");
    tap(UI::dupRect()); tap(UI::delRect()); tap(UI::delRect()); run(200000);
    CHECK(ui.currentPage() == UI::EDIT && Settings::count() == nb, "boutons caches actifs");
    setField(2, "33", true); setField(3, "444", true); setField(4, "1.5", true);
    tap(UI::saveRect()); run(800000);
    CHECK(ui.currentPage() == UI::COILS, "enregistrement : %s", ui.message());
    CHECK(Output::all[3].limits().maxOntimeUS == 33 && Output::all[3].limits().minOfftimeUS == 444 && Output::all[3].limits().maxDutyPerm == 15, "limites");
    uint32_t others2 = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++) if (c != 3) others2 += Output::all[c].limits().maxOntimeUS;
    CHECK(others == others2, "une autre bobine a change");
    CHECK(Settings::count() == nb + 1 && !strcmp(Settings::profile(Settings::active(3)).name, "Coil 4"), "%s", Settings::profile(Settings::active(3)).name);
    tap(row); run(800000); setField(2, "44", true); tap(UI::saveRect()); run(800000);
    CHECK(Settings::count() == nb + 1 && Output::all[3].limits().maxOntimeUS == 44, "profil propre recree");
    CHECK(Settings::init() && Output::all[3].limits().maxOntimeUS == 44, "relecture");
    goHome(); holdArm(1); goMenu(2); run(600000); tap(row); run(400000);
    CHECK(ui.currentPage() == UI::COILS, "limites ouvertes bobine armee");
    Safety::disarm(1); run(100000);
    tap(UI::backRect()); run(600000); goMenu(3); run(800000);

    printf("Maintien de + et -\n");
    tap(UI::backRect()); run(600000);
    goMenu(0); run(800000);
    { auto press = [](UI::Rect r) { scr.touch(cx(r), cy(r), true); };
      auto lift = [](UI::Rect r) { scr.touch(cx(r), cy(r), false); run(100000); };
      uint32_t a0 = ui.params().freqHz;
      tap(UI::plusRect(1)); CHECK(ui.params().freqHz == a0 + 1, "appui court : %u", ui.params().freqHz);
      press(UI::plusRect(1)); run(1400000); lift(UI::plusRect(1));
      uint32_t a1 = ui.params().freqHz;
      CHECK(a1 >= a0 + 8 && a1 <= a0 + 14, "1,4 s : +%u", a1 - a0);
      run(500000); CHECK(ui.params().freqHz == a1, "continue apres relachement");
      press(UI::plusRect(1)); run(4000000); lift(UI::plusRect(1));
      CHECK(ui.params().freqHz > a1 + 100, "pas d'acceleration : +%u", ui.params().freqHz - a1);
      uint32_t a2 = ui.params().freqHz;
      press(UI::minusRect(1)); run(700000); scr.fx = Screen::sx(300); scr.fy = 300; run(300000);
      uint32_t a3 = ui.params().freqHz; run(1000000);
      CHECK(a3 < a2 && ui.params().freqHz == a3, "continue hors du bouton"); lift(UI::minusRect(1));
      press(UI::plusRect(1)); run(700000); scr.fx = scr.fy = 0; run(200000); a3 = ui.params().freqHz; run(1000000);
      CHECK(ui.params().freqHz == a3, "relachement perdu : continue"); lift(UI::plusRect(1));
      press(UI::plusRect(1)); run(20000000); lift(UI::plusRect(1));
      CHECK(ui.params().freqHz == TransientParams::MAX_FREQ, "maximum : %u", ui.params().freqHz);
      press(UI::minusRect(1)); run(20000000); lift(UI::minusRect(1));
      CHECK(ui.params().freqHz == TransientParams::MIN_FREQ, "minimum : %u", ui.params().freqHz);
      press(UI::plusRect(0)); run(800000); Safety::trip(Safety::WEB_STOP); Engine::stop(); run(200000);
      uint32_t o = ui.params().ontimeUS; run(800000);
      CHECK(Safety::tripCauses() && ui.params().ontimeUS == o, "STOP pendant un maintien"); scr.touch(720, 200, false); run(3000000);
      tap(UI::ackRect()); }

    printf("Transient : reglages propres a chaque bobine, bornes par son profil\n");
    { TransientParams w; w.ontimeUS = 0; w.freqHz = 100;
      while (ui.targetCoil() != -1) tap(UI::targetRect());
      UI::Rect tr = UI::trackRect(0);
      auto slide = [&](int row, float x) { UI::Rect r = UI::trackRect(row); scr.touch(r.x + (int) (x * r.w), cy(r), true); run(250000); scr.touch(r.x + (int) (x * r.w), cy(r), false); run(150000); };
      slide(0, 1.0f); slide(1, 0.5f);
      for (uint32_t c = 0; c < COIL_COUNT; c++) CHECK(ui.params(c).ontimeUS == Output::all[c].limits().maxOntimeUS, "bobine %u : %u pour %u", c, ui.params(c).ontimeUS, Output::all[c].limits().maxOntimeUS);
      CHECK(Output::all[3].limits().maxOntimeUS == 44 && Output::all[1].limits().maxOntimeUS == 150, "profils");
      tap(ui.coilBox(3));
      CHECK(ui.targetCoil() == 3, "%d", ui.targetCoil());
      slide(0, 0.5f);
      CHECK(ui.params(3).ontimeUS >= 21 && ui.params(3).ontimeUS <= 23, "%u", ui.params(3).ontimeUS);
      CHECK(ui.params(1).ontimeUS == 150, "autre bobine modifiee");
      slide(1, 0.8f);
      uint32_t f3 = ui.params(3).freqHz, f1 = ui.params(1).freqHz;
      CHECK(f3 > f1 * 3, "%u %u", f3, f1);
      goHome(); holdArm(1); holdArm(3); goMenu(0); run(500000);
      tapRun(); run(2500000); clearPins(); run(1000000);
      CHECK(llabs((int64_t) ch[1].pin.size() - f1) <= 2 && llabs((int64_t) ch[3].pin.size() - f3) <= 3, "frequences %zu/%u %zu/%u", ch[1].pin.size(), f1, ch[3].pin.size(), f3);
      for (auto& x : ch[3].pin) CHECK(x.on <= 23, "%u", x.on);
      for (auto& x : ch[1].pin) CHECK(x.on <= 150, "%u", x.on);
      CHECK(ch[0].pin.empty(), "bobine desarmee");
      tapRun(); for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c); run(100000);
      while (ui.targetCoil() != -1) tap(UI::targetRect()); (void) tr; (void) w; }

    printf("Transient : appui court = regler, appui long = armer ou desarmer\n");
    { auto holdFor = [](int c, int64_t us) { scr.touch(cx(ui.coilBox(c)), cy(ui.coilBox(c)), true); run(us); scr.touch(cx(ui.coilBox(c)), cy(ui.coilBox(c)), false); run(120000); };
      CHECK(ui.currentPage() == UI::TRANSIENT && ui.targetCoil() == -1 && !Safety::armedMask(), "depart");
      tap(ui.coilBox(2)); CHECK(ui.targetCoil() == 2 && !Safety::armedMask(), "court : %d", ui.targetCoil());
      tap(ui.coilBox(5)); CHECK(ui.targetCoil() == 5, "autre : %d", ui.targetCoil());
      tap(ui.coilBox(5)); CHECK(ui.targetCoil() == -1, "a nouveau : %d", ui.targetCoil());
      tap(ui.coilBox(1)); tap(UI::targetRect()); CHECK(ui.targetCoil() == -1, "TOUTES : %d", ui.targetCoil());
      holdFor(0, 600000); CHECK(!Safety::armedMask() && ui.targetCoil() == 0, "0,6 s : %x %d", Safety::armedMask(), ui.targetCoil());
      tap(UI::targetRect());
      holdFor(0, 1100000); CHECK(Safety::armedMask() == 1 && ui.targetCoil() == -1, "long : %x %d", Safety::armedMask(), ui.targetCoil());
      tap(ui.coilBox(0)); CHECK(Safety::armedMask() == 1 && ui.targetCoil() == 0, "court sur bobine armee : %x", Safety::armedMask());
      tap(UI::targetRect());
      holdFor(0, 700000); CHECK(!Safety::armedMask() && ui.targetCoil() == -1, "long sur bobine armee : %x %d", Safety::armedMask(), ui.targetCoil());
      // doigt sorti de la bobine : ni reglage ni armement
      scr.touch(cx(ui.coilBox(4)), cy(ui.coilBox(4)), true); run(200000); scr.fx = Screen::sx(300); scr.fy = 200; run(1200000); scr.touch(300, 200, false); run(100000);
      CHECK(!Safety::armedMask() && ui.targetCoil() == -1, "doigt sorti");
      // relachement perdu : compte comme un appui court, n'arme pas
      scr.touch(cx(ui.coilBox(4)), cy(ui.coilBox(4)), true); run(200000); scr.fx = scr.fy = 0; run(1500000);
      CHECK(!Safety::armedMask() && ui.targetCoil() == 4, "relachement perdu : %x %d", Safety::armedMask(), ui.targetCoil());
      scr.touch(0, 0, false); run(100000); CHECK(ui.targetCoil() == 4, "relachement tardif : %d", ui.targetCoil());
      // STOP pendant un maintien
      scr.touch(cx(ui.coilBox(1)), cy(ui.coilBox(1)), true); run(300000); Safety::trip(Safety::WEB_STOP); Engine::stop(); run(900000); scr.touch(cx(ui.coilBox(1)), cy(ui.coilBox(1)), false); run(3000000);
      CHECK(!Safety::armedMask() && Safety::tripCauses() && ui.targetCoil() == 4, "STOP");
      tap(UI::ackRect()); tap(UI::targetRect());
      // les autres pages ne changent pas
      goHome(); holdArm(3); CHECK(Safety::armedMask() == 8, "menu"); tap(ui.coilBox(3)); CHECK(!Safety::armedMask(), "menu : desarmement immediat");
      goMenu(0); run(500000); }

    printf("Pages MIDI\n");
    tap(UI::backRect()); run(600000); goMenu(1); run(1200000);
    CHECK(ui.currentPage() == UI::MIDI && scr.has("CHANNELS") && scr.has("USB"), "page");
    { UI::Rect r = UI::midiTrackRect(); scr.touch(r.x + r.w, cy(r), true); run(200000); scr.touch(r.x + r.w, cy(r), false); run(100000); }
    CHECK(ui.noteOntime() == 100 && scr.has("100 %"), "%u", ui.noteOntime());
    tap(UI::Rect{560, 70, 64, 42}); tap(UI::Rect{620, 70, 38, 42}); CHECK(ui.noteOntime() == 100, "plus de - / + sur la page MIDI");
    { UI::Rect r = UI::midiTrackRect(); tap(UI::Rect{r.x + r.w / 2 - 1, r.y, 2, r.h}); CHECK(ui.noteOntime() >= 48 && ui.noteOntime() <= 52, "curseur %u", ui.noteOntime());
      scr.touch(r.x + r.w, cy(r), true); run(200000); scr.touch(r.x + r.w, cy(r), false); run(100000); CHECK(ui.noteOntime() == 100, ""); }
    CHECK(!strcmp(ui.hint(), "NO MIDI RECEIVED"), "%s", ui.hint());
    for (int b : {0xb0, 1, 0}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS); run(400000); CHECK(!strcmp(ui.hint(), "MIDI RECEIVED, NO NOTES"), "%s", ui.hint());
    for (int b : {0x90, 60, 100, 0x80, 60, 0}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS); run(400000); CHECK(strstr(ui.hint(), "TRIANGLE"), "%s", ui.hint());
    tapRun(); run(300000); CHECK(strstr(ui.hint(), "ARM A"), "%s", ui.hint()); tapRun(); run(200000);
    tap(UI::gearRect()); run(1200000); CHECK(ui.currentPage() == UI::ENVS && scr.has("STACCATO") && scr.has("AUTO"), "bouton ENVELOPPES : directement la liste");
    tap(UI::envCellRect(1)); run(900000); CHECK(ui.currentPage() == UI::ENVEDIT && scr.has("USE"), "fiche PIANO");
    tap(UI::envActionRect()); run(600000);
    CHECK(ui.midi().envMode == 2 && scr.has("IN USE") && strstr(ui.message(), "PIANO"), "instrument PIANO %u", ui.midi().envMode);
    tap(UI::envActionRect()); run(600000); CHECK(ui.midi().envMode == 0, "retoucher : AUTO");
    tap(UI::envActionRect()); run(600000); CHECK(ui.midi().envMode == 2, "PIANO");
    tap(UI::backRect()); run(900000); CHECK(ui.currentPage() == UI::ENVS && scr.has("IN USE"), "liste : EN SERVICE");
    tap(UI::autoRect()); run(600000); CHECK(ui.midi().envMode == 0, "bouton AUTO");
    tap(UI::envCellRect(1)); run(900000); tap(UI::envActionRect()); run(600000); CHECK(ui.midi().envMode == 2, "");
    tap(UI::backRect()); run(900000); tap(UI::backRect()); run(900000); CHECK(ui.currentPage() == UI::MIDI, "retour : MIDI");
    tap(UI::channelsRect()); run(1500000);
    CHECK(ui.currentPage() == UI::MATRIX, "canaux");
    tap(UI::matrixRect(2, 4)); CHECK(ui.midi().matrix[4] == (63 & ~4), "case : %x", ui.midi().matrix[4]);
    tap(UI::matrixRect(-1, 7)); CHECK(ui.midi().matrix[7] == 0, "colonne");
    tap(UI::matrixRect(-1, 7)); CHECK(ui.midi().matrix[7] == 63, "colonne");
    tap(UI::newRect()); CHECK(ui.midi().matrix[4] == (63 & ~4), "reinitialise sans confirmer");
    tap(UI::newRect()); for (int c = 0; c < 16; c++) CHECK(ui.midi().matrix[c] == 63, "reinitialisation %d", c);
    tap(UI::matrixRect(2, 4));
    tap(UI::matrixRect(5, -1)); for (int c = 0; c < 16; c++) CHECK(!(ui.midi().matrix[c] & 32), "ligne");
    tap(UI::backRect()); run(800000); CHECK(ui.currentPage() == UI::MIDI, "retour canaux");
    tap(UI::gearRect()); run(900000);
    CHECK(ui.currentPage() == UI::ENVS && scr.has("STACCATO"), "enveloppes");
    tap(UI::envCellRect(1)); run(800000); CHECK(ui.currentPage() == UI::ENVEDIT, "fiche");
    CHECK(scr.has("PIANO (SYST") && scr.has("AMOUNT") && scr.has("RELEASE") && scr.has("READ ONLY") && scr.has("IN USE"), "enveloppe systeme");
    MidiConfig sysEnv = ui.midi();
    // Fader : la valeur suit le doigt (position absolue sur le rail).
    auto fader = [&](int k, int y) { UI::Rect r = UI::knobRect(k); int x = r.x + r.w / 2;
        scr.touch(x, 300, true); run(200000); scr.fx = Screen::sx(x); scr.fy = y; run(400000); scr.touch(x, y, false); run(300000); };
    tap(UI::knobValueRect(2)); run(600000); fader(3, UI::FADER_BOTTOM + 20);
    CHECK(ui.currentPage() == UI::ENVEDIT && !memcmp(&sysEnv, &ui.midi(), sizeof(sysEnv)) && strstr(ui.message(), "Read only"), "lecture seule : %s", ui.message());
    // NOUVELLE ENVELOPPE : faders, bobines cochees (en direct), ENREGISTRER -> PERSO n ;
    // fiche PERSO : bobines (ajouter / retirer), SUPPRIMER avec confirmation.
    { tap(UI::backRect()); run(800000); CHECK(ui.currentPage() == UI::ENVS && scr.has("NEW ENVELOPE"), "bouton nouvelle enveloppe");
      const Envelope svc = ui.midi().env[ui.midi().envMode ? ui.midi().envMode - 1 : 0];
      tap(UI::newEnvRect()); run(1500000);
      CHECK(ui.currentPage() == UI::ENVNEW && scr.has("NEW ENVELOPE") && scr.has("SAVE") && scr.has("Coil 1") && !memcmp(&ui.newEnv(), &svc, sizeof(svc)) && !ui.newAssign(), "page nouvelle enveloppe, partie de l'enveloppe en service");
      fader(3, UI::FADER_BOTTOM + 20); CHECK(ui.newEnv().sustainPct == 0 && ui.envLib().used == 0, "fader");
      tap(UI::envCoilRect(1)); run(600000);
      CHECK(ui.newAssign() == 2 && ui.coilEnvelope(1).sustainPct == 0 && !memcmp(&ui.coilEnvelope(0), &svc, sizeof(svc)) && strstr(ui.message(), "plays the new"), "bobine 2 cochee : en direct");
      fader(0, (UI::FADER_TOP + UI::FADER_BOTTOM) / 2);
      CHECK(ui.newEnv().amountPct() >= 45 && ui.newEnv().amountPct() <= 55 && ui.coilEnvelope(1).amountPct() == ui.newEnv().amountPct(), "amount au milieu : %u", ui.newEnv().amountPct());
      fader(4, UI::FADER_TOP - 30); CHECK(ui.newEnv().releaseMS == Envelope::MAX_RELEASE, "release au maximum %u", ui.newEnv().releaseMS);
      fader(1, UI::FADER_BOTTOM + 30); CHECK(ui.newEnv().attackMS == 0, "attack a 0");
      tap(UI::knobValueRect(2)); run(800000); CHECK(ui.currentPage() == UI::KEYS && scr.has("DECAY"), "decay au clavier");
      type("1234", true); tap(UI::okRect()); run(600000);
      CHECK(ui.currentPage() == UI::ENVNEW && ui.newEnv().decayMS == 1234 && ui.newAssign() == 2 && ui.coilEnvelope(1).decayMS == 1234, "decay %u, bobine toujours cochee", ui.newEnv().decayMS);
      tap(UI::knobValueRect(3)); run(800000); type("101", true); tap(UI::okRect()); run(300000);
      CHECK(ui.currentPage() == UI::KEYS, "101 %% refuse"); tap(UI::backRect()); run(600000);
      CHECK(ui.currentPage() == UI::ENVNEW, "annuler");
      { size_t k0 = scr.log.size(); fader(2, UI::FADER_TOP + 10); bool curve = false;
        for (size_t k = k0; k < scr.log.size(); k++) curve |= scr.log[k].rfind("line", 0) == 0;
        CHECK(curve, "forme redessinee"); }
      tap(UI::knobValueRect(2)); run(800000); type("1234", true); tap(UI::okRect()); run(600000);
      CHECK(!memcmp(&sysEnv, &ui.midi(), sizeof(sysEnv)), "enveloppes systeme inchangees");
      tap(UI::envActionRect()); run(900000);
      CHECK(ui.currentPage() == UI::ENVS && ui.envLib().used == 1 && ui.envLib().use[1] == 1 && ui.envLib().user[0].decayMS == 1234 && !ui.newAssign() && ui.coilEnvelope(1).decayMS == 1234 && strstr(ui.message(), "USER 1 cr"), "ENREGISTRER : PERSO 1 pour la bobine 2 (%s)", ui.message());
      // Quitter sans enregistrer : la bobine cochee reprend son enveloppe.
      tap(UI::newEnvRect()); run(900000); tap(UI::envCoilRect(2)); run(300000); fader(3, UI::FADER_TOP - 20);
      CHECK(ui.coilEnvelope(2).sustainPct == 100, "bobine 3 en direct");
      tap(UI::backRect()); run(800000);
      CHECK(ui.currentPage() == UI::ENVS && ui.envLib().used == 1 && !memcmp(&ui.coilEnvelope(2), &svc, sizeof(svc)) && ui.coilEnvelope(1).decayMS == 1234, "abandon : rien d'enregistre, bobine 3 reprend la sienne");
      // Sans bobine cochee : juste dans la liste.
      tap(UI::newEnvRect()); run(900000); fader(3, UI::FADER_TOP - 20); tap(UI::envActionRect()); run(900000);
      CHECK(ui.envLib().used == 3 && !ui.envLib().use[2] && strstr(ui.message(), "USER 2 cr"), "USER 2 sans bobine (%s)", ui.message());
      for (int j = 0; j < 4; j++) { tap(UI::newEnvRect()); run(600000); fader(4, UI::FADER_TOP + 10 * j); tap(UI::envActionRect()); run(600000); }
      CHECK(ui.envLib().used == 63, "6 PERSO %x", ui.envLib().used);
      tap(UI::newEnvRect()); run(600000);
      CHECK(ui.currentPage() == UI::ENVS && strstr(ui.message(), "delete one"), "liste pleine : %s", ui.message());
      CHECK(Settings::saveCoilName(1, "Tesla Gauche") == Settings::Result::OK, "nom de bobine");
      // Fiche PERSO 2 : bobines par leur nom, ajouter / retirer.
      tap(UI::envCellRect(7)); run(1200000);
      CHECK(ui.currentPage() == UI::ENVEDIT && scr.has("USER 2") && scr.has("DELETE") && scr.has("Tesla"), "fiche PERSO 2");
      tap(UI::envCoilRect(3)); run(600000); CHECK(ui.envLib().use[3] == 2, "bobine 4 -> PERSO 2");
      tap(UI::envCoilRect(3)); run(600000); CHECK(ui.envLib().use[3] == 0 && strstr(ui.message(), "system envelope"), "bobine 4 retiree");
      tap(UI::backRect()); run(1200000);
      CHECK(ui.currentPage() == UI::ENVS && scr.has("USER 6") && scr.has("Tesla Gauche") && !scr.has(" B2"), "liste : PERSO et noms des bobines");
      // Supprimer : confirmation (deux appuis).
      tap(UI::envCellRect(7)); run(900000);
      tap(UI::envActionRect()); run(300000); CHECK(ui.envLib().used == 63 && strstr(ui.message(), "Tap again"), "confirmation demandee");
      tap(UI::envActionRect()); run(900000); CHECK(ui.envLib().used == 61 && ui.currentPage() == UI::ENVS, "USER 2 supprimee");
      for (int j = 2; j < 6; j++) { tap(UI::envCellRect(6 + j)); run(600000); tap(UI::envActionRect()); run(200000); tap(UI::envActionRect()); run(600000); }
      CHECK(ui.envLib().used == 1, "USER 3 a 6 supprimees %x", ui.envLib().used);
      tap(UI::envCellRect(6)); run(900000); CHECK(scr.has("Tesla") && ui.envLib().use[1] == 1, "USER 1 : Tesla Gauche");
      CHECK(Settings::saveCoilName(1, "") == Settings::Result::OK, "nom par defaut");
      tap(UI::backRect()); run(800000);
      tap(UI::envCellRect(9)); run(600000); CHECK(ui.currentPage() == UI::ENVS, "case vide : rien");
      tap(UI::envCellRect(1)); run(1200000); }
    tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); CHECK(ui.currentPage() == UI::MIDI, "retour enveloppes");
    run(2000000);
    CHECK(Settings::init() && Settings::envLib().used == 1 && Settings::envLib().use[1] == 1 && Settings::envLib().user[0].decayMS == 1234 && Settings::envLib().user[0].releaseMS == Envelope::MAX_RELEASE && Settings::midi().matrix[4] == (31 & ~4) && Settings::midi().envMode == 2, "enregistrement : %s", ui.message());
    holdArm(0); tap(UI::gearRect()); run(600000); tap(UI::envCellRect(2)); run(900000); tap(UI::envActionRect()); run(3000000);
    CHECK(Settings::midi().envMode == 2 && !ui.message()[0], "enregistre bobine armee (%s)", ui.message());
    Safety::disarm(0); run(2000000);
    CHECK(Settings::midi().envMode == 3 && Settings::init() && Settings::midi().envMode == 3, "pas enregistre au desarmement %u", Settings::midi().envMode);
    tap(UI::backRect()); run(600000); tap(UI::envCellRect(1)); run(900000); tap(UI::envActionRect()); run(300000);
    CHECK(Settings::midi().envMode == 3, "enregistre trop tot"); run(2000000);
    CHECK(Settings::midi().envMode == 2, "%u", Settings::midi().envMode);
    tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); // fiche -> ENVELOPPES -> MIDI
    holdArm(0);

    printf("MIDI : lancer, jouer, passer en Transient\n");
    tapRun(); run(800000);
    CHECK(Engine::isRunning(Engine::MIDI) && !Engine::isRunning(Engine::TRANSIENT), "mode");
    for (int b : {0xb0, 7, 127, 0x90, 69, 127}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS);
    run(100000); clearPins(); run(200000);
    CHECK(ch[0].pin.size() > 60 && ch[1].pin.empty(), "%zu", ch[0].pin.size());
    CHECK(ui.lamps() == 1 && scr.has("A4"), "voyant %x", ui.lamps());
    { uint32_t lim = Output::all[0].limits().maxDutyPerm, want = ui.duty(0) * 100 / lim;
      want = (want > 100 ? 100 : want) / 5 * 5; // duty reel / limite de duty
      CHECK(ui.duty(0) > 0 && ui.gauge(0) == want && ui.gauge(1) == 0, "jauge %u au lieu de %u (duty %u / %u)", ui.gauge(0), want, ui.duty(0), lim);
      CHECK(scr.has("cirs"), "jauge dessinee"); }
    CHECK(!Safety::isArmed(1) && (Engine::coilNotes(1) & 255) == 69 && (ui.notesShown(1) & 255) == 69 && ch[1].pin.empty(), "notes bobine desarmee %x %x", Engine::coilNotes(1), ui.notesShown(1));
    { char want[24]; snprintf(want, sizeof(want), "%u µs", ui.noteOntime() * Output::all[0].limits().maxOntimeUS / 100);
      CHECK(scr.has(want), "ontime de la bobine armee : %s", want); }
    CHECK(!strcmp(ui.hint(), "PLAYING"), "%s", ui.hint());
    CHECK(Engine::coilHz(0) == 440 && scr.has("\"440 Hz\""), "frequence en cours %u", Engine::coilHz(0));
    { char nn[24]; UI::noteNames(60 | 64 << 8 | 0x80 << 16, nn, sizeof(nn)); CHECK(!strcmp(nn, "C4 E4 *"), "%s", nn); }
    for (int b : {0x90, 70, 127, 0x90, 73, 127}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS);
    run(600000); CHECK(scr.has("\"C#5\"") && scr.has("\"A#4\"") && scr.has("\"A4\""), "accord");
    CHECK(Engine::coilHz(0) == 554 && scr.has("\"554 Hz\""), "frequence de la note la plus recente %u", Engine::coilHz(0));
    // Canal : allume tant que les notes durent (600 ms apres), pas seulement au debut.
    CHECK((ui.channelLamps() & 1) && !(ui.channelLamps() & 2), "voyant canal 1 tenu %x", ui.channelLamps());
    for (int b : {0xb0, 120, 0}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS);
    run(600000); CHECK(ui.lamps() == 0, "voyant reste allume");
    for (int b : {0x90, 69, 127}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS);
    run(300000); CHECK(ui.lamps() == 1, "voyant");
    Safety::disarm(0); run(50000); CHECK(ui.lamps() == 0, "voyant d'une bobine desarmee");
    goHome(); holdArm(0); goMenu(1); run(500000);
    tap(UI::backRect()); run(500000); CHECK(Engine::isRunning(Engine::MIDI), "retour coupe");
    goMenu(0); run(500000); tapRun(); run(100000);
    CHECK(Engine::isRunning(Engine::TRANSIENT) && !Engine::isRunning(Engine::MIDI), "bascule");
    tapRun(); run(100000); CHECK(!Engine::isRunning(), "arret");
    Safety::disarm(0); run(100000); tap(UI::backRect()); run(600000); goMenu(3); run(800000);

    printf("Wi-Fi : page, refus bobine armee\n");
    tap(UI::backRect()); run(600000); goMenu(4); run(900000);
    CHECK(ui.currentPage() == UI::WIFI && scr.has("THUNDER-LINK") && scr.has("WWWWMMMM2345"), "page");
    tap(UI::wifiRect()); run(300000); CHECK(netOn == 1 && scr.has("ACTIVE"), "activer");
    tap(UI::wifiRect()); run(300000); CHECK(netOff == 1, "couper");
    tap(UI::codeRect()); CHECK(netNew == 1, "code");
    uint32_t clipBefore = ui.screen.clipped;
    printf("Mode PC fixe : box, recherche, code\n");
    tap(UI::modeRect()); run(200000); CHECK(fakeMode == Net::AP, "mode box sans box");
    tap(UI::wifiRect()); run(200000); tap(UI::boxRect()); run(300000); CHECK(ui.currentPage() == UI::WIFI && netScan == 0, "recherche Wi-Fi actif");
    tap(UI::wifiRect()); run(200000); tap(UI::boxRect()); run(1200000);
    CHECK(ui.currentPage() == UI::SCAN && netScan == 1 && scr.has("Livebox-1234"), "recherche");
    tap(UI::nextRect()); run(900000); tap(UI::listRect(0)); run(300000); CHECK(ui.currentPage() == UI::SCAN && netBox == 0, "reseau ouvert accepte");
    tap(UI::prevRect()); run(900000); tap(UI::listRect(0)); run(1200000);
    CHECK(ui.currentPage() == UI::KEYS && ui.keyLayer() == UI::LOWER, "clavier");
    for (int k2 = 0; k2 < 7; k2++) tap(UI::keyRect(false, 1, 0));
    tap(UI::okRect()); run(300000); CHECK(ui.currentPage() == UI::KEYS && netBox == 0, "7 caracteres acceptes");
    tap(UI::shiftRect()); run(900000); CHECK(ui.keyLayer() == UI::SYMBOLS, "symboles");
    tap(UI::keyRect(false, 0, 1)); tap(UI::keyRect(false, 2, 3)); tap(UI::keyRect(false, 3, 1)); tap(UI::keyRect(false, 3, 5));
    tap(UI::shiftRect()); run(900000); CHECK(ui.keyLayer() == UI::UPPER, "majuscules"); tap(UI::keyRect(false, 1, 1)); tap(UI::spaceRect());
    CHECK(!strcmp(ui.keyed(), "qqqqqqq\"\\~W "), "%s", ui.keyed());
    for (int k2 = 0; k2 < 70; k2++) tap(UI::keyRect(false, 0, 0));
    CHECK(strlen(ui.keyed()) == UI::WIFI_MAX, "%zu", strlen(ui.keyed()));
    for (int k2 = 0; k2 < 40; k2++) tap(UI::eraseRect());
    char typed[64]; strcpy(typed, ui.keyed());
    tap(UI::okRect()); run(900000);
    CHECK(ui.currentPage() == UI::WIFI && netBox == 1 && !strcmp(fakeBox, "Livebox-1234") && !strcmp(fakePass, typed), "%s %s", fakeBox, fakePass);
    CHECK(!ui.keyed()[0], "code reste en memoire");
    tap(UI::wifiRect()); run(600000); CHECK(scr.has("192.168.100.200") && scr.has("DESKTOP PC"), "adresse");
    tap(UI::wifiRect()); run(300000); tap(UI::modeRect()); run(300000); CHECK(fakeMode == Net::AP, "retour telephone"); tap(UI::modeRect()); run(300000); CHECK(fakeMode == Net::BOX, "box");
    // Annuler efface la saisie
    tap(UI::boxRect()); run(900000); tap(UI::listRect(1)); run(900000); tap(UI::keyRect(false, 1, 0)); tap(UI::backRect()); run(600000);
    CHECK(ui.currentPage() == UI::WIFI && !ui.keyed()[0] && netBox == 1, "annuler");
    // Noms de profil : pas de symboles
    tap(UI::backRect()); run(600000); goMenu(3); run(600000); tap(UI::listRect(0)); run(600000); tap(UI::fieldRect(0)); run(900000);
    tap(UI::shiftRect()); tap(UI::shiftRect()); CHECK(ui.keyLayer() == UI::UPPER, "symboles dans un nom");
    tap(UI::backRect()); run(500000); tap(UI::backRect()); run(500000); tap(UI::backRect()); run(500000); goMenu(4); run(600000);
    ui.screen.clipped = clipBefore; // noms de box volontairement trop longs
    int on0 = netOn, off0 = netOff, new0 = netNew, scan0 = netScan;
    goHome(); holdArm(4); goMenu(4); run(500000);
    fakeNet = Net::OFF;
    tap(UI::wifiRect()); tap(UI::codeRect()); tap(UI::boxRect()); tap(UI::modeRect());
    CHECK(netOn == on0 && netOff == off0 && netNew == new0 && netScan == scan0 && fakeMode == Net::BOX && ui.currentPage() == UI::WIFI, "bobine armee");

    printf("Commandes web : memes bornes qu'a l'ecran, jamais d'armement\n");
    { auto web = [](const char* b) { WebCommand c; bool ok = WebBridge::parse(b, strlen(b), c) && WebBridge::post(c); run(20000); return ok; };
      uint32_t armedNow = Safety::armedMask();
      CHECK(web("cmd=transient&coil=3&field=0&value=999999"), "refuse");
      CHECK(ui.params(3).ontimeUS == Output::all[3].limits().maxOntimeUS, "%u", ui.params(3).ontimeUS);
      web("cmd=transient&coil=3&field=1&value=0"); CHECK(ui.params(3).freqHz == 1, "%u", ui.params(3).freqHz);
      web("cmd=transient&coil=all&field=1&value=250"); for (uint32_t c = 0; c < COIL_COUNT; c++) CHECK(ui.params(c).freqHz == 250, "bobine %u", c);
      web("cmd=transient&coil=all&field=0&value=1000"); for (uint32_t c = 0; c < COIL_COUNT; c++) CHECK(ui.params(c).ontimeUS == Output::all[c].limits().maxOntimeUS, "bobine %u", c);
      web("cmd=note&value=5000"); CHECK(ui.noteOntime() == 100, "%u", ui.noteOntime());
      web("cmd=note&value=0"); web("cmd=transient&coil=all&field=0&value=0");
      Engine::start(Engine::TRANSIENT); web("cmd=stoprun"); CHECK(!Engine::isRunning(), "stoprun");
      for (const char* b : {"cmd=arm&coil=0", "cmd=start", "cmd=run", "cmd=ack", "cmd=transient&coil=6&field=0&value=1", "cmd=transient&coil=-1&field=0&value=1", "cmd=transient&coil=0&field=4&value=1"}) CHECK(!web(b), "accepte : %s", b);
      CHECK(Safety::armedMask() == armedNow && !Engine::isRunning(), "etat modifie");
      for (int k2 = 0; k2 < 40; k2++) { WebCommand c = {WebCommand::NOTE, -1, 0, 1}; WebBridge::post(c); }
      run(50000);
      WebState w; WebBridge::getState(w); run(300000); WebBridge::getState(w);
      CHECK(w.armed == armedNow && w.coil[3].maxOntime == 44 && !strcmp(w.coil[3].profile, "Coil 4"), "etat publie"); }
    for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
    run(100000); tap(UI::backRect()); run(600000); goMenu(3); run(800000);

    printf("STOP et zones invisibles sur les nouvelles pages\n");
    tap(UI::listRect(0)); run(800000); tap(UI::fieldRect(0)); run(800000);
    tapRun();
    CHECK(!Engine::isRunning(), "Lancer actif sur le clavier");
    Safety::trip(Safety::WEB_STOP); Engine::stop(); run(300000); // STOP de la page web
    CHECK(Safety::tripCauses(), "arret web sur le clavier");
    { int x0 = 730, y0 = 220; scr.touch(x0, y0, true); run(60000); scr.touch(x0, y0, false); run(60000); } // ancienne colonne STOP : inerte
    run(3000000); tap(UI::ackRect());
    CHECK(!Safety::tripCauses(), "acquit");
    tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000);
    CHECK(ui.currentPage() == UI::MENU, "retour");
    CHECK(!flashViolation, "flash ecrite bobine armee");

    printf("Lecteur de fichiers MIDI\n");
    {
        uint32_t cb = ui.screen.clipped;
        Engine::stop(); run(200000);
        goMenu(5); run(1200000);
        CHECK(ui.currentPage() == UI::PLAYER && plScan == 1 && fakeCard == Player::READY, "page %d scan %d", ui.currentPage(), plScan);
        CHECK(scr.has("\"Bach - Toccata\""), "liste");
        tap(UI::plNextRect()); run(900000); CHECK(scr.has("\"b\""), "page 2");
        tap(UI::plNextRect()); run(900000); CHECK(scr.has("\"zz\""), "page 3");
        tap(UI::plNextRect()); run(300000); tap(UI::listRect(3)); run(300000); CHECK(plPlay == 0, "ligne vide jouee");
        tap(UI::plPrevRect()); tap(UI::plPrevRect()); tap(UI::plPrevRect()); run(900000);
        // Toucher un titre : lance le mode MIDI et lit ce titre.
        tap(UI::listRect(4)); run(900000);
        CHECK(plPlay == 1 && fakeCur == 4 && Engine::isRunning(Engine::MIDI), "lecture %d %d", plPlay, fakeCur);
        CHECK(scr.has("PLAYING") && scr.has("1:15 / 62:05"), "etat");
        CHECK(scr.has("PLAYING: a.midi") && scr.has(SIGNATURE_TEXT) && scr.has("Thunder Link " FW_BASE "."), "titre dans la barre d'etat");
        // Barre de progression : toucher = aller a ; glisser = suivre le doigt, saut au relachement.
        { UI::Rect b = UI::progRect(); plSeek = -1;
          tap(b); run(200000);
          CHECK(plSeek >= 3725 / 2 - 15 && plSeek <= 3725 / 2 + 15, "toucher la barre %d", plSeek);
          plSeek = -1;
          scr.touch(b.x + b.w / 4, cy(b), true); run(300000);
          CHECK(plSeek == -1, "pas de saut tant que le doigt est pose");
          scr.touch(b.x + b.w * 3 / 4, cy(b), true); run(300000);
          CHECK(scr.has("\"46:"), "date visee affichee");
          scr.touch(b.x + b.w * 3 / 4, cy(b), false); run(200000);
          CHECK(plSeek >= 3725 * 3 / 4 - 15 && plSeek <= 3725 * 3 / 4 + 15, "glisser %d", plSeek);
          plSeek = -1;
          scr.touch(b.x - 10, cy(b), true); run(300000); scr.touch(b.x - 10, cy(b), false); run(200000);
          CHECK(plSeek == -1, "hors de la barre : rien"); }
        // Precedent / suivant autour de lecture / pause.
        { const int sv[4] = {plPlay, plPause, plResume, plStop};
          Player::stop(); run(300000);
          tap(UI::listRect(0)); run(300000); CHECK(fakeCur == 0, "");
          tap(UI::songNextRect()); run(300000); CHECK(fakeCur == 1 && fakePlay == Player::PLAYING, "suivant %d", fakeCur);
          tap(UI::songNextRect()); run(300000); CHECK(fakeCur == 2, "suivant %d", fakeCur);
          plSeek = -1; tap(UI::songPrevRect()); run(300000);
          CHECK(fakeCur == 2 && plSeek == 0, "precedent apres 3 s : debut du titre (%d, %d)", fakeCur, plSeek);
          Player::stop(); run(300000); // arrete : precedent = titre d'avant le dernier choisi
          tap(UI::songPrevRect()); run(300000); CHECK(fakeCur == 1 && fakePlay == Player::PLAYING, "precedent %d", fakeCur);
          Player::stop(); run(300000); tap(UI::songPrevRect()); run(300000); CHECK(fakeCur == 0, "precedent %d", fakeCur);
          Player::stop(); run(300000); int p1 = plPlay; tap(UI::songPrevRect()); run(300000);
          CHECK(plPlay == p1, "rien avant le premier");
          { int last = (int) Player::count() - 1; Player::play((uint32_t) last); run(300000); p1 = plPlay;
            tap(UI::songNextRect()); run(300000); CHECK(plPlay == p1 && fakeCur == last, "rien apres le dernier"); }
          Player::stop(); run(300000);
          tap(UI::listRect(4)); run(600000); // etat d'avant
          plPlay = sv[0]; plPause = sv[1]; plResume = sv[2]; plStop = sv[3]; }
        // Boucle et aleatoire (boutons a la place des fleches, maintenant aux bouts de la barre).
        { const int sv[4] = {plPlay, plPause, plResume, plStop};
          Player::stop(); run(300000);
          auto ended = [&]() { fakePlay = Player::ENDED; run(300000); };
          tap(UI::loopRect()); run(300000); CHECK(ui.loopMode() && !ui.shuffleMode(), "boucle");
          tap(UI::listRect(3)); run(300000); int p1 = plPlay;
          ended(); CHECK(fakeCur == 3 && plPlay == p1 + 1 && fakePlay == Player::PLAYING, "boucle : meme titre %d", fakeCur);
          tap(UI::plCheckRect(0)); tap(UI::plCheckRect(2)); run(300000);
          tap(UI::listRect(2)); run(300000); ended();
          CHECK(fakeCur == 0, "boucle de playlist : retour au premier %d", fakeCur);
          tap(UI::songPrevRect()); run(300000); // apres 3 s : debut du titre
          Player::stop(); run(300000); tap(UI::songPrevRect()); run(300000);
          CHECK(fakeCur == 2, "precedent en boucle : dernier coche %d", fakeCur);
          tap(UI::loopRect()); tap(UI::shuffleRect()); run(300000); CHECK(!ui.loopMode() && ui.shuffleMode(), "aleatoire");
          tap(UI::plCheckRect(4)); run(300000);
          tap(UI::listRect(0)); run(300000);
          int a1, a2; ended(); a1 = fakeCur; ended(); a2 = fakeCur;
          CHECK((a1 == 2 || a1 == 4) && (a2 == 2 || a2 == 4) && a1 != a2, "aleatoire dans la playlist sans repetition %d %d", a1, a2);
          p1 = plPlay; ended();
          CHECK(plPlay == p1 && fakePlay == Player::ENDED, "tous joues, sans boucle : fin");
          tap(UI::loopRect()); run(300000); tap(UI::listRect(0)); run(300000);
          { bool ok = true; for (int k = 0; k < 7; k++) { ended(); ok = ok && fakePlay == Player::PLAYING && ui.checked(fakeCur); } CHECK(ok, "aleatoire + boucle : sans fin, dans la playlist"); }
          tap(UI::listRect(1)); run(300000); ended();
          CHECK(fakeCur != 1 && fakePlay == Player::PLAYING, "titre hors playlist : un autre au hasard %d", fakeCur);
          { int c0 = fakeCur; tap(UI::songNextRect()); run(300000); CHECK(fakeCur != c0 && fakePlay == Player::PLAYING, "suivant au hasard"); }
          tap(UI::loopRect()); tap(UI::shuffleRect()); run(300000);
          CHECK(!ui.loopMode() && !ui.shuffleMode(), "modes coupes");
          for (int k = 0; k < 4; k++) tap(UI::plPrevRect()); // haut de la liste (l'aleatoire a pu la faire defiler)
          run(300000);
          tap(UI::plCheckRect(0)); tap(UI::plCheckRect(2)); tap(UI::plCheckRect(4)); run(2000000);
          CHECK(ui.playlistSize() == 0, "playlist videe");
          Player::stop(); run(300000);
          tap(UI::listRect(4)); run(600000);
          plPlay = sv[0]; plPause = sv[1]; plResume = sv[2]; plStop = sv[3]; }
        // Playlist : cocher en debut de ligne, enregistree seule, enchainement des titres coches.
        { const int sv[4] = {plPlay, plPause, plResume, plStop};
          Player::stop(); run(300000);
          int p0 = plPlay;
          tap(UI::plCheckRect(0)); tap(UI::plCheckRect(2)); tap(UI::plCheckRect(4)); run(300000);
          CHECK(ui.playlistSize() == 3 && ui.checked(0) && ui.checked(2) && ui.checked(4) && !ui.checked(1) && !ui.checked(3), "cocher %u", ui.playlistSize());
          CHECK(plPlay == p0 && ui.currentPage() == UI::PLAYER, "cocher ne lance rien");
          CHECK(Settings::playlistCount() == 0, "pas tout de suite");
          run(2000000); CHECK(Settings::playlistCount() == 3, "enregistree seule %u", Settings::playlistCount());
          tap(UI::plCheckRect(2)); run(2000000); CHECK(!ui.checked(2) && Settings::playlistCount() == 2, "decocher");
          tap(UI::plCheckRect(2)); run(2000000); CHECK(Settings::playlistCount() == 3, "recocher");
          CHECK(Settings::init() && Settings::playlistCount() == 3, "relue apres redemarrage");
          // Un titre coche, puis les suivants coches, dans l'ordre de la liste.
          tap(UI::listRect(0)); run(300000);
          CHECK(fakeCur == 0 && fakePlay == Player::PLAYING && Engine::isRunning(Engine::MIDI), "lecture %d", fakeCur);
          // Ordre d'ajout : 0, puis 4, puis 2 (2 a ete decoche puis recoche : il passe en dernier).
          fakePlay = Player::ENDED; run(300000);
          CHECK(fakeCur == 4 && fakePlay == Player::PLAYING, "suivant coche : %d", fakeCur);
          CHECK(scr.has("[2/3]"), "place dans la playlist");
          fakePlay = Player::ENDED; run(300000);
          CHECK(fakeCur == 2 && fakePlay == Player::PLAYING, "suivant coche : %d", fakeCur);
          int p1 = plPlay;
          fakePlay = Player::ENDED; run(600000);
          CHECK(fakeCur == 2 && fakePlay == Player::ENDED && plPlay == p1, "fin de la playlist");
          // Titre non coche : joue seul.
          tap(UI::listRect(1)); run(300000); p1 = plPlay;
          fakePlay = Player::ENDED; run(600000);
          CHECK(fakeCur == 1 && plPlay == p1, "titre non coche : seul");
          // Arret demande : pas d'enchainement.
          tap(UI::listRect(0)); run(300000); p1 = plPlay;
          tap(UI::endRect()); run(600000);
          CHECK(fakePlay == Player::IDLE && plPlay == p1, "arreter : pas de suite");
          // Bouton lecture, titre choisi non coche : premier titre coche.
          tap(UI::plCheckRect(1)); tap(UI::plCheckRect(1)); run(100000); // sans effet (coche puis decoche)
          tap(UI::listRect(3)); run(300000); tap(UI::endRect()); run(300000);
          tap(UI::playRect()); run(300000);
          CHECK(fakeCur == 0 && fakePlay == Player::PLAYING, "lecture : premier coche %d", fakeCur);
          Player::stop(); run(300000);
          // Ordre d'ajout = ordre de passage ; la case montre le numero.
          tap(UI::plCheckRect(0)); tap(UI::plCheckRect(2)); tap(UI::plCheckRect(4)); run(300000); // vide
          CHECK(ui.playlistSize() == 0, "videe");
          tap(UI::plCheckRect(4)); tap(UI::plCheckRect(0)); tap(UI::plCheckRect(2)); run(600000);
          CHECK(ui.plPos(4) == 0 && ui.plPos(0) == 1 && ui.plPos(2) == 2, "numeros %d %d %d", ui.plPos(4), ui.plPos(0), ui.plPos(2));
          tap(UI::listRect(4)); run(300000);
          CHECK(scr.has("[1/3]"), "premier de la playlist");
          fakePlay = Player::ENDED; run(300000); CHECK(fakeCur == 0, "ordre d'ajout : 2e %d", fakeCur);
          fakePlay = Player::ENDED; run(300000); CHECK(fakeCur == 2, "ordre d'ajout : 3e %d", fakeCur);
          p1 = plPlay; fakePlay = Player::ENDED; run(300000); CHECK(plPlay == p1, "fin");
          tap(UI::songPrevRect()); run(300000); CHECK(fakeCur == 0, "precedent dans l'ordre d'ajout %d", fakeCur);
          Player::stop(); run(300000);
          tap(UI::plCheckRect(4)); run(300000);
          CHECK(ui.plPos(0) == 0 && ui.plPos(2) == 1 && !ui.checked(4), "retrait : renumerotes");
          tap(UI::listRect(3)); run(300000); tap(UI::endRect()); run(300000); tap(UI::playRect()); run(300000);
          CHECK(fakeCur == 0, "lecture : premier de la playlist %d", fakeCur);
          Player::stop(); run(300000);
          tap(UI::plCheckRect(4)); run(2000000); // remis comme avant : 0, 2, 4
          CHECK(Settings::playlistCount() == 3 && ui.plPos(4) == 2, "");
          // Bobine armee : rien n'est ecrit tant qu'elle l'est.
          Engine::stop(); run(200000);
          goHome(); holdArm(0); goMenu(5); run(900000);
          CHECK(Safety::isArmed(0) && ui.currentPage() == UI::PLAYER, "arme, lecteur");
          tap(UI::plCheckRect(0)); run(2500000);
          CHECK(Settings::playlistCount() == 3 && ui.playlistSize() == 2, "bobine armee : pas d'ecriture %u %u", Settings::playlistCount(), ui.playlistSize());
          Safety::disarm(0); run(2000000);
          CHECK(Settings::playlistCount() == 2, "ecrite apres desarmement");
          tap(UI::plCheckRect(2)); tap(UI::plCheckRect(4)); run(2000000);
          CHECK(Settings::playlistCount() == 0, "videe pour la suite");
          // Etat d'avant pour la suite : a.midi en lecture, compteurs remis.
          tap(UI::listRect(4)); run(600000);
          plPlay = sv[0]; plPause = sv[1]; plResume = sv[2]; plStop = sv[3]; }
        tap(UI::playRect()); run(600000); CHECK(plPause == 1 && fakePlay == Player::PAUSED, "pause");
        CHECK(scr.has("PAUSED: a.midi"), "pause dans la barre d'etat");
        Engine::stop();
        tap(UI::playRect()); run(600000); CHECK(plResume == 1 && fakePlay == Player::PLAYING && Engine::isRunning(Engine::MIDI), "reprise");
        tap(UI::endRect()); run(600000); CHECK(plStop == 1 && fakePlay == Player::IDLE && scr.has("0:00 / 0:00"), "arret %d %d", plStop, fakePlay);
        // LIRE sans titre touche : celui choisi en dernier.
        tap(UI::playRect()); run(300000); CHECK(plPlay == 2 && fakeCur == 4, "%d", fakeCur);
        // Arret memorise : rien ne demarre.
        Engine::stop(); Player::stop(); Safety::trip(Safety::WEB_STOP); run(300000);
        int before = plPlay;
        tap(UI::listRect(0)); run(300000);
        CHECK(plPlay == before && !Engine::isRunning(), "lecture malgre un arret");
        run(3000000); tap(UI::ackRect()); run(300000);
        // Pas de carte : CHERCHER relance la recherche.
        fakeCard = Player::NO_CARD; fakeProblem = "No SD card"; run(900000);
        CHECK(scr.has("No SD card") && scr.has("SEARCH"), "sans carte");
        tap(UI::listRect(0)); run(300000); CHECK(plPlay == before, "lecture sans carte");
        tap(UI::playRect()); run(900000); CHECK(plScan == 2 && fakeCard == Player::READY, "chercher");
        fakeProblem = "";
        tap(UI::backRect()); run(800000); CHECK(ui.currentPage() == UI::MENU, "retour");
        goMenu(5); run(300000); CHECK(plScan == 2, "recherche inutile");
        tap(UI::backRect()); run(800000);
        ui.screen.clipped = cb; // nom de fichier volontairement trop long
        // Lecteur <-> page MIDI ; retour sur la page du titre en cours.
        goMenu(5); run(900000);
        tap(UI::plNextRect()); run(300000); tap(UI::listRect(2)); run(900000); CHECK(fakeCur == 7, "%d", fakeCur);
        tap(UI::midiLinkRect()); run(1200000); CHECK(ui.currentPage() == UI::MIDI && scr.has("PLAYER"), "vers MIDI");
        tap(UI::playerLinkRect()); run(1200000); CHECK(ui.currentPage() == UI::PLAYER && scr.has("\"c\"") && scr.has("MIDI"), "vers lecteur");
        tap(UI::endRect()); run(300000); tap(UI::backRect()); run(800000);
        // Curseur de defilement
        goMenu(5); run(900000);
        { UI::Rect r = UI::scrollRect();
          scr.touch(cx(r), r.y + 2, true); run(300000); CHECK(ui.top() == 0, "haut %d", ui.top());
          scr.fy = r.y + r.h - 2; run(300000); CHECK(ui.top() == 12 - UI::PLINES, "bas %d", ui.top());
          scr.fy = r.y + r.h / 2; run(300000); CHECK(ui.top() >= 3 && ui.top() <= 4, "milieu %d", ui.top());
          scr.fx = Screen::sx(300); scr.fy = 5; run(300000); CHECK(ui.top() == 0 && ui.currentPage() == UI::PLAYER, "hors du curseur %d", ui.top());
          scr.touch(300, 5, false); run(900000);
          scr.touch(cx(r), r.y + r.h - 2, true); run(300000); scr.touch(cx(r), r.y + r.h - 2, false); run(900000);
          CHECK(ui.top() == 7 && scr.has("\"zz\""), "fin %d", ui.top());
          tap(UI::backRect()); run(800000); }
        // Saut par lettre
        goMenu(5); run(900000);
        tap(UI::letterBtnRect()); run(1500000);
        CHECK(ui.currentPage() == UI::LETTERS, "page lettres");
        tap(UI::letterRect(26)); run(1200000); CHECK(ui.currentPage() == UI::PLAYER && ui.top() == 11 && scr.has("\"zz\""), "Z %d", ui.top());
        tap(UI::letterBtnRect()); run(900000); tap(UI::letterRect(3)); run(900000); CHECK(ui.top() == 2, "C (Cafe) %d", ui.top());
        tap(UI::letterBtnRect()); run(900000); tap(UI::letterRect(17)); run(300000); CHECK(ui.currentPage() == UI::LETTERS, "Q sans titre");
        tap(UI::backRect()); run(600000); CHECK(ui.currentPage() == UI::PLAYER, "retour lettres");
        CHECK(UI::initialOf("\xc3\x89t\xc3\xa9") == 5 && UI::initialOf("\xc3\xa9") == 5 && UI::initialOf("9 lives") == 0 && UI::initialOf("") == 0 && UI::initialOf("\xff") == 0, "initiales");
        tap(UI::plPrevRect()); tap(UI::plPrevRect()); tap(UI::plPrevRect()); run(900000);
        // Appui long : reglages du morceau ; appui court : lecture.
        { int p0 = plPlay;
          UI::Rect l = UI::listRect(0);
          scr.touch(cx(l), cy(l), true); run(1100000); scr.touch(cx(l), cy(l), false); run(900000);
          CHECK(ui.currentPage() == UI::SONG && infoAsked == 0 && plPlay == p0, "appui long %d", ui.currentPage());
          CHECK(scr.has("Bach - Toccata.mid"), "titre");
          uint32_t key = Settings::songKey("Bach - Toccata.mid");
          CHECK(!Settings::song(key) && !memcmp(ui.songMatrix(), ui.midi().matrix, 16), "par defaut : page CANAUX");
          tap(UI::matrixRect(0, 0, true)); tap(UI::matrixRect(2, -1, true)); run(600000);
          uint8_t want0 = ui.midi().matrix[0] ^ 1;
          CHECK(ui.songMatrix()[0] == ((want0 & ~4) | (ui.songMatrix()[0] & 4)), "");
          CHECK(!memcmp(ui.midi().matrix, Settings::midi().matrix, 16), "page CANAUX modifiee");
          // Pistes : melodie -> canal 1 impose, basse muette.
          tap(UI::songTracksRect()); run(1500000);
          CHECK(ui.currentPage() == UI::TRACKS && scr.has("Melodie") && scr.has("(no name)") && scr.has("120 notes"), "page pistes");
          tap(UI::trackValueRect(1)); run(900000);
          CHECK(ui.currentPage() == UI::TRACKCH && scr.has("TRACK 2") && scr.has("ORIGINAL (channel 1)"), "choix du canal");
          tap(UI::chanPickRect(0)); run(600000);
          CHECK(ui.currentPage() == UI::TRACKS, "retour aux pistes");
          tap(UI::trackRowRect(2)); run(900000); tap(UI::chanPickRect(11)); run(600000);
          CHECK(ui.songTracks()[2] == 12, "canal 12 direct %u", ui.songTracks()[2]);
          tap(UI::trackRowRect(2)); run(900000); tap(UI::backRect()); run(600000);
          CHECK(ui.currentPage() == UI::TRACKS && ui.songTracks()[2] == 12, "fleche : rien de change");
          tap(UI::trackRowRect(2)); run(900000); tap(UI::mutePickRect()); run(600000);
          tap(UI::trackRowRect(3)); run(900000); tap(UI::keepPickRect()); run(600000);
          CHECK(ui.songTracks()[1] == 1 && ui.songTracks()[2] == SongMap::MUTE && ui.songTracks()[0] == 0, "pistes %u %u", ui.songTracks()[1], ui.songTracks()[2]);
          CHECK(scr.has("MUTED") && scr.has("channel 1"), "affichage pistes");
          tap(UI::backRect()); run(900000); CHECK(ui.currentPage() == UI::SONG, "retour pistes");
          // Ligne des pistes dans la grille : canal 1 <- piste 2, canal 4 vide (basse muette), canal 10 <- piste 4.
          CHECK(ui.chanTracks(0) == 2 && ui.chanTracks(3) == 0 && ui.chanTracks(9) == 8, "pistes par canal %x %x %x", ui.chanTracks(0), ui.chanTracks(3), ui.chanTracks(9));
          CHECK(scr.has("trk."), "ligne des pistes");
          tap(UI::trackCellRect(0)); run(300000); CHECK(scr.has("Channel 1: 2 Melodie"), "noms des pistes du canal");
          tap(UI::trackCellRect(3)); run(300000); CHECK(scr.has("Channel 4: no tracks"), "canal sans piste");
          { uint8_t before[16]; memcpy(before, ui.songMatrix(), 16); tap(UI::trackCellRect(5)); run(200000);
            CHECK(!memcmp(before, ui.songMatrix(), 16), "toucher les pistes ne coche rien"); }
          tap(UI::songSaveRect()); run(300000);
          CHECK(Settings::song(key) && !memcmp(Settings::song(key)->matrix, ui.songMatrix(), 16), "enregistre");
          CHECK(Settings::song(key)->tracks[1] == 1 && Settings::song(key)->tracks[2] == SongMap::MUTE, "pistes enregistrees");
          // Lecture : l'assignation du morceau va au moteur ; a l'arret, celle de la page CANAUX.
          tap(UI::songPlayRect()); run(300000);
          CHECK(fakeCur == 0 && fakePlay == Player::PLAYING && !memcmp(ui.pushedMidi().matrix, ui.songMatrix(), 16), "moteur");
          CHECK(fakeMap[1] == 1 && fakeMap[2] == SongMap::MUTE, "aiguillage envoye %u %u", fakeMap[1], fakeMap[2]);
          tap(UI::matrixRect(5, 15, true)); run(200000);
          CHECK(ui.pushedMidi().matrix[15] == ui.songMatrix()[15], "effet immediat");
          tap(UI::backRect()); run(300000); CHECK(ui.currentPage() == UI::SONG, "quitter sans confirmer");
          tap(UI::backRect()); run(600000); CHECK(ui.currentPage() == UI::PLAYER, "quitter");
          CHECK(!memcmp(ui.pushedMidi().matrix, Settings::song(key)->matrix, 16), "modif abandonnee");
          Player::stop(); run(300000);
          CHECK(!memcmp(ui.pushedMidi().matrix, ui.midi().matrix, 16), "arret : page CANAUX");
          CHECK(fakeMap[1] == 0 && fakeMap[2] == 0, "arret : pistes d'origine");
          // Bobine armee : rien n'est ecrit.
          scr.touch(cx(l), cy(l), true); run(1100000); scr.touch(cx(l), cy(l), false); run(900000);
          CHECK(ui.currentPage() == UI::SONG && !memcmp(ui.songMatrix(), Settings::song(key)->matrix, 16), "rechargement");
          Safety::acknowledge(); run(100000);
          tap(UI::backRect()); run(300000); tap(UI::backRect()); run(600000); goMenu(1); run(600000); holdArm(0);
          tap(UI::playerLinkRect()); run(600000);
          scr.touch(cx(l), cy(l), true); run(1100000); scr.touch(cx(l), cy(l), false); run(900000);
          tap(UI::songDefRect()); tap(UI::songDefRect()); run(300000);
          CHECK(Settings::song(key), "ecrit bobine armee");
          Safety::disarm(0); run(200000);
          tap(UI::songDefRect()); tap(UI::songDefRect()); run(300000);
          CHECK(!Settings::song(key) && !memcmp(ui.songMatrix(), ui.midi().matrix, 16), "general");
          // Doigt qui glisse hors du titre : rien.
          tap(UI::backRect()); run(600000);
          int p1 = plPlay;
          scr.touch(cx(l), cy(l), true); run(300000); scr.fy = cy(UI::listRect(2)); run(1000000); scr.touch(cx(l), cy(UI::listRect(2)), false); run(300000);
          CHECK(ui.currentPage() == UI::PLAYER && plPlay == p1, "glisse");
          (void) p0; }
        Engine::stop(); Player::stop(); run(300000);
        tap(UI::backRect()); run(800000);
        // Page web : lecture et reglages d'un morceau.
        { auto wcmd = [&](const char* b) { WebCommand c; bool ok = WebBridge::parse(b, strlen(b), c) && WebBridge::post(c); run(300000); return ok; };
          Engine::stop(); Player::stop(); run(200000);
          int p0 = plPlay;
          CHECK(wcmd("cmd=play&value=5") && plPlay == p0 + 1 && fakeCur == 5 && !Engine::isRunning(), "lecture web sans lancer");
          WebState w; WebBridge::getState(w);
          CHECK(w.song.current == 5 && w.song.count == 12 && strstr(w.song.msg, "MIDI") && !strcmp(w.song.title, "b.mid"), "etat web %d %s", w.song.current, w.song.msg);
          CHECK(wcmd("cmd=pause") && fakePlay == Player::PAUSED && wcmd("cmd=resume") && fakePlay == Player::PLAYING && wcmd("cmd=stopsong") && fakePlay == Player::IDLE, "transport web");
          CHECK(wcmd("cmd=play&value=99") && plPlay == p0 + 1, "titre hors liste");
          plSeek = -1; wcmd("cmd=play&value=5"); CHECK(wcmd("cmd=seek&value=600") && plSeek == 600, "saut web %d", plSeek);
          CHECK(wcmd("cmd=songsel&value=0") && ui.webSong() == 0 && infoAsked == 0, "choix web");
          WebBridge::getState(w);
          CHECK(w.song.sel == 0 && w.song.ready && w.song.tracks == 4 && !strcmp(w.song.track[1].name, "Melodie") && w.song.track[2].chans == 8, "pistes web %u", w.song.tracks);
          CHECK(wcmd("cmd=songtrack&field=2&value=17") && ui.webTracks()[2] == SongMap::MUTE, "piste muette web");
          CHECK(wcmd("cmd=songcell&field=0&coil=5&value=1") && (ui.webMatrix()[0] >> 5 & 1), "case web");
          // Effet immediat sur le morceau en lecture.
          Engine::start(Engine::MIDI); wcmd("cmd=play&value=0");
          CHECK(fakeMap[2] == SongMap::MUTE && (ui.pushedMidi().matrix[0] >> 5 & 1), "aiguillage web en direct");
          CHECK(wcmd("cmd=songsave") && Settings::song(Settings::songKey("Bach - Toccata.mid")) && Settings::song(Settings::songKey("Bach - Toccata.mid"))->tracks[2] == SongMap::MUTE, "enregistre web");
          WebBridge::getState(w); CHECK(w.song.own && !w.song.dirty && !strcmp(w.song.msg, "Saved"), "%s", w.song.msg);
          holdArm(0);
          CHECK(wcmd("cmd=songgeneral") && Settings::song(Settings::songKey("Bach - Toccata.mid")), "ecrit bobine armee");
          WebBridge::getState(w); CHECK(strstr(w.song.msg, "Disarm"), "%s", w.song.msg);
          for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
          run(200000);
          CHECK(wcmd("cmd=songgeneral") && !Settings::song(Settings::songKey("Bach - Toccata.mid")) && ui.webTracks()[2] == 0, "general web");
          Player::stop(); Engine::stop(); run(300000);
          CHECK(fakeMap[2] == 0, "arret : pistes d'origine"); }
        // Fichiers en memoire, sans carte : listes et lisibles.
        fakeMem = 3; fakeCard = Player::NO_CARD; fakeProblem = "";
        goMenu(5); run(1200000); tap(UI::plPrevRect()); run(1200000);
        CHECK(scr.has("Tetris (Good)") && Player::count() == 15, "memoire %u", Player::count());
        fakeCard = Player::NO_CARD; run(600000);
        int p0 = plPlay, s0 = plScan;
        tap(UI::listRect(1)); run(900000);
        CHECK(plPlay == p0 + 1 && fakeCur == 1 && plScan == s0, "lecture memoire sans carte");
        tap(UI::playRect()); run(300000); CHECK(fakePlay == Player::PAUSED && plScan == s0, "pause (pas de recherche)");
        tap(UI::endRect()); run(300000);
        fakeMem = 0; fakeCard = Player::READY;
        tap(UI::backRect()); run(800000);
        ui.screen.clipped = cb;
    }

    printf("Mode QCW : PARAMETRES > MODE, page QCW, tir, marche\n");
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
        if (Engine::isRunning()) Engine::stop();
        Safety::acknowledge();
        run(500000);
        goHome(); scr.log.clear(); tap(UI::homeRect(3)); run(900000);
        CHECK(ui.currentPage() == UI::SETUP && scr.has("SIMPLE") && scr.has("QCW") && !UI::qcwLayout, "choix SIMPLE / PRO / QCW");
        CHECK(Safety::arm(2) == Safety::ArmResult::OK, "armement");
        tap(UI::midiModeRect(2)); run(600000);
        CHECK(!UI::qcwLayout && !Safety::qcwMode() && strstr(ui.message(), "Disarm"), "QCW refuse bobine armee : %s", ui.message());
        Safety::disarm(2); run(300000);
        tap(UI::midiModeRect(2)); run(600000);
        CHECK(UI::qcwLayout && Safety::qcwMode() && !UI::proLayout && strstr(ui.message(), "QCW"), "QCW choisi");
        CHECK(!((Safety::usableMask() >> Qcw::BUCK_COIL) & 1) && Safety::arm(Qcw::BUCK_COIL) == Safety::ArmResult::UNUSED, "bobine 3 : sortie du buck");
        run(2000000);
        CHECK(Settings::qcw() && Settings::dashboard() == Settings::DASH_QCW, "QCW enregistre");
        scr.log.clear(); goHome(); run(1500000);
        CHECK(scr.has("\"QCW\""), "tuile QCW");
        tap(UI::homeRect(1)); run(1500000);
        CHECK(ui.currentPage() == UI::QCW && scr.has("WICK") && scr.has("ONTIME") && scr.has("AMPLITUDE") && scr.has("FALL") && scr.has("SHOTS/S") && scr.has("\"FIRE\""), "page QCW");
        CHECK(ui.qcw().amplitude == 0, "amplitude 0 au depart");
        CHECK(scr.has("ONTIME: OUTPUT 2") && scr.has("BUCK: OUTPUT 3") && scr.has("GPIO19 / GPIO21"), "branchements affiches");
        CHECK(scr.has("14.0 ms") && scr.has("20 %"), "ONTIME 14 ms, DESCENTE 20 %% au depart");
        auto qf = [&](int k, int y) { UI::Rect r = UI::qcwFaderRect(k); int x = r.x + r.w / 2;
            scr.touch(x, (UI::QCW_TOP + UI::QCW_BOTTOM) / 2, true); run(200000); scr.fx = Screen::sx(x); scr.fy = y; run(400000); scr.touch(x, y, false); run(300000); };
        qf(1, UI::QCW_TOP - 20);    CHECK(ui.qcw().onTimeUS == QCW_MAX_ON_US, "ontime max %u", (unsigned) ui.qcw().onTimeUS);
        qf(1, UI::QCW_BOTTOM + 20); CHECK(ui.qcw().onTimeUS == QcwParams::MIN_ON_US, "ontime min %u", (unsigned) ui.qcw().onTimeUS);
        qf(1, (UI::QCW_TOP + UI::QCW_BOTTOM) / 2); CHECK(ui.qcw().onTimeUS >= 12600 && ui.qcw().onTimeUS <= 14400 && (ui.qcw().onTimeUS - QcwParams::MIN_ON_US) % QcwParams::ON_STEP_US == 0, "ontime au milieu %u", (unsigned) ui.qcw().onTimeUS);
        const uint32_t onMid = ui.qcw().onTimeUS;
        qf(3, UI::QCW_TOP - 20);    CHECK(ui.qcw().downPct == 100 && ui.qcw().onUS() == onMid && scr.has("100 %"), "descente max %u", (unsigned) ui.qcw().downPct);
        qf(3, UI::QCW_BOTTOM + 20); CHECK(ui.qcw().downPct == 5 && ui.qcw().onUS() == onMid, "descente min %u", (unsigned) ui.qcw().downPct);
        qf(3, (UI::QCW_TOP + UI::QCW_BOTTOM) / 2); CHECK(ui.qcw().downPct >= 50 && ui.qcw().downPct <= 55 && ui.qcw().downPct % 5 == 0, "descente au milieu %u", (unsigned) ui.qcw().downPct);
        qf(2, (UI::QCW_TOP + UI::QCW_BOTTOM) / 2); CHECK(ui.qcw().amplitude >= 120 && ui.qcw().amplitude <= 132, "amplitude au milieu %u", (unsigned) ui.qcw().amplitude);
        qf(0, UI::QCW_TOP - 20);    CHECK(ui.qcw().wick == QCW_MAX_WICK && ui.qcw().peak() <= QCW_MAX_LEVEL, "wick max");
        qf(0, UI::QCW_BOTTOM + 20); CHECK(ui.qcw().wick == 1, "wick min");
        qf(4, UI::QCW_TOP - 20);    CHECK(ui.qcw().bps == 25, "25 tirs/s");

        const uint32_t s0 = Qcw::shots();
        tap(UI::qcwShotRect()); run(300000);
        CHECK(Qcw::shots() == s0 && strstr(ui.message(), "Arm"), "TIR bobine desarmee : refuse");
        holdArm(Qcw::COIL);
        CHECK(Safety::isArmed(Qcw::COIL), "QCW armee (appui long)");
        clearPins();
        tap(UI::qcwShotRect()); run(300000);
        CHECK(Qcw::shots() == s0 + 1, "TIR : un tir (%u)", (unsigned) (Qcw::shots() - s0));
        CHECK(ch[Qcw::CH_ON].pin.size() == 1 && ch[Qcw::CH_ON].pin[0].on == ui.qcw().onUS(), "ontime du tir");
        CHECK(ch[Qcw::CH_BUCK].pin.size() > 100, "PWM du buck");
        CHECK(ch[Qcw::COIL].pin.empty() && ch[Qcw::BUCK_COIL].pin.empty(), "rien sur les canaux normaux des bobines 2 et 3");

        // Ni Transient ni MIDI sur les sorties de la QCW, meme bobine 2 armee.
        TransientParams tp; tp.ontimeUS = 50; tp.freqHz = 100;
        Engine::setTransient(tp);
        const uint32_t f0 = Output::all[Qcw::COIL].stats().fired;
        CHECK(Engine::start(Engine::TRANSIENT), "Transient");
        run(500000);
        CHECK(Output::all[Qcw::COIL].stats().fired == f0 && Qcw::shots() == s0 + 1, "Transient : la QCW ne tire pas");
        Engine::stop(); Engine::setTransient(TransientParams()); run(200000);

        tapRun(); run(200000);
        const uint32_t sa = Qcw::shots();
        run(1000000);
        const uint32_t n = Qcw::shots() - sa;
        CHECK(Engine::isRunning(Engine::QCW) && n >= 24 && n <= 26, "marche : %u tirs en 1 s", (unsigned) n);
        tapRun(); run(300000);
        const uint32_t s1 = Qcw::shots();
        run(500000);
        CHECK(!Engine::isRunning() && Qcw::shots() == s1, "arret : plus de tir");

        goHome(); tap(UI::homeRect(3)); run(900000);
        tap(UI::midiModeRect(0)); run(600000);
        CHECK(UI::qcwLayout && Safety::qcwMode(), "retour refuse : QCW armee");
        Safety::disarm(Qcw::COIL); run(300000);
        tap(UI::midiModeRect(0)); run(600000);
        CHECK(!UI::qcwLayout && !Safety::qcwMode() && ((Safety::usableMask() >> Qcw::BUCK_COIL) & 1), "retour SIMPLE : bobine 3 en service");
        run(2000000);
        CHECK(!Settings::qcw() && Settings::dashboard() == Settings::DASH_SIMPLE, "SIMPLE enregistre");
        goHome(); run(500000);
    }

    if (const char* path = getenv("UI_DUMP"))
    {
        FILE* f = fopen(path, "w");
        auto dump = [&](const char* name) { if (getenv("DBG_OVF")) printf("  %s ovf=%u err=%u\n", name, ui.screen.overflow, ui.screen.errors); fprintf(f, "PAGE %s\n", name); for (auto& c : scr.log) fprintf(f, "%s\n", c.c_str()); };
        Safety::acknowledge();
        ui.screen.begin(&scr); scr.log.clear(); run(4000000);
        holdArm(0); holdArm(2); dump("menu");
        goMenu(0); run(800000); tap(ui.coilBox(1)); run(400000); dump("transient"); tap(UI::targetRect()); run(300000);
        for (int k2 = 0; k2 < 3; k2++) tap(UI::plusRect(0));
        tapRun(); run(2500000); dump("marche");
        tap(UI::backRect()); run(800000); goHome(); tap(UI::homeRect(3)); run(800000); dump("reglages"); for (int kind = 0; kind < 2; kind++) { tap(UI::setupRect(4 + kind)); run(1500000); for (int pg = 0; pg < UI::docCount(kind); pg++) { char nm[24]; snprintf(nm, sizeof(nm), "aide%d_%d", kind, pg + 1); dump(nm); tap(UI::nextRect()); run(1500000); } tap(UI::backRect()); run(800000); } tap(UI::setupRect(3)); run(1200000); dump("couleurs"); for (int th : {1, 2, 3, 4, 5}) { tap(UI::themeRect(th)); run(1500000); char nm[24]; snprintf(nm, sizeof(nm), "theme%d_couleurs", th); dump(nm); goHome(); run(1500000); snprintf(nm, sizeof(nm), "theme%d_accueil", th); dump(nm); tap(UI::homeRect(3)); run(800000); tap(UI::setupRect(3)); run(1200000); } tap(UI::themeRect(0)); run(3000000); tap(UI::backRect()); run(800000); tap(UI::setupRect(0)); run(800000); dump("bobines"); for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c); run(300000); tap(UI::coilOutRect(1)); run(1200000); dump("sortie"); tap(UI::backRect()); run(800000); if (Engine::isRunning()) Engine::stop(); run(500000); tap(UI::coilCountRect()); tap(UI::coilCountRect()); run(1200000); dump("bobines4"); goHome(); run(1500000); holdArm(1); run(600000); dump("accueil4"); goMenu(1); run(1500000); dump("midi4"); Safety::disarm(1); goMenu(2); run(800000); tap(UI::coilCountRect()); tap(UI::coilCountRect()); run(1200000);
        tapRun(); for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c); run(300000);
        tap(UI::backRect()); run(600000); goMenu(3); run(800000); dump("profils"); tap(UI::listRect(1)); run(800000); dump("profil"); tap(UI::fieldRect(UI::FIELD_CHANNELS)); run(1200000); dump("canauxprofil"); tap(UI::backRect()); run(700000); tap(UI::fieldRect(0)); run(1200000); dump("clavier"); tap(UI::backRect()); run(600000); tap(UI::fieldRect(4)); run(900000); type("7.", true); run(300000); dump("nombre");
        // Tableau MIDI PRO : boutons sur la ligne du triangle, fiches basses, fader ONTIME et clavier (note -> bobine).
        { goHome(); tap(UI::homeRect(3)); run(900000);
          CHECK(ui.currentPage() == UI::SETUP && scr.has("QCW") && scr.has("SIMPLE") && !UI::proLayout, "option tableau MIDI");
          tap(UI::midiModeRect(1)); run(600000); CHECK(UI::proLayout && strstr(ui.message(), "PRO"), "pro choisi");
          goMenu(1); run(2500000);
          CHECK(ui.currentPage() == UI::MIDI && scr.has("ONTIME") && !scr.has("ALL AUTO") && scr.has("CHANNELS") && UI::midiCardRect(0).h < 120 && UI::channelsRect().y == UI::runRect().y && UI::gearRect().y == UI::runRect().y, "tableau pro");
          CHECK(!scr.has("ATTACK") && !scr.has("PRESET") && !scr.has("INDIVIDUAL"), "plus de faders d'enveloppe ni d'interrupteurs");
          auto pf = [&](int k, int y) { UI::Rect r = UI::proFaderRect(k); int x = r.x + r.w / 2;
              scr.touch(x, 280, true); run(200000); scr.fx = Screen::sx(x); scr.fy = y; run(400000); scr.touch(x, y, false); run(300000); };
          pf(0, UI::PRO_TOP - 20); CHECK(ui.noteOntime() == 100, "ontime 100 : %u", ui.noteOntime());
          pf(0, (UI::PRO_TOP + UI::PRO_BOTTOM) / 2); CHECK(ui.noteOntime() >= 45 && ui.noteOntime() <= 55, "ontime au milieu %u", ui.noteOntime());
          CHECK(ui.keyMap().count() == 0 && ui.rollLo() == 36 && ui.rollHi() == 83 && ui.rowH() == 4, "grille vide, C2 a B5 (%d..%d)", ui.rollLo(), ui.rollHi());
          // Chaque ligne sous sa note.
          { bool ok = true; for (int n = ui.rollLo(); n <= ui.rollHi(); n++) ok &= ui.noteAt(ui.rowY(n) + 1) == n && ui.noteAt(ui.rowY(n) + ui.rowH() - 1) == n;
            CHECK(ok && ui.noteAt(UI::ROLL_Y + UI::ROLL_H) == -1, "ligne sous le doigt"); }
          const int gx = UI::ROLL_GRID_X + 100;
          auto row = [&](int n) { return ui.rowY(n) + ui.rowH() / 2; };
          // Glisser de C3 a E3 : C3..E3 choisies (5 notes) ; la fiche 2 les recoit.
          scr.touch(gx, row(48), true); run(200000); scr.fx = Screen::sx(gx); scr.fy = row(50); run(200000);
          scr.fy = row(52); run(300000); scr.touch(gx, row(52), false); run(300000);
          { bool ok = true; for (int n = 48; n <= 52; n++) ok &= ui.keyChosen(n);
            CHECK(ok && !ui.keyChosen(47) && !ui.keyChosen(53) && strstr(ui.message(), "Tap a coil"), "glisser : C3 a E3 choisies"); }
          run(600000); dump("midi_pro_choix");
          tap(ui.coilBox(1)); run(600000);
          CHECK(ui.keyMap().coil(48) == 2 && ui.keyMap().coil(52) == 2 && ui.keyMap().coil(47) == 0 && !ui.keyChosen(48), "cinq notes sur la bobine 2");
          CHECK(strstr(ui.message(), "5 notes on") && !Safety::isArmed(1), "message ; fiche touchee, pas armee (%s)", ui.message());
          { UI::Rect r = {gx, row(49), 1, 1}; tap(r); } tap(ui.coilBox(3)); run(600000); CHECK(ui.keyMap().coil(49) == 4 && ui.keyMap().coil(48) == 2, "une note : C#3 sur la bobine 4");
          { UI::Rect r = {UI::ROLL_STRIP_X + 4, row(60), 1, 1}; tap(r); run(200000); CHECK(ui.keyChosen(60), "colonne des notes : choisit aussi"); tap(r); run(200000); CHECK(!ui.keyChosen(60), "toucher encore : plus choisie"); }
          // Glisser au-dela du haut : jusqu'a la note du haut.
          scr.touch(gx, row(80), true); run(200000); scr.fx = Screen::sx(gx); scr.fy = UI::ROLL_Y - 30; run(300000); scr.touch(gx, UI::ROLL_Y - 30, false); run(300000);
          CHECK(ui.keyChosen(80) && ui.keyChosen(83) && !ui.keyChosen(79), "au-dela du haut : B5");
          tap(ui.coilBox(2)); run(600000); CHECK(ui.keyMap().coil(83) == 3 && ui.keyMap().coil(80) == 3, "A5..B5 sur la bobine 3");
          scr.touch(gx, row(80), true); run(200000); scr.fx = Screen::sx(gx); scr.fy = row(83); run(300000); scr.touch(gx, row(83), false); run(300000);
          tap(ui.coilBox(2)); run(600000); CHECK(ui.keyMap().coil(83) == 0 && ui.keyMap().coil(80) == 0 && !ui.keyChosen(83) && strstr(ui.message(), "on AUTO"), "deja a la bobine 3 : retour en AUTO (%s)", ui.message());
          // Fiche armee : avec des notes choisies, l'appui court les lui donne et elle reste armee.
          holdArm(3); CHECK(Safety::isArmed(3), "appui long : armee");
          { UI::Rect r = {gx, row(55), 1, 1}; tap(r); } tap(ui.coilBox(3)); run(600000); CHECK(Safety::isArmed(3) && ui.keyMap().coil(55) == 4, "fiche armee : recoit G3, reste armee");
          tap(ui.coilBox(3)); run(300000); CHECK(!Safety::isArmed(3), "rien de choisi : toucher une fiche armee la desarme");
          { UI::Rect r = {gx, row(49), 1, 1}; tap(r); } tap(ui.coilBox(3)); run(600000); CHECK(ui.keyMap().coil(49) == 0 && ui.keyMap().coil(48) == 2, "C#3 retouchee sur sa bobine : AUTO, les autres restent");
          run(2500000); CHECK(Settings::keys().coil(48) == 2 && Settings::keys().coil(55) == 4 && Settings::keys().coil(49) == 0, "grille enregistree");
          // Defile : une note jouee se dessine a la couleur de sa bobine.
          holdArm(0); holdArm(1); tapRun(); run(600000);
          const size_t k0 = scr.log.size(); // pas de log.clear() : l'image midi_pro du README rejoue tout le journal
          for (int b2 : {0x90, 48, 100}) Engine::midiByte(Engine::USB, (uint8_t) b2, simUS);
          run(1500000);
          { char want[24]; snprintf(want, sizeof(want), ",%u", (0xFF8C1Au >> 19 & 31) << 11 | (0xFF8C1Au >> 10 & 63) << 5 | (0xFF8C1Au >> 3 & 31));
            bool seen = false; for (size_t k = k0; k < scr.log.size(); k++) { const std::string& c = scr.log[k]; seen |= c.rfind("fill", 0) == 0 && c.size() > strlen(want) && !c.compare(c.size() - strlen(want), strlen(want), want); }
            CHECK(seen, "defile : C3 a la couleur de la bobine 2"); }
          dump("midi_pro");
          for (int b2 : {0x80, 48, 0}) Engine::midiByte(Engine::USB, (uint8_t) b2, simUS);
          tapRun(); Safety::disarm(0); Safety::disarm(1); run(600000);
          // Melange (bobines 2 et 4) : la fiche 2 les prend toutes ; touchee encore : toutes en AUTO.
          scr.touch(gx, row(48), true); run(200000); scr.fx = Screen::sx(gx); scr.fy = row(55); run(300000); scr.touch(gx, row(55), false); run(300000);
          tap(ui.coilBox(1)); run(600000); CHECK(ui.keyMap().coil(55) == 2 && ui.keyMap().coil(49) == 2 && ui.keyMap().count() == 8, "melange : tout a la bobine 2 (%u)", ui.keyMap().count());
          scr.touch(gx, row(48), true); run(200000); scr.fx = Screen::sx(gx); scr.fy = row(55); run(300000); scr.touch(gx, row(55), false); run(300000);
          tap(ui.coilBox(1)); run(600000); CHECK(ui.keyMap().count() == 0, "puis tout en AUTO");
          { UI::Rect r = {gx, row(60), 1, 1}; tap(r); } tap(ui.coilBox(0)); run(600000); CHECK(ui.keyMap().coil(60) == 1, "C4 sur la bobine 1");
          tap(UI::gearRect()); run(900000); CHECK(ui.currentPage() == UI::ENVS, "ENVELOPPES depuis le tableau pro");
          tap(UI::backRect()); run(900000); CHECK(ui.currentPage() == UI::MIDI, "retour");
          holdArm(0); CHECK(Safety::isArmed(0), "armer une fiche basse"); Safety::disarm(0); run(300000);
          run(2000000); CHECK(Settings::midiPro(), "enregistre");
          goHome(); tap(UI::homeRect(3)); run(900000); tap(UI::midiModeRect(0)); run(600000); CHECK(!UI::proLayout, "retour simple");
          run(2000000); CHECK(!Settings::midiPro(), "simple enregistre"); }
        // Mode QCW : apercus (parametres, accueil, page QCW armee), puis retour SIMPLE.
        { for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c); if (Engine::isRunning()) Engine::stop(); run(300000);
          goHome(); tap(UI::homeRect(3)); run(900000); tap(UI::midiModeRect(2)); run(1500000); dump("parametres_qcw");
          goHome(); run(1500000); dump("accueil_qcw"); tap(UI::homeRect(1)); run(1500000); holdArm(Qcw::COIL); run(1500000); dump("qcw");
          Safety::disarm(Qcw::COIL); run(300000); goHome(); tap(UI::homeRect(3)); run(900000); tap(UI::midiModeRect(0)); run(2500000); goHome(); run(600000); }
        tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); goMenu(1); run(1500000); for (int b : {0x90, 60, 100, 0x99, 36, 100}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS); run(100000); dump("midi"); tap(UI::channelsRect()); run(2000000); dump("canaux"); tap(UI::backRect()); run(800000); tap(UI::gearRect()); run(1500000); dump("enveloppes"); tap(UI::envCellRect(1)); run(1500000); dump("enveloppe"); tap(UI::backRect()); run(600000); tap(UI::envCellRect(2)); run(1500000); dump("enveloppe_pad"); tap(UI::backRect()); run(600000); dump("enveloppes_perso"); tap(UI::envCellRect(6)); run(1500000); dump("enveloppe_perso"); tap(UI::backRect()); run(600000); tap(UI::newEnvRect()); run(1500000); tap(UI::envCoilRect(2)); run(1500000); dump("nouvelle_enveloppe"); tap(UI::backRect()); run(600000); tap(UI::envCellRect(2)); run(1500000); tap(UI::backRect()); run(600000); tap(UI::backRect()); run(600000); WebBridge::post({WebCommand::NOTE, -1, 0, 80}); holdArm(0); holdArm(2); tapRun(); run(900000); for (int b : {0x90, 60, 127, 0x90, 64, 127, 0x90, 67, 127}) Engine::midiByte(Engine::USB, (uint8_t) b, simUS); run(900000); dump("notes"); tapRun(); for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c); run(300000); tap(UI::backRect()); run(600000); goMenu(4); run(900000); tap(UI::wifiRect()); run(400000); dump("wifi"); tap(UI::wifiRect()); run(300000); uint32_t cb = ui.screen.clipped; tap(UI::boxRect()); run(1200000); ui.screen.clipped = cb; dump("reseaux"); tap(UI::listRect(0)); run(1500000); tap(UI::shiftRect()); run(900000); dump("symboles"); tap(UI::backRect()); run(600000); ui.screen.clipped = cb;
        Safety::trip(Safety::WEB_STOP); Engine::stop(); run(800000); dump("arret");
        Safety::acknowledge(); run(300000); tap(UI::backRect()); run(800000); dump("accueil_arret");
        uint32_t cb2 = ui.screen.clipped;
        goMenu(5); run(300000); tap(UI::plCheckRect(2)); tap(UI::plCheckRect(0)); tap(UI::plCheckRect(4)); tap(UI::listRect(0)); run(1500000); dump("lecteur"); tap(UI::plCheckRect(2)); tap(UI::plCheckRect(0)); tap(UI::plCheckRect(4)); run(2000000); Player::stop(); run(300000);
        tap(UI::letterBtnRect()); run(2500000); dump("lettres"); tap(UI::backRect()); run(800000);
        { UI::Rect l = UI::listRect(0); scr.touch(cx(l), cy(l), true); run(1100000); scr.touch(cx(l), cy(l), false); run(2500000); dump("morceau"); tap(UI::songTracksRect()); run(1500000); tap(UI::trackRowRect(2)); run(1500000); dump("canal"); tap(UI::mutePickRect()); run(1500000); dump("pistes"); tap(UI::backRect()); run(800000); tap(UI::backRect()); run(300000); tap(UI::backRect()); run(800000); }
        ui.screen.clipped = cb2;
        fclose(f);
    }
    printf("Profils : fleches de page seulement au-dela de 6\n");
    { for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
      run(300000);
      while (Settings::count() < 7) { CoilProfile q; char nm[17]; snprintf(nm, sizeof(nm), "Page %u", Settings::count() + 1); q.setDefault(nm); CHECK(Settings::save(-1, q) == Settings::Result::OK, "ajout"); }
      size_t k0 = scr.log.size();
      goMenu(3); run(1500000);
      bool arrows = false; for (size_t k = k0; k < scr.log.size(); k++) arrows |= scr.log[k].find("\"<\"") != std::string::npos;
      CHECK(ui.currentPage() == UI::LIST && arrows, "7 profils : fleches");
      char last[24]; snprintf(last, sizeof(last), "%s", Settings::profile(Settings::count() - 1).name);
      k0 = scr.log.size(); tap(UI::nextRect()); run(1200000);
      bool seen = false; for (size_t k = k0; k < scr.log.size(); k++) seen |= scr.log[k].find(last) != std::string::npos;
      CHECK(seen, "page suivante : %s", last); }
    CHECK(ui.screen.overflow == 0, "%u commandes perdues", ui.screen.overflow);
    CHECK(ui.screen.clipped == 0, "%u textes coupes", ui.screen.clipped);
    CHECK(!scr.badCmd, "commande invalide");
    CHECK(scr.maxPacket < 700, "paquet %d", scr.maxPacket);
    CHECK(ui.screen.errors < 40, "%u", ui.screen.errors);
    printf("  plus gros paquet : %d octets\n", scr.maxPacket);
    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
