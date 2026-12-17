#include "UI.h"
#include "Docs.h"
#include "../engine/Output.h"
#include "../safety/Safety.h"
#include "../net/Net.h"
#include "../player/Player.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static constexpr uint16_t rgb(uint32_t c) { return (uint16_t) (((c >> 19) & 31) << 11 | ((c >> 10) & 63) << 5 | ((c >> 3) & 31)); }
// Palettes (PARAMETRES > COULEURS). Les couleurs d'etat des bobines ne changent
// jamais : vert = armee, rouge = desarmee, violet = elle joue.
struct Palette
{
    const char* name;
    uint16_t bg, surf2, bar, text, muted, accent, glow, orange, warn;
};
static const Palette PALETTES[] = {
    {"RADIOACTIVE", rgb(0x000000), rgb(0x1A2600), rgb(0x0F1700), rgb(0xCCFF33), rgb(0x8C9C1A), rgb(0x66FF00), rgb(0x2B4D00), rgb(0xFF6A00), rgb(0xFFE600)},
    {"AMBER",      rgb(0x000000), rgb(0x2A1A00), rgb(0x170E00), rgb(0xFFD27F), rgb(0xA07830), rgb(0xFFB000), rgb(0x5A3D00), rgb(0xFF6A00), rgb(0xFFF04D)},
    {"STEEL",      rgb(0x05080D), rgb(0x0E1A2A), rgb(0x08111C), rgb(0xD6E6FF), rgb(0x6F86A6), rgb(0x4DA3FF), rgb(0x1B3A5C), rgb(0xFF8C1A), rgb(0xFFD21F)},
    {"SYNTHWAVE",  rgb(0x0A0014), rgb(0x24093A), rgb(0x16052A), rgb(0xFFB8F0), rgb(0xA05AA0), rgb(0xFF2BD6), rgb(0x5A0F52), rgb(0xFF9F1C), rgb(0xFFE600)},
    {"CONTRAST",  rgb(0x000000), rgb(0x262626), rgb(0x141414), rgb(0xFFFFFF), rgb(0xA0A0A0), rgb(0xFFFFFF), rgb(0x5A5A5A), rgb(0xFFB000), rgb(0xFFE600)},
    {"PHOSPHOR",  rgb(0x000000), rgb(0x04200F), rgb(0x03150B), rgb(0x7CFFB0), rgb(0x40B878), rgb(0x00FF7F), rgb(0x006B38), rgb(0xFF6A00), rgb(0xFFB000)},
};
static constexpr int PALETTE_COUNT = (int) (sizeof(PALETTES) / sizeof(PALETTES[0]));
static const Palette* pal = &PALETTES[0];
#define BG     (pal->bg)
#define SURF2  (pal->surf2)
#define BAR    (pal->bar)
#define TEXT   (pal->text)
#define MUTED  (pal->muted)
#define ACCENT (pal->accent)
#define GLOW   (pal->glow)
#define ORANGE (pal->orange) // valeurs et titres
#define WARN   (pal->warn)
static constexpr uint16_t DANGER = rgb(0xF00000);
static constexpr uint16_t ARMED = rgb(0x66FF00), ARMGLOW = rgb(0x2B4D00), OKC = ARMED; // bobine armee : toujours vert
static constexpr uint16_t REDGLOW = rgb(0x6B0000); // halo des bobines desarmees
static constexpr uint16_t VIOLET = rgb(0x9B5CFF), VIOGLOW = rgb(0x3A1F66); // bobine qui joue (page MIDI)

static const char* const SIGNATURE = SIGNATURE_TEXT;
static const char* const TITLES[]  = {"THUNDER LINK", "TRANSIENT", "COILS", "PROFILES", "PROFILE", "INPUT", "MIDI", "CHANNELS", "ENVELOPES", "ENVELOPE", "CHANNELS", "WI-FI", "NETWORKS", "PLAYER", "LETTERS", "SONG", "MIDI SETTINGS", "TRACKS", "SETTINGS", "CHANNEL", "COLORS", "HELP", "NEW ENVELOPE", "OUTPUT", "QCW"};
static_assert(sizeof(TITLES) / sizeof(TITLES[0]) == UI::PAGE_COUNT, "un titre par page");
// ONTIME : le fader regle la rampe, la valeur affichee est l'ontime qui en decoule.
static const char* const QCW_NAME[5] = {"WICK", "ONTIME", "AMPLITUDE", "FALL", "SHOTS/S"};
static const char* modeName(Engine::Mode m) { return m == Engine::MIDI ? "MIDI" : m == Engine::QCW ? "QCW" : "TRANSIENT"; }
static const char* const HOME[]    = {"TRANSIENT", "MIDI", "PLAYER", "SETTINGS"};
static const char* const SETUP_ITEMS[] = {"COILS", "PROFILES", "WI-FI", "COLORS", "WIRING", "DOCUMENTATION"};
static const char* const FIELDNAME[] = {"NAME", "ONTIME MIN", "ONTIME MAX", "OFFTIME MIN", "DUTY MAX", "VOICES MAX", "CHANNELS"};
// Champs d'enveloppe au clavier (KEY_ENV + n) : n = 0 attack, 1 decay, 2 sustain, 3 release, 4 amount.
static const char* const ENVFIELD[] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE", "AMOUNT"};
// Potentiometres, dans l'ordre de l'ecran, et le champ clavier de chacun.
static const char* const KNOB_NAME[5] = {"AMOUNT", "ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
static const int KNOB_FIELD[5] = {4, 0, 1, 2, 3};
static float knobPos(const Envelope& e, int k);
static void knobSet(Envelope& e, int k, float p);
// Coupe un texte UTF-8 pour qu'il tienne en largeur w, avec ".." a la fin.
static void fitText(char* s, int font, int w)
{
    size_t n = strlen(s);
    if (Screen::textWidth(font, s) <= w)
    {
        return;
    }
    while (n > 0)
    {
        do n--; while (n > 0 && ((uint8_t) s[n] & 0xc0) == 0x80); // debut de caractere
        s[n] = 0;
        char t[128];
        snprintf(t, sizeof(t), "%s..", s);
        if (Screen::textWidth(font, t) <= w)
        {
            strcpy(s, t);
            return;
        }
    }
}

// Grande police si le texte tient dans le bouton, sinon la petite.
static int fits(const UI::Rect& r, const char* t) { return Screen::textWidth(BIG, t) <= r.w - 16 ? BIG : SMALL; }
enum { ASK_LEAVE = 1, ASK_DELETE, ASK_ENVDEF, ASK_MATRIX, ASK_SONGDEF, ASK_COILS, ASK_ENVDEL };

// Bobines en service (PARAMETRES > BOBINES) : 4 ou 6. Les rangees de bobines se partagent la largeur.
static int NC = COIL_COUNT;
static int coilW() { return (642 - 8 * (NC - 1)) / NC; }
static const char* const ROWNAME[] = {"ONTIME", "FREQ.", "CYCLES", "PAUSE"};
static const char* const ROWUNIT[] = {"µs", "Hz", "", "ms"};

// x < 660 : contenu. A droite : STOP, sur toutes les pages. En bas : etat.
UI::Rect UI::ackRect()       { return {318, 10, 340, 44}; }
UI::Rect UI::runRect()       { return {458, 390, 200, 48}; }
UI::Rect UI::backRect()      { return {16, 8, 50, 46}; }   // fleche discrete, en haut a gauche
UI::Rect UI::homeRect(int i)     { return {16 + (i % 3) * 218, 72 + (i / 3) * 142, 206, 134}; }
UI::Rect UI::homeCoilRect(int c) { return {16 + c * (coilW() + 8), 354, coilW(), 42}; }
UI::Rect UI::coilCountRect()     { return {16, 390, 300, 48}; }
int UI::coilsShown()             { return NC; }
UI::Rect UI::setupRect(int i)    { return {16 + (i % 3) * 218, 84 + (i / 3) * 132, 206, 120}; }
UI::Rect UI::themeRect(int i)    { return {16, 70 + i * 60, 642, 54}; }
int UI::themeCount()             { return PALETTE_COUNT; }
UI::Rect UI::coilRect(int c) { return {16 + c * (coilW() + 8), 304, coilW(), 42}; }
UI::Rect UI::midiCardRect(int c) { return proLayout ? Rect{16 + c * (coilW() + 8), 88, coilW(), 84} : Rect{16 + c * (coilW() + 8), 232, coilW(), 150}; }
UI::Rect UI::minusRect(int r){ return {374, 70 + r * 52, 40, 42}; }
UI::Rect UI::trackRect(int r){ return {438, 70 + r * 52, 160, 42}; }
UI::Rect UI::plusRect(int r) { return {620, 70 + r * 52, 38, 42}; }

UI::Rect UI::targetRect()     { return {186, 390, 262, 48}; }
// Page MIDI : grand curseur d'ontime ; canaux et lecteur ; le reste derriere l'engrenage.
UI::Rect UI::midiTrackRect()  { return {36, 114, 602, 36}; }
bool UI::proLayout = false;
bool UI::qcwLayout = false;
UI::Rect UI::qcwGraphRect()      { return {16, 70, 642, 112}; }
// Cinq faders de 16 a 456 (largeurs selon le nom : AMPLITUDE et DESCENTE sont les plus longs).
static const int16_t QCW_FX[5] = {16, 94, 180, 276, 368}, QCW_FW[5] = {78, 86, 96, 92, 88};
UI::Rect UI::qcwFaderRect(int k) { return {QCW_FX[k], 188, QCW_FW[k], 140}; }
UI::Rect UI::qcwValueRect(int k) { return {QCW_FX[k] + 2, 304, QCW_FW[k] - 4, 24}; }
UI::Rect UI::qcwShotRect()       { return {236, 390, 210, 48}; }
UI::Rect UI::qcwCoilRect()       { return {16, 334, 206, 42}; }
// Bobines qu'on peut armer : celles en service, sauf la sortie du buck en QCW.
static uint32_t usableCoils() { return ((1u << NC) - 1) & ~(UI::qcwLayout ? 1u << Qcw::BUCK_COIL : 0u); }UI::Rect UI::channelsRect()   { return proLayout ? Rect{16, 390, 140, 48} : Rect{16, 158, 208, 40}; }
// Tableau pro : reglages discrets a gauche (CANAUX, ENVELOPPES), actions a droite (LECTEUR, triangle).
UI::Rect UI::playerLinkRect() { return proLayout ? Rect{308, 390, 142, 48} : Rect{232, 158, 208, 40}; }
UI::Rect UI::gearRect()       { return proLayout ? Rect{162, 390, 140, 48} : Rect{448, 158, 210, 40}; } // ENVELOPPES
// Tableau pro, facon table de mixage : faders, puis les interrupteurs en dessous.
UI::Rect UI::proFaderRect(int k) { return {16 + k * 107, 176, 107, 156}; }

// Grille du tableau pro : couleur des notes de chaque bobine (les memes dans toutes les palettes).
static constexpr uint16_t COIL_HUE[COIL_COUNT] = {rgb(0x3DA5FF), rgb(0xFF8C1A), rgb(0xD04DFF), rgb(0x1EC8D2), rgb(0xFF4F8B), rgb(0xF5D02A)};
static constexpr uint16_t ROW_WHITE = rgb(0x3A3A3A), ROW_BLACK = rgb(0x1C1C1C);
static bool blackNote(int n) { return (0x54a >> (n % 12)) & 1; } // do#, re#, fa#, sol#, la#


UI::Rect UI::midiModeRect(int k) { return {224 + k * 146, 360, 138, 64}; }
UI::Rect UI::autoRect()       { return {324, 390, 126, 48}; }
UI::Rect UI::newEnvRect()         { return {16, 390, 300, 48}; }
UI::Rect UI::envCoilRect(int c)   { return {16 + c * 107, 392, 102, 46}; }
UI::Rect UI::envActionRect()      { return {496, 72, 162, 60}; }
UI::Rect UI::envCellRect(int i)   { return {i < 6 ? 16 : 341, 72 + (i % 6) * 51, 317, 45}; }
UI::Rect UI::knobRect(int k)      { return {16 + k * 128, 206, 128, 146}; }
UI::Rect UI::knobValueRect(int k) { return {16 + k * 128 + 8, 352, 112, 34}; }
UI::Rect UI::matrixRect(int r, int c, bool song)
{
    // Entetes : rangee -1 (canaux) et colonne -1 (bobines).
    // Page MORCEAU : une ligne de pistes sous les canaux, cases un peu moins hautes.
    int x = c < 0 ? 16 : 66 + c * 37, w = c < 0 ? 46 : 34;
    int y = song ? (r < 0 ? 66 : 128 + r * 43) : (r < 0 ? 70 : 106 + r * 46);
    int h = song ? (r < 0 ? 26 : 38) : (r < 0 ? 30 : 40);
    return {x, y, w, h};
}
UI::Rect UI::trackCellRect(int c)
{
    return c < 0 ? Rect{16, 94, 46, 30} : Rect{66 + c * 37, 94, 34, 30};
}
UI::Rect UI::tableRect(int n) { return {16, 84 + n * 42, 642, 38}; }
UI::Rect UI::coilNameRect(int c) { return {16, 84 + (c + 1) * 42, 92, 38}; }
UI::Rect UI::coilOutRect(int c)  { return {112, 84 + (c + 1) * 42, 64, 38}; }
UI::Rect UI::tableName(int n) { return {180, 84 + n * 42, 92, 38}; }
UI::Rect UI::coilRegRect(int c) { return {276, 84 + (c + 1) * 42, 84, 38}; }
UI::Rect UI::outPickRect(int k)  { return {16 + (k % 3) * 218, 80 + (k / 3) * 132, 206, 120}; }
UI::Rect UI::listRect(int n)  { return {16, 72 + n * 51, 642, 45}; }
UI::Rect UI::prevRect()       { return {196, 390, 110, 48}; }
UI::Rect UI::nextRect()       { return {316, 390, 110, 48}; }
UI::Rect UI::newRect()        { return {458, 390, 200, 48}; }
UI::Rect UI::fieldRect(int f) { return {230, 68 + f * 45, 428, 41}; }
UI::Rect UI::wifiRect()       { return {186, 390, 226, 48}; }
UI::Rect UI::codeRect()       { return {432, 390, 226, 48}; }
UI::Rect UI::modeRect()       { return {16, 322, 316, 48}; }
UI::Rect UI::boxRect()        { return {342, 322, 316, 48}; }
UI::Rect UI::playRect()       { return {524, 390, 68, 48}; }
UI::Rect UI::songPrevRect()   { return {458, 390, 60, 48}; }
UI::Rect UI::songNextRect()   { return {598, 390, 60, 48}; }
UI::Rect UI::scanRect()       { return {458, 390, 200, 48}; }
UI::Rect UI::endRect()        { return {458, 334, 200, 48}; }
UI::Rect UI::midiLinkRect()   { return {16, 390, 160, 48}; }  // mis en valeur
UI::Rect UI::plCheckRect(int n){ return {16, 72 + n * 51, 52, 45}; } // debut de ligne : cocher
UI::Rect UI::plLineRect(int n){ return {16, 72 + n * 51, 596, 45}; }
UI::Rect UI::scrollRect()     { return {622, 110, 36, 173}; } // entre les fleches
UI::Rect UI::progRect()       { return {16, 344, 430, 30}; }
UI::Rect UI::plPrevRect()     { return {622, 72, 36, 34}; }   // haut de la barre : page precedente
UI::Rect UI::plNextRect()     { return {622, 287, 36, 34}; }  // bas de la barre : page suivante
UI::Rect UI::loopRect()       { return {186, 390, 84, 48}; }
UI::Rect UI::shuffleRect()    { return {278, 390, 84, 48}; }
UI::Rect UI::letterBtnRect()  { return {370, 390, 80, 48}; }
UI::Rect UI::letterRect(int i){ return {16 + (i % 9) * 71, 80 + (i / 9) * 96, 65, 84}; }
UI::Rect UI::songDefRect()    { return {186, 390, 104, 48}; }
UI::Rect UI::songTracksRect() { return {298, 390, 104, 48}; }
UI::Rect UI::songSaveRect()   { return {410, 390, 140, 48}; }
UI::Rect UI::songPlayRect()   { return {558, 390, 100, 48}; }
UI::Rect UI::trackRowRect(int n)   { return {16, 72 + n * 51, 642, 45}; }
UI::Rect UI::trackValueRect(int n) { return {448, 72 + n * 51, 210, 45}; }
UI::Rect UI::chanPickRect(int c)   { return {16 + (c % 8) * 81, 84 + (c / 8) * 72, 75, 62}; }
UI::Rect UI::keepPickRect()        { return {16, 240, 316, 62}; }
UI::Rect UI::mutePickRect()        { return {342, 240, 316, 62}; }
UI::Rect UI::chanRect(int c)  { return {16 + (c % 4) * 162, 74 + (c / 4) * 76, 156, 66}; }
UI::Rect UI::allRect()        { return {186, 390, 226, 48}; }
UI::Rect UI::noneRect()       { return {432, 390, 226, 48}; }
UI::Rect UI::dupRect()        { return {186, 390, 140, 48}; }
UI::Rect UI::delRect()        { return {336, 390, 146, 48}; }
UI::Rect UI::saveRect()       { return {492, 390, 166, 48}; }
UI::Rect UI::shiftRect()      { return {186, 390, 80, 48}; }
UI::Rect UI::spaceRect()      { return {274, 390, 110, 48}; }
UI::Rect UI::eraseRect()      { return {392, 390, 110, 48}; }
UI::Rect UI::okRect()         { return {510, 390, 148, 48}; }
UI::Rect UI::keyRect(bool num, int row, int col)
{
    return num ? Rect{150 + col * 120, 130 + row * 63, 112, 56} : Rect{16 + col * 64, 130 + row * 63, 60, 56};
}
const char* const* UI::keyRows(bool num, int layer)
{
    static const char* const NUM[]   = {"123", "456", "789", "0."};
    static const char* const ALPHA[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL+", "ZXCVBNM-_."};
    static const char* const SYM[]   = {"!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~"};
    return num ? NUM : layer == SYMBOLS ? SYM : ALPHA;
}

// Caractere d'une touche selon la couche, 0 s'il n'y en a pas.
char UI::keyChar(int row, int col) const
{
    const char* r = keyRows(numeric(), layer)[row];
    for (int i = 0; i <= col; i++)
    {
        if (!r[i]) return 0;
    }
    char c = r[col];
    return (!numeric() && layer == LOWER && c >= 'A' && c <= 'Z') ? (char) (c + 32) : c;
}

void UI::say(const char* text, int64_t nowUS)
{
    // « Desarmer ... » : le message devient un bouton (le toucher desarme tout), affiche plus longtemps.
    noticeDisarm = strstr(text, "Disarm") != nullptr;
    snprintf(noticeBuf, sizeof(noticeBuf), noticeDisarm ? "%s: TAP HERE" : "%s", text);
    noticeSeq++;
    noticeUS = nowUS;
}

// Action a confirmer : vrai au deuxieme appui rapproche.
bool UI::confirm(int id, const char* text, int64_t nowUS)
{
    if (confirmId == id && nowUS - confirmUS < 2500000)
    {
        confirmId = 0;
        noticeUS  = 0;
        return true;
    }
    confirmId = id;
    confirmUS = nowUS;
    say(text, nowUS);
    return false;
}

void UI::begin(Port* port)
{
    screen.begin(port);
    p = TransientParams();
    for (TransientParams& t : q)
    {
        t = p;
    }
    for (uint32_t& n : shownNotes) n = Synth::NO_NOTES;
    note = 0;
    for (uint32_t& n : coilNote) n = 0;
    mc   = Settings::midi();
    mcDirty = false;
    proLayout = Settings::midiPro();
    proDirty = false;
    liveMask = 0;
    liveSel = -1;
    lastIndiv = 0;
    presetMode = false;
    lib  = Settings::envLib();
    libDirty = false;
    keys = Settings::keys();
    keysDirty = false;
    memset(keySel, 0, sizeof(keySel));
    pushKeys();
    assignMask = 0;
    syncCoilEnvs();
    NC = (int) Settings::coilCount();
    qcwLayout = Settings::qcw();
    Safety::setQcw(qcwLayout); // au demarrage : tout est desarme
    Safety::setUsable(usableCoils());
    qp = QcwParams();
    qcwK = -1;
    theme = (int) Settings::theme() < PALETTE_COUNT ? (int) Settings::theme() : 0;
    pal = &PALETTES[theme];
    themeDirty = false;
    plN = Settings::playlistCount();
    memcpy(plKeys, Settings::playlist(), plN * sizeof(uint32_t));
    plDirty = false;
    Engine::setTransient(p);
    Engine::setNoteLevel(0);
    Engine::setQcw(qp);
    pushed = mc;
    Engine::setMidi(mc);
    uint8_t reg[COIL_COUNT];
    Settings::coilRegs(reg);
    Engine::setRegs(reg);
    invalidate();
}

void UI::invalidate()
{
    for (int z = 0; z < Z_COUNT; z++)
    {
        valid[z] = false;
        part[z]  = 0;
    }
    cursor = 0;
}

// Plus grand ontime utile pour la cible : chaque bobine applique ensuite le sien.
uint32_t UI::maxOntime() const
{
    if (page == TRANSIENT && target >= 0)
    {
        return Output::all[target].limits().maxOntimeUS;
    }
    uint32_t m = 0;
    for (uint32_t c = 0; c < (uint32_t) NC; c++)
    {
        if (Output::all[c].limits().maxOntimeUS > m)
        {
            m = Output::all[c].limits().maxOntimeUS;
        }
    }
    return m;
}

// Ontime que la bobine jouera vraiment : son reglage, borne par son profil.
uint32_t UI::effectiveOntime(uint32_t c) const
{
    const CoilLimits& l = Output::all[c].limits();
    uint32_t on = Engine::allowedOntimeUS(l, q[c].ontimeUS, q[c].freqHz + 1);
    return on < l.minOntimeUS || on < MIN_ONTIME_US ? 0 : on;
}

// ----------------------------------------------------------------- reglages
uint32_t UI::rowValue(int r) const
{
    if (page == MIDI)
    {
        return note;
    }
    const TransientParams& t = params();
    switch (r)
    {
        case 0:  return t.ontimeUS;
        case 1:  return t.freqHz;
        case 2:  return t.burstCycles;
        default: return t.burstPauseMS;
    }
}

void UI::rowRange(int r, uint32_t& lo, uint32_t& hi) const
{
    lo = (r == 1) ? TransientParams::MIN_FREQ : 0;
    hi = (r == 0) ? (page == MIDI ? 100 : maxOntime()) : (r == 1) ? TransientParams::MAX_FREQ : (r == 2) ? TransientParams::MAX_CYCLES : TransientParams::MAX_PAUSE;
}

float UI::rowPos(int r) const
{
    uint32_t lo, hi;
    rowRange(r, lo, hi);
    float v = rowValue(r);
    // Frequence : echelle logarithmique
    float x = (r == 1) ? logf(v / lo) / logf((float) hi / lo) : (hi > lo ? (v - lo) / (hi - lo) : 0);
    return x < 0 ? 0 : (x > 1 ? 1 : x);
}

static uint32_t TransientParams::* const FIELDS_T[] = {&TransientParams::ontimeUS, &TransientParams::freqHz, &TransientParams::burstCycles, &TransientParams::burstPauseMS};
static uint32_t& field(TransientParams& t, int r) { return t.*FIELDS_T[r]; }

// Reporte la ligne modifiee : une bobine, ou toutes (chacune sous sa limite).
void UI::pushTransient(int r)
{
    if (target < 0)
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            field(q[c], r) = field(p, r);
        }
    }
    clampTransient();
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        Engine::setTransient(c, q[c]);
    }
}

void UI::clampTransient()
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        uint32_t m = Output::all[c].limits().maxOntimeUS;
        if (q[c].ontimeUS > m)
        {
            q[c].ontimeUS = m;
            Engine::setTransient(c, q[c]);
        }
    }
}

void UI::setRow(int r, float x)
{
    uint32_t lo, hi;
    rowRange(r, lo, hi);
    x = x < 0 ? 0 : (x > 1 ? 1 : x);
    float v = (r == 1) ? lo * powf((float) hi / lo, x) : lo + x * (hi - lo);
    uint32_t u = (uint32_t) (v + 0.5f);
    if (r == 3)
    {
        u = (u + 5) / 10 * 10;
    }
    if (page == MIDI)
    {
        setAllNotes(u);
        return;
    }
    field(target < 0 ? p : q[target], r) = u;
    pushTransient(r);
}

void UI::stepRow(int r, int dir, uint32_t size)
{
    uint32_t lo, hi;
    rowRange(r, lo, hi);
    int64_t v = (int64_t) rowValue(r) + dir * (int64_t) (size * (r == 3 ? 10 : 1));
    v = v < lo ? lo : (v > hi ? hi : v);
    if (page == MIDI)
    {
        setAllNotes((uint32_t) v);
        return;
    }
    field(target < 0 ? p : q[target], r) = (uint32_t) v;
    pushTransient(r);
}

// ------------------------------------------------------------------ tactile
void UI::release()
{
    holdFile = -1;
    dragList = false;
    knobK    = -1;
    proK     = -1;
    keyDrag  = keyFrom = keyLast = -1;
    qcwK     = -1;
    seekS    = -1;
    pressed  = false;
    holdCoil = dragRow = stepR = -1;
    holdPct  = 0;
    screen.track(false);
}

// Page Transient : appui court sur une bobine = la regler (a nouveau = toutes).
void UI::shortTap()
{
    if (page == PLAYER && pressed && holdFile >= 0)
    {
        if (startMidi(pressUS)) startSong(holdFile, pressUS);
        return;
    }
    if (page == PLAYER && pressed && seekS >= 0)
    {
        Player::seek((uint32_t) seekS); // au relachement : un seul saut
        return;
    }
    if (page == TRANSIENT && pressed && holdCoil >= 0)
    {
        target = target == holdCoil ? -1 : holdCoil;
    }
    else if (page == MIDI && coilSelect() && pressed && holdCoil >= 0)
    {
        assignKeys(holdCoil, pressUS); // tableau pro : les notes choisies vont a cette bobine
    }
}

void UI::touch(const Screen::Touch& t, int64_t nowUS)
{
    if (!t.down)
    {
        shortTap();
        release();
        return;
    }
    release();
    pressed = true;
    px = t.x;
    py = t.y;
    pressUS = nowUS;

    if (noticeUS && noticeDisarm && ackRect().has(px, py))
    {
        // Le message « Desarmer toutes les bobines » touche : tout est desarme (toujours sans danger).
        for (uint32_t c = 0; c < COIL_COUNT; c++) Safety::disarm(c);
        say("Coils disarmed", nowUS);
        release();
        return;
    }
    if (Safety::tripCauses() && ackRect().has(px, py))
    {
        if (!Safety::acknowledge())
        {
            say("Cause still present", nowUS);
        }
        return;
    }
    if (hasRun() && runRect().has(px, py))
    {
        if (Engine::isRunning(runMode()))
        {
            Engine::stop();
        }
        else if (!Engine::start(runMode()))
        {
            say("Acknowledge the stop first", nowUS);
        }
        return;
    }
    if (page != MENU && backRect().has(px, py))
    {
        back(nowUS);
        return;
    }
    if (page == MENU)
    {
        for (int i = 0; i < 6; i++)
        {
            if (!homeRect(i).has(px, py))
            {
                continue;
            }
            pickCoil = -1;
            listTop  = 0;
            switch (i)
            {
                case 0: go(TRANSIENT); break;
                case 1: go(qcwLayout ? QCW : MIDI); break; // mode QCW : la tuile MIDI devient QCW
                case 2: openPlayer(); break;
                case 3: go(SETUP); break;
                case 4: // tuile ETAT : marche / arret du dernier mode
                    if (Engine::isRunning()) Engine::stop();
                    // Dernier mode QCW mais mode QCW quitte depuis : Transient.
                    else if (!Engine::start(Engine::mode() == Engine::QCW && !qcwLayout ? Engine::TRANSIENT : Engine::mode())) say("Acknowledge the stop first", nowUS);
                    break;
                case 5: // arret d'urgence : coupe et desarme tout, acquit a l'ecran
                    Safety::trip(Safety::SCREEN_STOP);
                    Engine::stop();
                    break;
                default: break;
            }
            return;
        }
    }
    if (page == SETUP)
    {
        for (int k = 0; k < 3; k++)
        {
            if (midiModeRect(k).has(px, py))
            {
                setDashboard((uint32_t) k, nowUS);
                return;
            }
        }
        for (int i = 0; i < 6; i++)
        {
            if (setupRect(i).has(px, py))
            {
                pickCoil = -1;
                listTop  = 0;
                if (i >= 4)
                {
                    docK = i - 4; // cablage, manuel
                    docS = 0;
                    go(DOC);
                    return;
                }
                go(i == 0 ? COILS : i == 1 ? LIST : i == 2 ? WIFI : THEME);
                return;
            }
        }
    }
    if (page == DOC)
    {
        touchDoc();
        return;
    }
    if (page == THEME)
    {
        for (int i = 0; i < PALETTE_COUNT; i++)
        {
            if (themeRect(i).has(px, py) && i != theme)
            {
                // Tout de suite a l'ecran ; enregistree seule, bobines desarmees.
                theme = i;
                pal = &PALETTES[i];
                themeDirty = true;
                themeChangedUS = nowUS;
                invalidate();
                return;
            }
        }
    }
    if (hasCoilRow())
    {
        for (uint32_t c = 0; c < (uint32_t) NC; c++)
        {
            if (coilBox(c).has(px, py))
            {
                if (!coilSelect() && Safety::isArmed(c))
                {
                    // Desarmer : immediat.
                    Safety::disarm(c);
                }
                else
                {
                    holdCoil = c;
                    screen.track(true);
                }
                return;
            }
        }
    }
    switch (page)
    {
        case COILS: touchCoils(nowUS); return;
        case OUTPICK: touchOutPick(nowUS); return;
        case QCW:     touchQcw(nowUS); return;
        case LIST:  touchList(nowUS);  return;
        case EDIT:  touchEdit(nowUS);  return;
        case KEYS:  touchKeys(nowUS);  return;
        case MIDI:  touchMidi(nowUS);  break;
        case MATRIX:  touchMatrix(nowUS);     return;
        case TRACKS:  touchTracks();     return;
        case TRACKCH: touchTrackChannel(); return;
        case ENVS:    touchEnvs(nowUS);  return;
        case ENVEDIT:
            if (envIndex >= (int) MidiConfig::ENVELOPES)
            {
                // Fiche PERSO : bobines qui l'utilisent (toucher = ajouter / retirer).
                const int n = envIndex - (int) MidiConfig::ENVELOPES + 1;
                for (int c = 0; c < NC; c++)
                {
                    if (envCoilRect(c).has(px, py))
                    {
                        lib.use[c] = lib.use[c] == n ? 0 : (uint8_t) n;
                        libChanged();
                        syncCoilEnvs();
                        char t[64];
                        snprintf(t, sizeof(t), lib.use[c] ? "%s: USER %d" : "%s: system envelope", Settings::coilName((uint32_t) c), n);
                        say(t, nowUS);
                        return;
                    }
                }
            }
            if (envIndex < (int) MidiConfig::ENVELOPES && envActionRect().has(px, py))
            {
                // Instrument : cette enveloppe pour toutes les notes, ou retour a AUTO.
                mc.envMode = mc.envMode == envIndex + 1 ? 0 : (uint8_t) (envIndex + 1);
                midiChanged();
                char t[64];
                if (mc.envMode) snprintf(t, sizeof(t), "Instrument: %s (all notes)", MidiConfig::envName(envIndex));
                else snprintf(t, sizeof(t), "Instrument: AUTO (follows the song)");
                say(t, nowUS);
                return;
            }
            if (envIndex >= (int) MidiConfig::ENVELOPES && envActionRect().has(px, py))
            {
                char t[48];
                snprintf(t, sizeof(t), "Delete USER %d? Tap again", envIndex - (int) MidiConfig::ENVELOPES + 1);
                if (confirm(ASK_ENVDEL, t, nowUS))
                {
                    deleteUserEnv(envIndex - (int) MidiConfig::ENVELOPES);
                    say("Envelope deleted", nowUS);
                    go(ENVS);
                }
                return;
            }
            touchEnvEdit();
            return;
        case ENVNEW:
            for (int c = 0; c < NC; c++)
            {
                if (envCoilRect(c).has(px, py))
                {
                    // Bobine cochee : elle joue l'enveloppe en direct et la recevra a l'enregistrement.
                    assignMask ^= 1u << c;
                    syncCoilEnvs();
                    char t[64];
                    snprintf(t, sizeof(t), (assignMask >> c) & 1 ? "%s: plays the new envelope" : "%s: usual envelope", Settings::coilName((uint32_t) c));
                    say(t, nowUS);
                    return;
                }
            }
            if (envActionRect().has(px, py))
            {
                saveNewEnv(nowUS);
                return;
            }
            touchEnvEdit();
            return;
        case CHANS:   touchChans();      return;
        case WIFI:    touchWifi(nowUS);  return;
        case SCAN:    touchScan(nowUS);  return;
        case PLAYER:  touchPlayer(nowUS); return;
        case LETTERS: touchLetters(nowUS); return;
        case SONG:    touchSong(nowUS); return;
        default: break;
    }
    if (page == TRANSIENT && targetRect().has(px, py))
    {
        target = -1;
        return;
    }
    if (rows())
    {
        for (int r = 0; r < rows(); r++)
        {
            int dir = rowMinus(r).has(px, py) ? -1 : rowPlus(r).has(px, py) ? 1 : 0;
            if (dir)
            {
                // Un cran tout de suite, puis repetition tant que c'est maintenu.
                stepRow(r, dir);
                stepR   = r;
                stepDir = dir;
                steps   = 0;
                stepUS  = nowUS + REPEAT_DELAY_US;
                screen.track(true);
                return;
            }
            Rect k = rowTrack(r);
            // Un peu plus large que le trait : viser une extremite est facile.
            if (Rect{k.x - 18, k.y, k.w + 34, k.h}.has(px, py))
            {
                dragRow = r;
                screen.track(true);
                setRow(r, (float) (px - k.x) / k.w);
                return;
            }
        }
    }
}

void UI::go(Page to)
{
    if (page != to)
    {
        const bool wasNew = coilPage();
        page = to;
        confirmId = 0;
        memset(keySel, 0, sizeof(keySel)); // notes choisies sur la grille pro : oubliees
        heardLo = 127;
        heardHi = 0;
        sweepCol = -1;
        invalidate();
        if (wasNew && !coilPage() && assignMask)
        {
            // Nouvelle enveloppe quittee sans l'enregistrer : les bobines reprennent la leur.
            assignMask = 0;
            syncCoilEnvs();
        }
    }
}

void UI::back(int64_t nowUS)
{
    switch (page)
    {
        case KEYS:
            memset(keyText, 0, sizeof(keyText));
            go(keyReturn);
            break;
        case MATRIX:
            go(MIDI);
            break;
        case ENVS:
            go(MIDI);
            break;
        case ENVEDIT:
        case ENVNEW:
            go(ENVS);
            break;
        case OUTPICK:
            go(COILS);
            break;
        case CHANS:
            go(EDIT);
            break;
        case SCAN:
            go(WIFI);
            break;
        case LETTERS:
            go(PLAYER);
            break;
        case TRACKCH:
            go(TRACKS);
            break;
        case TRACKS:
            go(SONG);
            break;
        case SONG:
            if (!songDirty || confirm(ASK_LEAVE, "Not saved: leave?", nowUS))
            {
                songDirty = false;
                syncMidi();
                go(PLAYER);
            }
            break;
        case EDIT:
            if (!dirty || confirm(ASK_LEAVE, "Not saved: leave?", nowUS))
            {
                go(editCoil >= 0 ? COILS : LIST);
            }
            break;
        case LIST:
            go(pickCoil >= 0 ? COILS : SETUP);
            break;
        case COILS:
        case WIFI:
        case THEME:
        case DOC:
            go(SETUP);
            break;
        default:
            go(MENU);
            break;
    }
}

void UI::touchCoils(int64_t nowUS)
{
    if (coilCountRect().has(px, py))
    {
        // 4 ou 6 bobines : bobines desarmees, deux appuis.
        if (Safety::armedMask())
        {
            say("Disarm all coils", nowUS);
            return;
        }
        int n = NC == 4 ? (int) COIL_COUNT : 4;
        if (!confirm(ASK_COILS, n == 4 ? "4 coils? Tap again" : "6 coils? Tap again", nowUS))
        {
            return;
        }
        Settings::Result r = Settings::saveCoilCount((uint32_t) n);
        if (r != Settings::Result::OK)
        {
            say(Settings::text(r), nowUS);
            return;
        }
        NC = n;
        Safety::setUsable(usableCoils());
        if (target >= NC) target = -1;
        say(n == 4 ? "4 coils in use" : "6 coils in use", nowUS);
        invalidate();
        return;
    }
    for (int c = 0; c < NC; c++)
    {
        if (tableRect(c + 1).has(px, py))
        {
            if (Safety::armedMask())
            {
                say("Disarm all coils", nowUS);
                return;
            }
            if (coilNameRect(c).has(px, py))
            {
                nameCoil = c;
                openKeys(KEY_COIL);
                return;
            }
            if (coilOutRect(c).has(px, py))
            {
                outCoil = c;
                go(OUTPICK);
                return;
            }
            if (coilRegRect(c).has(px, py))
            {
                // TOUS -> GRAVE -> MEDIUM -> AIGU -> TOUS
                Settings::Result r = Settings::saveCoilReg((uint32_t) c, (Settings::coilReg((uint32_t) c) + 1) % 4);
                if (r != Settings::Result::OK)
                {
                    say(Settings::text(r), nowUS);
                    return;
                }
                uint8_t reg[COIL_COUNT];
                Settings::coilRegs(reg);
                Engine::setRegs(reg);
                invalidate();
                return;
            }
            if (tableName(c + 1).has(px, py))
            {
                pickCoil = c;
                listTop  = (int) Settings::active(c) / LINES * LINES;
                go(LIST);
                return;
            }
            // Reste de la ligne : limites de cette bobine.
            editCoil  = c;
            editIndex = (int) Settings::active(c);
            edit      = Settings::profile(editIndex);
            dirty     = false;
            go(EDIT);
            return;
        }
    }
}

void UI::touchList(int64_t nowUS)
{
    const bool pages = (int) Settings::count() > LINES;
    if (pages && prevRect().has(px, py))
    {
        listTop = listTop >= LINES ? listTop - LINES : 0;
        return;
    }
    if (pages && nextRect().has(px, py))
    {
        if (listTop + LINES < (int) Settings::count())
        {
            listTop += LINES;
        }
        return;
    }
    if (pickCoil < 0 && newRect().has(px, py))
    {
        edit.setDefault("New");
        editCoil  = -1;
        editIndex = -1;
        dirty     = true;
        go(EDIT);
        return;
    }
    for (int i = 0; i < LINES; i++)
    {
        int k = listTop + i;
        if (k < (int) Settings::count() && listRect(i).has(px, py))
        {
            if (pickCoil >= 0)
            {
                Settings::Result r = Settings::select(pickCoil, k);
                say(Settings::text(r), nowUS);
                if (r == Settings::Result::OK)
                {
                    go(COILS);
                }
                return;
            }
            edit      = Settings::profile(k);
            editCoil  = -1;
            editIndex = k;
            dirty     = false;
            go(EDIT);
            return;
        }
    }
}

void UI::touchEdit(int64_t nowUS)
{
    for (int f = 0; f < FIELDS; f++)
    {
        if (fieldRect(f).has(px, py))
        {
            if (f == FIELD_CHANNELS)
            {
                go(CHANS);
            }
            else
            {
                openKeys(f);
            }
            return;
        }
    }
    if (saveRect().has(px, py))
    {
        if (const char* why = edit.problem())
        {
            say(why, nowUS);
            return;
        }
        if (editCoil >= 0)
        {
            Settings::Result rc = Settings::saveForCoil(editCoil, edit);
            say(Settings::text(rc), nowUS);
            if (rc == Settings::Result::OK)
            {
                dirty = false;
                go(COILS);
            }
            return;
        }
        int at = editIndex;
        Settings::Result r = Settings::save(editIndex, edit, &at);
        say(Settings::text(r), nowUS);
        if (r == Settings::Result::OK)
        {
            editIndex = at;
            dirty     = false;
            listTop   = at / LINES * LINES;
            go(LIST);
        }
        return;
    }
    if (editCoil >= 0)
    {
        // Ni copie ni suppression ici : seulement les limites de la bobine.
        return;
    }
    if (dupRect().has(px, py))
    {
        // Copie en cours de saisie : creee a l'enregistrement.
        editIndex = -1;
        dirty     = true;
        char n[CoilProfile::NAME_LEN + 1];
        snprintf(n, sizeof(n), "%.12s +", edit.name);
        edit.setName(n);
        say("Copy, not saved yet", nowUS);
        return;
    }
    if (delRect().has(px, py))
    {
        if (editIndex < 0)
        {
            go(LIST);
            return;
        }
        if (!confirm(ASK_DELETE, "Delete? Tap again", nowUS))
        {
            return;
        }
        Settings::Result r = Settings::remove(editIndex);
        say(r == Settings::Result::OK ? "Deleted" : r == Settings::Result::INVALID ? "Last profile: kept" : Settings::text(r), nowUS);
        if (r == Settings::Result::OK)
        {
            listTop = 0;
            go(LIST);
        }
    }
}

void UI::fieldRange(int f, uint32_t& lo, uint32_t& hi) const
{
    switch (f)
    {
        case 1:  lo = 0; hi = HARD_MAX_ONTIME_US; break;
        case 2:  lo = MIN_ONTIME_US; hi = HARD_MAX_ONTIME_US; break;
        case 3:  lo = HARD_MIN_OFFTIME_US; hi = CoilProfile::MAX_OFF_US; break;
        case 4:  lo = 1; hi = HARD_MAX_DUTY_PERM; break; // dixiemes de %
        case KEY_ENV:     lo = 0; hi = Envelope::MAX_ATTACK; break;
        case KEY_ENV + 1: lo = 0; hi = Envelope::MAX_DECAY; break;
        case KEY_ENV + 2: lo = 0; hi = 100; break;
        case KEY_ENV + 3: lo = 0; hi = Envelope::MAX_RELEASE; break;
        case KEY_ENV + 4: lo = 0; hi = 100; break;
        default: lo = 1; hi = CoilProfile::MAX_VOICES; break;
    }
}

void UI::fieldText(int f, char* s, size_t n) const
{
    switch (f)
    {
        case 0:  snprintf(s, n, "%s", edit.name); break;
        case 1:  snprintf(s, n, "%u µs", edit.minOntimeUS); break;
        case 2:  snprintf(s, n, "%u µs", edit.maxOntimeUS); break;
        case 3:  snprintf(s, n, "%u µs", edit.minOfftimeUS); break;
        case 4:  snprintf(s, n, "%u.%u %%", edit.maxDutyPerm / 10, edit.maxDutyPerm % 10); break;
        case 5:  snprintf(s, n, "%u", edit.maxVoices); break;
        default:
        {
            // Canaux regroupes : 1-4 7 10-16
            if (edit.channels == 0xffff || !edit.channels)
            {
                snprintf(s, n, edit.channels ? "ALL" : "NONE");
                break;
            }
            size_t k = 0;
            s[0] = 0;
            for (int a = 0; a < 16; a++)
            {
                if (!((edit.channels >> a) & 1)) continue;
                int b = a;
                while (b < 15 && ((edit.channels >> (b + 1)) & 1)) b++;
                if (k + 8 < n)
                {
                    k += a == b ? snprintf(s + k, n - k, "%s%d", k ? " " : "", a + 1) : snprintf(s + k, n - k, "%s%d-%d", k ? " " : "", a + 1, b + 1);
                }
                a = b;
            }
            break;
        }
    }
}

void UI::openKeys(int f)
{
    keyField  = f;
    keyReturn = f == KEY_WIFI ? WIFI : f == KEY_COIL ? COILS : f >= KEY_ENV ? ENVNEW : EDIT;
    // La premiere touche remplace l'ancienne valeur.
    keyFresh = true;
    layer    = f == KEY_WIFI ? LOWER : UPPER;
    memset(keyText, 0, sizeof(keyText));
    switch (f)
    {
        case KEY_WIFI: break; // toujours vide : l'ancien code n'est jamais remontre
        case KEY_COIL: snprintf(keyText, sizeof(keyText), "%s", Settings::coilName((uint32_t) nameCoil)); break;
        case 0:  memcpy(keyText, edit.name, sizeof(edit.name)); break;
        case 1:  snprintf(keyText, sizeof(keyText), "%u", edit.minOntimeUS); break;
        case 2:  snprintf(keyText, sizeof(keyText), "%u", edit.maxOntimeUS); break;
        case 3:  snprintf(keyText, sizeof(keyText), "%u", edit.minOfftimeUS); break;
        case 4:  snprintf(keyText, sizeof(keyText), "%u.%u", edit.maxDutyPerm / 10, edit.maxDutyPerm % 10); break;
        case 5:  snprintf(keyText, sizeof(keyText), "%u", edit.maxVoices); break;
        default:
        {
            const Envelope& e = newDraft;
            const uint32_t v[] = {e.attackMS, e.decayMS, e.sustainPct, e.releaseMS, e.amountPct()};
            snprintf(keyText, sizeof(keyText), "%u", (unsigned) v[(f - KEY_ENV) % 5]);
            break;
        }
    }
    go(KEYS);
}

void UI::touchKeys(int64_t nowUS)
{
    size_t n = strlen(keyText);
    if (okRect().has(px, py))
    {
        acceptKey(nowUS);
        return;
    }
    if (eraseRect().has(px, py))
    {
        // Un nom se corrige ; un nombre se retape.
        if (keyFresh && numeric())
        {
            keyText[0] = 0;
        }
        else if (n)
        {
            keyText[n - 1] = 0;
        }
        keyFresh = false;
        return;
    }
    char add = 0;
    if (!numeric() && shiftRect().has(px, py))
    {
        // Les noms de profil n'ont pas de symboles.
        layer = layer == UPPER ? LOWER : (layer == LOWER && keyField == KEY_WIFI) ? SYMBOLS : UPPER;
        return;
    }
    if (!numeric() && spaceRect().has(px, py))
    {
        add = ' ';
    }
    for (int r = 0; r < KEYROWS && !add; r++)
    {
        for (int c = 0; c < 10 && !add; c++)
        {
            if (keyRect(numeric(), r, c).has(px, py))
            {
                add = keyChar(r, c);
            }
            if (numeric() && c >= 2) break;
        }
    }
    if (!add)
    {
        return;
    }
    if (keyFresh)
    {
        keyText[0] = 0;
        n = 0;
        keyFresh = false;
    }
    size_t max = numeric() ? 6 : keyField == KEY_WIFI ? WIFI_MAX : CoilProfile::NAME_LEN;
    if (n < max)
    {
        keyText[n]     = add;
        keyText[n + 1] = 0;
    }
}

const char* UI::keyName() const
{
    return keyField == KEY_WIFI ? "ROUTER PASSWORD" : keyField == KEY_COIL ? "COIL NAME" : keyField >= KEY_ENV ? ENVFIELD[(keyField - KEY_ENV) % 5] : FIELDNAME[keyField];
}

// ---------------------------------------------------------------- pages MIDI
void UI::midiChanged()
{
    mcDirty = true;
    mcChangedUS = nowSeen;
    syncMidi();
}

// Reglages MIDI envoyes au moteur : ceux de la page MIDI, avec l'assignation du
// morceau en lecture s'il en a une (celle en cours de modification si sa page est ouverte).
void UI::syncMidi()
{
    MidiConfig e = mc;
    uint8_t tr[16] = {};
    int cur = Player::current();
    if (cur >= 0 && (Player::state() == Player::PLAYING || Player::state() == Player::PAUSED))
    {
        if ((page == SONG || page == TRACKS) && cur == songIndex)
        {
            memcpy(e.matrix, songM, sizeof(e.matrix));
            memcpy(tr, songT, sizeof(tr));
        }
        else if (cur == wSel && wDirty)
        {
            // Reglage en cours depuis la page web : effet immediat.
            memcpy(e.matrix, wM, sizeof(e.matrix));
            memcpy(tr, wT, sizeof(tr));
        }
        else if (const SongMap* m = Settings::song(Settings::songKey(Player::name(cur))))
        {
            memcpy(e.matrix, m->matrix, sizeof(e.matrix));
            memcpy(tr, m->tracks, sizeof(tr));
        }
    }
    if (memcmp(tr, pushedT, sizeof(tr)))
    {
        memcpy(pushedT, tr, sizeof(tr));
        Player::setTrackMap(tr);
    }
    if (memcmp(&e, &pushed, sizeof(e)))
    {
        pushed = e;
        Engine::setMidi(e);
    }
}

void UI::touchMidi(int64_t nowUS)
{
    if (proLayout)
    {
        if (proFaderRect(0).has(px, py))
        {
            proK = 0; // ONTIME : la valeur suit le doigt
            proFaderTo(py);
            screen.track(true);
            return;
        }
        if (rollRect().has(px, py))
        {
            // Glisser verticalement : les notes de la note touchee a celle sous le doigt sont
            // choisies (ou enlevees, si la premiere l'etait deja).
            const int n = noteAt(py);
            if (n < 0) return;
            const bool first = !anyChosen();
            memcpy(selBefore, keySel, sizeof(keySel));
            keyDrag = keyChosen(n) ? 0 : 1;
            keyFrom = n;
            dragKeys(n);
            if (first && keyDrag) say("Tap a coil: these notes go to it", nowUS);
            screen.track(true);
            return;
        }
    }
    if (playerLinkRect().has(px, py))
    {
        openPlayer();
    }
    else if (channelsRect().has(px, py))
    {
        go(MATRIX);
    }
    else if (gearRect().has(px, py))
    {
        go(ENVS); // directement la liste des enveloppes
    }
}

// Pourquoi on n'entend rien, ou ce qui joue.
const char* UI::midiHint() const
{
    if (!showBytes[0] && !showBytes[1] && !Engine::bytes(Engine::SDCARD)) return "NO MIDI RECEIVED";
    if (!notesSeen)                              return "MIDI RECEIVED, NO NOTES";
    if (!Engine::isRunning(Engine::MIDI))        return "NOTES RECEIVED: TAP THE TRIANGLE";
    if (!Safety::armedMask())                    return "NOTES RECEIVED: ARM A COIL";
    if (!note && !maxNote())                     return "NOTES RECEIVED: ONTIME AT 0 %";
    if (showVoices && !lampLit)                  return "NOTES CUT: SEE CHANNELS AND PROFILE";
    return lampLit ? "PLAYING" : "READY TO PLAY";
}

void UI::touchMatrix(int64_t nowUS)
{
    uint8_t* mx = page == SONG ? songM : mc.matrix;
    if (page == MATRIX && newRect().has(px, py))
    {
        if (confirm(ASK_MATRIX, "Check all again? Tap again", nowUS))
        {
            MidiConfig def;
            def.setDefault();
            memcpy(mc.matrix, def.matrix, sizeof(mc.matrix));
            midiChanged();
        }
        return;
    }
    for (int r = -1; r < NC; r++)
    {
        for (int c = -1; c < 16; c++)
        {
            if ((r < 0 && c < 0) || !matrixRect(r, c, page == SONG).has(px, py))
            {
                continue;
            }
            const uint8_t all = (uint8_t) ((1 << NC) - 1);
            if (r < 0)
            {
                mx[c] = mx[c] ? 0 : all;
            }
            else if (c < 0)
            {
                bool any = false;
                for (int k = 0; k < 16; k++) any |= (mx[k] >> r) & 1;
                for (int k = 0; k < 16; k++) mx[k] = any ? mx[k] & ~(1 << r) : mx[k] | 1 << r;
            }
            else
            {
                mx[c] ^= 1 << r;
            }
            if (page == SONG)
            {
                songDirty = true;
                syncMidi(); // effet immediat si ce morceau joue
            }
            else
            {
                midiChanged();
            }
            return;
        }
    }
}

void UI::syncCoilEnvs()
{
    CoilEnvs r = {};
    for (int c = 0; c < (int) COIL_COUNT; c++)
    {
        if ((coilPage() && ((assignMask >> c) & 1)) || (!presetMode && ((liveMask >> c) & 1)) || lib.use[c])
        {
            r.mask |= 1u << c;
            r.env[c] = coilEnv(c);
        }
    }
    Engine::setCoilEnvs(r); // effet immediat, y compris sur les notes qui sonnent
}

void UI::libChanged()
{
    lib.magic = EnvLib::MAGIC;
    libDirty = true;
    libChangedUS = nowSeen;
}

// ENREGISTRER : la nouvelle enveloppe entre dans la liste (PERSO n) et devient
// l'enveloppe par defaut des bobines cochees.
void UI::saveNewEnv(int64_t nowUS)
{
    const Envelope e = newDraft;
    int k = -1;
    for (int j = 0; j < (int) EnvLib::USER && k < 0; j++)
    {
        if (((lib.used >> j) & 1) && !memcmp(&lib.user[j], &e, sizeof(e))) k = j; // deja dans la liste
    }
    const bool fresh = k < 0;
    for (int j = 0; j < (int) EnvLib::USER && k < 0; j++)
    {
        if (!((lib.used >> j) & 1)) k = j;
    }
    if (k < 0)
    {
        say("6 USER envelopes: delete one", nowUS);
        return;
    }
    lib.user[k] = e;
    lib.used |= 1u << k;
    for (int c = 0; c < NC; c++)
    {
        if ((assignMask >> c) & 1) lib.use[c] = (uint8_t) (k + 1);
    }
    libChanged();
    char who[128], t[160];
    const int n = coilsUsing(k + 1, who, sizeof(who));
    const uint32_t mask = assignMask;
    assignMask = 0;
    go(ENVS);
    syncCoilEnvs();
    if (mask && n) snprintf(t, sizeof(t), fresh ? "USER %d created: %s" : "Already in the list: USER %d for %s", k + 1, who);
    else snprintf(t, sizeof(t), fresh ? "USER %d created" : "Already in the list: USER %d", k + 1);
    say(t, nowUS);
}

void UI::deleteUserEnv(int k)
{
    if (k < 0 || k >= (int) EnvLib::USER) return;
    lib.used &= ~(1u << k);
    memset(&lib.user[k], 0, sizeof(lib.user[k]));
    for (uint8_t& u : lib.use)
    {
        if (u == k + 1) u = 0; // ses bobines reprennent l'enveloppe systeme
    }
    libChanged();
    syncCoilEnvs();
}

void UI::touchEnvs(int64_t nowUS)
{
    if (newEnvRect().has(px, py))
    {
        if ((lib.used & ((1u << EnvLib::USER) - 1)) == (1u << EnvLib::USER) - 1)
        {
            say("6 USER envelopes: delete one", nowUS);
            return;
        }
        newDraft = serviceEnv(); // point de depart : l'enveloppe en service
        assignMask = 0;
        go(ENVNEW);
        return;
    }
    for (int i = 0; i < (int) (MidiConfig::ENVELOPES + EnvLib::USER); i++)
    {
        const bool user = i >= (int) MidiConfig::ENVELOPES;
        if (envCellRect(i).has(px, py) && (!user || ((lib.used >> (i - MidiConfig::ENVELOPES)) & 1)))
        {
            envIndex = i;
            go(ENVEDIT);
            return;
        }
    }
    if (autoRect().has(px, py))
    {
        mc.envMode = 0;
        midiChanged();
        say("Instrument: AUTO (follows the song)", nowUS);
        return;
    }
    if (newRect().has(px, py) && confirm(ASK_ENVDEF, "Reset all? Tap again", nowUS))
    {
        MidiConfig def;
        def.setDefault();
        for (uint32_t i = 0; i < MidiConfig::ENVELOPES; i++)
        {
            mc.env[i] = def.env[i];
        }
        midiChanged();
    }
}

void UI::touchEnvEdit()
{
    for (int k = 0; k < KNOBS; k++)
    {
        if (!knobValueRect(k).has(px, py) && !knobRect(k).has(px, py))
        {
            continue;
        }
        if (!envEditable())
        {
            say("Read only: NEW ENVELOPE to create one", nowSeen);
            return;
        }
        if (knobValueRect(k).has(px, py))
        {
            openKeys(KEY_ENV + KNOB_FIELD[k]); // valeur exacte au clavier
            return;
        }
        // Fader : la valeur suit le doigt (haut = plus).
        knobK = k;
        faderTo(py);
        screen.track(true);
        return;
    }
}

void UI::faderTo(int y)
{
    Envelope& e = workEnv();
    Envelope before = e;
    knobSet(e, knobK, (float) (FADER_BOTTOM - y) / (FADER_BOTTOM - FADER_TOP));
    if (memcmp(&before, &e, sizeof(e))) syncCoilEnvs();
}

void UI::acceptKey(int64_t nowUS)
{
    if (keyField == KEY_WIFI)
    {
        if (strlen(keyText) < WIFI_MIN)
        {
            say("At least 8 characters", nowUS);
            return;
        }
        Net::requestBox(boxName, keyText);
        memset(keyText, 0, sizeof(keyText));
        say("Router saved", nowUS);
        go(WIFI);
        return;
    }
    if (!numeric())
    {
        // Espaces superflus
        char t[CoilProfile::NAME_LEN + 1];
        const char* a = keyText;
        while (*a == ' ') a++;
        snprintf(t, sizeof(t), "%s", a);
        for (size_t n = strlen(t); n && t[n - 1] == ' '; n--) t[n - 1] = 0;
        if (keyField == KEY_COIL)
        {
            // Vide : retour au nom par defaut. Ecrit en flash : bobines desarmees.
            Settings::Result r = Settings::saveCoilName((uint32_t) nameCoil, t);
            say(r == Settings::Result::OK ? "Name saved" : Settings::text(r), nowUS);
            if (r == Settings::Result::OK) go(COILS);
            return;
        }
        if (!t[0])
        {
            say("Empty name", nowUS);
            return;
        }
        if (strcmp(t, edit.name))
        {
            edit.setName(t);
            dirty = true;
        }
        go(EDIT);
        return;
    }
    // Nombre : chiffres, un seul point, au plus une decimale (duty).
    uint32_t whole = 0, tenth = 0;
    int digits = 0, dots = 0, dec = 0;
    bool ok = true;
    for (const char* c = keyText; *c; c++)
    {
        if (*c == '.')
        {
            dots++;
        }
        else if (dots)
        {
            tenth = *c - '0';
            dec++;
        }
        else
        {
            whole = whole * 10 + (*c - '0');
            digits++;
        }
    }
    ok = digits && dots <= 1 && dec <= 1 && (keyField == 4 || !dots);
    uint32_t v = keyField == 4 ? whole * 10 + tenth : whole;
    uint32_t lo, hi;
    fieldRange(keyField, lo, hi);
    if (!ok || v < lo || v > hi)
    {
        char t[40];
        if (keyField == 4)
        {
            snprintf(t, sizeof(t), "Between %u.%u and %u.%u %%", (unsigned) lo / 10, (unsigned) lo % 10, (unsigned) hi / 10, (unsigned) hi % 10);
        }
        else
        {
            snprintf(t, sizeof(t), "Between %u and %u", (unsigned) lo, (unsigned) hi);
        }
        say(t, nowUS);
        keyFresh = true;
        return;
    }
    if (keyField >= KEY_ENV)
    {
        Envelope& e = workEnv();
        switch ((keyField - KEY_ENV) % 5)
        {
            case 0: e.attackMS = (uint16_t) v; break;
            case 1: e.decayMS = (uint16_t) v; break;
            case 2: e.sustainPct = (uint8_t) v; break;
            case 3: e.releaseMS = (uint16_t) v; break;
            default: e.neutralPct = (uint8_t) (100 - v); break;
        }
        syncCoilEnvs();
        go(keyReturn);
        return;
    }
    CoilProfile before = edit;
    switch (keyField)
    {
        case 1:  edit.minOntimeUS  = (uint16_t) v; break;
        case 2:  edit.maxOntimeUS  = (uint16_t) v; break;
        case 3:  edit.minOfftimeUS = (uint16_t) v; break;
        case 4:  edit.maxDutyPerm  = (uint16_t) v; break;
        default: edit.maxVoices    = (uint8_t) v; break;
    }
    if (memcmp(&before, &edit, sizeof(edit)))
    {
        dirty = true;
    }
    go(EDIT);
}

// Maintien de - ou + : 10 fois par seconde, par 10 apres 1,5 s.
void UI::repeat(int x, int y, int64_t nowUS)
{
    Rect b = stepDir < 0 ? rowMinus(stepR) : rowPlus(stepR);
    // Marge : un doigt bouge un peu.
    if (!Rect{b.x - 12, b.y - 5, b.w + 24, b.h + 10}.has(x, y))
    {
        release();
        return;
    }
    if (nowUS >= stepUS)
    {
        steps++;
        stepRow(stepR, stepDir, steps > 15 ? 10 : 1);
        stepUS = nowUS + 100000;
    }
}

void UI::hold(int64_t nowUS)
{
    int x, y;
    if (!pressed || !screen.finger(x, y))
    {
        return;
    }
    if (x == 0 && y == 0)
    {
        // Plus de doigt : le message de relachement a ete perdu.
        shortTap();
        release();
        return;
    }
    if (dragList)
    {
        if (page == PLAYER) scrollTo(y);
        return;
    }
    if (qcwK >= 0)
    {
        if (page == QCW) qcwFaderTo(y);
        return;
    }
    if (proK >= 0)
    {
        if (page == MIDI) proFaderTo(y);
        return;
    }
    if (keyDrag >= 0)
    {
        if (page != MIDI) return;
        // Au-dela du haut ou du bas de la grille : la note extreme.
        const int top = ROLL_Y + ROLL_H - (viewHi - viewLo + 1) * rowH();
        const int n = noteAt(y < top ? top : y >= ROLL_Y + ROLL_H ? ROLL_Y + ROLL_H - 1 : y);
        if (n >= 0 && n != keyLast) dragKeys(n);
        return;
    }
    if (knobK >= 0)
    {
        if (page == ENVNEW)
        {
            faderTo(y);
        }
        return;
    }
    if (seekS >= 0)
    {
        if (page == PLAYER) seekS = seekAt(x);
        return;
    }
    if (holdFile >= 0)
    {
        int line = holdFile - listTop;
        if (page != PLAYER || line < 0 || line >= PLINES || !plLineRect(line).has(x, y))
        {
            release(); // doigt parti : ni lecture ni reglages
            return;
        }
        if (nowUS - pressUS >= HOLD_US)
        {
            int k = holdFile;
            release();
            openSong(k);
        }
        return;
    }
    if (stepR >= 0)
    {
        repeat(x, y, nowUS);
    }
    else if (dragRow >= 0)
    {
        Rect k = rowTrack(dragRow);
        setRow(dragRow, (float) (x - k.x) / k.w);
    }
    else if (holdCoil >= 0)
    {
        if (!coilBox(holdCoil).has(x, y))
        {
            release();
            return;
        }
        // Page Transient : l'appui long arme ou desarme.
        bool off = coilSelect() && Safety::isArmed(holdCoil);
        holdPct = (int) ((nowUS - pressUS) * 100 / (off ? DISARM_HOLD_US : HOLD_US));
        if (holdPct >= 100 && off)
        {
            Safety::disarm(holdCoil);
            release();
        }
        else if (holdPct >= 100)
        {
            switch (Safety::arm(holdCoil))
            {
                case Safety::ArmResult::OK:        break;
                case Safety::ArmResult::TRIPPED:   say("Acknowledge the stop first", nowUS); break;
                case Safety::ArmResult::NOT_READY: say("Monitoring not ready", nowUS); break;
                case Safety::ArmResult::BUSY:      say("Try again", nowUS); break;
                case Safety::ArmResult::UNUSED:    say(qcwLayout && holdCoil == (int) Qcw::BUCK_COIL ? "QCW buck output" : "Coil not in use", nowUS); break;
            }
            release();
        }
    }
}

// ------------------------------------------------------------------- dessin
static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

uint32_t UI::signature(int z, int64_t nowUS)
{
    uint32_t h = 2166136261u;
    switch (z)
    {
        case Z_HEAD:
            return mix(mix(mix(h, Safety::tripCauses()), Safety::activeConditions()), noticeUS ? noticeSeq : 0);
        case Z_RUN:    return mix(mix(h, Engine::isRunning(runMode())), Safety::tripCauses() != 0);
        case Z_TITLE:  return mix(mix(mix(h, page), page == SONG ? songKeyV : 0), envIndex);
        case Z_CURSOR: return h; // plus de curseur clignotant
        case Z_STATUS:
            h = mix(mix(mix(mix(mix(h, Safety::armedMask()), Engine::isRunning()), Engine::mode()), Player::state()), Player::current());
            if (Player::current() >= 0) for (const char* t = Player::name(Player::current()); *t; t++) h = mix(h, (uint8_t) *t);
            return h;
        default: break;
    }
    if (z >= Z_LAMP && z < Z_BODY)
    {
        int c = z - Z_LAMP;
        h = mix(mix(h, page == TRANSIENT && target == c), page == MIDI && proLayout && anyChosen());
        return mix(mix(mix(mix(h, Safety::isArmed(c)), (lampLit >> c) & 1), page == MIDI ? shownNotes[c] : 0), page == MIDI ? gaugePct[c] : 0);
    }
    if (z >= Z_COIL && z < Z_LAMP)
    {
        int c = z - Z_COIL;
        h = mix(mix(h, page == TRANSIENT ? effectiveOntime(c) : 0), page == TRANSIENT && target == c);
        h = mix(mix(h, page == MIDI && shownNotes[c] != Synth::NO_NOTES), page == MIDI ? coilNote[c] * Output::all[c].limits().maxOntimeUS : 0);
        h = mix(h, page == MIDI ? shownHz[c] : 0);
        h = mix(h, page != TRANSIENT && page != MIDI ? shownNotes[c] : 0); // notes sous les bobines (menu, bobines)
        h = mix(h, page == MIDI && ((lampLit >> c) & 1));
        h = mix(h, qcwLayout); // sortie du buck : BUCK QCW
        return mix(mix(mix(h, Safety::isArmed(c)), holdCoil == c ? 1 + holdPct / 10 : 0), dutyPerm[c]);
    }
    if (z >= Z_BODY)
    {
        int i = z - Z_BODY;
        if (page == MENU && (i == 4 || i == 6 || i == 7))
        {
            // Tuile ETAT : la marche redessine tout ; chaque jauge, seulement elle-meme.
            h = mix(mix(mix(h, Engine::isRunning()), Engine::mode()), Safety::tripCauses() != 0);
            if (i == 6) h = mix(h, loadPct());
            if (i == 7) h = mix(h, Safety::armedMask());
        }
        if (i < rows())
        {
            h = mix(mix(mix(h, rowValue(i)), maxOntime()), target);
            for (uint32_t c = 0; c < COIL_COUNT && page == TRANSIENT; c++)
            {
                h = mix(h, q[c].*FIELDS_T[i]);
            }
        }
        else if (page == TRANSIENT)
        {
            h = mix(h, target);
            for (uint32_t c = 0; c < COIL_COUNT && i == ROWS; c++)
            {
                h = mix(mix(mix(h, q[c].ontimeUS), q[c].freqHz), Output::all[c].limits().maxDutyPerm);
            }
        }
        else if (page == MIDI && proLayout)
        {
            if (i == 0) h = mix(mix(mix(h, shownNote()), proK == 0), liveSel); // nom ou valeur selon le doigt
            else if (i == 1)
            {
                // Grille : etendue, bobine imposee et choix de chaque note affichee.
                rollView();
                h = mix(mix(h, (uint32_t) viewLo), (uint32_t) viewHi);
                for (int n = viewLo; n <= viewHi; n++) h = mix(mix(h, keys.coil((uint32_t) n)), keyChosen(n));
            }
            else if (i == 3) h = mix(h, (uint32_t) (nowUS / (screen.baud() > Screen::SLOW_BAUD ? 50000 : 100000))); // defile
            else if (i < 7) h = mix(h, 0);
            else if (i == 8) h = mix(h, (uint32_t) (uintptr_t) midiHint());
            else h = mix(mix(h, liveSel), NC);
        }
        else if (page == MIDI)
        {
            h = i == 3 ? mix(mix(mix(mix(h, showBytes[0]), showBytes[1]), showVoices), (uint32_t) (uintptr_t) midiHint()) : mix(h, mc.envMode);
        }
        else if (page == SETUP)
        {
            h = mix(mix(h, proLayout), qcwLayout);
        }
        else if (page == QCW)
        {
            h = mix(mix(mix(mix(mix(h, qp.wick), qp.amplitude), qp.onTimeUS), qp.bps), qp.downPct);
            if (i < 5) h = mix(h, qcwK == i);
            if (i == 6) h = mix(mix(h, Safety::outputOf(Qcw::COIL)), Safety::outputOf(Qcw::BUCK_COIL));
        }
        else if (page == WIFI)
        {
            h = mix(mix(mix(h, Net::state()), Net::mode()), i == 3 ? Net::clients() : 0);
            for (const char* t = i == 0 ? Net::network() : i == 2 ? Net::address() : ""; *t; t++) h = mix(h, (uint8_t) *t);
            for (const char* t = Net::password(); *t && i == 1; t++) h = mix(h, (uint8_t) *t);
        }
        else if (page == PLAYER)
        {
            auto str = [&h](const char* t) { while (*t) h = mix(h, (uint8_t) *t++); };
            h = mix(mix(mix(mix(h, Player::card()), Player::count()), Player::memory()), listTop);
            if (i < PLINES)
            {
                h = mix(mix(mix(h, Player::current() == listTop + i), pickFile == listTop + i), plPos(listTop + i));
                str(Player::name(listTop + i));
                if (i == 0 && Player::card() != Player::READY) str(Player::problem());
            }
            else if (i == PLINES)
            {
                h = mix(mix(mix(mix(mix(h, Player::state()), Player::positionS()), Player::durationS()), Player::current()), seekS);
                h = mix(mix(h, plN), plPos(Player::current()));
                str(Player::problem());
                str(midiHint());
                if (Player::current() >= 0) str(Player::name(Player::current()));
            }
            else if (i == PLINES + 1)
            {
                h = mix(mix(h, loopOn), shuffleOn);
            }
            else
            {
                h = mix(h, Player::state());
            }
        }
        else if (page == SCAN)
        {
            h = mix(mix(mix(h, Net::scan()), Net::scanCount()), listTop);
        }
        else if (page == CHANS)
        {
            h = mix(h, i < 4 ? (edit.channels >> (i * 4)) & 15 : 0);
        }
        else if (page == MATRIX || page == SONG)
        {
            const uint8_t* mx = matrixShown();
            h = mix(h, i >= 1 && i <= (int) COIL_COUNT ? Output::all[i - 1].limits().channels : 0);
            for (int k = 0; k < 16 && i >= 1 && i <= (int) COIL_COUNT; k++)
            {
                h = mix(h, (mx[k] >> (i - 1)) & 1);
            }
            if (page == SONG)
            {
                h = mix(mix(h, songDirty), Player::infoReady(songIndex));
                h = mix(h, songUsed());
                for (int k = 0; i == 0 && k < 16; k++) h = mix(h, chanTracks(k));
            }
        }
        else if (page == THEME)
        {
            h = mix(h, theme);
        }
        else if (page == DOC)
        {
            h = mix(mix(h, docK), docS);
        }
        else if (page == TRACKCH)
        {
            h = mix(mix(h, pickTrack), pickTrack >= 0 && pickTrack < 16 ? songT[pickTrack] : 0);
        }
        else if (page == TRACKS)
        {
            h = mix(mix(mix(h, trackTop), Player::infoReady(songIndex)), Player::infoTracks());
            int k = trackTop + i;
            if (i < TLINES && k < (int) Player::infoTracks() && k < 16)
            {
                h = mix(mix(h, songT[k]), Player::infoTrack(k).notes);
                for (const char* t = Player::infoTrack(k).name; *t; t++) h = mix(h, (uint8_t) *t);
            }
        }
        else if (page == LETTERS)
        {
            h = mix(h, letters());
        }
        else if (page == ENVS || page == ENVEDIT || page == ENVNEW)
        {
            const Envelope& e = page != ENVS ? curEnv() : i < 6 ? mc.env[i] : i < 12 ? lib.user[i - 6] : mc.env[0];
            h = mix(mix(mix(mix(h, lib.used), assignMask), envIndex), mc.envMode);
            for (uint8_t u : lib.use) h = mix(h, u);
            h = mix(mix(mix(mix(mix(h, e.attackMS), e.decayMS), e.sustainPct), e.releaseMS), e.neutralPct);
            if (page != ENVS) h = mix(mix(h, knobK), NC); // fader tenu : contour allume
        }
        else if (page == LIST || page == EDIT)
        {
            auto str = [&h](const char* t) { while (*t) h = mix(h, (uint8_t) *t++); };
            auto prof = [&](const CoilProfile& q)
            {
                str(q.name);
                h = mix(mix(mix(h, q.maxOntimeUS), q.maxDutyPerm), q.minOfftimeUS);
                h = mix(mix(mix(h, q.minOntimeUS), q.maxVoices), q.channels);
            };
            if (page == LIST)
            {
                h = mix(mix(h, listTop), Settings::count());
                if (i < LINES && listTop + i < (int) Settings::count())
                {
                    prof(Settings::profile(listTop + i));
                    h = mix(h, Settings::users(listTop + i));
                }
            }
            else if (i < FIELDS)
            {
                char t[40];
                fieldText(i, t, sizeof(t));
                str(t);
            }
            else
            {
                h = mix(mix(h, dirty), editIndex < 0);
            }
        }
        else if (page == KEYS)
        {
            if (i == 0)
            {
                for (const char* t = keyText; *t; t++) h = mix(h, (uint8_t) *t);
                h = mix(h, keyFresh);
            }
            else
            {
                h = mix(h, layer);
            }
        }
        else if (page == COILS && i == (int) COIL_COUNT + 1)
        {
            h = mix(h, NC);
        }
        else if (page == COILS && i >= 1 && i <= (int) COIL_COUNT)
        {
            for (const char* t = Settings::profile(Settings::active(i - 1)).name; *t; t++) h = mix(h, (uint8_t) *t);
            const CoilLimits& l = Output::all[i - 1].limits();
            h = mix(mix(mix(mix(mix(h, l.maxOntimeUS), l.minOfftimeUS), l.maxDutyPerm), Safety::outputOf(i - 1)), Settings::coilReg(i - 1));
        }
        else if (page == OUTPICK)
        {
            h = mix(h, outCoil);
            for (uint32_t c = 0; c < COIL_COUNT; c++) h = mix(h, Safety::outputOf(c));
        }
    }
    return h;
}

// Double contour : trait vif et halo.
void UI::neon(const Rect& r, uint16_t color, uint16_t glow)
{
    screen.frame(r.x, r.y, r.w, r.h, color);
    screen.frame(r.x + 2, r.y + 2, r.w - 4, r.h - 4, glow);
}

// Bouton a contour ; plein quand il est actif.
void UI::button(const Rect& r, const char* label, bool on, int font)
{
    screen.text(r.x, r.y, r.w, r.h, font, on ? BG : ACCENT, on ? ACCENT : BG, label);
    neon(r, ACCENT, GLOW);
}

void UI::drawCoil(int c)
{
    Rect r = coilBox(c);
    bool armed = Safety::isArmed(c), holding = holdCoil == c && holdPct >= 30; // pas sur un appui court
    char s[24];
    if (holding)
    {
        int w = r.w * (holdPct > 100 ? 100 : holdPct) / 100;
        screen.fill(r.x, r.y + r.h + 4, w, 8, WARN);
        screen.fill(r.x + w, r.y + r.h + 4, r.w - w, 8, SURF2);
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, WARN, BG, armed ? "DISARM" : "HOLD");
        return;
    }
    if (page == QCW)
    {
        screen.fill(r.x, r.y + r.h + 4, r.w, 8, BG);
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, armed ? ORANGE : DANGER, BG, armed ? "ARMED" : "LONG PRESS: ARM");
        return;
    }
    const CoilLimits& l = Output::all[c].limits();
    uint32_t d = dutyPerm[c];
    int w = l.maxDutyPerm ? (int) (r.w * d / l.maxDutyPerm) : 0;
    w = w > r.w ? r.w : w;
    screen.fill(r.x, r.y + r.h + 4, w, 8, d * 10 > l.maxDutyPerm * 9 ? WARN : ORANGE);
    screen.fill(r.x + w, r.y + r.h + 4, r.w - w, 8, SURF2);
    for (int k = 1; k < 5; k++)
    {
        screen.fill(r.x + k * r.w / 5 - 1, r.y + r.h + 4, 2, 8, BG);
    }
    if (page == TRANSIENT)
    {
        // Ce que cette bobine jouera, une fois son profil applique.
        uint32_t e = effectiveOntime(c);
        snprintf(s, sizeof(s), "%s%lu µs", target == c ? "> " : "", (unsigned long) e);
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, q[c].ontimeUS > e ? WARN : armed ? ORANGE : MUTED, BG, s);
        return;
    }
    if (page == MIDI && armed && ((lampLit >> c) & 1) && shownNotes[c] != Synth::NO_NOTES)
    {
        return; // en jeu : les notes sont ecrites par la zone du bouton
    }
    if (page == MIDI && armed)
    {
        // Armee : l'ontime qu'elle joue (pleine velocite), % MIDI x son maximum.
        snprintf(s, sizeof(s), "%lu µs", (unsigned long) (coilNote[c] * l.maxOntimeUS / 100));
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, ORANGE, BG, s);
        return;
    }
    if (page == MIDI && shownNotes[c] != Synth::NO_NOTES)
    {
        return; // desarmee : les notes sont ecrites par la zone du bouton
    }
    // Les notes jouees (la barre au-dessus donne deja le duty) ; desarmee sans note : le dire.
    if (shownNotes[c] != Synth::NO_NOTES)
    {
        noteNames(shownNotes[c], s, sizeof(s));
        fitText(s, SMALL, r.w);
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, armed ? ORANGE : DANGER, BG, s);
        return;
    }
    if (qcwLayout && c == (int) Qcw::BUCK_COIL)
    {
        screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, MUTED, BG, "BUCK QCW"); // sortie du buck : jamais armee
        return;
    }
    screen.text(r.x, r.y + r.h + 14, r.w, 24, SMALL, DANGER, BG, armed ? "" : "DISARMED");
}

// Nom des notes d'une bobine : "A4 C5 E5".
void UI::noteNames(uint32_t packed, char* s, size_t n)
{
    static const char* const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    size_t k = 0;
    s[0] = 0;
    bool drum = false;
    for (int i = 0; i < 3; i++)
    {
        uint32_t v = (packed >> (8 * i)) & 0xff;
        if (v == 0xff) continue;
        int r;
        if (v & 0x80)
        {
            if (drum) continue;
            drum = true;
            r = snprintf(s + k, n - k, "%s*", k ? " " : "");
        }
        else
        {
            r = snprintf(s + k, n - k, "%s%s%d", k ? " " : "", N[v % 12], (int) v / 12 - 1);
        }
        if (r < 0 || (size_t) r >= n - k) return;
        k += (size_t) r;
    }
}

// Bouton de bobine : contour = desarmee, vert = armee, cyan = en train de jouer.
void UI::drawLamp(int c)
{
    Rect r = coilBox(c);
    bool armed = Safety::isArmed(c), lit2 = (lampLit >> c) & 1;
    char s[24];
    snprintf(s, sizeof(s), page == QCW ? "QCW" : "%d", c + 1);
    // Armee : verte et pleine ; qui joue : cyan (page MIDI : violette, avec une jauge
    // de l'ontime reel a la place du numero). Desarmee : rouge, pleine quand une note
    // lui arrive (page MIDI ; elle ne tire pas pour autant).
    bool heard = page == MIDI && !armed && shownNotes[c] != Synth::NO_NOTES;
    bool play = page == MIDI && armed && lit2;
    uint16_t fillC = lit2 ? VIOLET : armed ? ARMED : heard ? DANGER : BG; // qui joue : violet, partout
    if (play)
    {
        screen.fill(r.x, r.y, r.w, r.h, fillC);
        drawGauge(r, gaugePct[c]);
    }
    else
    {
        screen.text(r.x, r.y, r.w, r.h, BIG, lit2 ? 0xffff : armed || heard ? BG : DANGER, fillC, s);
    }
    // Cadre ambre : bobine en cours de reglage.
    bool sel = page == TRANSIENT && target == c;
    neon(r, sel ? WARN : lit2 ? VIOLET : armed ? ARMED : DANGER, sel ? WARN : lit2 ? VIOGLOW : armed ? ARMGLOW : REDGLOW);
    if ((heard || (play && shownNotes[c] != Synth::NO_NOTES)) && holdCoil != c)
    {
        noteNames(shownNotes[c], s, sizeof(s));
        screen.text(r.x - 2, r.y + r.h + 14, r.w + 4, 24, SMALL, ORANGE, BG, s);
    }
}

// Lecture verte (a l'arret) ou pause ambre (en marche), dessinees.
// ------------------------------------------------------------------ aide
int UI::docCount(int kind) { return kind ? Docs::MANUAL_COUNT : Docs::WIRING_COUNT; }
static constexpr int DOC_WRAP = 740; // largeur reelle (pixels de l'ecran) d'une ligne de 642 logiques

// Coupe un texte (\n = paragraphe) en lignes de largeur w (police SMALL). Renvoie leur nombre.
static int wrapText(const char* t, char lines[][100], int max, int w)
{
    int n = 0;
    char cur[100] = "";
    while (*t && n < max)
    {
        if (*t == '\n')
        {
            snprintf(lines[n++], 100, "%s", cur);
            cur[0] = 0;
            t++;
            continue;
        }
        const char* e = t;
        while (*e && *e != ' ' && *e != '\n') e++;
        char word[100];
        int len = (int) (e - t) < 99 ? (int) (e - t) : 99;
        memcpy(word, t, len);
        word[len] = 0;
        char trial[200];
        snprintf(trial, sizeof(trial), "%s%s%s", cur, cur[0] ? " " : "", word);
        // Largeur, et longueur de la commande envoyee a l'ecran (bornee).
        if (cur[0] && (Screen::textWidth(SMALL, trial) > w || strlen(trial) > 84))
        {
            snprintf(lines[n++], 100, "%s", cur);
            snprintf(cur, sizeof(cur), "%s", word);
        }
        else
        {
            snprintf(cur, sizeof(cur), "%s", trial);
        }
        t = *e == ' ' ? e + 1 : e;
    }
    if (cur[0] && n < max) snprintf(lines[n++], 100, "%s", cur);
    return n;
}

int UI::manualLines(int pg)
{
    static char lines[40][100];
    return wrapText(Docs::MANUAL[pg < Docs::MANUAL_COUNT ? pg : 0].text, lines, 40, DOC_WRAP);
}

void UI::touchDoc()
{
    int n = docCount(docK);
    int was = docS;
    if (prevRect().has(px, py) && docS > 0) docS--;
    else if (nextRect().has(px, py) && docS + 1 < n) docS++;
    if (docS != was) invalidate(); // nouvelle page : tout redessiner, dans l'ordre
}

static uint16_t docColor(uint8_t c)
{
    switch (c)
    {
        case Docs::ACC: return ACCENT;
        case Docs::TXT: return TEXT;
        case Docs::MUT: return MUTED;
        case Docs::ORG: return ORANGE;
        case Docs::RED: return rgb(0xFF4040);
        case Docs::YEL: return rgb(0xFFE600);
        case Docs::BLU: return rgb(0x4DA3FF);
        case Docs::GRY: return rgb(0xA0A0A0);
        default:        return ARMED;
    }
}

static void docText(char* s, size_t n, const Docs::Shape& h)
{
    char list[48] = "";
    if (h.a == Docs::ARG_OUTS)
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++) snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%d", c ? " " : "", PIN_OUTPUTS[c]);
        snprintf(s, n, h.text, list);
    }
    else if (h.a == Docs::ARG_SD)
    {
        snprintf(list, sizeof(list), "%d %d %d %d", PIN_SD_SCK, PIN_SD_MOSI, PIN_SD_MISO, PIN_SD_CS);
        snprintf(s, n, h.text, list);
    }
    else if (h.a == Docs::ARG_ESTOP)
    {
        snprintf(s, n, h.text, ESTOP_FITTED ? "enabled" : "DISABLED (ESTOP_FITTED 0 in Config.h)");
    }
    else
    {
        snprintf(s, n, h.text, h.a, h.b);
    }
}

// Zone 0 : fond ; 1..7 : contenu (5 formes ou 2 lignes chacune) ; 8 : boutons.
bool UI::drawDoc(int i)
{
    char s[120];
    if (i == 0)
    {
        screen.fill(16, 66, 642, 318, BG);
        return true;
    }
    if (i == 8)
    {
        int n = docCount(docK);
        button(prevRect(), "<", false);
        button(nextRect(), ">", false);
        snprintf(s, sizeof(s), "page %d / %d", docS + 1, n);
        screen.text(440, 390, 218, 48, SMALL, MUTED, BG, s);
        if (docS == 0) screen.frame(prevRect().x, prevRect().y, prevRect().w, prevRect().h, GLOW);
        return true;
    }
    if (i > 8)
    {
        return true;
    }
    if (docK == 0)
    {
        const Docs::Sheet& sh = Docs::WIRING[docS];
        for (int k = (i - 1) * 5; k < (i - 1) * 5 + 5 && k < sh.count; k++)
        {
            const Docs::Shape& h = sh.shapes[k];
            uint16_t c = docColor(h.col);
            switch (h.kind)
            {
                case Docs::BOX:
                    screen.frame(h.x, h.y, h.w, h.h, c);
                    screen.frame(h.x + 1, h.y + 1, h.w - 2, h.h - 2, c);
                    docText(s, sizeof(s), h);
                    screen.text(h.x + 4, h.y + 3, h.w - 8, 24, SMALL, c, BG, s);
                    break;
                case Docs::LINE:
                    for (int t = 0; t < 3; t++)
                    {
                        if (h.w) screen.line(h.x, h.y + t, h.x + h.w, h.y + h.h + t, c);
                        else screen.line(h.x + t, h.y, h.x + t, h.y + h.h, c);
                    }
                    break;
                default:
                    docText(s, sizeof(s), h);
                    fitText(s, SMALL, h.w);
                    screen.text(h.x, h.y, h.w, 26, SMALL, c, BG, s, false);
                    break;
            }
        }
        return true;
    }
    // Manuel (titre en haut de l'ecran) : texte coupe a la largeur, deux lignes par zone.
    static char lines[DOC_LINES][100];
    static int cachedFor = -1, count = 0;
    if (cachedFor != docS)
    {
        cachedFor = docS;
        count = wrapText(Docs::MANUAL[docS].text, lines, DOC_LINES, DOC_WRAP);
    }
    for (int k = (i - 1) * 2; k < (i - 1) * 2 + 2 && k < count; k++)
    {
        screen.text(16, 72 + k * 26, 642, 26, SMALL, TEXT, BG, lines[k], false);
    }
    return true;
}

// Accueil : tuile ETAT. En haut le mode et son etat ; deux jauges facon
// carburant (charge = duty de la bobine la plus chargee / sa limite ; bobines
// armees) autour d'un bouton rond lecture (vert) / pause (jaune).
uint32_t UI::loadPct() const
{
    uint32_t m = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++) m = gaugePct[c] > m ? gaugePct[c] : m;
    return m;
}

// Tuile ETAT : le cadre, le texte et le bouton ne changent qu'avec la marche ;
// chaque jauge a sa propre zone et se redessine seule (sans faire clignoter le reste).
void UI::drawStateTile(const Rect& r, int step)
{
    const bool run = Engine::isRunning(), trip = Safety::tripCauses() != 0;
    char s[32];
    if (step == 0)
    {
        screen.fill(r.x, r.y, r.w, r.h, BG);
        snprintf(s, sizeof(s), "%s  %s", modeName(Engine::mode()), trip ? "STOP" : run ? "RUNNING" : "STOPPED");
        screen.text(r.x + 2, r.y + 4, r.w - 4, 24, SMALL, trip ? DANGER : run ? ACCENT : MUTED, BG, s);
        screen.text(r.x + 2, r.y + 104, 66, 22, SMALL, MUTED, BG, "load");
        screen.text(r.x + r.w - 68, r.y + 104, 66, 22, SMALL, MUTED, BG, "armed");
        return;
    }
    // Bouton rond au centre : lecture (vert) / pause (jaune)
    const int cx = r.x + r.w / 2, cy = r.y + 72;
    const uint16_t bc = run ? WARN : trip ? GLOW : ACCENT;
    screen.circle(cx, cy, 25, bc);
    screen.disc(cx, cy, 21, bc);
    if (run)
    {
        screen.fill(cx - 8, cy - 9, 6, 18, BG);
        screen.fill(cx + 2, cy - 9, 6, 18, BG);
    }
    else
    {
        for (int k = 0; k < 5; k++) // triangle vers la droite, en bandes
        {
            int h = 20 - k * 4;
            screen.fill(cx - 6 + k * 3, cy - h / 2, 3, h, BG);
        }
    }
    neon(r, trip ? DANGER : run ? ACCENT : GLOW, trip ? REDGLOW : GLOW);
}

// Une jauge de la tuile ETAT : 0 = charge, 1 = bobines armees. Efface seulement sa place.
void UI::drawStateGauge(int which)
{
    Rect r = homeRect(4);
    Rect g = which == 0 ? Rect{r.x + 4, r.y + 30, 62, 46} : Rect{r.x + r.w - 66, r.y + 30, 62, 46};
    char s[16];
    uint32_t pct;
    if (which == 0)
    {
        pct = loadPct();
        snprintf(s, sizeof(s), "%lu %%", (unsigned long) pct);
    }
    else
    {
        int n = __builtin_popcount(Safety::armedMask());
        pct = (uint32_t) n * 100 / (uint32_t) NC;
        snprintf(s, sizeof(s), "%d/%d", n, NC);
    }
    screen.fill(g.x, g.y, g.w, g.h, BG);
    drawGauge(g, pct);
    screen.text(g.x, r.y + 80, g.w, 22, SMALL, which == 0 && pct >= 90 ? WARN : pct ? TEXT : MUTED, BG, s);
}

// Accueil : arret d'urgence tactile (en attendant le coup de poing physique).
void UI::drawStopTile(const Rect& r)
{
    screen.fill(r.x, r.y, r.w, r.h, DANGER);
    screen.text(r.x + 2, r.y + 18, r.w - 4, 46, BIG, 0xffff, DANGER, "EMERGENCY");
    screen.text(r.x + 2, r.y + 64, r.w - 4, 46, BIG, 0xffff, DANGER, "STOP");
    screen.frame(r.x, r.y, r.w, r.h, 0xffff);
    screen.frame(r.x + 3, r.y + 3, r.w - 6, r.h - 6, REDGLOW);
}

void UI::drawRunIcon(const Rect& r, bool running)
{
    int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    if (running)
    {
        screen.fill(cx - 13, cy - 15, 9, 30, WARN);
        screen.fill(cx + 4, cy - 15, 9, 30, WARN);
        return;
    }
    // Triangle vers la droite, en bandes verticales.
    for (int i = 0; i < 7; i++)
    {
        int h = 32 - i * 32 / 7;
        screen.fill(cx - 12 + i * 4, cy - h / 2, 4, h, ACCENT);
    }
}

// Page MIDI : fiche d'une bobine, de haut en bas : etat (numero ou jauge),
// notes recues, puis son ontime et son duty. Toute la fiche se touche.
bool UI::drawCardTop(int c)
{
    Rect r = midiCardRect(c);
    int z = Z_LAMP + c;
    bool armed = Safety::isArmed(c), lit2 = (lampLit >> c) & 1, notes = shownNotes[c] != Synth::NO_NOTES;
    bool play = armed && lit2, heard = !armed && notes;
    uint16_t edge = play ? VIOLET : armed ? ARMED : DANGER;
    const int hh = proLayout ? 40 : 42; // tableau pro : fiches basses
    if (part[z] == 0)
    {
        Rect h = {r.x, r.y, r.w, hh};
        uint16_t fillC = play ? VIOLET : armed ? ARMED : heard ? DANGER : BG;
        screen.fill(h.x, h.y, h.w, h.h, fillC);
        if (play)
        {
            drawGauge(h, gaugePct[c]);
        }
        else
        {
            char n[4];
            snprintf(n, sizeof(n), "%d", c + 1);
            screen.text(h.x, h.y, h.w, h.h, BIG, armed || heard ? BG : DANGER, fillC, n);
        }
        screen.frame(r.x, r.y, r.w, r.h, edge);
        if (proLayout)
        {
            // Tableau pro, notes choisies sur le clavier : cadre ambre, toucher une fiche les lui donne.
            const uint16_t sel = anyChosen() ? WARN : BG;
            screen.frame(r.x - 3, r.y - 3, r.w + 6, r.h + 6, sel);
            screen.frame(r.x - 2, r.y - 2, r.w + 4, r.h + 4, sel);
        }
        part[z] = 1;
        return false;
    }
    // Notes, une par ligne (tableau pro : sur une seule ligne).
    screen.fill(r.x + 1, r.y + hh + 1, r.w - 2, proLayout ? 20 : 60, BG);
    if (notes && proLayout)
    {
        char all[24];
        noteNames(shownNotes[c], all, sizeof(all));
        fitText(all, SMALL, r.w - 4);
        // Couleur de la bobine (celle de ses notes sur la grille) ; desarmee : rouge.
        screen.text(r.x + 1, r.y + hh + 1, r.w - 2, 20, SMALL, armed ? COIL_HUE[c] : DANGER, BG, all);
    }
    else if (notes)
    {
        char all[24];
        noteNames(shownNotes[c], all, sizeof(all));
        int line = 0;
        for (char* t = strtok(all, " "); t && line < 3; t = strtok(nullptr, " "), line++)
        {
            screen.text(r.x + 1, r.y + 43 + line * 20, r.w - 2, 20, SMALL, play ? ORANGE : armed ? TEXT : DANGER, BG, t);
        }
    }
    part[z] = 0;
    return true;
}

void UI::drawCardFoot(int c)
{
    Rect r = midiCardRect(c);
    bool armed = Safety::isArmed(c);
    if (proLayout)
    {
        // Fiche basse : une ligne (ontime et frequence), ou la barre de l'appui long.
        const int y = r.y + 62, w = r.w - 12;
        screen.fill(r.x + 1, y, r.w - 2, r.y + r.h - 1 - y, BG);
        if (holdCoil == c && holdPct >= 30)
        {
            int p = w * (holdPct > 100 ? 100 : holdPct) / 100;
            screen.fill(r.x + 6, y + 6, p, 8, WARN);
            screen.fill(r.x + 6 + p, y + 6, w - p, 8, SURF2);
            return;
        }
        char s[32];
        const uint32_t us = coilNote[c] * Output::all[c].limits().maxOntimeUS / 100;
        if (!armed) snprintf(s, sizeof(s), "DISARMED");
        else if (!us) snprintf(s, sizeof(s), "ONTIME AT 0");
        else if (shownHz[c]) snprintf(s, sizeof(s), "%luµs %luHz", (unsigned long) us, (unsigned long) shownHz[c]);
        else snprintf(s, sizeof(s), "%lu µs", (unsigned long) us);
        fitText(s, SMALL, Screen::sx(r.x + r.w) - Screen::sx(r.x) - 4);
        screen.text(r.x + 1, y, r.w - 2, 20, SMALL, !armed ? DANGER : us ? ORANGE : WARN, BG, s);
        return;
    }
    int x = r.x + 6, w = r.w - 12, y = r.y + 104;
    screen.fill(r.x + 1, y, r.w - 2, r.y + r.h - 1 - y, BG);
    screen.fill(x, y, w, 1, armed ? ARMGLOW : REDGLOW);
    if (holdCoil == c && holdPct >= 30)
    {
        int p = w * (holdPct > 100 ? 100 : holdPct) / 100;
        screen.text(r.x + 1, y + 4, r.w - 2, 22, SMALL, WARN, BG, armed ? "DISARM" : "HOLD");
        screen.fill(x, y + 30, p, 8, WARN);
        screen.fill(x + p, y + 30, w - p, 8, SURF2);
        return;
    }
    if (!armed)
    {
        screen.text(r.x + 1, y + 4, r.w - 2, 22, SMALL, DANGER, BG, "DISARMED");
        return;
    }
    const CoilLimits& l = Output::all[c].limits();
    char s[16];
    const uint32_t us = coilNote[c] * l.maxOntimeUS / 100;
    if (us) snprintf(s, sizeof(s), "%lu µs", (unsigned long) us);
    else snprintf(s, sizeof(s), "ONTIME AT 0");
    screen.text(r.x + 1, y + 2, r.w - 2, 21, SMALL, us ? ORANGE : WARN, BG, s);
    // Frequence en cours (la jauge du haut donne deja le duty).
    if (shownHz[c]) snprintf(s, sizeof(s), "%lu Hz", (unsigned long) shownHz[c]);
    else snprintf(s, sizeof(s), "- Hz");
    screen.text(r.x + 1, y + 23, r.w - 2, 21, SMALL, shownHz[c] ? TEXT : MUTED, BG, s);
}

// Jauge facon carburant : demi-cercle de reperes, aiguille a pct (0 a gauche, 100 a droite).
void UI::drawGauge(const Rect& r, uint32_t pct)
{
    int cx = r.x + r.w / 2, cy = r.y + r.h - 7;
    const int R = 25;
    for (int k = 0; k <= 6; k++)
    {
        float a = 3.14159265f * (1.0f - k / 6.0f);
        int x = cx + (int) (R * cosf(a)), y = cy - (int) (R * sinf(a));
        // Echelle vert -> jaune -> orange -> rouge ; reperes au-dela de l'aiguille eteints.
        static const uint16_t SCALE[7] = {rgb(0x66FF00), rgb(0x66FF00), rgb(0xFFE600), rgb(0xFFE600), rgb(0xFF6A00), rgb(0xFF2020), rgb(0xFF2020)};
        screen.fill(x - 3, y - 3, 7, 7, (uint32_t) k * 100 <= pct * 6 ? SCALE[k] : VIOGLOW);
    }
    float a = 3.14159265f * (1.0f - pct / 100.0f);
    int x = cx + (int) ((R - 6) * cosf(a)), y = cy - (int) ((R - 6) * sinf(a));
    screen.line(cx, cy, x, y, 0xffff);
    screen.line(cx + 1, cy, x + 1, y, 0xffff);
    screen.disc(cx, cy, 3, 0xffff);
}

// ------------------------------------------------------------ pistes d'un morceau
// Canaux joues par le morceau, une fois les pistes aiguillees (tous si pas encore analyse).
uint32_t UI::songUsed() const
{
    if (!Player::infoReady(songIndex))
    {
        return 0xffff;
    }
    uint32_t m = 0;
    for (uint32_t k = 0; k < Player::infoTracks() && k < 16; k++)
    {
        const Smf::TrackInfo& t = Player::infoTrack(k);
        if (!t.notes) continue;
        m |= songT[k] == SongMap::KEEP ? t.chans : songT[k] == SongMap::MUTE ? 0 : 1u << (songT[k] - 1);
    }
    return m;
}

// Playlist : l'ordre d'ajout est l'ordre de passage (plKeys[0] d'abord).
int UI::plPos(int k) const
{
    if (k < 0 || k >= (int) Player::count() || !plN) return -1;
    uint32_t key = Settings::songKey(Player::name((uint32_t) k));
    for (uint32_t j = 0; j < plN; j++)
    {
        if (plKeys[j] == key) return (int) j;
    }
    return -1;
}

int UI::titleOfKey(uint32_t key) const
{
    for (int k = 0; k < (int) Player::count(); k++)
    {
        if (Settings::songKey(Player::name((uint32_t) k)) == key) return k;
    }
    return -1;
}

// Titre de la playlist avant celui-ci (before hors playlist : le dernier). Titres absents (carte) sautes.
int UI::prevChecked(int before) const
{
    int p = plPos(before);
    for (int j = (p >= 0 ? p : (int) plN) - 1; j >= 0; j--)
    {
        int k = titleOfKey(plKeys[j]);
        if (k >= 0) return k;
    }
    return -1;
}

// Titre precedent / suivant. Dans la playlist (titre coche) : le coche voisin.
// Precedent apres 3 s de lecture : retour au debut du titre.
void UI::skipSong(int dir, int64_t nowUS)
{
    const int n = (int) Player::count();
    const int cur = Player::current();
    const Player::State st = Player::state();
    const bool active = cur >= 0 && (st == Player::PLAYING || st == Player::PAUSED);
    if (dir < 0 && active && Player::positionS() >= 3)
    {
        Player::seek(0);
        return;
    }
    const int base = cur >= 0 ? cur : pickFile;
    int k = pickNext(base, dir);
    if (k < 0 || k >= n)
    {
        say(dir > 0 ? "Last song" : "First song", nowUS);
        return;
    }
    if (startMidi(nowUS))
    {
        startSong(k, nowUS);
    }
}

void UI::startSong(int k, int64_t)
{
    pickFile = k;
    if (k < listTop || k >= listTop + PLINES) listTop = k / PLINES * PLINES; // le titre reste visible
    if (k >= 0 && k < 256) played[k >> 5] |= 1u << (k & 31);
    Player::play((uint32_t) k);
}

// Titre suivant (dir > 0) ou precedent. Dans la playlist (titre coche) : les titres
// coches ; sinon toute la liste. Aleatoire (suivant seulement) : un titre pas encore
// joue ; tous joues : on recommence si boucle (ou hors playlist), sinon fin.
// Boucle : apres le dernier, le premier (et inversement).
int UI::pickNext(int from, int dir)
{
    const int n = (int) Player::count();
    const bool inList = from >= 0 && checked(from);
    if (shuffleOn && dir > 0)
    {
        for (int pass = 0; pass < 2; pass++)
        {
            int cand = 0;
            for (int k = 0; k < n && k < 256; k++)
            {
                if (k != from && (!inList || checked(k)) && !((played[k >> 5] >> (k & 31)) & 1)) cand++;
            }
            if (cand)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                int pick = (int) (rng % (uint32_t) cand);
                for (int k = 0; k < n && k < 256; k++)
                {
                    if (k != from && (!inList || checked(k)) && !((played[k >> 5] >> (k & 31)) & 1) && pick-- == 0) return k;
                }
            }
            if (!(loopOn || !inList)) return -1;
            memset(played, 0, sizeof(played)); // tout a ete joue : on recommence
        }
        return -1;
    }
    int k = inList ? (dir > 0 ? nextChecked(from) : prevChecked(from)) : from + dir;
    if ((k < 0 || k >= n) && loopOn)
    {
        k = inList ? (dir > 0 ? nextChecked(-1) : prevChecked(n)) : (dir > 0 ? 0 : n - 1);
    }
    return k >= 0 && k < n ? k : -1;
}

// Logos : boucle (fleches en rond) et aleatoire (fleches croisees).
void UI::drawModeIcon(const Rect& r, bool shuffle, uint16_t c)
{
    int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    if (shuffle)
    {
        for (int t = 0; t < 2; t++)
        {
            screen.line(cx - 16, cy - 8 + t, cx + 12, cy + 8 + t, c);
            screen.line(cx - 16, cy + 8 + t, cx + 12, cy - 8 + t, c);
        }
        for (int s = -1; s <= 1; s += 2) // pointes a droite
        {
            screen.line(cx + 13, cy + 8 * s, cx + 6, cy + 8 * s, c);
            screen.line(cx + 13, cy + 8 * s, cx + 13, cy + 8 * s - 7 * s, c);
        }
        return;
    }
    screen.frame(cx - 15, cy - 9, 30, 18, c);
    screen.frame(cx - 14, cy - 8, 28, 16, c);
    screen.fill(cx - 4, cy - 11, 8, 6, c == BG ? ACCENT : BG); // ouverture en haut (couleur du fond)
    for (int k = 0; k < 5; k++) // pointe vers la droite, en haut
    {
        screen.fill(cx - 4 + k, cy - 13 + k, 2, 10 - 2 * k, c);
    }
}

// Logo precedent / suivant : triangle et barre.
void UI::drawSkipIcon(const Rect& r, int dir)
{
    int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    for (int i = 0; i < 6; i++) // triangle en bandes, pointe vers dir
    {
        int h = 24 - i * 4;
        int x = dir > 0 ? cx - 10 + i * 3 : cx + 7 - i * 3;
        screen.fill(x, cy - h / 2, 3, h, ACCENT);
    }
    screen.fill(dir > 0 ? cx + 9 : cx - 12, cy - 12, 4, 24, ACCENT);
}

// Titre de la playlist apres celui-ci (after hors playlist : le premier).
int UI::nextChecked(int after) const
{
    int p = plPos(after);
    for (uint32_t j = (uint32_t) (p >= 0 ? p + 1 : 0); j < plN; j++)
    {
        int k = titleOfKey(plKeys[j]);
        if (k >= 0) return k;
    }
    return -1;
}

uint32_t UI::chanTracks(int ch) const
{
    uint32_t m = 0;
    for (uint32_t k = 0; Player::infoReady(songIndex) && k < Player::infoTracks() && k < 16; k++)
    {
        const Smf::TrackInfo& t = Player::infoTrack(k);
        if (!t.notes) continue;
        uint32_t c = songT[k] == SongMap::KEEP ? t.chans : songT[k] == SongMap::MUTE ? 0 : 1u << (songT[k] - 1);
        if ((c >> ch) & 1) m |= 1u << k;
    }
    return m;
}

void UI::touchTracks()
{
    const int n = (int) Player::infoTracks();
    if (n > TLINES && prevRect().has(px, py))
    {
        trackTop = trackTop >= TLINES ? trackTop - TLINES : 0;
        return;
    }
    if (n > TLINES && nextRect().has(px, py))
    {
        if (trackTop + TLINES < n) trackTop += TLINES;
        return;
    }
    for (int i = 0; i < TLINES; i++)
    {
        int k = trackTop + i;
        if (k < n && k < 16 && trackRowRect(i).has(px, py))
        {
            // Toute la ligne : choisir directement le canal (1..16, origine, muette).
            pickTrack = k;
            go(TRACKCH);
            return;
        }
    }
}

void UI::touchTrackChannel()
{
    int v = -1;
    for (int c = 0; c < 16 && v < 0; c++)
    {
        if (chanPickRect(c).has(px, py)) v = c + 1;
    }
    if (keepPickRect().has(px, py)) v = SongMap::KEEP;
    if (mutePickRect().has(px, py)) v = SongMap::MUTE;
    if (v < 0 || pickTrack < 0 || pickTrack >= 16)
    {
        return;
    }
    songT[pickTrack] = (uint8_t) v;
    songDirty = true;
    syncMidi(); // effet immediat si ce morceau joue
    go(TRACKS);
}

// Page CANAL : 16 canaux, origine, muette ; le choix actuel est plein.
// « canal 1 » ou « canaux 1, 2, 10 » (canaux MIDI 1..16).
static void chanList(uint16_t chans, char* out, size_t n)
{
    const bool many = __builtin_popcount(chans) > 1;
    size_t k = (size_t) snprintf(out, n, many ? "channels" : "channel");
    bool first = true;
    for (int c = 0; c < 16 && k < n; c++)
    {
        if ((chans >> c) & 1)
        {
            k += (size_t) snprintf(out + k, n - k, first ? " %d" : ", %d", c + 1);
            first = false;
        }
    }
}

bool UI::drawTrackChannel(int i)
{
    const uint8_t m = pickTrack >= 0 && pickTrack < 16 ? songT[pickTrack] : 0;
    const Smf::TrackInfo& t = Player::infoTrack((uint32_t) pickTrack);
    char s[48];
    if (i < 4)
    {
        for (int c = i * 4; c < i * 4 + 4; c++)
        {
            snprintf(s, sizeof(s), "%d", c + 1);
            // Piste a l'origine : ses vrais canaux sont le choix actuel.
            button(chanPickRect(c), s, m == c + 1 || (m == SongMap::KEEP && ((t.chans >> c) & 1)));
            if ((t.chans >> c) & 1) // canal d'origine de la piste : trait orange
            {
                Rect r = chanPickRect(c);
                screen.fill(r.x + 8, r.y + r.h - 9, r.w - 16, 3, ORANGE);
            }
        }
        return true;
    }
    if (i == 4)
    {
        char o[32];
        chanList(t.chans, o, sizeof(o));
        snprintf(s, sizeof(s), "ORIGINAL (%s)", o);
        const char* lbl = t.chans && Screen::textWidth(SMALL, s) <= keepPickRect().w - 16 ? s : "ORIGINAL";
        button(keepPickRect(), lbl, m == SongMap::KEEP, fits(keepPickRect(), lbl));
        button(mutePickRect(), "MUTED", m == SongMap::MUTE);
        return true;
    }
    if (i == 5)
    {
        screen.text(16, 320, 642, 30, SMALL, MUTED, BG, "Orange mark: the track's original channel", false);
    }
    return true;
}

bool UI::drawTracks(int i)
{
    const int n = (int) Player::infoTracks();
    if (i < TLINES)
    {
        Rect r = trackRowRect(i);
        int k = trackTop + i;
        screen.fill(r.x, r.y, r.w, r.h, BG);
        if (!Player::infoReady(songIndex) || !n)
        {
            if (i == 0) screen.text(r.x, r.y, r.w, r.h, SMALL, WARN, BG, Player::infoReady(songIndex) ? "No tracks" : "Reading the file...", false);
            return true;
        }
        if (k >= n || k >= 16)
        {
            return true;
        }
        const Smf::TrackInfo& t = Player::infoTrack(k);
        char s[64], v[32];
        snprintf(s, sizeof(s), "%d  %s", k + 1, t.name[0] ? t.name : "(no name)");
        fitText(s, SMALL, 300);
        screen.text(r.x + 8, r.y, 300, r.h, SMALL, t.notes ? TEXT : GLOW, BG, s, false);
        snprintf(s, sizeof(s), "%lu notes", (unsigned long) t.notes);
        screen.text(r.x + 310, r.y, 128, r.h, SMALL, GLOW, BG, s);
        uint8_t m = songT[k];
        if (m == SongMap::KEEP)
        {
            // Origine : les vrais canaux de la piste (« canal 1 », « canaux 1, 2 »).
            chanList(t.chans, v, sizeof(v));
            if (!t.chans || Screen::textWidth(SMALL, v) > trackValueRect(i).w - 8) snprintf(v, sizeof(v), "ORIGINAL");
        }
        else if (m == SongMap::MUTE) snprintf(v, sizeof(v), "MUTED");
        else snprintf(v, sizeof(v), "channel %d", m);
        // Le canal : un bouton (toute la ligne se touche).
        Rect b = trackValueRect(i);
        screen.text(b.x, b.y, b.w, b.h, SMALL, m == SongMap::MUTE ? DANGER : m ? ORANGE : MUTED, BG, v);
        neon(b, m ? ORANGE : ACCENT, GLOW);
        screen.fill(r.x, r.y + r.h + 2, r.w, 1, GLOW);
        return true;
    }
    if (i == TLINES && n > TLINES)
    {
        button(prevRect(), "<", false);
        button(nextRect(), ">", false);
    }
    return true;
}


// Page MIDI : ontime bien visible, curseur epais sur toute la largeur.
void UI::drawOntime()
{
    int zone = Z_BODY;
    if (part[zone] == 0)
    {
        screen.text(16, 70, 200, 42, BIG, ACCENT, BG, "ONTIME", false);
        part[zone] = 1;
        return;
    }
    char s[16];
    snprintf(s, sizeof(s), "%lu %%", (unsigned long) note);
    screen.text(220, 70, 438, 42, BIG, ORANGE, BG, s, false);
    Rect k = midiTrackRect();
    int x = k.x + (int) (rowPos(0) * k.w), y = k.y + k.h / 2;
    screen.fill(16, k.y - 2, 642, k.h + 4, BG);
    screen.fill(k.x, y - 7, k.w, 14, SURF2);
    screen.fill(k.x, y - 7, x - k.x, 14, ORANGE);
    screen.fill(x - 9, k.y, 19, k.h, ORANGE);
    screen.frame(x - 12, k.y - 1, 25, k.h + 2, GLOW);
    part[zone] = 0;
}

void UI::drawRow(int i)
{
    if (page == MIDI)
    {
        drawOntime();
        return;
    }
    Rect k = trackRect(i);
    char s[40];
    int zone = Z_BODY + i;
    if (part[zone] == 0)
    {
        screen.text(16, k.y, 196, k.h, BIG, ACCENT, BG, ROWNAME[i], false);
        button(minusRect(i), "-", false);
        button(plusRect(i), "+", false);
        part[zone] = 1;
        return;
    }
    uint32_t v = rowValue(i);
    if (i == 2 && v == 0)
    {
        snprintf(s, sizeof(s), "NONSTOP");
    }
    else
    {
        snprintf(s, sizeof(s), "%lu %s", (unsigned long) v, page == MIDI ? "%" : ROWUNIT[i]);
    }
    if (page == TRANSIENT && target < 0)
    {
        // * : au moins une bobine a un autre reglage.
        bool other = false;
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            uint32_t want = p.*FIELDS_T[i], lim = Output::all[c].limits().maxOntimeUS;
            other |= q[c].*FIELDS_T[i] != (i == 0 && want > lim ? lim : want);
        }
        if (other)
        {
            snprintf(s + strlen(s), sizeof(s) - strlen(s), "*");
        }
    }
    screen.text(212, k.y, 158, k.h, BIG, ORANGE, BG, s);
    int x = k.x + (int) (rowPos(i) * k.w), y = k.y + k.h / 2;
    screen.fill(k.x - 20, k.y, k.w + 39, k.h, BG);
    screen.fill(k.x, y - 1, k.w, 3, GLOW);
    screen.fill(k.x, y - 1, x - k.x, 3, ORANGE);
    screen.fill(x - 5, k.y + 6, 11, k.h - 12, ORANGE);
    screen.frame(x - 9, k.y + 3, 19, k.h - 6, GLOW);
}

void UI::drawTable(int n)
{
    Rect r = tableRect(n);
    char s[24];
    if (n == 0)
    {
        screen.text(112, r.y, 64, r.h, SMALL, MUTED, BG, "OUTPUT");
        screen.text(180, r.y, 92, r.h, SMALL, MUTED, BG, "PROFILE");
        screen.text(276, r.y, 84, r.h, SMALL, MUTED, BG, "RANGE");
        screen.text(364, r.y, 88, r.h, SMALL, MUTED, BG, "ONTIME");
        screen.text(456, r.y, 100, r.h, SMALL, MUTED, BG, "OFFTIME");
        screen.text(560, r.y, 98, r.h, SMALL, MUTED, BG, "DUTY");
    }
    else
    {
        const CoilLimits& l = Output::all[n - 1].limits();
        snprintf(s, sizeof(s), "%s", Settings::coilName(n - 1));
        fitText(s, SMALL, 92);
        screen.text(16, r.y, 92, r.h, SMALL, TEXT, BG, s, false);
        snprintf(s, sizeof(s), "%lu", (unsigned long) Safety::outputOf(n - 1) + 1); // sortie cablee
        screen.text(112, r.y, 64, r.h, SMALL, ORANGE, SURF2, s);
        snprintf(s, sizeof(s), "%s", Settings::profile(Settings::active(n - 1)).name);
        fitText(s, SMALL, 90);
        screen.text(180, r.y, 92, r.h, SMALL, TEXT, SURF2, s);
        static const char* const REG[] = {"ALL", "LOW", "MID", "HIGH"};
        const uint32_t g = Settings::coilReg(n - 1);
        screen.text(276, r.y, 84, r.h, SMALL, g ? ACCENT : MUTED, SURF2, REG[g & 3]);
        snprintf(s, sizeof(s), "%lu µs", (unsigned long) l.maxOntimeUS);
        screen.text(364, r.y, 88, r.h, SMALL, ORANGE, SURF2, s);
        snprintf(s, sizeof(s), "%lu µs", (unsigned long) l.minOfftimeUS);
        screen.text(456, r.y, 100, r.h, SMALL, ORANGE, SURF2, s);
        snprintf(s, sizeof(s), "%lu.%lu %%", (unsigned long) l.maxDutyPerm / 10, (unsigned long) l.maxDutyPerm % 10);
        screen.text(560, r.y, 98, r.h, SMALL, ORANGE, SURF2, s);
    }
}

// Page SORTIE : sur quelle sortie (GPIO) la bobine est cablee. Sortie deja prise :
// les deux bobines echangent (jamais deux bobines sur la meme sortie).
bool UI::drawOutPick(int i)
{
    char s[48];
    if (i < (int) COIL_COUNT)
    {
        Rect r = outPickRect(i);
        int user = -1;
        for (uint32_t c = 0; c < COIL_COUNT; c++) if ((int) Safety::outputOf(c) == i) user = (int) c;
        const bool on = user == outCoil;
        screen.fill(r.x, r.y, r.w, r.h, on ? ACCENT : BG);
        snprintf(s, sizeof(s), "OUTPUT %d", i + 1);
        screen.text(r.x + 4, r.y + 12, r.w - 8, 44, BIG, on ? BG : ACCENT, on ? ACCENT : BG, s);
        snprintf(s, sizeof(s), "GPIO%d", PIN_OUTPUTS[i]);
        screen.text(r.x + 4, r.y + 58, r.w - 8, 24, SMALL, on ? BG : MUTED, on ? ACCENT : BG, s);
        snprintf(s, sizeof(s), "%s", user >= 0 ? Settings::coilName((uint32_t) user) : "");
        fitText(s, SMALL, Screen::sx(r.x + r.w) - Screen::sx(r.x) - 16);
        screen.text(r.x + 4, r.y + 86, r.w - 8, 24, SMALL, on ? BG : (user >= (int) NC ? MUTED : ORANGE), on ? ACCENT : BG, s);
        neon(r, ACCENT, GLOW);
        return true;
    }
    if (i == (int) COIL_COUNT)
    {
        screen.text(16, 352, 642, 26, SMALL, MUTED, BG, "Tap the output this coil is wired to (coils disarmed).", false);
        screen.text(16, 380, 642, 26, SMALL, MUTED, BG, "Output already taken: the two coils swap their outputs.", false);
    }
    return true;
}

void UI::touchOutPick(int64_t nowUS)
{
    for (int k = 0; k < (int) COIL_COUNT; k++)
    {
        if (!outPickRect(k).has(px, py))
        {
            continue;
        }
        if (Safety::armedMask())
        {
            say("Disarm all coils", nowUS);
            return;
        }
        uint8_t was[COIL_COUNT], now[COIL_COUNT];
        for (uint32_t c = 0; c < COIL_COUNT; c++) was[c] = now[c] = (uint8_t) Safety::outputOf(c);
        int other = -1;
        for (uint32_t c = 0; c < COIL_COUNT; c++) if (now[c] == k && (int) c != outCoil) other = (int) c;
        if (other >= 0) now[other] = now[outCoil]; // echange
        now[outCoil] = (uint8_t) k;
        if (!Safety::route(now))
        {
            say("Disarm all coils", nowUS);
            return;
        }
        Settings::Result r = Settings::saveOutputs(now);
        if (r != Settings::Result::OK)
        {
            Safety::route(was); // rien d'enregistre : l'ancien cablage
            say(Settings::text(r), nowUS);
            return;
        }
        char t[96];
        if (other >= 0) snprintf(t, sizeof(t), "%s: output %d; %s: output %d", Settings::coilName((uint32_t) outCoil), k + 1, Settings::coilName((uint32_t) other), now[other] + 1);
        else snprintf(t, sizeof(t), "%s: output %d", Settings::coilName((uint32_t) outCoil), k + 1);
        say(t, nowUS);
        go(COILS);
        return;
    }
}

bool UI::drawList(int i)
{
    char s[64];
    if (i < LINES)
    {
        Rect r = listRect(i);
        int k = listTop + i;
        if (k >= (int) Settings::count())
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            return true;
        }
        const CoilProfile& q = Settings::profile(k);
        uint32_t u = Settings::users(k);
        bool sel = pickCoil >= 0 && ((u >> pickCoil) & 1);
        uint16_t bg = sel ? ACCENT : SURF2, fg = sel ? BG : TEXT;
        snprintf(s, sizeof(s), "%s%s", sel ? "> " : "  ", q.name);
        screen.text(r.x, r.y, 250, r.h, SMALL, fg, bg, s, false);
        snprintf(s, sizeof(s), "%u µs  %u.%u %%", q.maxOntimeUS, q.maxDutyPerm / 10, q.maxDutyPerm % 10);
        screen.text(r.x + 250, r.y, 200, r.h, SMALL, fg, bg, s);
        int n = 0;
        s[0] = 0;
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            if ((u >> c) & 1)
            {
                n += snprintf(s + n, sizeof(s) - n, "%s%u", n ? " " : "USED BY ", (unsigned) c + 1);
            }
        }
        screen.text(r.x + 450, r.y, r.w - 450, r.h, SMALL, sel ? BG : MUTED, bg, s);
        return true;
    }
    if (i == LINES)
    {
        // Fleches de page : seulement au-dela de 6 profils (une seule page sinon).
        if ((int) Settings::count() > LINES)
        {
            button(prevRect(), "<", false);
            button(nextRect(), ">", false);
        }
        else
        {
            screen.fill(prevRect().x, prevRect().y, nextRect().x + nextRect().w - prevRect().x, prevRect().h, BG);
        }
        if (pickCoil < 0)
        {
            button(newRect(), "NEW", false);
        }
        else
        {
            snprintf(s, sizeof(s), "FOR COIL %d", pickCoil + 1);
            screen.text(newRect().x, newRect().y, newRect().w, newRect().h, SMALL, MUTED, BG, s);
        }
    }
    return true;
}

bool UI::drawEdit(int i)
{
    if (i < FIELDS)
    {
        Rect r = fieldRect(i);
        char s[40];
        fieldText(i, s, sizeof(s));
        screen.text(16, r.y, 212, r.h, BIG, MUTED, BG, FIELDNAME[i], false);
        button(r, s, false, i && i != FIELD_CHANNELS ? BIG : SMALL);
    }
    else if (i == FIELDS)
    {
        if (editCoil >= 0)
        {
            screen.text(dupRect().x, dupRect().y, 296, 48, SMALL, MUTED, BG, "THIS COIL ONLY");
        }
        else
        {
            button(dupRect(), "DUPLICATE", false, SMALL);
            button(delRect(), editIndex < 0 ? "CANCEL" : "DELETE", false, SMALL);
        }
        button(saveRect(), "SAVE", dirty, SMALL);
    }
    return true;
}

bool UI::drawKeys(int i)
{
    int z = Z_BODY + i;
    if (i == 0)
    {
        char s[48];
        screen.text(16, 72, 170, 48, SMALL, MUTED, BG, keyName(), false);
        // Long code de box : en petit, et seulement la fin.
        size_t len = strlen(keyText);
        snprintf(s, sizeof(s), "%s%s", keyText + (len > 24 ? len - 24 : 0), keyFresh ? "" : "_");
        screen.text(190, 72, 468, 48, keyField == KEY_WIFI ? SMALL : BIG, keyFresh ? MUTED : ORANGE, SURF2, s);
        return true;
    }
    if (i <= KEYROWS)
    {
        // Une rangee depasse un paquet : 5 touches a la fois.
        const int n = numeric() ? (int) strlen(keyRows(true)[i - 1]) : 10;
        for (int c = part[z] * 5; c < n && c < part[z] * 5 + 5; c++)
        {
            char k = keyChar(i - 1, c), t[4] = {k, 0};
            // Interdits dans une commande de l'ecran : libelles de remplacement.
            if (k == '"') snprintf(t, sizeof(t), "''");
            if (k == '\\') snprintf(t, sizeof(t), "AS");
            Rect b = keyRect(numeric(), i - 1, c);
            screen.text(b.x, b.y, b.w, b.h, BIG, TEXT, k ? SURF2 : BG, t);
        }
        part[z]++;
        if (part[z] * 5 >= n)
        {
            part[z] = 0;
            return true;
        }
        return false;
    }
    if (i == KEYROWS + 1)
    {
        if (part[z] == 0)
        {
            part[z] = 1;
            button(eraseRect(), "CLEAR", false, SMALL);
            button(okRect(), "OK", false);
            return false;
        }
        part[z] = 0;
        if (!numeric())
        {
            button(shiftRect(), layer == UPPER ? "SHIFT" : layer == LOWER ? "abc" : "#+=", layer == UPPER, SMALL);
            button(spaceRect(), "SPACE", false, SMALL);
        }
    }
    return true;
}

bool UI::drawMidi(int i)
{
    if (proLayout)
    {
        return drawMidiPro(i);
    }
    char s[64];
    int z = Z_BODY + i;
    switch (i)
    {
        case 0:
        {
            bool first = part[z] == 0;
            drawOntime();
            return !first;
        }
        case 1:
        case 2:
            return true; // plus de rangee de canaux (retiree a la demande)
        case 3:
            snprintf(s, sizeof(s), "USB %lu  DIN %lu  VOICES %lu", (unsigned long) showBytes[0], (unsigned long) showBytes[1], (unsigned long) showVoices);
            screen.text(16, 204, 270, 24, SMALL, MUTED, BG, s, false);
            screen.text(290, 204, 368, 24, SMALL, lampLit ? ORANGE : WARN, BG, midiHint());
            return true;
        case 4:
            button(channelsRect(), "CHANNELS", false);
            button(playerLinkRect(), "PLAYER", false);
            return true;
        case 6:
            button(gearRect(), "ENVELOPES", false, fits(gearRect(), "ENVELOPES"));
            return true;
        default:
            return true;
    }
}

bool UI::drawMatrix(int i)
{
    char s[8];
    int z = Z_BODY + i;
    if (i == (int) COIL_COUNT + 1 && page == MATRIX)
    {
        button(newRect(), "RESET", false, SMALL);
    }
    if (i == (int) COIL_COUNT + 1 && page == SONG)
    {
        button(songDefRect(), "GENERAL", false, SMALL);
        button(songTracksRect(), "TRACKS", false, SMALL);
        button(songSaveRect(), "SAVE", songDirty, SMALL);
        button(songPlayRect(), "PLAY", false, SMALL);
    }
    const uint8_t* mx = matrixShown();
    // Page MORCEAU : canaux absents du morceau en gris.
    const uint32_t used = songUsed();
    auto unused = [&](int c) { return page == SONG && !((used >> c) & 1); };
    if (i > (int) COIL_COUNT || i > NC)
    {
        return true; // rangee d'une bobine hors service : rien
    }
    // Rangee d'entete, puis une par bobine, en deux paquets.
    const bool song = page == SONG;
    if (i == 0 && song && part[z] == 0)
    {
        Rect r = trackCellRect(-1);
        screen.text(r.x, r.y, r.w + 4, r.h, SMALL, MUTED, BG, "trk.");
    }
    // Entete de la page MORCEAU (canaux + pistes) : 4 paquets de 4 colonnes.
    const int per = i == 0 && song ? 4 : 8;
    for (int c = part[z] * per; c < part[z] * per + per; c++)
    {
        Rect r = matrixRect(i - 1, c, song);
        if (i == 0)
        {
            snprintf(s, sizeof(s), "%d", c + 1);
            screen.text(r.x, r.y, r.w, r.h, SMALL, unused(c) ? GLOW : c == (int) Synth::DRUM_CHAN ? WARN : ACCENT, BG, s);
            if (song)
            {
                // Pistes de ce canal : numero de la premiere, "+" s'il y en a d'autres.
                uint32_t m = chanTracks(c);
                s[0] = 0;
                if (m) snprintf(s, sizeof(s), "%d%s", __builtin_ctz(m) + 1, (m & (m - 1)) ? "+" : "");
                Rect t = trackCellRect(c);
                screen.text(t.x, t.y, t.w, t.h, SMALL, TEXT, m ? SURF2 : BG, s); // fond plein : efface aussi
            }
        }
        else
        {
            // Ambre : coche ici mais refuse par le profil de la bobine.
            bool on = (mx[c] >> (i - 1)) & 1, allowed = (Output::all[i - 1].limits().channels >> c) & 1;
            // Canal absent du morceau : case sombre, cochee ou non.
            screen.fill(r.x, r.y, r.w, r.h, unused(c) ? (on ? GLOW : BG) : !on ? SURF2 : allowed ? ACCENT : WARN);
            if (unused(c)) screen.frame(r.x, r.y, r.w, r.h, SURF2);
        }
    }
    if (i > 0 && part[z] == 0)
    {
        Rect r = matrixRect(i - 1, -1, song);
        snprintf(s, sizeof(s), "B%d", i);
        screen.text(r.x, r.y, r.w, r.h, SMALL, ACCENT, BG, s);
    }
    part[z] = (part[z] + 1) % (16 / per);
    return part[z] == 0;
}

// --------------------------------------------------------------------- Wi-Fi
void UI::touchWifi(int64_t nowUS)
{
    bool toggle = wifiRect().has(px, py), code = codeRect().has(px, py), mode = modeRect().has(px, py), box = boxRect().has(px, py);
    if (!toggle && !code && !mode && !box)
    {
        return;
    }
    if (Safety::armedMask())
    {
        say("Disarm all coils", nowUS);
        return;
    }
    if (mode)
    {
        if (Net::mode() == Net::AP && !Net::hasBox())
        {
            say("Choose a router first", nowUS);
            return;
        }
        Net::requestMode(Net::mode() == Net::AP ? Net::BOX : Net::AP);
    }
    else if (box)
    {
        if (Net::state() != Net::OFF && Net::state() != Net::FAILED)
        {
            say("Turn Wi-Fi off first", nowUS);
            return;
        }
        Net::requestScan();
        listTop = 0;
        go(SCAN);
    }
    else if (code)
    {
        Net::requestNewPassword();
        say("New code", nowUS);
    }
    else if (Net::state() == Net::ON || Net::state() == Net::STARTING)
    {
        Net::requestOff();
    }
    else
    {
        Net::requestOn();
    }
}

bool UI::drawWifi(int i)
{
    static const char* const L[] = {"NETWORK", "CODE", "ADDRESS", "STATUS"};
    char s[48];
    if (i < 4)
    {
        int y = 78 + i * 58;
        switch (i)
        {
            case 0:  snprintf(s, sizeof(s), "%s", Net::network()[0] ? Net::network() : "-"); break;
            case 1:  snprintf(s, sizeof(s), "%s", Net::password()[0] ? Net::password() : "-"); break;
            case 2:  snprintf(s, sizeof(s), "%s", Net::address()); break;
            default:
                switch (Net::state())
                {
                    case Net::ON:
                        if (Net::mode() == Net::AP) snprintf(s, sizeof(s), "ACTIVE // %u", (unsigned) Net::clients());
                        else snprintf(s, sizeof(s), "ACTIVE");
                        break;
                    case Net::STARTING: snprintf(s, sizeof(s), "STARTING"); break;
                    case Net::STOPPING: snprintf(s, sizeof(s), "STOPPING"); break;
                    case Net::FAILED:   snprintf(s, sizeof(s), "FAILED"); break;
                    default:            snprintf(s, sizeof(s), "OFF"); break;
                }
        }
        screen.text(16, y, 190, 48, BIG, MUTED, BG, L[i], false);
        // Nom de box et adresse parfois longs.
        int font = Screen::textWidth(BIG, s) <= 440 ? BIG : SMALL;
        screen.text(212, y, 446, 48, font, ORANGE, SURF2, s);
    }
    else if (i == 4)
    {
        button(modeRect(), Net::mode() == Net::AP ? "MODE: PHONE" : "MODE: DESKTOP PC / ROUTER", Net::mode() == Net::BOX, SMALL);
        button(boxRect(), "CHOOSE ROUTER", false, SMALL);
    }
    else if (i == 5)
    {
        bool on = Net::state() == Net::ON || Net::state() == Net::STARTING;
        button(wifiRect(), on ? "TURN OFF" : "TURN ON", on);
        button(codeRect(), "NEW CODE", false, SMALL);
    }
    return true;
}

void UI::touchScan(int64_t nowUS)
{
    if (Net::scan() != Net::DONE)
    {
        return;
    }
    if (prevRect().has(px, py))
    {
        listTop = listTop >= LINES ? listTop - LINES : 0;
        return;
    }
    if (nextRect().has(px, py))
    {
        if (listTop + LINES < (int) Net::scanCount()) listTop += LINES;
        return;
    }
    if (newRect().has(px, py))
    {
        listTop = 0;
        Net::requestScan();
        return;
    }
    for (int i = 0; i < LINES; i++)
    {
        int k = listTop + i;
        if (k < (int) Net::scanCount() && listRect(i).has(px, py))
        {
            if (!Net::scanSecure(k))
            {
                say("Open network: refused", nowUS);
                return;
            }
            snprintf(boxName, sizeof(boxName), "%s", Net::scanName(k));
            openKeys(KEY_WIFI);
            return;
        }
    }
}

bool UI::drawScan(int i)
{
    if (i < LINES)
    {
        Rect r = listRect(i);
        int k = listTop + i;
        if (Net::scan() != Net::DONE || !Net::scanCount())
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            if (i == 0)
            {
                screen.text(r.x, r.y, r.w, r.h, SMALL, WARN, BG, Net::scan() == Net::DONE ? "No network found" : "Searching...", false);
            }
            return true;
        }
        if (k >= (int) Net::scanCount())
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            return true;
        }
        char s[48];
        snprintf(s, sizeof(s), "  %s", Net::scanName(k));
        screen.text(r.x, r.y, 460, r.h, SMALL, Net::scanSecure(k) ? TEXT : MUTED, SURF2, s, false);
        snprintf(s, sizeof(s), Net::scanSecure(k) ? "%d dBm" : "OPEN", Net::scanLevel(k));
        screen.text(r.x + 460, r.y, r.w - 460, r.h, SMALL, ORANGE, SURF2, s);
    }
    else if (i == LINES)
    {
        button(prevRect(), "<", false);
        button(nextRect(), ">", false);
        button(newRect(), "SEARCH", false);
    }
    return true;
}

// ---------------------------------------------------------------- lecteur
// Initiale pour le saut par lettre : 0 = chiffre ou signe, 1..26 = A..Z (accents compris).
int UI::initialOf(const char* n)
{
    uint8_t c = (uint8_t) n[0];
    if (c == 0xc3)
    {
        uint8_t d = (uint8_t) n[1] & ~0x20; // minuscules -> majuscules
        if (d >= 0x80 && d <= 0x85) return 1;
        if (d == 0x87) return 3;
        if (d >= 0x88 && d <= 0x8b) return 5;
        if (d >= 0x8c && d <= 0x8f) return 9;
        if (d == 0x91) return 14;
        if (d >= 0x92 && d <= 0x96) return 15;
        if (d >= 0x99 && d <= 0x9c) return 21;
        if (d == 0x9d || d == 0x9f) return 25;
        return 0;
    }
    if (c >= 'a' && c <= 'z') c -= 32;
    return c >= 'A' && c <= 'Z' ? c - 'A' + 1 : 0;
}

uint32_t UI::letters()
{
    if (letterCount != Player::count())
    {
        letterCount = Player::count();
        letterMask = 0;
        for (uint32_t k = 0; k < letterCount; k++) letterMask |= 1u << initialOf(Player::name(k));
    }
    return letterMask;
}

void UI::touchLetters(int64_t nowUS)
{
    for (int i = 0; i < 27; i++)
    {
        if (!letterRect(i).has(px, py))
        {
            continue;
        }
        for (uint32_t k = 0; k < Player::count(); k++)
        {
            if (initialOf(Player::name(k)) == i)
            {
                listTop = (int) k;
                go(PLAYER);
                return;
            }
        }
        say("No song at this letter", nowUS);
        return;
    }
}

bool UI::drawLetters(int i)
{
    if (i >= 3)
    {
        return true;
    }
    int z = Z_BODY + i;
    uint32_t mask = letters();
    for (int j = i * 9 + part[z] * 3; j < i * 9 + part[z] * 3 + 3; j++)
    {
        char t[2] = {j ? (char) ('A' + j - 1) : '#', 0};
        Rect r = letterRect(j);
        if ((mask >> j) & 1)
        {
            button(r, t, false);
        }
        else
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            screen.text(r.x, r.y, r.w, r.h, BIG, SURF2, BG, t);
        }
    }
    part[z] = (part[z] + 1) % 3;
    return part[z] == 0;
}

void UI::openSong(int k)
{
    if (k < 0 || k >= (int) Player::count())
    {
        return;
    }
    songIndex = k;
    songKeyV  = Settings::songKey(Player::name(k));
    const SongMap* m = Settings::song(songKeyV);
    memcpy(songM, m ? m->matrix : mc.matrix, sizeof(songM));
    if (m) memcpy(songT, m->tracks, sizeof(songT));
    else memset(songT, 0, sizeof(songT));
    songDirty = false;
    Player::requestInfo((uint32_t) k);
    go(SONG);
    say(m ? "Settings of this song" : "General settings (CHANNELS page)", pressUS);
}

void UI::touchSong(int64_t nowUS)
{
    if (songSaveRect().has(px, py))
    {
        Settings::Result r = Settings::saveSong(songKeyV, songM, songT);
        say(Settings::text(r), nowUS);
        if (r == Settings::Result::OK)
        {
            songDirty = false;
            syncMidi();
        }
        return;
    }
    if (songDefRect().has(px, py))
    {
        if (confirm(ASK_SONGDEF, "General settings? Tap again", nowUS))
        {
            Settings::Result r = Settings::saveSong(songKeyV, nullptr);
            say(r == Settings::Result::OK ? "General settings (CHANNELS page)" : Settings::text(r), nowUS);
            if (r == Settings::Result::OK)
            {
                memcpy(songM, mc.matrix, sizeof(songM));
                memset(songT, 0, sizeof(songT));
                songDirty = false;
                syncMidi();
            }
        }
        return;
    }
    if (songTracksRect().has(px, py))
    {
        trackTop = 0;
        go(TRACKS);
        return;
    }
    for (int c = 0; c < 16; c++)
    {
        if (!trackCellRect(c).has(px, py)) continue;
        // Noms des pistes qui jouent sur ce canal
        char s[sizeof(noticeBuf)];
        uint32_t m = chanTracks(c);
        int n = snprintf(s, sizeof(s), "Channel %d:", c + 1);
        if (!Player::infoReady(songIndex)) snprintf(s + n, sizeof(s) - n, " reading...");
        else if (!m) snprintf(s + n, sizeof(s) - n, " no tracks");
        for (int k = 0; k < 16 && m && n < (int) sizeof(s) - 1; k++)
        {
            if (!((m >> k) & 1)) continue;
            const char* nm = Player::infoTrack(k).name;
            n += snprintf(s + n, sizeof(s) - n, "%s %d %s", n > 10 ? "," : "", k + 1, nm[0] ? nm : "");
            if (n > (int) sizeof(s) - 1) n = sizeof(s) - 1;
        }
        say(s, nowUS);
        return;
    }
    if (songPlayRect().has(px, py))
    {
        if (startMidi(nowUS))
        {
            pickFile = songIndex;
            Player::play((uint32_t) songIndex);
        }
        return;
    }
    touchMatrix(nowUS);
}

// Ouvre le lecteur sur la page du titre en cours (ou choisi).
// Curseur : position du doigt -> premier titre affiche.
void UI::scrollTo(int y)
{
    const int n = (int) Player::count();
    if (n <= PLINES)
    {
        listTop = 0;
        return;
    }
    Rect r = scrollRect();
    int th = r.h * PLINES / n;
    if (th < 28) th = 28;
    float x = (float) (y - r.y - th / 2) / (r.h - th);
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    listTop = (int) (x * (n - PLINES) + 0.5f);
}

void UI::openPlayer()
{
    if (Player::card() != Player::READY && Player::state() != Player::PLAYING)
    {
        Player::requestScan(); // carte inseree depuis
    }
    int k = Player::current() >= 0 ? Player::current() : pickFile;
    listTop = k >= 0 && k < (int) Player::count() ? k / PLINES * PLINES : 0;
    go(PLAYER);
}

bool UI::startMidi(int64_t nowUS)
{
    if (Engine::isRunning(Engine::MIDI))
    {
        return true;
    }
    if (!Engine::start(Engine::MIDI))
    {
        say("Acknowledge the stop first", nowUS);
        return false;
    }
    return true;
}

// Barre du lecteur : abscisse -> date (s), bornee au morceau.
int UI::seekAt(int x) const
{
    Rect r = progRect();
    int64_t d = Player::durationS();
    int64_t v = (int64_t) (x - r.x) * d / r.w;
    return (int) (v < 0 ? 0 : v > d ? d : v);
}

void UI::touchPlayer(int64_t nowUS)
{
    const int n = (int) Player::count();
    if (midiLinkRect().has(px, py))
    {
        go(MIDI);
        return;
    }
    {
        Player::State st = Player::state();
        if (progRect().has(px, py) && Player::current() >= 0 && (st == Player::PLAYING || st == Player::PAUSED) && Player::durationS())
        {
            seekS = seekAt(px);
            screen.track(true);
            return;
        }
    }
    if (scrollRect().has(px, py) && n > PLINES)
    {
        dragList = true;
        screen.track(true);
        scrollTo(py);
        return;
    }
    if (loopRect().has(px, py))
    {
        loopOn = !loopOn;
        say(loopOn ? "Loop on" : "Loop off", nowUS);
        return;
    }
    if (shuffleRect().has(px, py))
    {
        shuffleOn = !shuffleOn;
        memset(played, 0, sizeof(played));
        rng ^= (uint32_t) nowUS | 1;
        say(shuffleOn ? "Shuffle on" : "Play in order", nowUS);
        return;
    }
    if (plPrevRect().has(px, py))
    {
        listTop = listTop >= PLINES ? listTop - PLINES : 0;
        return;
    }
    if (plNextRect().has(px, py))
    {
        if (listTop + PLINES < n) listTop += PLINES;
        return;
    }
    if (letterBtnRect().has(px, py) && n)
    {
        go(LETTERS);
        return;
    }
    if (!n)
    {
        if (scanRect().has(px, py) && Player::card() != Player::SCANNING)
        {
            Player::requestScan();
        }
        return;
    }
    if (endRect().has(px, py))
    {
        Player::stop();
        return;
    }
    if (songPrevRect().has(px, py) || songNextRect().has(px, py))
    {
        skipSong(songNextRect().has(px, py) ? 1 : -1, nowUS);
        return;
    }
    if (playRect().has(px, py))
    {
        Player::State st = Player::state();
        if (st == Player::PLAYING)
        {
            Player::pause();
        }
        else if (st == Player::PAUSED && Player::current() >= 0)
        {
            if (startMidi(nowUS)) Player::resume();
        }
        else if (n)
        {
            // Titre choisi ; s'il n'est pas coche et qu'une playlist existe : son premier titre.
            int k = pickFile < n ? pickFile : 0;
            if (plN && !checked(k) && nextChecked(-1) >= 0) k = nextChecked(-1);
            if (startMidi(nowUS))
            {
                pickFile = k;
                Player::play((uint32_t) k);
            }
        }
        else
        {
            Player::requestScan();
        }
        return;
    }
    for (int i = 0; i < PLINES; i++)
    {
        int k = listTop + i;
        if (k < n && plCheckRect(i).has(px, py))
        {
            // Cocher / decocher (playlist) ; enregistre seul, bobines desarmees.
            uint32_t key = Settings::songKey(Player::name(k));
            uint32_t j = 0;
            while (j < plN && plKeys[j] != key) j++;
            if (j < plN)
            {
                // Retire en gardant l'ordre : les suivants avancent d'une place.
                memmove(&plKeys[j], &plKeys[j + 1], (plN - j - 1) * sizeof(uint32_t));
                plN--;
            }
            else if (plN < Settings::MAX_PLAYLIST)
            {
                plKeys[plN++] = key;
            }
            else
            {
                say("Playlist full", nowUS);
                return;
            }
            plDirty = true;
            plChangedUS = nowUS;
            return;
        }
        if (k < n && plLineRect(i).has(px, py))
        {
            // Appui court : lire (au relachement). Appui long : reglages du morceau.
            pickFile = k;
            holdFile = k;
            screen.track(true);
            return;
        }
    }
}

static void clock(char* s, size_t n, uint32_t t)
{
    snprintf(s, n, "%lu:%02lu", (unsigned long) (t / 60), (unsigned long) (t % 60));
}

bool UI::drawPlayer(int i)
{
    if (i < PLINES)
    {
        Rect r = plLineRect(i);
        int k = listTop + i;
        if (k >= (int) Player::count())
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            if (i == 0 && !Player::count())
            {
                const char* t = Player::card() == Player::SCANNING ? "Reading the card..."
                              : Player::card() == Player::READY ? "No .mid file (root or midi folder)"
                              : Player::problem()[0] ? Player::problem() : "No SD card";
                screen.text(r.x, r.y, r.w, r.h, SMALL, WARN, BG, t, false);
            }
            return true;
        }
        // Ligne : numero, titre sans extension, origine ; le titre joue a un trait cyan.
        char s[64];
        bool now = Player::current() == k, picked = pickFile == k;
        screen.fill(r.x, r.y, r.w, r.h, now ? SURF2 : BG);
        screen.fill(r.x, r.y, 5, r.h, now ? ORANGE : picked ? ACCENT : BG);
        // Case de la playlist : vide, ou son numero de passage.
        {
            int at = plPos(k), cy = r.y + r.h / 2;
            screen.frame(r.x + 7, cy - 15, 38, 30, at >= 0 ? ACCENT : GLOW);
            if (at >= 0)
            {
                snprintf(s, sizeof(s), "%d", at + 1);
                screen.text(r.x + 9, cy - 13, 34, 26, SMALL, BG, ACCENT, s);
            }
            else
            {
                screen.fill(r.x + 9, cy - 13, 34, 26, now ? SURF2 : BG);
            }
        }
        snprintf(s, sizeof(s), "%d", k + 1);
        screen.text(r.x + 46, r.y, 40, r.h, SMALL, now ? ORANGE : GLOW, now ? SURF2 : BG, s);
        snprintf(s, sizeof(s), "%s", Player::name(k));
        size_t n = strlen(s);
        if (n > 4 && !strcasecmp(s + n - 4, ".mid")) s[n - 4] = 0;
        else if (n > 5 && !strcasecmp(s + n - 5, ".midi")) s[n - 5] = 0;
        fitText(s, SMALL, r.w - 180);
        screen.text(r.x + 90, r.y, r.w - 180, r.h, SMALL, now ? ORANGE : picked ? TEXT : MUTED, now ? SURF2 : BG, s, false);
        bool memo = k < (int) Player::memory();
        screen.text(r.x + r.w - 84, r.y + 9, 76, r.h - 18, SMALL, memo ? GLOW : WARN, now ? SURF2 : BG, memo ? "MEM" : "SD");
        screen.fill(r.x, r.y + r.h + 2, r.w, 1, GLOW);
        return true;
    }
    if (i == PLINES)
    {
        char s[96], a[12], b[12];
        static const char* const ST[] = {"STOPPED", "PLAYING", "PAUSE", "END", "ERROR"};
        int cur = Player::current();
        // Etat, titre ; titre coche : sa place dans la playlist. Sinon, la taille de la playlist.
        char pl[24] = "";
        if (cur >= 0 && checked(cur))
        {
            snprintf(pl, sizeof(pl), "  [%d/%lu]", plPos(cur) + 1, (unsigned long) plN);
        }
        else if (cur < 0 && plN)
        {
            snprintf(pl, sizeof(pl), "  playlist: %lu", (unsigned long) plN);
        }
        char t[80];
        snprintf(t, sizeof(t), "%s", cur >= 0 ? Player::name(cur) : "");
        fitText(t, SMALL, 430 - Screen::textWidth(SMALL, ST[Player::state() < 5 ? Player::state() : 0]) - Screen::textWidth(SMALL, pl) - 16);
        snprintf(s, sizeof(s), "%s  %s%s", ST[Player::state() < 5 ? Player::state() : 0], t, pl);
        screen.text(16, 326, 430, 24, SMALL, Player::state() == Player::PLAYING ? ORANGE : TEXT, BG, s, false);
        // Barre de progression du morceau ; doigt pose : la date visee.
        const uint32_t pos = seekS >= 0 ? (uint32_t) seekS : Player::positionS();
        {
            uint32_t dur = Player::durationS();
            int w = 430, done = dur ? (int) ((uint64_t) (pos < dur ? pos : dur) * (w - 2) / dur) : 0;
            uint16_t c = seekS >= 0 ? TEXT : Player::state() == Player::PAUSED ? WARN : ORANGE;
            screen.frame(16, 351, w, 12, GLOW);
            if (done > 0) screen.fill(17, 352, done, 10, c);
            if (done < w - 2) screen.fill(17 + done, 352, w - 2 - done, 10, BG);
        }
        clock(a, sizeof(a), pos);
        clock(b, sizeof(b), Player::durationS());
        const char* why = Player::problem()[0] ? Player::problem() : Player::state() == Player::PLAYING ? midiHint() : "";
        snprintf(s, sizeof(s), "%s / %s   %s", a, b, why);
        screen.text(16, 364, 430, 24, SMALL, Player::problem()[0] ? WARN : MUTED, BG, s, false);
        return true;
    }
    if (i == PLINES + 1)
    {
        // Boucle, aleatoire (pleins quand actifs), lettres : un paquet chacun.
        int z = Z_BODY + PLINES + 1;
        if (part[z] == 0) { button(loopRect(), "", loopOn); drawModeIcon(loopRect(), false, loopOn ? BG : ACCENT); }
        if (part[z] == 1) { button(shuffleRect(), "", shuffleOn); drawModeIcon(shuffleRect(), true, shuffleOn ? BG : ACCENT); }
        if (part[z] == 2) button(letterBtnRect(), "A-Z", false, SMALL);
        part[z] = (part[z] + 1) % 3;
        return part[z] == 0;
    }
    if (i == PLINES + 2)
    {
        Player::State st = Player::state();
        if (!Player::count())
        {
            button(scanRect(), "SEARCH", false, SMALL);
        }
        else
        {
            // Precedent, lecture / pause (meme logo que le lancement), suivant : trois paquets.
            int z = Z_BODY + PLINES + 2;
            if (part[z] == 0)
            {
                screen.fill(scanRect().x, scanRect().y, scanRect().w, scanRect().h, BG);
                button(songPrevRect(), "", false);
                drawSkipIcon(songPrevRect(), -1);
                part[z] = 1;
                return false;
            }
            if (part[z] == 1)
            {
                button(playRect(), "", false);
                drawRunIcon(playRect(), st == Player::PLAYING);
                part[z] = 2;
                return false;
            }
            part[z] = 0;
            button(songNextRect(), "", false);
            drawSkipIcon(songNextRect(), 1);
        }
        button(endRect(), "STOP", false, SMALL);
        return true;
    }
    if (i == PLINES + 3)
    {
        button(midiLinkRect(), "MIDI", true);
        return true;
    }
    if (i == PLINES + 4)
    {
        // Curseur de defilement : sa taille montre la part visible, sa place l'endroit.
        Rect r = scrollRect();
        const int n = (int) Player::count();
        int z = Z_BODY + PLINES + 4;
        for (int d = 0; d < 2 && part[z] < 2; d++) // fleches : page precedente (haut), suivante (bas)
        {
            if (d != part[z]) continue;
            Rect a = d ? plNextRect() : plPrevRect();
            bool can = d ? listTop + PLINES < n : listTop > 0;
            screen.fill(a.x, a.y, a.w, a.h, BG);
            screen.frame(a.x, a.y, a.w, a.h, can ? ACCENT : GLOW);
            int cx = a.x + a.w / 2, cy = a.y + a.h / 2;
            for (int k = 0; k < 6; k++)
            {
                int w = 2 + k * 4;
                screen.fill(cx - w / 2, d ? cy + 5 - k * 2 : cy - 6 + k * 2, w, 2, can ? ACCENT : GLOW);
            }
        }
        if (part[z] < 2)
        {
            part[z]++;
            return false;
        }
        part[z] = 0;
        screen.fill(r.x, r.y, r.w, r.h, SURF2);
        if (n > PLINES)
        {
            int th = r.h * PLINES / n;
            if (th < 28) th = 28;
            int y = r.y + (r.h - th) * listTop / (n - PLINES);
            screen.fill(r.x + 4, y, r.w - 8, th, ACCENT);
        }
        return true;
    }
    return true;
}

// Reglages venus du web : memes bornes qu'a l'ecran, jamais d'armement.
void UI::remote(const WebCommand& c)
{
    uint32_t v = c.value;
    const uint32_t n = Player::count();
    auto msg = [this](const char* t) { snprintf(wMsg, sizeof(wMsg), "%s", t); wMsgUS = 1; };
    switch (c.type)
    {
        // --- morceaux : jamais de lancement du mode MIDI ni d'armement depuis le web
        case WebCommand::PLAY:
            if (v < n)
            {
                pickFile = (int) v;
                Player::play(v);
                msg(Engine::isRunning(Engine::MIDI) ? "" : "Start MIDI mode on the screen");
            }
            break;
        case WebCommand::PAUSE:     Player::pause(); break;
        case WebCommand::RESUME:
            Player::resume();
            if (!Engine::isRunning(Engine::MIDI)) msg("Start MIDI mode on the screen");
            break;
        case WebCommand::STOP_SONG: Player::stop(); break;
        case WebCommand::SEEK:
            if (Player::current() >= 0 && (Player::state() == Player::PLAYING || Player::state() == Player::PAUSED)) Player::seek(v);
            break;
        case WebCommand::SONG_SEL:
            if (v < n)
            {
                wSel = (int) v;
                const SongMap* m = Settings::song(Settings::songKey(Player::name(v)));
                memcpy(wM, m ? m->matrix : mc.matrix, sizeof(wM));
                if (m) memcpy(wT, m->tracks, sizeof(wT));
                else memset(wT, 0, sizeof(wT));
                wOwn = m != nullptr;
                wDirty = false;
                msg("");
                Player::requestInfo(v);
            }
            break;
        case WebCommand::SONG_TRACK:
            if (wSel >= 0 && c.field < 16 && v <= SongMap::MUTE)
            {
                wT[c.field] = (uint8_t) v;
                wDirty = true;
                syncMidi();
            }
            break;
        case WebCommand::SONG_CELL:
            if (wSel >= 0 && c.field < 16 && c.coil >= 0 && c.coil < (int) COIL_COUNT)
            {
                wM[c.field] = (uint8_t) (v ? wM[c.field] | 1 << c.coil : wM[c.field] & ~(1 << c.coil));
                wDirty = true;
                syncMidi();
            }
            break;
        case WebCommand::SONG_SAVE:
        case WebCommand::SONG_GENERAL:
            if (wSel >= 0 && wSel < (int) n)
            {
                bool general = c.type == WebCommand::SONG_GENERAL;
                Settings::Result r = Settings::saveSong(Settings::songKey(Player::name(wSel)), general ? nullptr : wM, general ? nullptr : wT);
                msg(r == Settings::Result::OK ? (general ? "General settings (CHANNELS page)" : "Saved") : Settings::text(r));
                if (r == Settings::Result::OK)
                {
                    if (general)
                    {
                        memcpy(wM, mc.matrix, sizeof(wM));
                        memset(wT, 0, sizeof(wT));
                    }
                    wOwn = !general;
                    wDirty = false;
                    syncMidi();
                }
            }
            break;
        case WebCommand::STOP_RUN:
            Engine::stop();
            break;
        case WebCommand::NOTE:
        {
            setAllNotes(v); // page web : % de l'ontime max, toutes les bobines
            break;
        }
        case WebCommand::TRANSIENT:
        {
            static const uint32_t HI[] = {HARD_MAX_ONTIME_US, TransientParams::MAX_FREQ, TransientParams::MAX_CYCLES, TransientParams::MAX_PAUSE};
            if (c.field > 3 || c.coil >= NC) return;
            if (v > HI[c.field]) v = HI[c.field];
            if (c.field == 1 && v < TransientParams::MIN_FREQ) v = TransientParams::MIN_FREQ;
            if (c.coil < 0)
            {
                field(p, c.field) = v;
            }
            for (int i = 0; i < (int) COIL_COUNT; i++)
            {
                if (c.coil < 0 || c.coil == i) field(q[i], c.field) = v;
            }
            clampTransient();
            for (uint32_t i = 0; i < COIL_COUNT; i++)
            {
                Engine::setTransient(i, q[i]);
            }
            break;
        }
    }
}

void UI::publish(int64_t nowUS)
{
    static WebState w;
    w.uptimeS    = (uint32_t) (nowUS / 1000000);
    w.armed      = Safety::armedMask();
    w.trips      = Safety::tripCauses();
    w.conditions = Safety::activeConditions();
    w.voices     = Engine::voices();
    w.bytesUSB   = Engine::bytes(Engine::USB);
    w.bytesDIN   = Engine::bytes(Engine::DIN);
    w.noteOntime = note;
    w.running    = Engine::isRunning();
    w.coils      = (uint8_t) NC;
    w.mode       = Engine::mode();
    for (uint32_t i = 0; i < COIL_COUNT; i++)
    {
        const CoilLimits& l = Output::all[i].limits();
        snprintf(w.coil[i].profile, sizeof(w.coil[i].profile), "%s", Settings::coilName(i)); // nom de la bobine
        w.coil[i].maxOntime = l.maxOntimeUS;
        w.coil[i].maxDuty   = l.maxDutyPerm;
        w.coil[i].duty      = dutyPerm[i];
        w.coil[i].notes     = shownNotes[i];
        for (int k = 0; k < 4; k++) w.coil[i].p[k] = field(q[i], k);
    }
    // Morceaux
    WebState::Song& g = w.song;
    int cur = Player::current();
    g.state   = Player::state();
    g.current = (int16_t) cur;
    g.posS    = Player::positionS();
    g.durS    = Player::durationS();
    g.count   = (uint16_t) Player::count();
    g.memory  = (uint16_t) Player::memory();
    snprintf(g.title, sizeof(g.title), "%s", cur >= 0 ? Player::name(cur) : "");
    snprintf(g.problem, sizeof(g.problem), "%s", Player::problem()[0] ? Player::problem() : Player::state() == Player::PLAYING ? midiHint() : "");
    if (wSel >= (int) g.count) wSel = -1; // liste changee (carte)
    g.sel   = (int16_t) wSel;
    g.ready = wSel >= 0 && Player::infoReady(wSel);
    g.own   = wOwn;
    g.dirty = wDirty;
    memcpy(g.matrix, wM, sizeof(g.matrix));
    g.tracks = 0;
    for (uint32_t k = 0; g.ready && k < Player::infoTracks() && k < 16; k++)
    {
        const Smf::TrackInfo& t = Player::infoTrack(k);
        memcpy(g.track[k].name, t.name, sizeof(g.track[k].name));
        g.track[k].notes = t.notes;
        g.track[k].chans = t.chans;
        g.track[k].map   = wT[k];
        g.tracks = (uint8_t) (k + 1);
    }
    if (wMsgUS && wMsgUS++ > 25) // environ 5 s
    {
        wMsg[0] = 0;
        wMsgUS = 0;
    }
    snprintf(g.msg, sizeof(g.msg), "%s", wMsg);
    WebBridge::setState(w);
}

void UI::touchChans()
{
    uint16_t before = edit.channels;
    for (int c = 0; c < 16; c++)
    {
        if (chanRect(c).has(px, py)) edit.channels ^= 1 << c;
    }
    if (allRect().has(px, py))  edit.channels = 0xffff;
    if (noneRect().has(px, py)) edit.channels = 0;
    if (edit.channels != before)
    {
        dirty = true;
    }
}

bool UI::drawChans(int i)
{
    if (i < 4)
    {
        for (int c = i * 4; c < i * 4 + 4; c++)
        {
            char s[4];
            snprintf(s, sizeof(s), "%d", (c & 15) + 1);
            button(chanRect(c), s, (edit.channels >> c) & 1);
        }
    }
    else if (i == 4)
    {
        button(allRect(), "ALL", false);
        button(noneRect(), "NONE", false);
    }
    return true;
}

// Noms des bobines qui utilisent la PERSO n (« Tesla A, Bobine 3 ») ; nombre de bobines.
int UI::coilsUsing(int n, char* out, size_t size) const
{
    int count = 0;
    size_t k = 0;
    out[0] = 0;
    for (int c = 0; c < NC && k < size; c++)
    {
        if (lib.use[c] == n)
        {
            k += (size_t) snprintf(out + k, size - k, count ? ", %s" : "%s", Settings::coilName((uint32_t) c));
            count++;
        }
    }
    return count;
}

// Gauche : les 6 enveloppes systeme ; droite : les PERSO (et les bobines qui les utilisent).
bool UI::drawEnvs(int i)
{
    if (i < 12)
    {
        Rect r = envCellRect(i);
        const bool user = i >= 6;
        const int k = i - 6;
        if (user && !((lib.used >> k) & 1))
        {
            screen.fill(r.x, r.y, r.w, r.h, BG);
            return true;
        }
        const Envelope& e = user ? lib.user[k] : mc.env[i];
        char s[64], t[128] = "";
        if (user)
        {
            snprintf(s, sizeof(s), "  USER %d", k + 1);
            coilsUsing(k + 1, t, sizeof(t)); // noms des bobines qui l'utilisent
            fitText(t, SMALL, r.w - 104);
        }
        else
        {
            snprintf(s, sizeof(s), "  %s", MidiConfig::envName(i));
            if (mc.envMode == i + 1) snprintf(t, sizeof(t), "IN USE"); // instrument choisi
        }
        screen.text(r.x, r.y, 96, 22, SMALL, TEXT, SURF2, s, false);
        screen.text(r.x + 96, r.y, r.w - 96, 22, SMALL, ACCENT, SURF2, t, false);
        int n = snprintf(s, sizeof(s), "  A %u  D %u  S %u %%  R %u", e.attackMS, e.decayMS, e.sustainPct, e.releaseMS);
        if (e.amountPct() < 100) snprintf(s + n, sizeof(s) - n, "  AMT %u %%", (unsigned) e.amountPct());
        screen.text(r.x, r.y + 22, r.w, 23, SMALL, ORANGE, SURF2, s, false);
    }
    else if (i == 12)
    {
        // Trois boutons, meme taille de texte ; NOUVELLE ENVELOPPE avec un « + ».
        Rect r = newEnvRect();
        const char* lbl = "NEW ENVELOPE";
        const int tw = Screen::textWidth(SMALL, lbl), x0 = r.x + (r.w - (tw + 34)) / 2, cy = r.y + r.h / 2;
        screen.fill(r.x, r.y, r.w, r.h, BG);
        screen.fill(x0, cy - 2, 22, 4, ACCENT);
        screen.fill(x0 + 9, cy - 11, 4, 22, ACCENT);
        screen.text(x0 + 32, r.y + 2, tw + 4, r.h - 4, SMALL, ACCENT, BG, lbl);
        neon(r, ACCENT, GLOW);
        button(autoRect(), "AUTO", mc.envMode == 0, SMALL); // instrument : suit le morceau
        button(newRect(), "DEFAULTS", false, SMALL);
    }
    return true;
}

// ------------------------------------------------------------- enveloppe
// Position (0..1) d'un potentiometre. Temps : courbe carree (precis dans les petites valeurs).
static float knobPos(const Envelope& e, int k)
{
    switch (k)
    {
        case 0:  return e.amountPct() / 100.0f;
        case 1:  return sqrtf(e.attackMS / (float) Envelope::MAX_ATTACK);
        case 2:  return sqrtf(e.decayMS / (float) Envelope::MAX_DECAY);
        case 3:  return e.sustainPct / 100.0f;
        default: return sqrtf(e.releaseMS / (float) Envelope::MAX_RELEASE);
    }
}

static void knobSet(Envelope& e, int k, float p)
{
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    switch (k)
    {
        case 0:  e.neutralPct = (uint8_t) (100 - (int) (p * 100 + 0.5f)); break;
        case 1:  e.attackMS = (uint16_t) (Envelope::MAX_ATTACK * p * p + 0.5f); break;
        case 2:  e.decayMS = (uint16_t) (Envelope::MAX_DECAY * p * p + 0.5f); break;
        case 3:  e.sustainPct = (uint8_t) (p * 100 + 0.5f); break;
        default: e.releaseMS = (uint16_t) (Envelope::MAX_RELEASE * p * p + 0.5f); break;
    }
}

static void knobText(const Envelope& e, int k, char* s, size_t n)
{
    uint32_t v = k == 0 ? e.amountPct() : k == 1 ? e.attackMS : k == 2 ? e.decayMS : k == 3 ? e.sustainPct : e.releaseMS;
    if (k == 0 || k == 3) snprintf(s, n, "%u %%", (unsigned) v);
    else if (v >= 1000) snprintf(s, n, "%u.%02u s", (unsigned) (v / 1000), (unsigned) (v % 1000 / 10));
    else snprintf(s, n, "%u ms", (unsigned) v);
}

// Forme du signal : niveau de sortie (Amount compris) sur un appui type,
// maintien affiche puis relachement. 49 points.
static constexpr int ENV_PTS = 49;
static void envCurve(const Envelope& e, float out[ENV_PTS], float& offAt)
{
    const float A = e.attackMS, D = e.decayMS, Rl = e.releaseMS, S = e.sustainPct / 100.0f;
    float hold = 0.3f * (A + D + Rl);
    if (hold < 200) hold = 200;
    float T = A + D + hold + Rl * (S > 0 ? S : 0.05f);
    if (T < 1) T = 1;
    offAt = (A + D + hold) / T;
    for (int k = 0; k < ENV_PTS; k++)
    {
        float t = T * k / (ENV_PTS - 1), lvl;
        bool rel = t >= A + D + hold;
        if (t < A) lvl = A > 0 ? t / A : 1;
        else if (t < A + D) lvl = 1 - (1 - S) * (t - A) / (D > 0 ? D : 1);
        else if (!rel) lvl = S;
        else lvl = Rl > 0 ? S - (t - (A + D + hold)) / Rl : 0;
        if (lvl < 0) lvl = 0;
        out[k] = e.shape(lvl, rel);
    }
}

// Zone 0 : fond de l'affichage ; 1..4 : courbe ; 5..9 : faders (2 paquets chacun) ; 10 : ligne du bas.
bool UI::drawEnvEdit(int i)
{
    const Envelope& e = curEnv();
    const int gx = 24, gy = 76, gw = 454, gh = 118; // a droite : ENREGISTRER / SUPPRIMER
    if (i == 0)
    {
        screen.fill(16, 68, 470, 134, BG);
        screen.frame(16, 68, 470, 134, GLOW);
        screen.fill(gx, gy + gh, gw, 1, GLOW);           // zero
        float c[ENV_PTS], off;
        envCurve(e, c, off);
        int xo = gx + (int) (off * gw);
        for (int y = gy; y < gy + gh; y += 8) screen.fill(xo, y, 1, 4, MUTED); // relachement de la touche
        return true;
    }
    if (i <= 4)
    {
        // 12 segments par zone, en deux paquets de 6 (trait double).
        float c[ENV_PTS], off;
        envCurve(e, c, off);
        const int zc = Z_BODY + i, k0 = (i - 1) * 12 + part[zc] * 6;
        part[zc] ^= 1;
        for (int k = k0; k < k0 + 6 && k + 1 < ENV_PTS; k++)
        {
            int x0 = gx + gw * k / (ENV_PTS - 1), x1 = gx + gw * (k + 1) / (ENV_PTS - 1);
            int y0 = gy + gh - (int) (c[k] * gh), y1 = gy + gh - (int) (c[k + 1] * gh);
            screen.line(x0, y0, x1, y1, ORANGE);
            screen.line(x0, y0 - 1, x1, y1 - 1, ORANGE);
        }
        return part[zc] == 0;
    }
    const bool user = page == ENVEDIT && envIndex >= (int) MidiConfig::ENVELOPES;
    if (i == 10)
    {
        // Ligne du bas : bobines (noms) qui recoivent l'enveloppe, deux paquets de trois.
        if (page == ENVEDIT && !user)
        {
            screen.text(16, 392, 642, 46, SMALL, MUTED, BG, "SYSTEM ENVELOPE (READ ONLY)  //  CREATE: NEW ENVELOPE");
            return true;
        }
        const int z10 = Z_BODY + 10, ph = part[z10];
        part[z10] ^= 1;
        if (!ph) screen.fill(16, 392, 642, 46, BG);
        const int n = envIndex - (int) MidiConfig::ENVELOPES + 1;
        for (int c = ph * 3; c < NC && c < ph * 3 + 3; c++)
        {
            char t[48];
            snprintf(t, sizeof(t), "%s", Settings::coilName((uint32_t) c));
            fitText(t, SMALL, envCoilRect(c).w - 10);
            const bool on = user ? lib.use[c] == n : (assignMask >> c) & 1;
            button(envCoilRect(c), t, on, SMALL);
        }
        return ph == 1;
    }
    if (i == 11)
    {
        // Colonne de droite : ENREGISTRER (nouvelle), SUPPRIMER (PERSO), rien (systeme).
        screen.fill(494, 68, 164, 134, BG);
        if (page == ENVNEW)
        {
            button(envActionRect(), "SAVE", false, SMALL);
        }
        else if (user)
        {
            button(envActionRect(), "DELETE", false, SMALL);
        }
        else
        {
            const bool on = mc.envMode == envIndex + 1;
            button(envActionRect(), on ? "IN USE" : "USE", on, SMALL);
            screen.text(494, 136, 164, 30, SMALL, MUTED, BG, on ? "tap: AUTO" : "for all notes");
        }
        return true;
    }
    if (i > 9)
    {
        return true;
    }
    const int k = i - 5;
    char s[24];
    knobText(e, k, s, sizeof(s));
    return drawFader(Z_BODY + i, knobRect(k), FADER_TOP, FADER_BOTTOM, KNOB_NAME[k], knobPos(e, k), s, knobValueRect(k), envEditable(), knobK == k);
}

// Fader : nom, rail gradue, niveau (barre orange), curseur, valeur. Deux paquets.
bool UI::drawFader(int z, const Rect& r, int top, int bottom, const char* name, float p, const char* value, const Rect& v, bool live, bool held)
{
    const int cx = r.x + r.w / 2;
    const int ty = bottom - (int) (p * (bottom - top) + 0.5f);
    if (part[z] == 0)
    {
        screen.fill(r.x, r.y, r.w, r.h, BG);
        screen.text(r.x, r.y, r.w, 22, SMALL, live ? TEXT : MUTED, BG, name);
        screen.fill(cx - 3, top, 7, bottom - top + 1, SURF2);
        screen.frame(cx - 4, top - 1, 9, bottom - top + 3, GLOW);
        for (int j = 0; j <= 10; j += 2) // graduations tous les 20 % (taille du paquet)
        {
            int y = bottom - j * (bottom - top) / 10;
            int w = j % 5 ? 8 : 14;
            screen.fill(cx - 12 - w, y, w, 1, GLOW);
            if (!(j % 5)) screen.fill(cx + 13, y, w, 1, GLOW);
        }
        part[z] = 1;
        return false;
    }
    part[z] = 0;
    if (ty < bottom) screen.fill(cx - 2, ty, 5, bottom - ty + 1, live ? ORANGE : MUTED);
    const int col = held ? ACCENT : live ? TEXT : MUTED;
    screen.fill(cx - 26, ty - 7, 53, 15, SURF2);
    screen.frame(cx - 26, ty - 7, 53, 15, col);
    screen.fill(cx - 20, ty, 41, 1, col);
    if (value) screen.text(v.x, v.y, v.w, v.h, SMALL, live ? ORANGE : MUTED, BG, value);
    return true;
}

int UI::noteAt(int y) const
{
    const int rows = viewHi - viewLo + 1, h = rowH(), bottom = ROLL_Y + ROLL_H;
    if (y >= bottom || y < bottom - rows * h) return -1;
    return viewLo + (bottom - 1 - y) / h;
}

// Etendue de la grille : celle du morceau en lecture (2 octaves au moins), sinon C2..B5 et les
// notes entendues depuis l'arrivee sur la page ; 3 pixels par ligne au moins.
void UI::rollView()
{
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        for (int k = 0; k < 3; k++)
        {
            const uint32_t v = (shownNotes[c] >> (8 * k)) & 0xff;
            if (v == 0xff || (v & 0x80)) continue;
            if ((int) v < heardLo) heardLo = (int) v;
            if ((int) v > heardHi) heardHi = (int) v;
        }
    }
    uint32_t slo, shi;
    Engine::songRange(slo, shi);
    int a = shi > slo ? (int) slo : heardLo < 36 ? heardLo : 36;
    int b = shi > slo ? (int) shi : heardHi > 83 ? heardHi : 83;
    while (b - a + 1 < 24)
    {
        if (a > 0) a--;
        if (b - a + 1 < 24 && b < 127) b++;
    }
    const int most = ROLL_H / 3;
    if (b - a + 1 > most)
    {
        a = (a + b + 1) / 2 - most / 2;
        if (a < 0) a = 0;
        if (a + most - 1 > 127) a = 128 - most;
        b = a + most - 1;
    }
    viewLo = a;
    viewHi = b;
}

void UI::dragKeys(int note)
{
    memcpy(keySel, selBefore, sizeof(keySel));
    const int a = keyFrom < note ? keyFrom : note, b = keyFrom < note ? note : keyFrom;
    for (int n = a; n <= b; n++) choose(n, keyDrag);
    keyLast = note;
}

// Cote gauche de la grille. Paquet 0 : grille effacee, noms des do ; puis 12 lignes par paquet :
// colonne des notes (choisie : accent ; imposee : couleur de sa bobine ; sinon touche de piano).
bool UI::drawRollSide(int part)
{
    const int h = rowH(), rows = viewHi - viewLo + 1;
    if (part == 0)
    {
        screen.fill(ROLL_X, ROLL_Y, ROLL_W, ROLL_H, BG);
        sweepCol = -1;
        char s[6];
        for (int n = viewLo; n <= viewHi; n++)
        {
            if (n % 12) continue;
            int y = rowY(n) + h / 2 - 10;
            y = y < ROLL_Y ? ROLL_Y : y > ROLL_Y + ROLL_H - 20 ? ROLL_Y + ROLL_H - 20 : y;
            snprintf(s, sizeof(s), "C%d", n / 12 - 1);
            screen.text(ROLL_X, y, ROLL_LABEL_W, 20, SMALL, MUTED, BG, s, false);
            screen.fill(ROLL_STRIP_X + ROLL_STRIP_W, rowY(n) + h - 1, ROLL_GRID_X - ROLL_STRIP_X - ROLL_STRIP_W, 1, MUTED); // repere
        }
        return false;
    }
    for (int n = viewLo + (part - 1) * 12; n < viewLo + part * 12 && n <= viewHi; n++)
    {
        const uint32_t c = keys.coil((uint32_t) n);
        const uint16_t col = keyChosen(n) ? ACCENT : c ? COIL_HUE[c - 1] : blackNote(n) ? ROW_BLACK : ROW_WHITE;
        screen.fill(ROLL_STRIP_X, rowY(n), ROLL_STRIP_W, h > 3 ? h - 1 : h, col);
    }
    return viewLo + part * 12 > viewHi || part * 12 >= rows;
}

// Defile : une colonne par pas de temps, de gauche a droite puis on recommence (comme un
// oscilloscope) ; chaque note jouee a la couleur de la bobine qui la joue, un trait marque la
// colonne suivante. Rien ne joue : les colonnes vides ne sont pas redessinees.
void UI::drawSweep()
{
    constexpr int cols = (ROLL_W - (ROLL_GRID_X - ROLL_X)) / ROLL_COL_W;
    static uint32_t usedBits[(cols + 31) / 32]; // colonne a effacer au prochain passage (bits : DRAM comptee)
    auto used = [](int k) { return (usedBits[k >> 5] >> (k & 31)) & 1; };
    auto mark = [](int k, bool on) { if (on) usedBits[k >> 5] |= 1u << (k & 31); else usedBits[k >> 5] &= ~(1u << (k & 31)); };
    const int64_t step = screen.baud() > Screen::SLOW_BAUD ? 50000 : 100000;
    const int col = (int) ((drawUS / step) % cols);
    const int h = rowH(), rows = viewHi - viewLo + 1, top = ROLL_Y + ROLL_H - rows * h;
    bool playing = false;
    for (int c = 0; c < NC; c++) playing |= shownNotes[c] != Synth::NO_NOTES;
    if (sweepCol < 0)
    {
        memset(usedBits, 0, sizeof(usedBits)); // grille effacee
        sweepCol = (col + cols - 1) % cols;
    }
    for (int k = 0; sweepCol != col && k < 4; k++)
    {
        sweepCol = (sweepCol + 1) % cols;
        const int x = ROLL_GRID_X + sweepCol * ROLL_COL_W;
        if (!playing && !used(sweepCol)) continue;
        screen.fill(x, top, ROLL_COL_W, rows * h, BG);
        mark(sweepCol, false);
        // Bobines armees de chaque note jouee ; plusieurs bobines sur la meme note : rayures (une
        // colonne a la couleur de chacune, a tour de role). Aucune bobine armee ne la joue : gris.
        uint8_t val[3 * COIL_COUNT], who[3 * COIL_COUNT];
        int nv = 0;
        for (int c = 0; c < NC; c++)
        {
            for (int j = 0; j < 3; j++)
            {
                const int v = (int) ((shownNotes[c] >> (8 * j)) & 0xff);
                if (v == 0xff || (v & 0x80) || v < viewLo || v > viewHi) continue;
                int m = 0;
                while (m < nv && val[m] != v) m++;
                if (m == nv) { val[nv] = (uint8_t) v; who[nv++] = 0; }
                if (Safety::isArmed(c)) who[m] |= (uint8_t) (1u << c);
            }
        }
        for (int m = 0; m < nv; m++)
        {
            uint16_t col = MUTED;
            if (who[m])
            {
                int pick = sweepCol % __builtin_popcount(who[m]), c = 0;
                for (; c < NC; c++) if (((who[m] >> c) & 1) && pick-- == 0) break;
                col = COIL_HUE[c];
            }
            screen.fill(x, rowY(val[m]), ROLL_COL_W, h > 3 ? h - 1 : h, col);
            mark(sweepCol, true);
        }
    }
    sweepCol = col;
    if (playing)
    {
        const int next = (col + 1) % cols;
        screen.fill(ROLL_GRID_X + next * ROLL_COL_W, top, 1, rows * h, GLOW);
        mark(next, true);
    }
}

// Tableau MIDI pro. Zone 0 : fader ONTIME ; 1 : cote gauche de la grille ;
// 3 : defile des notes ; 7 : CANAUX, LECTEUR, ENVELOPPES (le triangle est a cote) ;
// 8 : etat.
bool UI::drawMidiPro(int i)
{
    char s[64];
    if (i == 0)
    {
        snprintf(s, sizeof(s), "%lu %%", (unsigned long) shownNote());
        // Pas de valeur sous le fader (place) : elle remplace le nom tant que le doigt est dessus.
        return drawFader(Z_BODY, proFaderRect(0), PRO_TOP, PRO_BOTTOM, proK == 0 ? s : "ONTIME", shownNote() / 100.0f,
                         nullptr, Rect{0, 0, 0, 0}, true, proK == 0);
    }
    if (i == 1)
    {
        const int z = Z_BODY + 1;
        const bool done = drawRollSide(part[z]);
        part[z] = done ? 0 : part[z] + 1;
        return done;
    }
    switch (i)
    {
        case 3:
            drawSweep();
            return true;
        case 7:
        {
            // CANAUX et ENVELOPPES discrets (texte gris, sans cadre) ; LECTEUR reste un bouton.
            const Rect c = channelsRect(), g = gearRect();
            screen.fill(c.x, c.y, c.w, c.h, BG);
            screen.text(c.x, c.y, c.w, c.h, SMALL, MUTED, BG, "CHANNELS");
            button(playerLinkRect(), "PLAYER", false, SMALL);
            screen.fill(g.x, g.y, g.w, g.h, BG);
            screen.text(g.x, g.y, g.w, g.h, SMALL, MUTED, BG, "ENVELOPES");
            return true;
        }
        case 8:
            // Pourquoi rien ne joue : sous l'etat general.
            screen.text(ackRect().x, 58, ackRect().w, 22, SMALL, lampLit ? ORANGE : WARN, BG, midiHint());
            return true;
        default:
            return true;
    }
}

void UI::pushKeys()
{
    static const KeyMap none = {};
    Engine::setKeys(proLayout ? keys : none);
}

// Notes choisies sur la grille -> bobine touchee. Si elles etaient deja toutes a cette bobine,
// elles retournent en AUTO (repartition habituelle : canaux, registres).
void UI::assignKeys(int coil, int64_t nowUS)
{
    if (!anyChosen() || coil < 0) return;
    bool already = true;
    for (int k = 0; k < 128; k++) if (keyChosen(k)) already &= keys.coil((uint32_t) k) == (uint32_t) coil + 1;
    uint32_t n = 0;
    for (int k = 0; k < 128; k++)
    {
        if (!keyChosen(k)) continue;
        keys.set((uint32_t) k, already ? 0 : (uint32_t) coil + 1);
        n++;
    }
    memset(keySel, 0, sizeof(keySel));
    char t[72];
    if (!already) snprintf(t, sizeof(t), "%lu note%s on %s", (unsigned long) n, n > 1 ? "s" : "", Settings::coilName((uint32_t) coil));
    else snprintf(t, sizeof(t), "%lu note%s on AUTO", (unsigned long) n, n > 1 ? "s" : "");
    say(t, nowUS);
    keysDirty = true;
    keysChangedUS = nowUS;
    pushKeys();
}

void UI::setAllNotes(uint32_t pct)
{
    note = pct > 100 ? 100 : pct;
    for (uint32_t& n : coilNote) n = note;
    Engine::setNoteLevel(note);
}

uint32_t UI::maxNote() const
{
    uint32_t m = 0;
    for (int c = 0; c < NC; c++) m = coilNote[c] > m ? coilNote[c] : m;
    return m;
}

void UI::proFaderTo(int y)
{
    float p = (float) (PRO_BOTTOM - y) / (PRO_BOTTOM - PRO_TOP);
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    if (proK == 0)
    {
        // % de l'ontime max de chaque bobine : la bobine choisie (individuel) ou toutes.
        const uint32_t v = (uint32_t) (p * 100 + 0.5f);
        if (liveSel >= 0)
        {
            coilNote[liveSel] = v;
            Engine::setCoilNoteLevel((uint32_t) liveSel, v);
        }
        else
        {
            setAllNotes(v);
        }
        return;
    }
    // Cible : une bobine, ou toutes (seul ce parametre change sur chacune).
    bool changed = false;
    for (int c = 0; c < NC; c++)
    {
        if (liveSel >= 0 && c != liveSel) continue;
        if (!((liveMask >> c) & 1))
        {
            liveEnv[c] = coilEnv(c); // depart : son enveloppe habituelle
            liveMask |= 1u << c;
            changed = true;
        }
        Envelope before = liveEnv[c];
        knobSet(liveEnv[c], proK - 1, p);
        changed |= memcmp(&before, &liveEnv[c], sizeof(before)) != 0;
    }
    if (changed) syncCoilEnvs(); // effet immediat, y compris sur les notes qui sonnent
}

bool UI::drawZone(int z, int64_t nowUS)
{
    drawUS = nowUS;
    char s[96];
    switch (z)
    {
        case Z_BACK:
            // Plus de bouton STOP a l'ecran (demande de l'utilisateur) : arret d'urgence
            // physique (GPIO34) et STOP de la page web.
            screen.fill(0, 0, 800, 446, BG);
            return true;
        case Z_STOP:
            return true;
        case Z_TITLE:
            if (page == EDIT && editCoil >= 0)
            {
                snprintf(s, sizeof(s), "%d  %s", editCoil + 1, Settings::coilName(editCoil));
            }
            else if (page == SONG && songIndex >= 0)
            {
                snprintf(s, sizeof(s), "%s", Player::name(songIndex));
            }
            else if (page == OUTPICK)
            {
                snprintf(s, sizeof(s), "OUTPUT: %s", Settings::coilName((uint32_t) outCoil));
            }
            else if (page == ENVEDIT)
            {
                if (envIndex < (int) MidiConfig::ENVELOPES) snprintf(s, sizeof(s), "%s (SYSTEM)", MidiConfig::envName(envIndex));
                else snprintf(s, sizeof(s), "USER %d", envIndex - (int) MidiConfig::ENVELOPES + 1);
            }

            else if (page == DOC)
            {
                snprintf(s, sizeof(s), "%s %d/%d", docK ? Docs::MANUAL[docS].title : Docs::WIRING[docS].title, docS + 1, docCount(docK));
            }
            else if (page == TRACKCH)
            {
                const char* nm = Player::infoTrack((uint32_t) pickTrack).name;
                snprintf(s, sizeof(s), "TRACK %d  %s", pickTrack + 1, nm[0] ? nm : "");
            }
            else
            {
                snprintf(s, sizeof(s), "%s", TITLES[page]);
            }
            {
                // Nom de morceau : petite police et coupe propre si trop long.
                // Titre apres la fleche de retour (sauf au menu).
                int x0 = page == MENU ? 16 : 74, w0 = 314 - x0;
                int font = Screen::textWidth(BIG, s) <= w0 ? BIG : SMALL;
                fitText(s, font, w0);
                screen.text(x0, 8, w0, 48, font, ORANGE, BG, s, false);
                titleEnd = 314;
            }
            if (!(page == MIDI && proLayout)) // tableau pro : pas de trait, la place va a l'etat (sous le titre)
            {
                screen.fill(16, 60, 642, 1, ACCENT);
                screen.fill(16, 62, 642, 1, GLOW);
            }
            if (page != MENU)
            {
                // Fleche de retour (annuler, sur le clavier) : discrete.
                Rect b = backRect();
                int cy = b.y + b.h / 2;
                screen.frame(b.x, b.y, b.w, b.h, GLOW);
                screen.fill(b.x + 14, cy - 2, 24, 5, ACCENT);
                for (int k = 0; k < 4; k++)
                {
                    screen.line(b.x + 12 + k, cy, b.x + 24 + k, cy - 11, ACCENT);
                    screen.line(b.x + 12 + k, cy, b.x + 24 + k, cy + 11, ACCENT);
                }
            }
            return true;
        case Z_CURSOR:
            return true;
        case Z_HEAD:
        {
            Rect r = ackRect();
            uint32_t t = Safety::tripCauses(), c = Safety::activeConditions();
            const char* why = (t & Safety::ESTOP) || (c & Safety::ESTOP) ? "E-STOP OPEN" : (t & Safety::SCREEN_LOST) ? "SCREEN LOST"
                            : (t & Safety::SCREEN_STOP) ? "SCREEN STOP" : (t & Safety::WEB_STOP) ? "WEB STOP"
                            : (t & Safety::ENGINE) || (c & Safety::ENGINE) ? "ENGINE STALLED" : t ? "INTERNAL FAULT"
                            : ESTOP_FITTED ? "READY" : "READY // E-STOP DISABLED";
            if (noticeUS)
            {
                snprintf(s, sizeof(s), "%s", noticeBuf);
                fitText(s, SMALL, r.w - 8);
                screen.text(r.x, r.y, r.w, r.h, SMALL, BG, WARN, s);
            }
            else if (t)
            {
                snprintf(s, sizeof(s), "!! %s: ACKNOWLEDGE", why);
                screen.text(r.x, r.y, r.w, r.h, SMALL, 0xffff, DANGER, s);
            }
            else
            {
                screen.text(r.x, r.y, r.w, r.h, SMALL, (c || !ESTOP_FITTED) ? WARN : OKC, BG, why);
            }
            return true;
        }
        case Z_RUN:
            if (hasRun())
            {
                bool run = Engine::isRunning(runMode());
                button(runRect(), "", false);
                drawRunIcon(runRect(), run);
            }
            return true;
        case Z_STATUS:
        {
            int n = __builtin_popcount(Safety::armedMask());
            bool run = Engine::isRunning();
            const char* mode = modeName(Engine::mode());
            Player::State st = Player::state();
            if (Player::current() >= 0 && (st == Player::PLAYING || st == Player::PAUSED))
            {
                // Morceau en cours : son titre au milieu, la signature reste.
                snprintf(s, sizeof(s), "  inter:~$ %d/%d", n, NC); // bobines armees
                // Signature : place pour une version longue (1.7.1234+) et les polices reelles, un peu plus larges.
                screen.text(0, 446, 110, 34, SMALL, n ? OKC : MUTED, BAR, s, false);
                snprintf(s, sizeof(s), "%s %s", st == Player::PLAYING ? "PLAYING:" : "PAUSED:", Player::name(Player::current()));
                fitText(s, SMALL, 200);
                screen.text(110, 446, 206, 34, SMALL, st == Player::PLAYING ? ORANGE : WARN, BAR, s, false);
                screen.text(316, 446, 324, 34, SMALL, MUTED, BAR, SIGNATURE);
                screen.text(640, 446, 160, 34, SMALL, run ? ACCENT : MUTED, BAR, mode); // mode : texte seul (plus de pave vert)
                return true;
            }
            snprintf(s, sizeof(s), n > 1 ? "  inter:~$ %d COILS ARMED" : n ? "  inter:~$ %d COIL ARMED" : "  inter:~$ NO COIL ARMED", n);
            screen.text(0, 446, 278, 34, SMALL, n ? OKC : MUTED, BAR, s, false);
            screen.text(278, 446, 332, 34, SMALL, ORANGE, BAR, SIGNATURE);
            screen.text(610, 446, 190, 34, SMALL, run ? ACCENT : MUTED, BAR, mode); // mode : texte seul (plus de pave vert)
            return true;
        }
        default:
            break;
    }
    if (z >= Z_LAMP && z < Z_BODY)
    {
        if (z - Z_LAMP >= NC || (page == QCW && z - Z_LAMP != (int) Qcw::COIL))
        {
            return true; // hors service : rien (l'ecran a ete efface au changement) ; page QCW : la QCW seule
        }
        if (page == MIDI)
        {
            return drawCardTop(z - Z_LAMP);
        }
        if (hasCoilRow())
        {
            drawLamp(z - Z_LAMP);
        }
        return true;
    }
    if (z >= Z_COIL && z < Z_LAMP)
    {
        if (z - Z_COIL >= NC || (page == QCW && z - Z_COIL != (int) Qcw::COIL))
        {
            return true;
        }
        if (page == MIDI)
        {
            drawCardFoot(z - Z_COIL);
        }
        else if (hasCoilRow())
        {
            drawCoil(z - Z_COIL);
        }
        return true;
    }
    int i = z - Z_BODY;
    if (page == MENU)
    {
        // Six tuiles, une par paquet.
        if (i < 4)
        {
            Rect r = homeRect(i);
            screen.text(r.x, r.y, r.w, r.h, BIG, ACCENT, BG, i == 1 && qcwLayout ? "QCW" : HOME[i]);
            neon(r, ACCENT, GLOW);
        }
        else if (i == 4)
        {
            // Plusieurs paquets : l'ecran recoit un paquet a la fois.
            int z = Z_BODY + 4;
            drawStateTile(homeRect(4), part[z]);
            part[z] = (part[z] + 1) % 2;
            return part[z] == 0;
        }
        else if (i == 6 || i == 7)
        {
            drawStateGauge(i - 6); // apres la tuile (zone 4) : par-dessus son fond
        }
        else if (i == 5)
        {
            drawStopTile(homeRect(5));
        }
        return true;
    }
    if (page == THEME)
    {
        if (i < PALETTE_COUNT)
        {
            // La palette dessinee avec ses propres couleurs ; l'active encadree.
            const Palette& q = PALETTES[i];
            Rect r = themeRect(i);
            screen.fill(r.x, r.y, r.w, r.h, q.bg);
            screen.text(r.x + 14, r.y, 300, r.h, BIG, q.accent, q.bg, q.name, false);
            const uint16_t sw[] = {q.text, q.muted, q.orange, q.warn, q.surf2};
            for (int k = 0; k < 5; k++) screen.fill(r.x + 340 + k * 44, r.y + 12, 34, r.h - 24, sw[k]);
            screen.frame(r.x, r.y, r.w, r.h, i == theme ? q.accent : q.glow);
            if (i == theme) screen.frame(r.x + 2, r.y + 2, r.w - 4, r.h - 4, q.accent);
        }
        return true;
    }
    if (page == DOC)
    {
        return drawDoc(i);
    }
    if (page == SETUP)
    {
        if (i < 6)
        {
            Rect r = setupRect(i);
            // Libelle trop large pour la grande police : la petite.
            int f = Screen::textWidth(BIG, SETUP_ITEMS[i]) <= Screen::sx(r.x + r.w) - Screen::sx(r.x) - 12 ? BIG : SMALL;
            screen.text(r.x, r.y, r.w, r.h, f, ACCENT, BG, SETUP_ITEMS[i]);
            neon(r, ACCENT, GLOW);
        }
        if (i == 6)
        {
            screen.text(16, 360, 200, 64, SMALL, MUTED, BG, "MODE", false);
            const char* const label[3] = {"SIMPLE", "PRO", "QCW"};
            for (int k = 0; k < 3; k++) button(midiModeRect(k), label[k], dashboard() == (uint32_t) k, fits(midiModeRect(k), label[k]));
        }
        return true;
    }
    if (page == LIST) return drawList(i);
    if (page == EDIT) return drawEdit(i);
    if (page == KEYS) return drawKeys(i);
    if (page == MIDI) return drawMidi(i);
    if (page == MATRIX) return drawMatrix(i);
    if (page == ENVS) return drawEnvs(i);
    if (page == ENVEDIT || page == ENVNEW) return drawEnvEdit(i);
    if (page == CHANS) return drawChans(i);
    if (page == WIFI) return drawWifi(i);
    if (page == SCAN) return drawScan(i);
    if (page == PLAYER) return drawPlayer(i);
    if (page == LETTERS) return drawLetters(i);
    if (page == SONG) return drawMatrix(i);
    if (page == TRACKS) return drawTracks(i);
    if (page == TRACKCH) return drawTrackChannel(i);
    if (page == OUTPICK) return drawOutPick(i);
    if (page == QCW) return drawQcw(i);
    if (page == COILS)
    {
        if (i <= NC)
        {
            drawTable(i);
        }
        else if (i == (int) COIL_COUNT + 1)
        {
            char s[32];
            snprintf(s, sizeof(s), "COILS IN USE: %d", NC);
            button(coilCountRect(), s, false, SMALL);
        }
        return true;
    }
    if (i < ROWS)
    {
        bool first = part[z] == 0;
        drawRow(i);
        return !first;
    }
    if (i == ROWS)
    {
        // La plus chargee (ou la cible) : demande et limite.
        int w = target < 0 ? 0 : target;
        for (int c = 0; c < NC && target < 0; c++)
        {
            if (q[c].ontimeUS * q[c].freqHz * (Output::all[w].limits().maxDutyPerm + 1) > q[w].ontimeUS * q[w].freqHz * (Output::all[c].limits().maxDutyPerm + 1))
            {
                w = c;
            }
        }
        uint32_t d = q[w].ontimeUS * q[w].freqHz / 1000, m = Output::all[w].limits().maxDutyPerm;
        snprintf(s, sizeof(s), "COIL %d: DUTY REQUESTED %lu.%lu %%  //  LIMIT %lu.%lu %%", w + 1, (unsigned long) d / 10, (unsigned long) d % 10, (unsigned long) m / 10, (unsigned long) m % 10);
        screen.text(16, 276, 640, 26, SMALL, d > m ? WARN : MUTED, BG, s, false);
    }
    else if (i == ROWS + 1)
    {
        if (target < 0)
        {
            button(targetRect(), "ALL", false);
        }
        else
        {
            snprintf(s, sizeof(s), "%d  %s", target + 1, Settings::coilName(target));
            fitText(s, BIG, targetRect().w - 8);
            button(targetRect(), s, true);
        }
    }
    return true;
}

void UI::draw(int64_t nowUS)
{
    if (!screen.canDraw())
    {
        return;
    }
    for (int n = 0; n < Z_COUNT; n++)
    {
        // Le fond d'abord, puis l'E-stop, puis a tour de role.
        int z = !valid[Z_BACK] ? Z_BACK : !valid[Z_STOP] ? Z_STOP : cursor;
        uint32_t h = signature(z, nowUS);
        if (valid[z] && h == sig[z])
        {
            cursor = (cursor + 1) % Z_COUNT;
            continue;
        }
        bool done = drawZone(z, nowUS);
        valid[z] = done;
        sig[z]   = h;
        screen.flush(nowUS);
        return;
    }
}

void UI::loop(int64_t nowUS)
{
    nowSeen = nowUS;
    bool fresh = screen.poll(nowUS);
    if (fresh)
    {
        release();
        invalidate();
    }

    // Un arret (bouton physique, page web...) annule tout appui en cours :
    // pas de reglage qui continue, pas d'armement qui aboutit.
    uint32_t trips = Safety::tripCauses();
    if (trips && !lastTrips)
    {
        release();
    }
    lastTrips = trips;

    Screen::Touch t;
    while (screen.nextTouch(t))
    {
        touch(t, nowUS);
    }
    hold(nowUS);

    // Un profil peut reduire l'ontime autorise.
    clampTransient();
    uint32_t now = 0;
    for (uint32_t k = 0; k < 16; k++)
    {
        uint32_t n = Engine::noteCount(k);
        if (n != lastNotes[k])
        {
            lastNotes[k] = n;
            litUS[k] = nowUS + 120000;
            notesSeen++;
        }
        // Allume tant qu'une note sonne sur ce canal, et un instant a chaque note
        // (ce qui montre aussi l'activite a l'arret).
        now |= (uint32_t) (nowUS < litUS[k] || ((Engine::activeChannels() >> k) & 1)) << k;
    }
    lit = now;

    // Bobines qui tirent vraiment (compteur de la sortie), et leurs notes.
    uint32_t lamp = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        // QCW : ses tirs allument sa bobine (Qcw::COIL).
        uint32_t f = Output::all[c].stats().fired + (qcwLayout && c == Qcw::COIL ? Qcw::shots() : 0);
        if (f != lastFired[c])
        {
            lastFired[c] = f;
            lampUS[c] = nowUS + 150000;
        }
        bool playing = nowUS < lampUS[c] && Safety::isArmed(c);
        lamp |= (uint32_t) playing << c;
        // Notes affichees meme bobine desarmee (elle ne tire pas pour autant).
        uint32_t n = Engine::isRunning(Engine::MIDI) ? Engine::coilNotes(c) : Synth::NO_NOTES;
        // Au plus 16 changements par seconde a 921600 (8 a 115200) : l'ecran reste reactif.
        uint32_t hz = n == Synth::NO_NOTES ? 0 : Engine::coilHz(c);
        if ((n != shownNotes[c] || hz != shownHz[c]) && (nowUS - notesUS[c] > (screen.baud() > Screen::SLOW_BAUD ? 60000 : 120000) || n == Synth::NO_NOTES))
        {
            shownNotes[c] = n;
            shownHz[c] = hz;
            notesUS[c] = nowUS;
        }
    }
    lampLit = lamp;

    syncMidi(); // morceau qui commence ou s'arrete

    // Reglages MIDI enregistres seuls, une fois les changements finis et toutes
    // les bobines desarmees (comme toute ecriture en flash).
    if (mcDirty && nowUS - mcChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::saveMidi(mc);
        if (r == Settings::Result::OK)
        {
            mcDirty = false;
        }
        else
        {
            mcChangedUS = nowUS; // nouvel essai plus tard
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }

    // Palette : enregistree seule, comme la playlist.
    // Tableau MIDI simple / pro : enregistre seul, bobines desarmees.
    if (proDirty && nowUS - proChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::saveDashboard(dashboard());
        if (r == Settings::Result::OK) proDirty = false;
        else
        {
            proChangedUS = nowUS;
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }
    if (themeDirty && nowUS - themeChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::saveTheme((uint32_t) theme);
        if (r == Settings::Result::OK) themeDirty = false;
        else
        {
            themeChangedUS = nowUS;
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }
    // Clavier du tableau pro : enregistre seul, bobines desarmees.
    if (keysDirty && nowUS - keysChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::saveKeys(keys);
        if (r == Settings::Result::OK) keysDirty = false;
        else
        {
            keysChangedUS = nowUS;
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }
    // Playlist : enregistree seule (comme les reglages MIDI).
    // Enveloppes PERSO : enregistrees seules, bobines desarmees.
    if (libDirty && nowUS - libChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::saveEnvLib(lib);
        if (r == Settings::Result::OK) libDirty = false;
        else
        {
            libChangedUS = nowUS;
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }
    if (plDirty && nowUS - plChangedUS > MIDI_SAVE_US && !Safety::armedMask())
    {
        Settings::Result r = Settings::savePlaylist(plKeys, plN);
        if (r == Settings::Result::OK) plDirty = false;
        else
        {
            plChangedUS = nowUS;
            if (r != Settings::Result::BUSY) say(Settings::text(r), nowUS);
        }
    }
    // Fin d'un titre coche : le titre coche suivant (ordre de la liste), mode MIDI en marche.
    {
        Player::State st = Player::state();
        int cur = Player::current();
        if (st == Player::ENDED && plSeen == Player::PLAYING && plSeenCur >= 0 && Engine::isRunning(Engine::MIDI))
        {
            // Titre coche ou aleatoire : le suivant ; boucle sur un titre seul : le meme.
            int k = -1;
            if (checked(plSeenCur) || shuffleOn) k = pickNext(plSeenCur, 1);
            else if (loopOn) k = plSeenCur;
            if (k >= 0)
            {
                startSong(k, nowUS);
            }
        }
        plSeen = st;
        plSeenCur = cur;
    }

    WebCommand wc;
    while (WebBridge::take(wc))
    {
        remote(wc);
    }
    if (nowUS - publishUS > 200000)
    {
        publishUS = nowUS;
        publish(nowUS);
    }
    if (noticeUS && nowUS - noticeUS > (noticeDisarm ? 6000000 : 2500000))
    {
        noticeUS = 0;
        noticeDisarm = false;
    }
    if (nowUS - dutyUS > 250000)
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            uint32_t sum = Output::all[c].stats().ontimeSumUS + (qcwLayout && c == Qcw::COIL ? Qcw::onSumUS() : 0), n = Output::all[c].stats().fired;
            dutyPerm[c] = (uint32_t) ((uint64_t) (sum - lastSum[c]) * 1000 / (uint64_t) (nowUS - dutyUS));
            // Jauge : duty reel par rapport a la limite de duty de la bobine (par pas de 5 %).
            uint32_t mx = Output::all[c].limits().maxDutyPerm;
            uint32_t pct = mx ? dutyPerm[c] * 100 / mx : 0;
            gaugePct[c] = (pct > 100 ? 100 : pct) / 5 * 5;
            (void) n;
            lastSum[c]  = sum;
            lastFiredN[c] = n;
        }
        dutyUS = nowUS;
        showBytes[0] = Engine::bytes(Engine::USB);
        showBytes[1] = Engine::bytes(Engine::DIN);
        showVoices   = Engine::voices();
    }
    blink = (nowUS / 600000) & 1;
    draw(nowUS);
}

// ------------------------------------------------------------------ QCW
// PARAMETRES > MODE : SIMPLE ou PRO (tableau MIDI), ou QCW. Le QCW change le role de
// deux sorties : seulement toutes bobines desarmees. Enregistre seul, comme le tableau.
void UI::setDashboard(uint32_t mode, int64_t nowUS)
{
    const uint32_t before = dashboard();
    const bool toQcw = mode == Settings::DASH_QCW;
    if (toQcw != qcwLayout)
    {
        if (Safety::armedMask() || !Safety::setQcw(toQcw))
        {
            say("Disarm all coils", nowUS);
            return;
        }
        if (Engine::isRunning(Engine::QCW))
        {
            Engine::stop();
        }
        qcwLayout = toQcw;
        Safety::setUsable(usableCoils());
    }
    proLayout = mode == Settings::DASH_PRO;
    pushKeys(); // le clavier ne compte qu'en mode pro
    if (dashboard() != before)
    {
        proDirty = true;
        proChangedUS = nowUS;
        invalidate();
    }
    say(toQcw ? "QCW: output 2 = ontime, 3 = buck" : proLayout ? "MIDI desk: PRO" : "MIDI desk: SIMPLE", nowUS);
}

void UI::touchQcw(int64_t nowUS)
{
    for (int k = 0; k < 5; k++)
    {
        if (qcwFaderRect(k).has(px, py))
        {
            qcwK = k;
            qcwFaderTo(py);
            screen.track(true);
            return;
        }
    }
    if (qcwShotRect().has(px, py))
    {
        if (Safety::tripCauses())
        {
            say("Acknowledge the stop first", nowUS);
        }
        else if (!Safety::isArmed(Qcw::COIL))
        {
            say("Arm the QCW: long press", nowUS);
        }
        else
        {
            Engine::qcwShot();
        }
    }
}

void UI::qcwFaderTo(int y)
{
    float p = (float) (QCW_BOTTOM - y) / (QCW_BOTTOM - QCW_TOP);
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    switch (qcwK)
    {
        case 0: qp.wick = QcwParams::MIN_WICK + (uint32_t) (p * (QCW_MAX_WICK - QcwParams::MIN_WICK) + 0.5f); break;
        case 1: qp.onTimeUS = QcwParams::MIN_ON_US + (uint32_t) (p * (QCW_MAX_ON_US - QcwParams::MIN_ON_US) / QcwParams::ON_STEP_US + 0.5f) * QcwParams::ON_STEP_US; break;
        case 2: qp.amplitude = (uint32_t) (p * (QCW_MAX_LEVEL - QcwParams::MIN_WICK) + 0.5f); break; // borne ensuite par le WICK
        case 3: qp.downPct = QcwParams::MIN_DOWN_PCT + (uint32_t) (p * (QcwParams::MAX_DOWN_PCT - QcwParams::MIN_DOWN_PCT) / QcwParams::DOWN_STEP_PCT + 0.5f) * QcwParams::DOWN_STEP_PCT; break;
        case 4: qp.bps = QcwParams::MIN_BPS + (uint32_t) (p * (QcwParams::MAX_BPS - QcwParams::MIN_BPS) + 0.5f); break;
        default: return;
    }
    qp = qp.sanitized();
    Engine::setQcw(qp);
}

float UI::qcwPos(int k) const
{
    switch (k)
    {
        case 0:  return (float) (qp.wick - QcwParams::MIN_WICK) / (QCW_MAX_WICK - QcwParams::MIN_WICK);
        case 1:  return (float) (qp.onTimeUS - QcwParams::MIN_ON_US) / (QCW_MAX_ON_US - QcwParams::MIN_ON_US);
        case 2:  return (float) qp.amplitude / (QCW_MAX_LEVEL - QcwParams::MIN_WICK);
        case 3:  return (float) (qp.downPct - QcwParams::MIN_DOWN_PCT) / (QcwParams::MAX_DOWN_PCT - QcwParams::MIN_DOWN_PCT);
        default: return (float) (qp.bps - QcwParams::MIN_BPS) / (QcwParams::MAX_BPS - QcwParams::MIN_BPS);
    }
}

// Niveaux du buck en % du PWM (sur 255, au dixieme).
void UI::qcwText(int k, char* s, size_t n) const
{
    const uint32_t lv = k == 0 ? qp.wick : qp.amplitude, pm = lv * 1000 / 255;
    switch (k)
    {
        case 1:  snprintf(s, n, "%lu.%lu ms", (unsigned long) qp.onUS() / 1000, (unsigned long) qp.onUS() % 1000 / 100); break;
        case 3:  snprintf(s, n, "%lu %%", (unsigned long) qp.downPct); break; // descente en % de la montee
        case 4:  snprintf(s, n, "%lu /s", (unsigned long) qp.bps); break;
        default: snprintf(s, n, "%lu.%lu %%", (unsigned long) pm / 10, (unsigned long) pm % 10); break;
    }
}

// Page QCW. Zones 0..4 : faders ; 5 : forme du tir (deux paquets) ; 6 : valeurs et branchements ; 7 : TIR.
bool UI::drawQcw(int i)
{
    char s[48];
    if (i < 5)
    {
        qcwText(i, s, sizeof(s));
        return drawFader(Z_BODY + i, qcwFaderRect(i), QCW_TOP, QCW_BOTTOM, QCW_NAME[i], qcwPos(i), s, qcwValueRect(i), true, qcwK == i);
    }
    if (i == 5)
    {
        // Forme du tir a l'echelle du plus long possible : buck (orange) et ontime (dessous).
        const Rect g = qcwGraphRect();
        const int gx = g.x + 10, gw = g.w - 20, gy = g.y + 10, gh = 60, hi = g.y + 84, lo = g.y + 100;
        const uint32_t total = QcwParams::ON_DELAY_US + QCW_MAX_ON_US; // fin de l'ontime le plus long
        auto X = [&](uint32_t t) { return gx + (int) ((uint64_t) (t > total ? total : t) * gw / total); };
        auto Y = [&](uint32_t l) { return gy + gh - (int) (l * gh / 255); };
        const int z = Z_BODY + 5;
        if (part[z] == 0)
        {
            screen.fill(g.x, g.y, g.w, g.h, BG);
            screen.frame(g.x, g.y, g.w, g.h, GLOW);
            screen.fill(gx, gy, gw, 1, SURF2);      // 100 %
            screen.fill(gx, gy + gh, gw, 1, GLOW);  // 0
            part[z] = 1;
            return false;
        }
        part[z] = 0;
        const uint32_t w = qp.wick, pk = qp.peak(), t1 = QcwParams::WICK_US, t2 = t1 + qp.rampUS(), t3 = qp.buckEndUS();
        const uint32_t on0 = QcwParams::ON_DELAY_US, on1 = on0 + qp.onUS();
        for (int d = 0; d < 2; d++)
        {
            screen.line(X(0), Y(w) - d, X(t1), Y(w) - d, ORANGE);
            screen.line(X(t1), Y(w) - d, X(t2), Y(pk) - d, ORANGE);
            screen.line(X(t2), Y(pk) - d, X(t3), Y(0) - d, ORANGE);
        }
        screen.line(X(0), lo, X(on0), lo, TEXT);
        screen.line(X(on0), lo, X(on0), hi, TEXT);
        screen.line(X(on0), hi, X(on1), hi, TEXT);
        screen.line(X(on1), hi, X(on1), lo, TEXT);
        screen.line(X(on1), lo, X(total), lo, TEXT);
        return true;
    }
    if (i == 6)
    {
        // Legende, ce que donne le reglage, puis les branchements (suivent BOBINES > SORTIE).
        const int x = 458, w = 200;
        const uint32_t on = qp.onUS(), duty = on * qp.bps / 1000, pk = qp.peak() * 1000 / 255; // dixiemes de %
        const uint32_t oOn = Safety::outputOf(Qcw::COIL), oBuck = Safety::outputOf(Qcw::BUCK_COIL);
        screen.fill(x, 188, w, 212, BG);
        screen.text(x, 188, 70, 26, SMALL, ORANGE, BG, "BUCK", false);
        screen.text(x + 70, 188, w - 70, 26, SMALL, TEXT, BG, "ONTIME", false);
        snprintf(s, sizeof(s), "PEAK  %lu.%lu %%", (unsigned long) pk / 10, (unsigned long) pk % 10);
        screen.text(x, 218, w, 26, SMALL, ORANGE, BG, s, false);
        snprintf(s, sizeof(s), "DUTY  %lu.%lu %%", (unsigned long) duty / 10, (unsigned long) duty % 10);
        screen.text(x, 246, w, 26, SMALL, MUTED, BG, s, false);
        snprintf(s, sizeof(s), "ONTIME: OUTPUT %lu", (unsigned long) oOn + 1);
        screen.text(x, 318, w, 26, SMALL, TEXT, BG, s, false);
        snprintf(s, sizeof(s), "BUCK: OUTPUT %lu", (unsigned long) oBuck + 1);
        screen.text(x, 344, w, 26, SMALL, ORANGE, BG, s, false);
        snprintf(s, sizeof(s), "GPIO%d / GPIO%d", PIN_OUTPUTS[oOn < COIL_COUNT ? oOn : 0], PIN_OUTPUTS[oBuck < COIL_COUNT ? oBuck : 0]);
        screen.text(x, 370, w, 26, SMALL, MUTED, BG, s, false);
        return true;
    }
    if (i == 7)
    {
        button(qcwShotRect(), "FIRE", false);
    }
    return true;
}
