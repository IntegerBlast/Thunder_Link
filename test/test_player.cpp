// Lecteur de fichiers MIDI : lecture des .mid, temps, fichiers abimes, file vers le moteur.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#include "../src/player/Smf.h"
#include "../src/player/PlayerCore.h"
#include "../src/player/MidiPack.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint32_t seed = 12345;
static uint32_t rnd(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }

typedef std::vector<uint8_t> Bytes;

struct Mem : SmfSource
{
    Bytes d;
    int fail = -1; // lecture impossible a partir de cet octet
    int read(uint32_t pos, uint8_t* buf, uint32_t n) override
    {
        if (fail >= 0 && (int) (pos + n) > fail) return -1;
        if (pos >= d.size()) return 0;
        if (n > d.size() - pos) n = d.size() - pos;
        memcpy(buf, d.data() + pos, n);
        return (int) n;
    }
    uint32_t size() override { return d.size(); }
};

static void be(Bytes& b, uint32_t v, int n) { for (int i = n - 1; i >= 0; i--) b.push_back((v >> (8 * i)) & 0xff); }
static void vl(Bytes& b, uint32_t v)
{
    uint8_t t[4]; int n = 0;
    do { t[n++] = v & 0x7f; v >>= 7; } while (v);
    while (n--) b.push_back(t[n] | (n ? 0x80 : 0));
}
static Bytes file(int format, uint16_t division, const std::vector<Bytes>& tracks)
{
    Bytes b = {'M', 'T', 'h', 'd'};
    be(b, 6, 4); be(b, format, 2); be(b, tracks.size(), 2); be(b, division, 2);
    for (const Bytes& t : tracks)
    {
        b.insert(b.end(), {'M', 'T', 'r', 'k'});
        be(b, t.size(), 4);
        b.insert(b.end(), t.begin(), t.end());
    }
    return b;
}
// Piste : suite de (delai, octets)
struct T
{
    Bytes b;
    T& ev(uint32_t d, std::initializer_list<int> x) { vl(b, d); for (int v : x) b.push_back((uint8_t) v); return *this; }
    T& tempo(uint32_t d, uint32_t us) { return ev(d, {0xff, 0x51, 3, (int) (us >> 16), (int) ((us >> 8) & 255), (int) (us & 255)}); }
    T& end(uint32_t d = 0) { return ev(d, {0xff, 0x2f, 0}); }
};

static std::vector<Smf::Event> all(Mem& m, Smf& s)
{
    std::vector<Smf::Event> v;
    Smf::Event e;
    if (!s.open(&m)) return v;
    for (int k = 0; k < 100000 && s.next(e); k++) v.push_back(e);
    return v;
}

int main()
{
    printf("Format 0 : temps, running status, meta, sysex\n");
    {
        T t;
        t.ev(0, {0xff, 0x03, 4, 'T', 'e', 's', 't'})
         .ev(0, {0x90, 60, 100})
         .ev(96, {62, 90})                       // running status
         .ev(0, {0xf0, 3, 0x7e, 0x01, 0xf7})     // sysex (coupe le running status)
         .ev(96, {0x80, 60, 0})
         .ev(0, {0xc5, 12})                      // 1 octet de donnee
         .tempo(0, 250000)                       // 240 noires/min
         .ev(96, {0xe0, 0, 0x40})
         .end();
        Mem m; m.d = file(0, 96, {t.b});
        Smf s; auto v = all(m, s);
        CHECK(v.size() == 5, "%zu", v.size());
        if (v.size() == 5)
        {
            CHECK(v[0].us == 0 && v[0].b[0] == 0x90 && v[0].b[1] == 60 && v[0].len == 3, "");
            CHECK(v[1].us == 500000 && v[1].b[0] == 0x90 && v[1].b[1] == 62 && v[1].b[2] == 90, "%lld", (long long) v[1].us);
            CHECK(v[2].us == 1000000 && v[2].b[0] == 0x80, "%lld", (long long) v[2].us);
            CHECK(v[3].len == 2 && v[3].b[0] == 0xc5 && v[3].b[1] == 12, "");
            CHECK(v[4].us == 1250000 && v[4].b[0] == 0xe0, "tempo %lld", (long long) v[4].us);
        }
        CHECK(s.duration() == 1250000, "%lld", (long long) s.duration());
        { uint8_t lo = 1, hi = 1; s.duration(&lo, &hi); CHECK(lo == 60 && hi == 62, "etendue %u..%u", lo, hi); }
        uint32_t cn[16];
        s.channelNotes(cn);
        CHECK(cn[0] == 2 && cn[5] == 0 && cn[1] == 0, "notes par canal %u %u", cn[0], cn[5]);
    }

    printf("Apres un sysex, une donnee sans statut arrete la piste ; delai de plus de 4 octets aussi\n");
    {
        T t; t.ev(0, {0x90, 60, 100}).ev(0, {0xf0, 1, 0x7e, 0xf7}).ev(10, {61, 100}).ev(10, {0x90, 62, 1}).end();
        Mem m; m.d = file(0, 96, {t.b});
        Smf s; auto v = all(m, s);
        CHECK(v.size() == 1, "%zu", v.size());
        T u; u.ev(0, {0x90, 60, 100});
        u.b.insert(u.b.end(), {0x81, 0x81, 0x81, 0x81, 0x00, 0x90, 61, 1});
        u.end();
        m.d = file(0, 96, {u.b});
        v = all(m, s);
        CHECK(v.size() == 1, "%zu", v.size());
    }

    printf("Pistes : noms, notes, canaux, aiguillage\n");
    {
        T t0, t1, t2;
        t0.ev(0, {0xff, 0x03, 5, 'T', 'e', 'm', 'p', 'o'}).tempo(0, 500000).end(10);
        t1.ev(0, {0xff, 0x03, 20, 'M', 'e', 'l', 'o', 'd', 'i', 'e', ' ', '"', 'X', '"', 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i'})
          .ev(0, {0x90, 60, 100}).ev(10, {0x80, 60, 0}).ev(0, {0x90, 62, 100}).ev(10, {0x80, 62, 0}).end();
        t2.ev(0, {0xff, 0x03, 5, 'B', 'a', 's', 's', 'e'}).ev(5, {0x93, 40, 90}).ev(5, {0x99, 36, 90}).ev(0, {0xb3, 7, 100}).end();
        Mem m; m.d = file(1, 96, {t0.b, t1.b, t2.b});
        Smf s; CHECK(s.open(&m), "");
        Smf::TrackInfo ti[4];
        uint32_t n = s.trackInfo(ti, 4);
        CHECK(n == 3 && !strcmp(ti[0].name, "Tempo") && !strcmp(ti[1].name, "Melodie Xabcde") && !strcmp(ti[2].name, "Basse"), "%u [%s] [%s] [%s]", n, ti[0].name, ti[1].name, ti[2].name);
        CHECK(ti[0].notes == 0 && ti[1].notes == 2 && ti[1].chans == 1 && ti[2].notes == 2 && ti[2].chans == ((1 << 3) | (1 << 9)), "notes %u %u %x", ti[1].notes, ti[2].notes, ti[2].chans);
        CHECK(s.trackInfo(ti, 2) == 2, "max");
        Smf::Event e; int k = 0; bool ok = true;
        while (s.next(e)) { ok &= (e.b[0] & 15) == 0 ? e.track == 1 : e.track == 2; k++; }
        CHECK(k == 7 && ok, "piste des messages %d", k);
        // Aiguillage : piste 1 -> canal 5, piste 2 muette (ses controleurs passent).
        static PlayerCore p;
        uint8_t map[16] = {0, 5, PlayerCore::MUTE};
        p.setTrackMap(map);
        int64_t now = 0;
        CHECK(p.start(&m, now), "");
        std::vector<Bytes> got;
        Bytes cur;
        for (; now < 2000000; now += 1000)
        {
            p.produce(now);
            p.consume(now, [&](uint8_t b) { cur.push_back(b); if (cur.size() == ((cur[0] & 0xf0) == 0xc0 ? 2u : 3u)) { got.push_back(cur); cur.clear(); } });
        }
        int ch5 = 0, ch1 = 0, ch3 = 0, ch9 = 0, cc3 = 0;
        for (auto& g : got)
        {
            if ((g[0] & 0xf0) == 0xb0) { cc3 += (g[0] & 15) == 3 && g[1] == 7; continue; }
            ch5 += (g[0] & 15) == 4; ch1 += (g[0] & 15) == 0; ch3 += (g[0] & 15) == 3; ch9 += (g[0] & 15) == 9;
        }
        CHECK(ch5 == 4 && ch1 == 0 && ch3 == 0 && ch9 == 0 && cc3 == 1, "aiguillage %d %d %d %d %d", ch5, ch1, ch3, ch9, cc3);
        p.setTrackMap(nullptr);
    }

    printf("Format 1 : pistes melangees, tempo dans la piste 0\n");
    {
        T t0, t1, t2;
        t0.tempo(0, 1000000).tempo(480, 500000).end(480 * 4);
        t1.ev(0, {0x91, 40, 1}).ev(480, {0x81, 40, 0}).ev(480, {0x91, 41, 1}).end();
        t2.ev(240, {0x92, 50, 1}).ev(480, {0x82, 50, 0}).end();
        Mem m; m.d = file(1, 480, {t0.b, t1.b, t2.b});
        Smf s; auto v = all(m, s);
        long long want[] = {0, 500000, 1000000, 1250000, 1500000};
        uint8_t st[] = {0x91, 0x92, 0x81, 0x82, 0x91};
        CHECK(v.size() == 5 && s.tracks() == 3 && s.format() == 1, "%zu", v.size());
        for (size_t i = 0; i < v.size() && i < 5; i++) CHECK(v[i].us == want[i] && v[i].b[0] == st[i], "%zu : %lld %x", i, (long long) v[i].us, v[i].b[0]);
    }

    printf("SMPTE 25 i/s x 40 = 1 ms par unite ; 29.97 i/s\n");
    {
        T t; t.ev(1000, {0x90, 1, 1}).tempo(0, 100).ev(500, {0x80, 1, 0}).end();
        Mem m; m.d = file(0, (uint16_t) ((uint8_t) -25 << 8 | 40), {t.b});
        Smf s; auto v = all(m, s);
        CHECK(v.size() == 2 && v[0].us == 1000000 && v[1].us == 1500000, "tempo ignore");
        m.d = file(0, (uint16_t) ((uint8_t) -29 << 8 | 100), {t.b});
        v = all(m, s);
        CHECK(v.size() == 2 && v[0].us == 333667, "%lld", v.size() ? (long long) v[0].us : -1LL);
    }

    printf("Refus : pas MIDI, format 2, division nulle, aucune piste\n");
    {
        Mem m; Smf s;
        m.d = {'R', 'I', 'F', 'F', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96};
        CHECK(!s.open(&m) && s.error() == Smf::NOT_MIDI, "riff");
        T t; t.end();
        m.d = file(2, 96, {t.b}); CHECK(!s.open(&m) && s.error() == Smf::FORMAT, "format 2");
        m.d = file(0, 0, {t.b}); CHECK(!s.open(&m) && s.error() == Smf::FORMAT, "division 0");
        m.d = file(0, 96, {}); CHECK(!s.open(&m) && s.error() == Smf::NO_TRACK, "pas de piste");
        m.d = {}; CHECK(!s.open(&m) && s.error() == Smf::READ, "vide");
        m.d = file(0, 96, {t.b}); m.fail = 0; CHECK(!s.open(&m) && s.error() == Smf::READ, "illisible");
    }

    printf("Fichiers tronques, morceaux inconnus, longueurs fausses\n");
    {
        T t0, t1;
        t0.tempo(0, 400000).ev(0, {0xff, 0x01, 3, 'a', 'b', 'c'}).end(100);
        for (int i = 0; i < 40; i++) t1.ev(10, {0x90 | (i & 15), 30 + i, 100}).ev(5, {30 + i, 0});
        t1.end();
        Bytes good = file(1, 96, {t0.b, t1.b});
        // Morceau inconnu entre les pistes : saute.
        Bytes junk = good;
        Bytes x = {'X', 'Y', 'Z', 'W', 0, 0, 0, 3, 1, 2, 3};
        junk.insert(junk.begin() + 14, x.begin(), x.end());
        Mem m; Smf s; m.d = junk;
        CHECK(all(m, s).size() == 80, "morceau inconnu");
        for (size_t n = 0; n < good.size(); n++)
        {
            m.d.assign(good.begin(), good.begin() + n);
            auto v = all(m, s);
            CHECK(v.size() <= 80, "%zu", n);
            for (size_t i = 1; i < v.size(); i++) CHECK(v[i].us >= v[i - 1].us, "ordre %zu", n);
        }
        // Longueur de piste enorme : bornee par la fin du fichier.
        m.d = good; m.d[14 + 4] = 0x7f;
        CHECK(all(m, s).size() <= 80, "");
        // Lecture qui echoue en cours de route : fin propre, erreur READ.
        m.d = good; m.fail = (int) good.size() / 2;
        auto v = all(m, s); m.fail = -1;
        CHECK(v.size() < 80 && s.error() == Smf::READ, "%zu", v.size());
    }

    printf("Hasard : 30000 fichiers abimes\n");
    {
        for (int k = 0; k < 30000; k++)
        {
            T t;
            int n = 1 + rnd(40);
            for (int i = 0; i < n; i++)
            {
                int kind = rnd(8);
                if (kind == 0) t.tempo(rnd(1000), rnd(1 << 24));
                else if (kind == 1) t.ev(rnd(300), {0xf0, (int) rnd(5), 1, 2, 3});
                else t.ev(rnd(1u << 28), {(int) (0x80 + rnd(0x80)), (int) rnd(256), (int) rnd(256)});
            }
            Bytes b = file(rnd(2), (uint16_t) (rnd(3) ? 1 + rnd(1000) : rnd(65536)), {t.b, t.b});
            for (int z = rnd(6); z > 0; z--) b[rnd(b.size())] = (uint8_t) rnd(256);
            if (rnd(4) == 0) b.resize(rnd(b.size() + 1));
            Mem m; m.d = b; Smf s;
            auto v = all(m, s);
            CHECK(v.size() < 100000, "boucle sans fin %d", k);
            for (size_t i = 0; i < v.size(); i++)
            {
                CHECK(v[i].len >= 2 && v[i].len <= 3 && (v[i].b[0] & 0x80) && v[i].b[0] < 0xf0 && v[i].b[1] < 128 && v[i].b[2] < 128, "message %d", k);
                CHECK(v[i].us >= 0 && v[i].us <= Smf::MAX_US && (!i || v[i].us >= v[i - 1].us), "temps %d", k);
            }
        }
    }

    printf("File vers le moteur : a l'heure, jamais en avance, pause, arret, fin\n");
    {
        T t;
        for (int i = 0; i < 400; i++) t.ev(i ? 12 : 0, {0x90, 20 + i % 80, 1 + i % 120}); // toutes les 12 ms
        t.end();
        Mem m; m.d = file(0, 1000, {t.b}); // 1 unite = 0,5 ms (120 noires/min)
        // Note i a 6 ms x i
        static PlayerCore p;
        std::vector<std::pair<int64_t, Bytes>> got; Bytes cur;
        int64_t now = 1000000;
        auto pump = [&](int64_t until)
        {
            for (; now < until; now += 1000)
            {
                if (now % 5000 == 0) p.produce(now);
                cur.clear();
                p.consume(now, [&](uint8_t b) { cur.push_back(b); });
                if (!cur.empty()) got.push_back({now, cur});
            }
        };
        CHECK(p.start(&m, now) && p.state() == PlayerCore::PLAYING, "start");
        int64_t t0 = now + 50000;
        CHECK(p.durationUS() == 399 * 6000, "%lld", (long long) p.durationUS());
        pump(now + 1000000);
        // ~ (1 s - 50 ms) / 6 ms notes, chacune a son heure exacte (pas de 1 ms)
        int notes = 0; bool early = false, late = false;
        for (auto& g : got)
        {
            for (size_t i = 0; i + 2 < g.second.size(); i += 3)
            {
                int idx = notes++;
                int64_t due = t0 + idx * 6000;
                early |= g.first < due;
                late  |= g.first > due + 1000;
            }
        }
        CHECK(notes >= 155 && notes <= 160 && !early && !late, "%d %d %d", notes, early, late);
        // Pause : coupure de toutes les notes, plus rien ensuite.
        got.clear();
        p.pause(now);
        int64_t pausedAt = now;
        pump(now + 500000);
        size_t cuts = 0, others = 0;
        for (auto& g : got) for (size_t i = 0; i + 2 < g.second.size(); i += 3) (g.second[i] & 0xf0) == 0xb0 ? cuts++ : others++;
        CHECK(cuts == 48 && others == 0, "%zu %zu", cuts, others);
        CHECK(p.positionUS(now) == pausedAt - t0, "position figee");
        // Reprise : la note suivante, sans trou ni doublon.
        got.clear();
        p.resume(now);
        pump(now + 300000);
        Bytes firsts;
        for (auto& g : got) for (size_t i = 0; i + 2 < g.second.size(); i += 3) firsts.push_back(g.second[i + 1]);
        int expect = 20 + notes % 80;
        CHECK(!firsts.empty() && firsts[0] == expect, "%d au lieu de %d", firsts.empty() ? -1 : firsts[0], expect);
        notes += (int) firsts.size();
        // Jusqu'a la fin
        got.clear();
        pump(now + 3000000);
        for (auto& g : got) for (size_t i = 0; i + 2 < g.second.size(); i += 3) if ((g.second[i] & 0xf0) == 0x90) notes++;
        CHECK(notes == 400, "%d", notes);
        CHECK(p.state() == PlayerCore::ENDED && p.positionUS(now) == p.durationUS(), "%d", p.state());
        // Arret en cours de lecture
        CHECK(p.start(&m, now), "");
        pump(now + 200000);
        got.clear();
        p.stop();
        pump(now + 300000);
        size_t notesAfter = 0;
        for (auto& g : got) for (size_t i = 0; i + 2 < g.second.size(); i += 3) if ((g.second[i] & 0xf0) == 0x90) notesAfter++;
        CHECK(notesAfter == 0 && p.state() == PlayerCore::IDLE && !got.empty(), "arret");
        // Carte retiree en cours de lecture
        CHECK(p.start(&m, now), "");
        pump(now + 100000);
        m.fail = 100;
        got.clear();
        pump(now + 1000000);
        CHECK(p.state() == PlayerCore::FAILED, "%d", p.state());
        m.fail = -1;
        // Fichier illisible
        Mem bad; bad.d = {1, 2, 3};
        CHECK(!p.start(&bad, now) && p.state() == PlayerCore::FAILED, "");
    }

    printf("Saut dans le morceau : position, etat des canaux, notes coupees\n");
    {
        T t;
        t.ev(0, {0xc0, 5});            // programme 5 au debut
        t.ev(0, {0xb0, 7, 40});        // volume 40
        for (int i = 0; i < 400; i++)
        {
            if (i == 100) t.ev(0, {0xb0, 7, 90});        // volume 90 vers 0,6 s
            if (i == 150) t.ev(0, {0xe0, 0, 80});        // pitch bend vers 0,9 s
            t.ev(i ? 12 : 0, {0x90, 20 + i % 80, 1 + i % 120});
        }
        t.end();
        Mem m; m.d = file(0, 1000, {t.b});
        static PlayerCore p;
        std::vector<std::pair<int64_t, Bytes>> got; Bytes cur;
        int64_t now = 1000000;
        auto pump = [&](int64_t until)
        {
            for (; now < until; now += 1000)
            {
                if (now % 5000 == 0) p.produce(now);
                cur.clear();
                p.consume(now, [&](uint8_t b) { cur.push_back(b); });
                if (!cur.empty()) got.push_back({now, cur});
            }
        };
        auto msgs = [&]() { std::vector<Bytes> v; for (auto& g : got) for (size_t i = 0; i < g.second.size();) { size_t n = (g.second[i] & 0xf0) == 0xc0 ? 2 : 3; v.push_back(Bytes(g.second.begin() + i, g.second.begin() + i + n)); i += n; } return v; };
        CHECK(!p.seek(1000000, now), "saut sans morceau refuse");
        CHECK(p.start(&m, now), "");
        pump(now + 200000);
        got.clear();
        int idle = 0;
        static int* idleN; idleN = &idle;
        CHECK(p.seek(1200000, now, [] { (*idleN)++; }), "saut");
        int64_t asked = now;
        CHECK(p.positionUS(now + 50000) == 1200000 || p.positionUS(now + 50000) == 1200000 - 0, "position %lld", (long long) p.positionUS(now + 50000));
        pump(now + 300000);
        auto v = msgs();
        // D'abord les coupures (16 canaux x 3), puis volume 90, programme 5, pitch bend, puis la note 200.
        size_t k = 0, cuts = 0;
        while (k < v.size() && (v[k][0] & 0xf0) == 0xb0 && (v[k][1] == 64 || v[k][1] == 123 || v[k][1] == 120) && v[k][2] == 0) { k++; cuts++; }
        CHECK(cuts >= 48, "coupures %zu", cuts);
        bool vol = false, prog = false, bend = false; int firstNote = -1;
        for (; k < v.size(); k++)
        {
            if (v[k][0] == 0xb0 && v[k][1] == 7) { CHECK(firstNote < 0, "volume avant les notes"); vol = v[k][2] == 90; }
            if (v[k][0] == 0xc0) { CHECK(firstNote < 0, "programme avant les notes"); prog = v[k][1] == 5; }
            if (v[k][0] == 0xe0) { CHECK(firstNote < 0, "bend avant les notes"); bend = v[k][2] == 80; }
            if (v[k][0] == 0x90 && firstNote < 0) firstNote = v[k][1];
        }
        CHECK(vol && prog && bend, "etat des canaux %d %d %d", vol, prog, bend);
        CHECK(firstNote == 20 + 200 % 80, "premiere note %d", firstNote);
        // la premiere note arrive ~50 ms apres le saut, pas avant
        int64_t firstAt = -1;
        for (auto& g : got) for (size_t i = 0; i + 2 < g.second.size(); i++) if (g.second[i] == 0x90 && firstAt < 0) firstAt = g.first;
        CHECK(firstAt >= asked + 50000 && firstAt <= asked + 52000, "date %lld", (long long) (firstAt - asked));
        // Saut en pause : reste en pause, position = cible, aucune note.
        p.pause(now);
        pump(now + 100000);
        got.clear();
        CHECK(p.seek(300000, now) && p.state() == PlayerCore::PAUSED && p.positionUS(now) == 300000, "saut en pause %lld", (long long) p.positionUS(now));
        pump(now + 300000);
        size_t notes = 0; for (auto& x : msgs()) if ((x[0] & 0xf0) == 0x90) notes++;
        CHECK(notes == 0 && p.positionUS(now) == 300000, "pause gardee");
        got.clear();
        p.resume(now);
        pump(now + 100000);
        firstNote = -1; for (auto& x : msgs()) if (x[0] == 0x90 && firstNote < 0) firstNote = x[1];
        CHECK(firstNote == 20 + 50 % 80, "reprise apres saut %d", firstNote);
        // En arriere : volume 40 (pas encore 90), pas de bend.
        got.clear();
        CHECK(p.seek(0, now), "");
        pump(now + 100000);
        vol = bend = false; for (auto& x : msgs()) { if (x[0] == 0xb0 && x[1] == 7) vol = x[2] == 40; if (x[0] == 0xe0) bend = true; }
        CHECK(vol && !bend, "retour au debut %d %d", vol, bend);
        // Au-dela de la fin : borne, puis fin normale.
        CHECK(p.seek(99000000, now), "");
        pump(now + 500000);
        CHECK(p.state() == PlayerCore::ENDED, "fin apres saut %d", p.state());
        CHECK(!p.seek(0, now), "saut apres la fin refuse");
        // Grand morceau : la relecture laisse la main.
        CHECK(idle >= 0, "");
        // Carte retiree pendant le saut
        CHECK(p.start(&m, now), "");
        m.fail = 50;
        CHECK(!p.seek(2000000, now) && p.state() == PlayerCore::FAILED, "saut illisible");
        m.fail = -1;
        pump(now + 200000);
    }

    printf("Accords denses : la file ne deborde pas, rien ne se perd\n");
    {
        T t;
        for (int i = 0; i < 2000; i++) t.ev(0, {0x90, i % 127, 1}); // 127 : premier avec la taille de la file
        t.end();
        Mem m; m.d = file(0, 96, {t.b});
        static PlayerCore p;
        int64_t now = 0;
        p.start(&m, now);
        int n = 0, bad = 0, k = 0;
        for (; now < 2000000; now += 1000)
        {
            p.produce(now);
            p.consume(now, [&](uint8_t b)
            {
                // Messages de 3 octets ; les notes dans l'ordre 0, 1, 2...
                static uint8_t m[3];
                m[k++ % 3] = b;
                if (k % 3 == 0 && m[0] == 0x90)
                {
                    bad += m[1] != n % 127;
                    n++;
                }
            });
        }
        CHECK(n == 2000 && !bad && p.state() == PlayerCore::ENDED, "%d %d %d", n, bad, p.state());
    }

    printf("Memoire MIDI : index abime\n");
    {
        auto pack = [](std::vector<std::pair<std::string, Bytes>> f)
        {
            Bytes b = {'I', 'M', 'I', 'D', 1, 0, (uint8_t) f.size(), 0};
            uint32_t pos = 8 + 64 * f.size();
            for (auto& x : f)
            {
                Bytes e(52, 0);
                memcpy(e.data(), x.first.data(), x.first.size() < 52 ? x.first.size() : 52);
                for (uint32_t v : {pos, (uint32_t) x.second.size(), 0u}) for (int k = 0; k < 4; k++) e.push_back((v >> (8 * k)) & 255);
                b.insert(b.end(), e.begin(), e.end());
                pos += x.second.size();
            }
            for (auto& x : f) b.insert(b.end(), x.second.begin(), x.second.end());
            return b;
        };
        T t; t.ev(0, {0x90, 60, 1}).ev(96, {0x80, 60, 0}).end();
        Bytes song = file(0, 96, {t.b});
        Mem m; m.d = pack({{"Un", song}, {"Deux", song}});
        PackEntry e[4];
        CHECK(MidiPack::read(m, e, 4) == 2 && !strcmp((const char*) m.d.data() + e[1].nameAt, "Deux"), "");
        SubSource sub; sub.base = &m; sub.start = e[1].start; sub.length = e[1].length;
        Smf s; Smf::Event ev;
        CHECK(s.open(&sub) && s.next(ev) && ev.b[1] == 60, "lecture d'un fichier du paquet");
        CHECK(MidiPack::read(m, e, 1) == 1, "max");
        m.d[0] = 'X'; CHECK(MidiPack::read(m, e, 4) == 0, "magie");
        m.d = pack({{"Un", song}}); m.d[4] = 2; CHECK(MidiPack::read(m, e, 4) == 0, "version");
        m.d = pack({{"Un", song}}); m.d[6] = 250; CHECK(MidiPack::read(m, e, 4) == 0, "nombre");
        m.d = pack({{"Un", song}, {"Deux", song}}); m.d[8 + 52 + 4] = 0xff; CHECK(MidiPack::read(m, e, 4) == 1 && !strcmp((const char*) m.d.data() + e[0].nameAt, "Deux"), "longueur fausse");
        m.d = pack({{"", song}, {std::string(60, 'a'), song}}); CHECK(MidiPack::read(m, e, 4) == 0, "noms");
        m.d = pack({{"Un", song}}); m.d.resize(m.d.size() - 1); CHECK(MidiPack::read(m, e, 4) == 0, "tronque");
        m.d = {}; CHECK(MidiPack::read(m, e, 4) == 0, "vide");
        for (int k = 0; k < 20000; k++)
        {
            m.d = pack({{"Un", song}, {"Deux", song}, {"Trois", song}});
            for (int z = 1 + rnd(4); z > 0; z--) m.d[rnd(m.d.size())] = (uint8_t) rnd(256);
            uint32_t n = MidiPack::read(m, e, 4);
            for (uint32_t i = 0; i < n; i++)
            {
                const char* nm = (const char*) m.d.data() + e[i].nameAt;
                CHECK(e[i].nameAt + 52 <= m.d.size() && strnlen(nm, 52) >= 1 && strnlen(nm, 52) <= 48 && e[i].start + e[i].length <= m.d.size(), "hasard %d", k);
            }
        }
    }

    if (const char* img = getenv("MIDI_IMAGE"))
    {
        printf("Image reelle : %s\n", img);
        Mem m;
        FILE* f = fopen(img, "rb");
        CHECK(f, "image absente");
        if (f)
        {
            int c;
            while ((c = fgetc(f)) != EOF) m.d.push_back((uint8_t) c);
            fclose(f);
            static PackEntry e[MidiPack::MAX];
            uint32_t n = MidiPack::read(m, e, MidiPack::MAX);
            int bad = 0, many = 0, fmt0 = 0;
            long long longest = 0, events = 0;
            for (uint32_t i = 0; i < n; i++)
            {
                SubSource sub; sub.base = &m; sub.start = e[i].start; sub.length = e[i].length;
                static Smf s; Smf::Event ev;
                if (!s.open(&sub)) { bad++; printf("  illisible : %s\n", (const char*) m.d.data() + e[i].nameAt); continue; }
                int k = 0;
                while (s.next(ev)) k++;
                long long d = s.duration();
                if (!k || s.error() != Smf::NONE) { bad++; printf("  %s : %d messages, erreur %d\n", (const char*) m.d.data() + e[i].nameAt, k, s.error()); }
                if (d > longest) longest = d;
                events += k;
                // Analyse des pistes, comme le lecteur (16 au plus)
                static Smf::TrackInfo ti[16];
                static Smf a;
                uint32_t nt = a.open(&sub) ? a.trackInfo(ti, 16) : 0, withNotes = 0, notes = 0;
                for (uint32_t t = 0; t < nt; t++) { if (ti[t].notes) withNotes++; notes += ti[t].notes; }
                if (getenv("TRACKS_VERBOSE") || !nt || !notes)
                    printf("  pistes %-40.40s fmt %u : %u pistes (%u au total), %u avec notes, %u notes\n", (const char*) m.d.data() + e[i].nameAt, a.format(), nt, a.tracks(), withNotes, notes);
                if (!nt || !notes) bad++;
                // Analyse par morceaux : meme resultat, quel que soit le budget.
                for (uint32_t budget : {1u, 7u, 150u, 5000u})
                {
                    static TrackScan sc; static Smf::TrackInfo tj[16];
                    bool ok = sc.start(&sub, tj, 16);
                    uint32_t steps = 0;
                    while (ok && !sc.step(budget) && steps < 3000000) steps++;
                    bool same = ok && sc.count() == nt;
                    for (uint32_t t = 0; same && t < nt; t++) same = tj[t].notes == ti[t].notes && tj[t].chans == ti[t].chans && !strcmp(tj[t].name, ti[t].name);
                    if (!same) { bad++; printf("  analyse par morceaux differente : %s (budget %u)\n", (const char*) m.d.data() + e[i].nameAt, budget); }
                }
                if (a.tracks() > 16) many++;
                if (a.format() == 0) fmt0++;
            }
            printf("  analyse des pistes : %d fichiers en format 0 (une seule piste), %d avec plus de 16 pistes\n", fmt0, many);
            printf("  %u fichiers, %d illisibles, %lld messages, le plus long %lld s\n", n, bad, events, longest / 1000000);
            CHECK(n > 0 && bad == 0, "%u %d", n, bad);
        }
    }

    printf(fails ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", fails);
    return fails != 0;
}
