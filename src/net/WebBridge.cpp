#include "WebBridge.h"
#include "freertos/FreeRTOS.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

WebCommand WebBridge::queue[QUEUE];
uint32_t WebBridge::head = 0, WebBridge::tail = 0;
WebState WebBridge::state = {};

static portMUX_TYPE webMux = portMUX_INITIALIZER_UNLOCKED;

// Valeur d'un champ ; faux s'il est absent, vide, trop long ou en double.
static bool field(const char* b, size_t n, const char* key, char* out, size_t max)
{
    size_t k = strlen(key);
    bool found = false;
    for (size_t i = 0; i < n; )
    {
        size_t e = i;
        while (e < n && b[e] != '&') e++;
        if (e - i > k && !memcmp(b + i, key, k) && b[i + k] == '=')
        {
            size_t len = e - i - k - 1;
            if (found || !len || len >= max)
            {
                return false;
            }
            memcpy(out, b + i + k + 1, len);
            out[len] = 0;
            found = true;
        }
        i = e + 1;
    }
    return found;
}

// Entier positif strict, 6 chiffres au plus.
static bool number(const char* s, uint32_t& v)
{
    v = 0;
    size_t n = 0;
    for (; s[n]; n++)
    {
        if (n >= 6 || s[n] < '0' || s[n] > '9') return false;
        v = v * 10 + (uint32_t) (s[n] - '0');
    }
    return n > 0;
}

bool WebBridge::parse(const char* b, size_t n, WebCommand& c)
{
    char t[16];
    uint32_t v;
    c = {WebCommand::STOP_RUN, -1, 0, 0};
    if (!field(b, n, "cmd", t, sizeof(t)))
    {
        return false;
    }
    if (!strcmp(t, "stoprun"))
    {
        return true;
    }
    // Morceaux, sans parametre
    static const struct { const char* name; WebCommand::Type type; } SIMPLE[] = {
        {"pause", WebCommand::PAUSE}, {"resume", WebCommand::RESUME}, {"stopsong", WebCommand::STOP_SONG},
        {"songsave", WebCommand::SONG_SAVE}, {"songgeneral", WebCommand::SONG_GENERAL}};
    for (const auto& k : SIMPLE)
    {
        if (!strcmp(t, k.name))
        {
            c.type = k.type;
            return true;
        }
    }
    bool seek = !strcmp(t, "seek");
    if (seek)
    {
        c.type = WebCommand::SEEK;
        return field(b, n, "value", t, sizeof(t)) && number(t, v) && (c.value = v) <= 86400;
    }
    bool play = !strcmp(t, "play"), sel = !strcmp(t, "songsel"), track = !strcmp(t, "songtrack"), cell = !strcmp(t, "songcell");
    if (play || sel || track || cell)
    {
        if (!field(b, n, "value", t, sizeof(t)) || !number(t, v))
        {
            return false;
        }
        c.value = v;
        if (play || sel)
        {
            c.type = play ? WebCommand::PLAY : WebCommand::SONG_SEL;
            return v < 1000;
        }
        c.type = track ? WebCommand::SONG_TRACK : WebCommand::SONG_CELL;
        if (v > (track ? 17u : 1u) || !field(b, n, "field", t, sizeof(t)) || !number(t, v) || v > 15)
        {
            return false;
        }
        c.field = (uint8_t) v;
        if (cell)
        {
            if (!field(b, n, "coil", t, sizeof(t)) || !number(t, v) || v >= COIL_COUNT)
            {
                return false;
            }
            c.coil = (int8_t) v;
        }
        return true;
    }
    bool transient = !strcmp(t, "transient");
    if (!transient && strcmp(t, "note"))
    {
        return false;
    }
    if (!field(b, n, "value", t, sizeof(t)) || !number(t, v))
    {
        return false;
    }
    c.value = v;
    if (!transient)
    {
        c.type = WebCommand::NOTE;
        return true;
    }
    c.type = WebCommand::TRANSIENT;
    if (!field(b, n, "field", t, sizeof(t)) || !number(t, v) || v > 3)
    {
        return false;
    }
    c.field = (uint8_t) v;
    if (!field(b, n, "coil", t, sizeof(t)))
    {
        return false;
    }
    if (strcmp(t, "all"))
    {
        if (!number(t, v) || v >= COIL_COUNT)
        {
            return false;
        }
        c.coil = (int8_t) v;
    }
    return true;
}

bool WebBridge::post(const WebCommand& c)
{
    portENTER_CRITICAL_SAFE(&webMux);
    uint32_t next = (head + 1) % QUEUE;
    bool ok = next != tail;
    if (ok)
    {
        queue[head] = c;
        head = next;
    }
    portEXIT_CRITICAL_SAFE(&webMux);
    return ok;
}

bool WebBridge::take(WebCommand& c)
{
    portENTER_CRITICAL_SAFE(&webMux);
    bool ok = head != tail;
    if (ok)
    {
        c = queue[tail];
        tail = (tail + 1) % QUEUE;
    }
    portEXIT_CRITICAL_SAFE(&webMux);
    return ok;
}

void WebBridge::setState(const WebState& s)
{
    portENTER_CRITICAL_SAFE(&webMux);
    state = s;
    portEXIT_CRITICAL_SAFE(&webMux);
}

void WebBridge::getState(WebState& s)
{
    portENTER_CRITICAL_SAFE(&webMux);
    s = state;
    portEXIT_CRITICAL_SAFE(&webMux);
}

static bool put(char* out, size_t n, size_t& k, const char* f, ...)
{
    va_list a;
    va_start(a, f);
    int r = vsnprintf(out + k, n - k, f, a);
    va_end(a);
    if (r < 0 || (size_t) r >= n - k)
    {
        return false;
    }
    k += (size_t) r;
    return true;
}

bool WebBridge::jsonString(const char* in, size_t maxIn, char* out, size_t n)
{
    size_t k = 0;
    if (n < 3) return false;
    out[k++] = '"';
    const uint8_t* p = (const uint8_t*) in;
    const uint8_t* end = p + maxIn;
    while (p < end && *p)
    {
        uint32_t cp = *p++;
        // UTF-8 de 2 ou 3 octets ; le reste (4 octets, octets isoles) -> '?'
        if (cp >= 0x80)
        {
            int more = (cp & 0xe0) == 0xc0 ? 1 : (cp & 0xf0) == 0xe0 ? 2 : -1;
            uint32_t v = more == 1 ? cp & 0x1f : cp & 0x0f;
            for (int q = 0; q < more; q++)
            {
                if (p >= end || (*p & 0xc0) != 0x80) { more = -1; break; }
                v = v << 6 | (*p++ & 0x3f);
            }
            cp = more < 0 || v < 0x80 ? '?' : v;
        }
        char e[8];
        size_t m;
        if (cp == '"' || cp == '\\') { e[0] = '\\'; e[1] = (char) cp; m = 2; }
        else if (cp < 0x20 || cp >= 0x7f || cp == '<' || cp == '>' || cp == '&') { m = (size_t) snprintf(e, sizeof(e), "\\u%04x", (unsigned) cp); }
        else { e[0] = (char) cp; m = 1; }
        if (k + m + 2 > n) return false;
        memcpy(out + k, e, m);
        k += m;
    }
    out[k++] = '"';
    out[k] = 0;
    return true;
}

size_t WebBridge::json(const WebState& s, char* out, size_t n)
{
    size_t k = 0;
    bool ok = put(out, n, k, "{\"up\":%u,\"armed\":%u,\"trips\":%u,\"cond\":%u,\"run\":%u,\"mode\":%u,\"voices\":%u,\"usb\":%u,\"din\":%u,\"note\":%u,\"estop\":%d,\"coils\":[",
                  (unsigned) s.uptimeS, (unsigned) s.armed, (unsigned) s.trips, (unsigned) s.conditions, s.running, s.mode, (unsigned) s.voices,
                  (unsigned) s.bytesUSB, (unsigned) s.bytesDIN, (unsigned) s.noteOntime, ESTOP_FITTED);
    const uint32_t nc = s.coils >= 1 && s.coils <= COIL_COUNT ? s.coils : COIL_COUNT;
    for (uint32_t i = 0; i < nc && ok; i++)
    {
        const WebState::Coil& c = s.coil[i];
        // Les noms sont deja limites a l'ASCII sans guillemet ni antislash ;
        // reverifie ici, la page ne doit jamais recevoir autre chose.
        char name[17];
        size_t m = 0;
        for (; m < 16 && c.profile[m]; m++)
        {
            char ch = c.profile[m];
            name[m] = (ch < 32 || ch > 126 || ch == '"' || ch == '\\' || ch == '<' || ch == '>' || ch == '&') ? '_' : ch;
        }
        name[m] = 0;
        ok = put(out, n, k, "%s{\"name\":\"%s\",\"max\":%u,\"lim\":%u,\"duty\":%u,\"notes\":%u,\"p\":[%u,%u,%u,%u]}", i ? "," : "", name,
                 (unsigned) c.maxOntime, (unsigned) c.maxDuty, (unsigned) c.duty, (unsigned) c.notes,
                 (unsigned) c.p[0], (unsigned) c.p[1], (unsigned) c.p[2], (unsigned) c.p[3]);
    }
    // Morceaux
    const WebState::Song& g = s.song;
    char a[300], b2[300], c2[300];
    ok = ok && jsonString(g.title, sizeof(g.title), a, sizeof(a)) && jsonString(g.problem, sizeof(g.problem), b2, sizeof(b2)) && jsonString(g.msg, sizeof(g.msg), c2, sizeof(c2));
    ok = ok && put(out, n, k, "],\"song\":{\"st\":%u,\"cur\":%d,\"pos\":%u,\"dur\":%u,\"n\":%u,\"mem\":%u,\"title\":%s,\"pb\":%s,\"msg\":%s,\"sel\":%d,\"ready\":%u,\"own\":%u,\"dirty\":%u,\"mx\":[",
                    g.state, g.current, (unsigned) g.posS, (unsigned) g.durS, g.count, g.memory, a, b2, c2, g.sel, g.ready, g.own, g.dirty);
    for (int i = 0; i < 16 && ok; i++) ok = put(out, n, k, "%s%u", i ? "," : "", g.matrix[i]);
    ok = ok && put(out, n, k, "],\"tracks\":[");
    for (uint32_t i = 0; i < g.tracks && i < 16 && ok; i++)
    {
        ok = jsonString(g.track[i].name, sizeof(g.track[i].name), a, sizeof(a)) &&
             put(out, n, k, "%s[%s,%u,%u,%u]", i ? "," : "", a, (unsigned) g.track[i].notes, g.track[i].chans, g.track[i].map);
    }
    ok = ok && put(out, n, k, "]}}");
    return ok ? k : 0;
}
