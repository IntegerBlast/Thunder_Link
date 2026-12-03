// Simulation : analyse des commandes web et JSON.
#include <stdio.h>
#include <string.h>
#include <string>
#include "host.h"
#include "../src/net/WebBridge.h"
#include "../src/net/WebAuth.h"
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  ECHEC ligne %d : %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
void simEnter() {}
void simExit() {}
static uint32_t rng = 9;
static uint32_t rnd(uint32_t n) { rng = rng * 1664525 + 1013904223; return (rng >> 8) % n; }
static bool parse(const std::string& s, WebCommand& c) { return WebBridge::parse(s.data(), s.size(), c); }
int main()
{
    WebCommand c;
    printf("Commandes valides\n");
    CHECK(parse("cmd=transient&coil=2&field=1&value=440", c) && c.type == WebCommand::TRANSIENT && c.coil == 2 && c.field == 1 && c.value == 440, "");
    CHECK(parse("value=7&field=3&coil=all&cmd=transient", c) && c.coil == -1 && c.value == 7, "ordre");
    CHECK(parse("cmd=note&value=33", c) && c.type == WebCommand::NOTE && c.value == 33, "");
    CHECK(parse("cmd=stoprun", c) && c.type == WebCommand::STOP_RUN, "");
    printf("Commandes refusees\n");
    for (const char* b : {"", "&", "=", "cmd", "cmd=", "cmd=x", "cmd=arm", "cmd=note", "cmd=note&value=", "cmd=note&value=-1", "cmd=note&value=1e3", "cmd=note&value=+5", "cmd=note&value=1234567",
                          "cmd=note&value=1&value=2", "cmd=note&cmd=stoprun&value=1", "cmd=transient&value=1", "cmd=transient&coil=0&value=1", "cmd=transient&coil=0&field=9&value=1", "cmd=transient&coil=&field=0&value=1",
                          "cmd=transient&coil=06x&field=0&value=1", "xcmd=note&value=1", "cmd=aaaaaaaaaaaaaaaaaaaaaaaaaaaa"})
        CHECK(!parse(b, c), "%s", b);
    printf("Octets au hasard\n");
    const char* bits[] = {"cmd=", "transient", "note", "stoprun", "&", "=", "value", "coil", "field", "1", "99999", "all", "\0", "%00", "\xff", "6", "3"};
    for (int k = 0; k < 300000; k++)
    {
        std::string s;
        for (uint32_t j = rnd(14); j; j--) { if (rnd(5)) s += bits[rnd(17)]; else s += (char) rnd(256); }
        if (parse(s, c)) CHECK(c.coil >= -1 && c.coil < (int) COIL_COUNT && c.field <= 3 && c.value <= 999999 && c.type <= WebCommand::STOP_RUN, "%s", s.c_str());
    }
    printf("File pleine\n");
    int ok = 0; for (int k = 0; k < 40; k++) ok += WebBridge::post({WebCommand::NOTE, -1, 0, (uint32_t) k});
    CHECK(ok == 15, "%d", ok);
    int got = 0; while (WebBridge::take(c)) { CHECK(c.value == (uint32_t) got, "ordre"); got++; }
    CHECK(got == 15, "%d", got);
    printf("Acces par code\n");
    {
        WebAuth a;
        auto in = [&](const char* b, int64_t t) { return a.login(b, strlen(b), t); };
        CHECK(!a.allowed("") && !a.allowed("abcdefghijkmnpqr") && in("code=", 0) == WebAuth::WRONG && in("code=ABCDEFGHJKLM", 0) == WebAuth::WRONG, "avant initialisation");
        a.begin("ABCDEFGHJKLM", "abcdefghijkmnpqr");
        CHECK(a.allowed("abcdefghijkmnpqr"), "jeton");
        for (const char* k : {"", "abcdefghijkmnpq", "abcdefghijkmnpqs", "abcdefghijkmnpqrs", "ABCDEFGHIJKMNPQR"}) CHECK(!a.allowed(k), "%s", k);
        CHECK(in("code=ABCDEFGHJKLM", 1) == WebAuth::OK && in("code=abcdefghjklm", 1) == WebAuth::OK, "bon code");
        for (const char* k : {"code=ABCDEFGHJKLN", "code=ABCDEFGHJKL", "code=ABCDEFGHJKLMM", "ABCDEFGHJKLM"}) CHECK(in(k, 2) == WebAuth::WRONG, "%s", k);
        CHECK(in("code=ABCDEFGHJKLM", 3) == WebAuth::OK, "compteur remis a zero");
        for (int k = 0; k < 5; k++) CHECK(in("code=XXXXXXXXXXXX", 10) == WebAuth::WRONG, "");
        CHECK(in("code=ABCDEFGHJKLM", 11) == WebAuth::LOCKED, "pas de blocage");
        CHECK(in("code=ABCDEFGHJKLM", 10 + WebAuth::LOCK_US - 1) == WebAuth::LOCKED, "debloque trop tot");
        CHECK(in("code=ABCDEFGHJKLM", 10 + WebAuth::LOCK_US) == WebAuth::OK, "reste bloque");
        a.begin("", "");
        CHECK(!a.allowed("") && in("code=", 1) == WebAuth::WRONG, "code vide");
        for (int k = 0; k < 100000; k++) { char b[24]; size_t n = rnd(24); for (size_t q = 0; q < n; q++) b[q] = (char) rnd(256); CHECK(a.login(b, n, 1000000000000LL * (k + 1)) != WebAuth::OK, "hasard"); }
    }
    printf("Commandes des morceaux\n");
    {
        WebCommand c;
        CHECK(parse("cmd=play&value=12", c) && c.type == WebCommand::PLAY && c.value == 12, "play");
        CHECK(parse("cmd=songsel&value=0", c) && c.type == WebCommand::SONG_SEL && c.value == 0, "sel");
        CHECK(parse("cmd=pause", c) && c.type == WebCommand::PAUSE, "");
        CHECK(parse("cmd=seek&value=125", c) && c.type == WebCommand::SEEK && c.value == 125, "seek");
        CHECK(!parse("cmd=seek", c) && !parse("cmd=seek&value=90000", c) && !parse("cmd=seek&value=-1", c), "seek borne");
        CHECK(parse("cmd=resume", c) && c.type == WebCommand::RESUME, "");
        CHECK(parse("cmd=stopsong", c) && c.type == WebCommand::STOP_SONG, "");
        CHECK(parse("cmd=songsave", c) && c.type == WebCommand::SONG_SAVE, "");
        CHECK(parse("cmd=songgeneral", c) && c.type == WebCommand::SONG_GENERAL, "");
        CHECK(parse("cmd=songtrack&field=15&value=17", c) && c.type == WebCommand::SONG_TRACK && c.field == 15 && c.value == 17, "piste");
        CHECK(parse("cmd=songcell&field=9&coil=5&value=1", c) && c.type == WebCommand::SONG_CELL && c.field == 9 && c.coil == 5 && c.value == 1, "case");
        for (const char* b : {"cmd=play", "cmd=play&value=1000", "cmd=songsel&value=", "cmd=songtrack&field=16&value=1", "cmd=songtrack&field=1&value=18",
                              "cmd=songtrack&value=1", "cmd=songcell&field=1&value=1", "cmd=songcell&field=1&coil=6&value=1", "cmd=songcell&field=1&coil=1&value=2",
                              "cmd=songcell&field=16&coil=1&value=1", "cmd=arm&value=1", "cmd=start", "cmd=play&value=1&value=2", "cmd=Play&value=1"})
            CHECK(!parse(b, c), "%s accepte", b);
        char o[64];
        CHECK(WebBridge::jsonString("Caf\xc3\xa9 \"x\" \\ <b>&", 64, o, sizeof(o)) && !strcmp(o, "\"Caf\\u00e9 \\\"x\\\" \\\\ \\u003cb\\u003e\\u0026\""), "%s", o);
        CHECK(WebBridge::jsonString("\xff\xc3", 64, o, sizeof(o)) && !strcmp(o, "\"??\""), "%s", o);
        CHECK(WebBridge::jsonString("abcdef", 3, o, sizeof(o)) && !strcmp(o, "\"abc\""), "borne %s", o);
        CHECK(!WebBridge::jsonString("abcdef", 64, o, 6), "trop long");
    }
    printf("JSON\n");
    WebState s; memset((void*) &s, 0xff, sizeof(s));
    for (auto& k : s.coil) memcpy(k.profile, "a\"\\</script>&bc\x01\xe9", 17);
    static char out[WebBridge::JSON_MAX];
    size_t n = WebBridge::json(s, out, sizeof(out));
    CHECK(n > 100 && n == strlen(out), "%zu", n);
    CHECK(!strpbrk(out, "<>&\\") , "caractere dangereux");
    int depth = 0, quotes = 0; for (size_t i = 0; i < n; i++) { depth += out[i] == '{' || out[i] == '['; depth -= out[i] == '}' || out[i] == ']'; quotes += out[i] == '"'; CHECK(out[i] >= 32 && out[i] < 127, "octet %d", out[i]); }
    CHECK(!depth && !(quotes & 1), "JSON mal forme");
    printf("  taille maximale : %zu octets sur %zu\n", n, sizeof(out));
    for (size_t m = 1; m < n + 1; m += 7) CHECK(WebBridge::json(s, out, m) == 0, "depassement a %zu", m);
    printf(failures ? "\n%d ECHEC(S)\n" : "\nTOUT EST BON\n", failures);
    return failures != 0;
}
