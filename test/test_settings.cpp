// Simulation : profils et enregistrement.
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include "host.h"
#include "fakeflash.h"
#include "../src/config/Settings.h"
#include "../src/config/Store.h"
#include "../src/engine/Output.h"
#include "../src/safety/Safety.h"

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int64_t simUS = 1000000;
int64_t esp_timer_get_time() { return simUS; }
void simEnter() {}
void simExit() {}
void RMTOut::init(uint32_t, int, bool, void (*)(void*), void*) {}
void RMTOut::connect(uint32_t) {}
void RMTOut::setPin(uint32_t, int) {}
void RMTOut::forceLow(uint32_t) {}
void RMTOut::start(uint32_t, Sequence&) {}
using R = Settings::Result;
static uint32_t rng = 7;
static uint32_t rnd(uint32_t n) { rng = rng * 1664525 + 1013904223; return (rng >> 8) % n; }

static void arm(uint32_t c)
{
    for (int i = 0; i < 10; i++) { simUS += 1000; Safety::screenAlive(simUS); Safety::engineAlive(simUS); Safety::tick(simUS, true); }
    CHECK(Safety::acknowledge() && Safety::arm(c) == Safety::ArmResult::OK, "armement");
}

int main()
{
    memset(flash, 0xff, sizeof(flash));
    Safety::init();
    for (uint32_t i = 0; i < COIL_COUNT; i++) Output::all[i].init(i);
    flashGuard = [] { return Safety::armedMask() == 0; };

    printf("Flash vierge : profil prudent\n");
    CHECK(!Settings::init() && Settings::count() == 1, "defaut");
    CHECK(Output::all[5].limits().maxOntimeUS == 50 && Output::all[5].limits().maxDutyPerm == 20, "limites");

    printf("Ajout, selection, rechargement\n");
    CoilProfile p; p.setDefault("Grande bobine");
    p.maxOntimeUS = 180; p.minOntimeUS = 12; p.minOfftimeUS = 250; p.maxDutyPerm = 60; p.maxVoices = 6;
    int idx = -1;
    CHECK(Settings::save(-1, p, &idx) == R::OK && idx == 1, "%d", idx);
    CHECK(Settings::select(3, 1) == R::OK, "selection");
    CHECK(Output::all[3].limits().maxOntimeUS == 180 && Output::all[2].limits().maxOntimeUS == 50, "application");
    CHECK(Settings::init() && Settings::count() == 2 && Settings::active(3) == 1, "rechargement");
    CHECK(!strcmp(Settings::profile(1).name, "Grande bobine") && Settings::profile(1).maxVoices == 6, "contenu");
    CHECK(Output::all[3].limits().minOfftimeUS == 250 && Output::all[3].limits().minOntimeUS == 12, "limites");

    printf("Refus\n");
    CoilProfile bad = p; bad.minOntimeUS = 200;
    CHECK(Settings::save(1, bad) == R::INVALID, "min > max");
    bad = p; bad.maxOntimeUS = 5000;                      CHECK(Settings::save(1, bad) == R::INVALID, "ontime");
    bad = p; bad.maxDutyPerm = 500;                       CHECK(Settings::save(1, bad) == R::INVALID, "duty");
    bad = p; bad.minOfftimeUS = 2;                        CHECK(Settings::save(1, bad) == R::INVALID, "offtime");
    bad = p; bad.maxDutyPerm = 1;                         CHECK(Settings::save(1, bad) == R::INVALID, "ontime > budget");
    bad = p; bad.name[0] = 0;                             CHECK(Settings::save(1, bad) == R::INVALID, "nom vide");
    bad = p; bad.setName("a\"b");                         CHECK(Settings::save(1, bad) == R::INVALID, "nom");
    CHECK(Settings::remove(1) == R::IN_USE, "supprime un profil utilise");
    CHECK(Settings::save(9, p) == R::INVALID && Settings::select(0, 9) == R::INVALID && Settings::select(9, 0) == R::INVALID, "indices");

    printf("Coil armee : aucune ecriture\n");
    arm(0);
    CHECK(Settings::save(1, p) == R::ARMED && Settings::select(1, 1) == R::ARMED && Settings::remove(1) == R::ARMED, "ecriture");
    Safety::disarm(0);
    CHECK(!flashViolation, "flash touchee bobine armee");

    printf("Suppression : les indices suivent\n");
    for (int i = 0; i < 4; i++) { char n[8]; snprintf(n, 8, "P%d", i); CoilProfile q = p; q.setName(n); CHECK(Settings::save(-1, q) == R::OK, "ajout"); }
    CHECK(Settings::select(4, 5) == R::OK && Settings::remove(2) == R::OK, "suppression");
    CHECK(Settings::active(4) == 4 && !strcmp(Settings::profile(Settings::active(4)).name, "P3"), "%s", Settings::profile(Settings::active(4)).name);
    CHECK(Settings::active(3) == 1, "indice precedent modifie");
    while (Settings::count() < Settings::MAX_PROFILES) Settings::save(-1, p);
    CHECK(Settings::save(-1, p) == R::FULL, "33 profils");

    printf("Limites propres a une bobine, liste pleine\n");
    { CoilProfile q = p; CHECK(Settings::saveForCoil(0, q) == R::FULL && Settings::active(0) == 0, "pleine"); }
    CHECK(Settings::saveForCoil(9, p) == R::INVALID, "bobine 10");
    arm(2); CHECK(Settings::saveForCoil(0, p) == R::ARMED, "armee"); Safety::disarm(2);

    printf("Coupure de courant a chaque moment d'une ecriture\n");
    for (int k = 0; k < 200; k++)
    {
        CoilProfile q = p; q.maxOntimeUS = 100 + k % 50; q.setName("Avant");
        CHECK(Settings::save(1, q) == R::OK, "avant");
        CoilProfile z = p; z.maxOntimeUS = 150 + k % 50; z.setName("Apres");
        flashFailAfter = k % 3;
        CHECK(Settings::save(1, z) == R::FLASH, "devait echouer");
        CHECK(!strcmp(Settings::profile(1).name, "Avant"), "RAM non restauree");
        flashFailAfter = -1;
        CHECK(Settings::init(), "rien de lisible");
        CHECK(!strcmp(Settings::profile(1).name, "Avant") && Settings::profile(1).maxOntimeUS == 100 + k % 50, "ancien profil perdu");
    }

    printf("Flash corrompue au hasard : jamais de limites hors plafond\n");
    uint8_t good[sizeof(flash)]; memcpy(good, flash, sizeof(flash));
    for (int k = 0; k < 3000; k++)
    {
        memcpy(flash, good, sizeof(flash));
        for (int j = 0; j < 1 + k % 60; j++) flash[rnd(sizeof(flash))] = (uint8_t) rnd(256);
        Settings::init();
        CHECK(Settings::count() >= 1 && Settings::count() <= Settings::MAX_PROFILES, "%u", Settings::count());
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            CHECK(Settings::active(c) < Settings::count(), "indice");
            const CoilLimits& l = Output::all[c].limits();
            CHECK(l.maxOntimeUS <= HARD_MAX_ONTIME_US && l.maxDutyPerm <= HARD_MAX_DUTY_PERM && l.minOfftimeUS >= HARD_MIN_OFFTIME_US, "plafond");
        }
    }
    printf("CRC seul : valeur plausible mais modifiee en flash\n");
    memset(flash, 0xff, sizeof(flash));
    Settings::init();
    { CoilProfile q = p; q.setName("Unique"); q.maxOntimeUS = 100; q.minOntimeUS = 0; CHECK(Settings::save(0, q) == R::OK, "profil"); }
    int changed = 0;
    for (size_t i = 0; i + 1 < sizeof(flash); i += 2)
    {
        // 100 -> 900 us : coherent avec le reste du profil (duty 6 %)
        uint16_t v; memcpy(&v, flash + i, 2);
        if (v == 100) { v = 900; memcpy(flash + i, &v, 2); changed++; }
    }
    CHECK(changed >= 1, "%d", changed);
    Settings::init();
    CHECK(Output::all[0].limits().maxOntimeUS != 900, "valeur modifiee acceptee");

    printf("Contenu incoherent mais CRC correct (autre version, bogue)\n");
    memset(flash, 0xff, sizeof(flash));
    Settings::init();
    { CoilProfile q = p; q.setName("Unique"); CHECK(Settings::save(0, q) == R::OK, "profil"); }
    {
        // L'enregistrement complet, relu puis abime, et reecrit proprement.
        uint32_t size; memcpy(&size, flash + 8, 4);
        static uint8_t raw[Store::MAX_SIZE], mod[Store::MAX_SIZE];
        CHECK(Store::read(raw, size), "lecture");
        int rejected = 0;
        for (uint32_t i = 0; i < 64; i++)
        {
            memcpy(mod, raw, size);
            mod[i] = 0xff;
            CHECK(Store::update(mod, size), "ecriture");
            if (!Settings::init()) rejected++;
            for (uint32_t c = 0; c < COIL_COUNT; c++) CHECK(Settings::active(c) < Settings::count(), "indice");
            CHECK(!Settings::profile(0).problem(), "profil incoherent charge (octet %u)", i);
        }
        CHECK(rejected > 20, "%d", rejected);
    }
    printf("Conversion des formats 1 (etape 3) et 2 (etape 4)\n");
    for (uint32_t fmt = 1; fmt <= 2; fmt++)
    {
        // Image ecrite octet par octet, independante des structures du programme.
        static uint8_t raw[916];
        memset(raw, 0, sizeof(raw));
        auto u16 = [&](size_t o, uint16_t v) { memcpy(raw + o, &v, 2); };
        raw[0] = (uint8_t) fmt; raw[4] = 2; raw[8 + 2] = 1;
        for (int k = 0; k < 2; k++)
        {
            size_t o = 16 + k * 26;
            strcpy((char*) raw + o, k ? "Ma bobine" : "Prudent");
            raw[o + 17] = 5; u16(o + 18, 3); u16(o + 20, k ? 123 : 50); u16(o + 22, 100); u16(o + 24, 20);
        }
        MidiConfig def; def.setDefault();
        MidiConfig two = def; two.envMode = 4; two.matrix[3] = 5;
        memcpy(raw + 848, &two, sizeof(two));
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(raw, fmt == 1 ? 848 : 916), "ecriture");
        CHECK(Settings::init() && Settings::count() == 2 && !strcmp(Settings::profile(1).name, "Ma bobine"), "format %u : profils perdus", fmt);
        CHECK(Settings::active(2) == 1 && Output::all[2].limits().maxOntimeUS == 123 && Output::all[2].limits().maxVoices == 5, "format %u : affectation", fmt);
        CHECK(Settings::profile(0).channels == 0xffff && Output::all[2].limits().channels == 0xffff, "format %u : canaux", fmt);
        CHECK(!memcmp(&Settings::midi(), fmt == 1 ? &def : &two, sizeof(def)), "format %u : MIDI", fmt);
        CoilProfile q = Settings::profile(1); q.channels = 0x0203;
        CHECK(Settings::save(1, q) == R::OK && Settings::init() && Settings::profile(1).channels == 0x0203 && Output::all[2].limits().channels == 0x0203, "format %u : nouveau format", fmt);
        MidiConfig m = def; m.envMode = 3;
        CHECK(Settings::saveMidi(m) == R::OK && Settings::init() && Settings::midi().envMode == 3 && Settings::count() == 2, "MIDI");
        m.matrix[0] = 0xff; CHECK(Settings::saveMidi(m) == R::INVALID, "matrice");
        m.matrix[0] = 1; m.env[0].sustainPct = 101; CHECK(Settings::saveMidi(m) == R::INVALID, "enveloppe");
    }
    printf("Format 3 (avant les morceaux) : rien de perdu ; reglages par morceau\n");
    {
        // Image format 3 = debut du format 4, version 3.
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CoilProfile p3; p3.setDefault("Format3"); p3.channels = 0x00f0;
        CHECK(Settings::save(-1, p3) == R::OK, "");
        MidiConfig m3; m3.setDefault(); m3.matrix[2] = 9; m3.envMode = 2;
        CHECK(Settings::saveMidi(m3) == R::OK, "");
        static uint8_t img[4096];
        uint32_t v3size = 0;
        {
            // Lecture de l'image courante, puis reecriture en version 3 tronquee.
            const SongMap* none = Settings::song(1); CHECK(!none, "");
        }
        struct V3 { uint32_t version, count; uint8_t active[8]; CoilProfile profiles[Settings::MAX_PROFILES]; MidiConfig midi; };
        v3size = sizeof(V3);
        static V3 v; memset((void*) &v, 0, sizeof(v));
        v.version = 3; v.count = Settings::count();
        for (uint32_t k = 0; k < v.count; k++) v.profiles[k] = Settings::profile(k);
        v.active[4] = 1; v.midi = Settings::midi();
        memcpy(img, &v, v3size);
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, v3size), "ecriture v3");
        CHECK(Settings::init() && Settings::count() == 2 && !strcmp(Settings::profile(1).name, "Format3") && Settings::profile(1).channels == 0x00f0, "profils v3");
        CHECK(Settings::active(4) == 1 && Settings::midi().matrix[2] == 9 && Settings::midi().envMode == 2 && Settings::songCount() == 0, "MIDI v3");
        // Morceaux
        uint32_t k1 = Settings::songKey("Tetris (Good)"), k2 = Settings::songKey("Axel F");
        CHECK(k1 && k2 && k1 != k2 && Settings::songKey("") != 0, "cles");
        uint8_t a[16] = {}; a[0] = 1; a[9] = 0x3f;
        CHECK(Settings::saveSong(k1, a) == R::OK && Settings::song(k1) && Settings::song(k1)->matrix[9] == 0x3f, "ajout");
        CHECK(Settings::init() && Settings::song(k1) && Settings::song(k1)->matrix[0] == 1 && !Settings::song(k2), "rechargement");
        a[0] = 2; CHECK(Settings::saveSong(k1, a) == R::OK && Settings::songCount() == 1 && Settings::song(k1)->matrix[0] == 2, "remplacement");
        a[3] = 0x40; CHECK(Settings::saveSong(k2, a) == R::INVALID && !Settings::song(k2), "bobine 7");
        a[3] = 0; CHECK(Settings::saveSong(0, a) == R::INVALID, "cle 0");
        CHECK(Settings::saveSong(k2, a) == R::OK && Settings::songCount() == 2, "");
        CHECK(Settings::saveSong(k1, nullptr) == R::OK && !Settings::song(k1) && Settings::song(k2) && Settings::songCount() == 1, "retrait");
        CHECK(Settings::saveSong(k1, nullptr) == R::OK && Settings::songCount() == 1, "retrait absent");
        CHECK(Settings::init() && !Settings::song(k1) && Settings::song(k2) && Settings::count() == 2, "rechargement 2");
        arm(0);
        uint32_t c0 = Settings::songCount();
        CHECK(Settings::saveSong(k1, a) == R::ARMED && Settings::songCount() == c0, "bobine armee");
        Safety::disarm(0);
        int n = 0;
        for (uint32_t k = 0; k < 200 && Settings::saveSong(Settings::songKey(std::to_string(k).c_str()), a) == R::OK; k++) n++;
        CHECK(Settings::songCount() == Settings::MAX_SONGS && Settings::saveSong(12345, a) == R::SONGS_FULL, "%u", Settings::songCount());
        CHECK(Settings::init() && Settings::songCount() == Settings::MAX_SONGS && Settings::count() == 2, "plein rechargé");
        (void) n;
    }
    printf("Format 4 (morceaux sans pistes) -> 5 ; pistes\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CoilProfile p4; p4.setDefault("Format4");
        CHECK(Settings::save(-1, p4) == R::OK, "");
        // Image format 4 ecrite a la main : debut commun, puis 96 morceaux de 20 octets.
        struct Song4 { uint32_t key; uint8_t matrix[16]; };
        static uint8_t img[4096];
        size_t head = (8 + 8 + sizeof(CoilProfile) * Settings::MAX_PROFILES + sizeof(MidiConfig) + 3) / 4 * 4; // alignement
        size_t total = head + 4 + 96 * sizeof(Song4);
        memset(img, 0, sizeof(img));
        uint32_t v4 = 4, cnt = Settings::count();
        memcpy(img, &v4, 4); memcpy(img + 4, &cnt, 4);
        for (uint32_t k = 0; k < cnt; k++) { CoilProfile q = Settings::profile(k); memcpy(img + 16 + k * sizeof(CoilProfile), &q, sizeof(q)); }
        MidiConfig mm = Settings::midi(); memcpy(img + 16 + sizeof(CoilProfile) * Settings::MAX_PROFILES, &mm, sizeof(mm));
        uint32_t ns = 70; memcpy(img + head, &ns, 4);
        for (uint32_t k = 0; k < ns; k++) { Song4 so = {1000 + k, {}}; so.matrix[0] = (uint8_t) (k & 63); memcpy(img + head + 4 + k * sizeof(Song4), &so, sizeof(so)); }
        CHECK(total <= Store::MAX_SIZE, "%zu", total);
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, (uint32_t) total), "ecriture v4");
        CHECK(Settings::init() && Settings::count() == 2 && !strcmp(Settings::profile(1).name, "Format4"), "profils v4");
        CHECK(Settings::songCount() == Settings::MAX_SONGS && Settings::song(1005) && Settings::song(1005)->matrix[0] == 5 && Settings::song(1005)->tracks[3] == 0 && !Settings::song(1000 + 69), "morceaux v4 %u", Settings::songCount());
        uint8_t mx[16] = {1}, tr[16] = {0, 5, SongMap::MUTE};
        CHECK(Settings::saveSong(1005, nullptr) == R::OK, "");
        CHECK(Settings::saveSong(777, mx, tr) == R::OK && Settings::init() && Settings::song(777)->tracks[1] == 5 && Settings::song(777)->tracks[2] == SongMap::MUTE, "pistes");
        tr[4] = 18; CHECK(Settings::saveSong(778, mx, tr) == R::INVALID, "piste 18");
        CHECK(Settings::saveSong(777, mx) == R::OK && Settings::song(777)->tracks[1] == 0, "sans pistes");
    }
    printf("Playlist (format 6) ; format 5 -> 6 sans rien perdre\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(Settings::playlistCount() == 0, "vide au depart");
        uint32_t k[3] = {11, 22, 33};
        CHECK(Settings::savePlaylist(k, 3) == R::OK && Settings::init() && Settings::playlistCount() == 3 && Settings::playlist()[2] == 33, "enregistree, relue");
        uint32_t dup[2] = {5, 5}, zero[1] = {0};
        CHECK(Settings::savePlaylist(dup, 2) == R::INVALID && Settings::savePlaylist(zero, 1) == R::INVALID && Settings::playlistCount() == 3, "refus");
        CHECK(Settings::savePlaylist(k, Settings::MAX_PLAYLIST + 1) == R::INVALID, "trop longue");
        static uint32_t big[Settings::MAX_PLAYLIST];
        for (uint32_t i = 0; i < Settings::MAX_PLAYLIST; i++) big[i] = 1000 + i;
        CHECK(Settings::savePlaylist(big, Settings::MAX_PLAYLIST) == R::OK && Settings::init() && Settings::playlistCount() == Settings::MAX_PLAYLIST, "pleine");
        arm(0);
        CHECK(Settings::savePlaylist(k, 1) == R::ARMED && Settings::playlistCount() == Settings::MAX_PLAYLIST, "bobine armee");
        Safety::disarm(0);
        CHECK(Settings::savePlaylist(k, 2) == R::OK, "");
        // Image format 5 : la meme, sans la playlist, version 5.
        uint8_t mx[16] = {3};
        CHECK(Settings::saveSong(4242, mx) == R::OK, "");
        static uint8_t img[4096];
        uint32_t n6 = 0;
        for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n6; z += 4) if (Store::read(img, z)) n6 = z;
        uint32_t n5 = n6 - 4 - 4 * 160 - 8 * (CoilProfile::NAME_LEN + 1) - 4 - 4, v5 = 5; // 160 places (144 + enveloppes de bobine)
        CHECK(n6 && n6 <= Store::MAX_SIZE, "taille %u", n6); printf("  taille des reglages : %u / %u octets\n", n6, Store::MAX_SIZE);
        memcpy(img, &v5, 4);
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, n5), "ecriture v5");
        CHECK(Settings::init() && Settings::playlistCount() == 0 && Settings::song(4242) && Settings::song(4242)->matrix[0] == 3, "format 5 -> 6");
        CHECK(Settings::savePlaylist(k, 3) == R::OK && Settings::init() && Settings::playlistCount() == 3, "puis playlist");
    }
    printf("Enveloppes PERSO : fin de l'ancienne playlist (format 8 inchange)\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(Settings::envLib().used == 0 && Settings::envLib().magic == 0, "aucune au depart");
        EnvLib lb = {}; lb.magic = EnvLib::MAGIC; lb.used = 0b101; lb.user[0] = {10, 200, 40, 30, 300}; lb.user[2] = {0, 0, 100, 0, 5000};
        lb.use[1] = 1; lb.use[4] = 3;
        CHECK(Settings::saveEnvLib(lb) == R::OK && Settings::init() && !memcmp(&Settings::envLib(), &lb, sizeof(lb)), "enregistrees, relues");
        CHECK(!Settings::midiPro() && Settings::saveDashboard(Settings::DASH_PRO) == R::OK && Settings::init() && Settings::midiPro() && !memcmp(&Settings::envLib(), &lb, sizeof(lb)), "tableau MIDI pro, enveloppes intactes");
        CHECK(Settings::saveEnvLib(lb) == R::OK && Settings::init() && Settings::midiPro(), "enveloppes enregistrees : tableau pro garde");
        arm(0); CHECK(Settings::saveDashboard(Settings::DASH_SIMPLE) == R::ARMED && Settings::midiPro(), "tableau : bobine armee"); Safety::disarm(0);
        CHECK(Settings::saveDashboard(Settings::DASH_SIMPLE) == R::OK && Settings::init() && !Settings::midiPro(), "tableau simple");
        static uint32_t big[Settings::MAX_PLAYLIST];
        for (uint32_t i = 0; i < Settings::MAX_PLAYLIST; i++) big[i] = 5000 + i;
        CHECK(Settings::savePlaylist(big, Settings::MAX_PLAYLIST) == R::OK && Settings::init() && !memcmp(&Settings::envLib(), &lb, sizeof(lb)), "playlist pleine : enveloppes intactes");
        EnvLib bad = lb; bad.user[0].sustainPct = 101;
        CHECK(Settings::saveEnvLib(bad) == R::INVALID, "maintien 101 refuse");
        bad = lb; bad.use[0] = 2;
        CHECK(Settings::saveEnvLib(bad) == R::INVALID, "bobine sur une PERSO absente");
        bad = lb; bad.use[0] = 7;
        CHECK(Settings::saveEnvLib(bad) == R::INVALID, "numero trop grand");
        bad = lb; bad.used |= 1u << EnvLib::USER;
        CHECK(Settings::saveEnvLib(bad) == R::INVALID, "trop de PERSO");
        bad = lb; bad.magic = 0;
        CHECK(Settings::saveEnvLib(bad) == R::INVALID, "sans marque");
        arm(0); CHECK(Settings::saveEnvLib(lb) == R::ARMED, "bobine armee"); Safety::disarm(0);
        // Zone ecrite par la 1.8.130 (masque + 6 enveloppes de bobine) : ignoree, remise a zero.
        { struct Old { uint32_t mask; Envelope env[COIL_COUNT]; } old = {};
          old.mask = 2; old.env[1] = {0, 300, 50, 0, 200};
          static uint8_t img0[4096]; uint32_t n0 = 0;
          for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n0; z += 4) if (Store::read(img0, z)) n0 = z;
          size_t at0 = 0;
          for (size_t o = 0; o + 4 <= n0 && !at0; o += 4) { uint32_t v; memcpy(&v, img0 + o, 4); if (v == Settings::MAX_PLAYLIST) { uint32_t f; memcpy(&f, img0 + o + 4, 4); if (f == 5000) at0 = o; } }
          CHECK(at0, "playlist trouvee");
          memcpy(img0 + at0 + 4 + 4 * 144, &old, sizeof(old)); // place 144 : debut de l'ancienne zone
          memset(flash, 0xff, sizeof(flash)); Store::init();
          CHECK(Store::update(img0, n0) && Settings::init() && Settings::envLib().used == 0 && Settings::envLib().magic == 0 && Settings::playlistCount() == Settings::MAX_PLAYLIST, "ancienne zone 1.8.130 effacee");
          CHECK(Settings::saveEnvLib(lb) == R::OK, ""); }
        // Reglages d'une version a 160 places : playlist de 150 titres -> 144, zone remise a zero.
        static uint8_t img[4096];
        uint32_t n = 0;
        for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n; z += 4) if (Store::read(img, z)) n = z;
        uint32_t pc = 150; size_t at = 0;
        for (size_t o = 0; o + 4 <= n && !at; o += 4) { uint32_t v; memcpy(&v, img + o, 4); if (v == Settings::MAX_PLAYLIST) { uint32_t f; memcpy(&f, img + o + 4, 4); if (f == 5000) at = o; } }
        CHECK(at, "playlist trouvee");
        memcpy(img + at, &pc, 4);
        for (uint32_t i = 0; i < 160; i++) { uint32_t key = 7000 + i; memcpy(img + at + 4 + 4 * i, &key, 4); }
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, n), "ecriture");
        CHECK(Settings::init() && Settings::playlistCount() == Settings::MAX_PLAYLIST && Settings::playlist()[127] == 7127 && Settings::envLib().used == 0 && Settings::keys().count() == 0, "150 titres : coupee a 128, enveloppes et clavier vides (%u)", Settings::playlistCount());
    }
    printf("Clavier du tableau pro\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(Settings::keys().count() == 0, "vide par defaut");
        KeyMap k = {}; k.set(60, 2); k.set(127, 6); k.set(0, 1);
        CHECK(Settings::saveKeys(k) == R::OK && Settings::init() && Settings::keys().coil(60) == 2 && Settings::keys().coil(127) == 6 && Settings::keys().coil(0) == 1 && Settings::keys().count() == 3, "enregistre, relu");
        KeyMap bad = k; bad.nib[10] = 0x77;
        CHECK(Settings::saveKeys(bad) == R::INVALID && Settings::keys().coil(60) == 2, "bobine 7 refusee");
        arm(0); CHECK(Settings::saveKeys(k) == R::ARMED, "bobine armee"); Safety::disarm(0);
        // Avec une playlist pleine et des enveloppes : rien ne se marche dessus.
        { uint32_t keysP[Settings::MAX_PLAYLIST]; for (uint32_t i = 0; i < Settings::MAX_PLAYLIST; i++) keysP[i] = 9000 + i;
          CHECK(Settings::savePlaylist(keysP, Settings::MAX_PLAYLIST) == R::OK && Settings::init() && Settings::keys().coil(60) == 2 && Settings::playlist()[127] == 9127, "playlist pleine : clavier intact");
          EnvLib lb = {}; lb.magic = EnvLib::MAGIC; lb.used = 1; lb.user[0] = {10, 20, 30, 0, 40}; lb.use[2] = 1;
          CHECK(Settings::saveEnvLib(lb) == R::OK && Settings::init() && Settings::keys().coil(127) == 6 && Settings::envLib().use[2] == 1, "enveloppes : clavier intact"); }
        // Reglages d'une version a 144 places (140 titres, places 128..143 = titres) : 128 titres, enveloppes gardees, clavier vide.
        { static uint8_t img[4096]; uint32_t n = 0;
          for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n; z += 4) if (Store::read(img, z)) n = z;
          size_t at = 0;
          for (size_t o = 0; o + 4 <= n && !at; o += 4) { uint32_t v; memcpy(&v, img + o, 4); if (v == Settings::MAX_PLAYLIST) { uint32_t f; memcpy(&f, img + o + 4, 4); if (f == 9000) at = o; } }
          CHECK(at, "playlist trouvee");
          uint32_t pc = 140; memcpy(img + at, &pc, 4);
          for (uint32_t i = 0; i < 144; i++) { uint32_t key = 7000 + i; memcpy(img + at + 4 + 4 * i, &key, 4); }
          memset(flash, 0xff, sizeof(flash)); Store::init();
          CHECK(Store::update(img, n) && Settings::init() && Settings::playlistCount() == 128 && Settings::playlist()[127] == 7127 && Settings::envLib().use[2] == 1 && Settings::keys().count() == 0, "version a 144 places : %u titres", Settings::playlistCount()); }
    }
    printf("Cablage des sorties\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        bool def = true; for (uint32_t c = 0; c < COIL_COUNT; c++) def &= Settings::output(c) == c;
        CHECK(def, "par defaut : bobine n sur sortie n");
        const uint8_t m[COIL_COUNT] = {2, 0, 1, 5, 4, 3}, dup[COIL_COUNT] = {2, 2, 1, 5, 4, 3}, big[COIL_COUNT] = {2, 0, 1, 5, 4, 6};
        CHECK(Settings::saveOutputs(m) == R::OK && Settings::init() && Settings::output(0) == 2 && Settings::output(5) == 3, "enregistre, relu");
        CHECK(Settings::saveOutputs(dup) == R::INVALID && Settings::saveOutputs(big) == R::INVALID && Settings::output(0) == 2, "refus");
        arm(0); CHECK(Settings::saveOutputs(m) == R::ARMED, "bobine armee"); Safety::disarm(0);
        CHECK(Settings::saveDashboard(Settings::DASH_PRO) == R::OK && Settings::init() && Settings::output(0) == 2 && Settings::midiPro(), "avec le tableau pro : intact");
        CHECK(Settings::saveDashboard(Settings::DASH_SIMPLE) == R::OK, "");
    }
    printf("Noms des bobines\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(!strcmp(Settings::coilName(0), "Coil 1") && !strcmp(Settings::coilName(5), "Coil 6"), "par defaut");
        CHECK(Settings::saveCoilName(2, "ROUGE") == R::OK && Settings::init() && !strcmp(Settings::coilName(2), "ROUGE") && !strcmp(Settings::coilName(1), "Coil 2"), "nommee, relue");
        CHECK(Settings::saveCoilName(2, "ABCDEFGHIJKLMNOPQ") == R::INVALID && !strcmp(Settings::coilName(2), "ROUGE"), "trop long");
        CHECK(Settings::saveCoilName(6, "X") == R::INVALID && Settings::saveCoilName(1, "a\"b") == R::INVALID, "refus");
        arm(0); CHECK(Settings::saveCoilName(2, "VERTE") == R::ARMED && !strcmp(Settings::coilName(2), "ROUGE"), "bobine armee"); Safety::disarm(0);
        CHECK(Settings::saveCoilName(2, "") == R::OK && !strcmp(Settings::coilName(2), "Coil 3"), "retour au nom par defaut");
        CHECK(Settings::saveCoilName(3, "Coil 4") == R::OK && !strcmp(Settings::coilName(3), "Coil 4"), "nom par defaut tape");
    }
    printf("Palette (format 7) ; format 6 -> 7\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(Settings::theme() == 0, "palette par defaut");
        CHECK(Settings::saveTheme(3) == R::OK && Settings::init() && Settings::theme() == 3, "enregistree");
        CHECK(Settings::saveTheme(16) == R::INVALID && Settings::theme() == 3, "hors bornes");
        arm(0); CHECK(Settings::saveTheme(1) == R::ARMED, "bobine armee"); Safety::disarm(0);
        CHECK(Settings::saveCoilName(1, "AXE") == R::OK, "");
        static uint8_t img[4096];
        uint32_t n7 = 0;
        for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n7; z += 4) if (Store::read(img, z)) n7 = z;
        uint32_t v6 = 6; memcpy(img, &v6, 4);
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, n7 - 8), "ecriture v6");
        CHECK(Settings::init() && Settings::theme() == 0 && !strcmp(Settings::coilName(1), "AXE"), "format 6 -> 7");
    }
    printf("Nombre de bobines (format 8) ; format 7 -> 8\n");
    {
        memset(flash, 0xff, sizeof(flash)); Store::init(); Settings::init();
        CHECK(Settings::coilCount() == 6, "6 par defaut");
        CHECK(Settings::saveCoilCount(4) == R::OK && Settings::init() && Settings::coilCount() == 4, "4 enregistre");
        CHECK(Settings::saveCoilCount(5) == R::INVALID && Settings::saveCoilCount(0) == R::INVALID && Settings::coilCount() == 4, "refus");
        arm(0); CHECK(Settings::saveCoilCount(6) == R::ARMED && Settings::coilCount() == 4, "bobine armee"); Safety::disarm(0);
        CHECK(Settings::saveTheme(2) == R::OK, "");
        static uint8_t img[4096];
        uint32_t n8 = 0;
        for (uint32_t z = 1000; z <= Store::MAX_SIZE && !n8; z += 4) if (Store::read(img, z)) n8 = z;
        uint32_t v7 = 7; memcpy(img, &v7, 4);
        memset(flash, 0xff, sizeof(flash)); Store::init();
        CHECK(Store::update(img, n8 - 4), "ecriture v7");
        CHECK(Settings::init() && Settings::coilCount() == 6 && Settings::theme() == 2, "format 7 -> 8 : 6 bobines, palette gardee");
        CHECK(Settings::saveCoilCount(6) == R::OK, "");
    }
    if (const char* path = getenv("REAL_SETTINGS"))
    {
        FILE* f = fopen(path, "rb");
        CHECK(f && fread(flash, 1, sizeof(flash), f) == sizeof(flash), "lecture");
        if (f) fclose(f);
        bool ok = Settings::init();
        CHECK(ok, "sauvegarde reelle refusee");
        printf("  sauvegarde reelle : %u profils", Settings::count());
        for (uint32_t k = 0; k < Settings::count(); k++) printf(" [%s %u us]", Settings::profile(k).name, Settings::profile(k).maxOntimeUS);
        printf("\n");
    }
    flashMissing = true;
    CHECK(!Settings::init() && Settings::count() == 1 && Settings::save(-1, p) == R::FLASH && Settings::count() == 1, "sans partition");

    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
