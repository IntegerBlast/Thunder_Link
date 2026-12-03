#include "Screen.h"
#include "../safety/Safety.h"
#include <stdio.h>
#include <string.h>

static constexpr int64_t BOOT_TIMEOUT_MAX = 12000000;
static constexpr int64_t PROBE_US         = 500000;
static constexpr int64_t QUIET_US         = 150000;
static constexpr int64_t REPLY_TIMEOUT_US = 250000;
static constexpr int64_t KEEPALIVE_US     = 200000;

void Screen::begin(Port* p)
{
    port = p;
    state = RESET;
}

void Screen::send(const char* s)
{
    static const uint8_t END[3] = {0xff, 0xff, 0xff};
    port->write((const uint8_t*) s, strlen(s));
    port->write(END, 3);
}

void Screen::restart(int64_t nowUS)
{
    restarts++;
    if (fastBaud && fastBaud != SLOW_BAUD)
    {
        // L'ecran est peut-etre reste a la vitesse rapide (seul l'ESP32 a redemarre).
        setBaud(fastBaud);
        send("");
        send("baud=115200");
        port->drain();
    }
    setBaud(SLOW_BAUD);
    send("");
    send("bkcmd=0");
    send("rest");
    listen(nowUS);
}

// Attend la fin d'un demarrage (ou une reponse) sans provoquer de reset : un
// "rest" envoye pendant le demarrage peut etre execute juste apres et relancer
// l'ecran sans fin.
void Screen::listen(int64_t nowUS)
{
    if (curBaud != SLOW_BAUD && !fastConfirmed)
    {
        fastFails++; // la vitesse rapide n'a jamais repondu
    }
    // Un ecran qui redemarre revient a 115200 ; s'il est reste rapide, le
    // delai d'attente passe par restart(), qui le ramene.
    setBaud(SLOW_BAUD);
    fastConfirmed = false;
    fastAtUS = 0;
    state   = BOOT;
    stateUS = nowUS;
    probeUS = nowUS;
    waiting = false;
    sawReady = false;
    used = rxLen = 0;
    pendingCount = replies = 0;
    tHead = tTail = 0;
    fingerValid = false;
}

void Screen::message()
{
    // rx contient un message et ses 3 octets de fin. Les donnees utiles sont
    // prises par la fin : des octets parasites peuvent preceder.
    size_t n = rxLen - 3;
    if (state == BOOT)
    {
        // Pret, ou deja pret : repond a une question.
        if ((n >= 1 && rx[n - 1] == 0x88) || (n >= 5 && rx[n - 5] == 0x71))
        {
            sawReady = true;
            readyUS  = now;
        }
        else if (n >= 1 && rx[n - 1] == 0x00)
        {
            // Demarrage commence : attendre le "pret" qui suit.
            sawReady = false;
        }
    }
    else if (state == READY)
    {
        if (n >= 6 && rx[n - 6] == 0x67)
        {
            int next = (tHead + 1) % 8;
            if (next != tTail)
            {
                touches[tHead] = {rx[n - 5] << 8 | rx[n - 4], rx[n - 3] << 8 | rx[n - 2], rx[n - 1] == 1};
                tHead = next;
            }
        }
        else if (n >= 5 && rx[n - 5] == 0x71 && waiting && replies < pendingCount)
        {
            int v = (int) ((uint32_t) rx[n - 4] | (uint32_t) rx[n - 3] << 8 | (uint32_t) rx[n - 2] << 16 | (uint32_t) rx[n - 1] << 24);
            pending[replies++] = v;
            if (replies == pendingCount)
            {
                waiting = false;
                replyOK++;
                bootTimeoutUS = 3000000;
                if (curBaud != SLOW_BAUD && !fastConfirmed)
                {
                    fastConfirmed = true;
                    fastFails = 0;
                }
                Safety::screenAlive(now);
                if (pendingCount == 3)
                {
                    fx = pending[0];
                    fy = pending[1];
                    fingerValid = tracking;
                }
            }
        }
        else if (n >= 1 && (rx[n - 1] == 0x88 || rx[n - 1] == 0x00))
        {
            // L'ecran a redemarre tout seul.
            errors++;
            if (rx[n - 1] == 0x88)
            {
                listen(now);
                sawReady = true;
                readyUS  = now;
            }
        }
        else
        {
            errors++;
        }
    }
    rxLen = 0;
}

bool Screen::poll(int64_t nowUS)
{
    now = nowUS;
    int c;
    while ((c = port->read()) >= 0)
    {
        if (rxLen == sizeof(rx))
        {
            memmove(rx, rx + 1, --rxLen);
        }
        rx[rxLen++] = (uint8_t) c;
        rxBytes++;
        if (rxLen >= 3 && rx[rxLen - 1] == 0xff && rx[rxLen - 2] == 0xff && rx[rxLen - 3] == 0xff)
        {
            message();
        }
    }

    switch (state)
    {
        case RESET:
            restart(nowUS);
            break;
        case BOOT:
            if (sawReady && nowUS - readyUS > QUIET_US)
            {
                // Page d'accueil du TFT Syntherrupter : composants inertes et
                // caches. Sans effet sur un HMI vide.
                send("bkcmd=0");
                send("tmConnTimeout.en=0");
                send("tsw 255,0");
                send("vis 255,0");
                send("sendxy=1");
                // Vitesse rapide : apres 1 s de reponses normales (un ecran qui
                // redemarre encore une fois le fait a 115200, et on le voit).
                fastAtUS = fastBaud && fastBaud != SLOW_BAUD && !fastGivenUp() ? nowUS + 1000000 : 0;
                okAtReady = replyOK;
                state = READY;
                waiting = false;
                sentUS = nowUS - KEEPALIVE_US;
                stateUS = nowUS;
                justReady = true;
            }
            else if (!sawReady && nowUS - stateUS > bootTimeoutUS)
            {
                bootTimeoutUS = bootTimeoutUS * 2 > BOOT_TIMEOUT_MAX ? BOOT_TIMEOUT_MAX : bootTimeoutUS * 2;
                state = RESET;
            }
            else if (!sawReady && nowUS - probeUS > PROBE_US)
            {
                probeUS = nowUS;
                send("get dim");
            }
            break;
        case READY:
            if (waiting && nowUS - sentUS > REPLY_TIMEOUT_US)
            {
                // Paquet perdu. Retenter ; apres plusieurs echecs, redemarrer.
                errors++;
                waiting = false;
                if (nowUS - stateUS > 4 * REPLY_TIMEOUT_US)
                {
                    listen(nowUS);
                    break;
                }
                // Rien ne garantit ce qui a ete dessine.
                justReady = true;
            }
            else if (!waiting)
            {
                stateUS = nowUS;
                if (fastAtUS && nowUS >= fastAtUS && replyOK > okAtReady)
                {
                    // Bascule ; un court temps pour que l'ecran change de vitesse.
                    char b[24];
                    snprintf(b, sizeof(b), "baud=%lu", (unsigned long) fastBaud);
                    send(b);
                    setBaud(fastBaud);
                    settleUS = nowUS + 20000;
                    fastAtUS = 0;
                    break;
                }
                if (nowUS - sentUS > (tracking ? 15000 : KEEPALIVE_US))
                {
                    flush(nowUS);
                }
            }
            break;
    }
    bool r = justReady && state == READY;
    justReady = false;
    return r;
}

void Screen::add(const char* s)
{
    size_t n = strlen(s);
    if (used + n + 3 > PACKET)
    {
        errors++;
        overflow++;
        return;
    }
    memcpy(buf + used, s, n);
    used += n;
    memset(buf + used, 0xff, 3);
    used += 3;
}

// Rectangle logique -> ecran (voir Screen.h).
static void stretch(int& x, int& w, int y)
{
    if (Screen::scaled(x, w, y))
    {
        int x2 = Screen::sx(x + w);
        x = Screen::sx(x);
        w = x2 - x;
    }
}

void Screen::fill(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0)
    {
        return;
    }
    stretch(x, w, y);
    char s[48];
    snprintf(s, sizeof(s), "fill %d,%d,%d,%d,%u", x, y, w, h, color);
    add(s);
}

void Screen::line(int x0, int y0, int x1, int y1, uint16_t color)
{
    if (y0 < BAR_Y && y1 < BAR_Y && x0 <= LOG_RIGHT && x1 <= LOG_RIGHT)
    {
        x0 = sx(x0);
        x1 = sx(x1);
    }
    char s[48];
    snprintf(s, sizeof(s), "line %d,%d,%d,%d,%u", x0, y0, x1, y1, color);
    add(s);
}

void Screen::frame(int x, int y, int w, int h, uint16_t color)
{
    stretch(x, w, y);
    char s[48];
    snprintf(s, sizeof(s), "draw %d,%d,%d,%d,%u", x, y, x + w - 1, y + h - 1, color);
    add(s);
}

void Screen::disc(int x, int y, int r, uint16_t color)
{
    if (y < BAR_Y && x <= LOG_RIGHT) x = sx(x); // reste rond
    char s[48];
    snprintf(s, sizeof(s), "cirs %d,%d,%d,%u", x, y, r, color);
    add(s);
}

void Screen::circle(int x, int y, int r, uint16_t color)
{
    if (y < BAR_Y && x <= LOG_RIGHT) x = sx(x);
    char s[48];
    snprintf(s, sizeof(s), "cir %d,%d,%d,%u", x, y, r, color);
    add(s);
}

// Caractere suivant d'un texte UTF-8, limite a 0x20-0xff ('?' sinon).
static uint8_t nextChar(const uint8_t*& p)
{
    uint32_t u = *p++;
    if (u >= 0xc0)
    {
        int more = u >= 0xf0 ? 3 : u >= 0xe0 ? 2 : 1;
        u &= 0x3f >> more;
        while (more-- && (*p & 0xc0) == 0x80)
        {
            u = u << 6 | (*p++ & 0x3f);
        }
    }
    // Guillemet et antislash sont interdits dans la commande ; 0xff est son
    // marqueur de fin.
    return u < 0x20 || u == '"' || u == '\\' || (u >= 0x7f && u < 0xa0) ? ' ' : u >= 0xff ? '?' : (uint8_t) u;
}

int Screen::textWidth(int font, const char* utf8)
{
    int w = 0;
    for (const uint8_t* p = (const uint8_t*) utf8; *p; )
    {
        w += FONT_WIDTH[font][nextChar(p) - 0x20];
    }
    return w;
}

void Screen::text(int x, int y, int w, int h, int font, uint16_t color, uint16_t bg, const char* utf8, bool center)
{
    stretch(x, w, y);
    char s[MAX_CMD];
    int n = snprintf(s, sizeof(s), "xstr %d,%d,%d,%d,%d,%u,%u,%d,1,1,\"", x, y, w, h, font, color, bg, center ? 1 : 0);
    int used = 0;
    for (const uint8_t* p = (const uint8_t*) utf8; *p; )
    {
        uint8_t ch = nextChar(p);
        used += FONT_WIDTH[font][ch - 0x20];
        if (used > w || n > (int) MAX_CMD - 5)
        {
            clipped++;
            break;
        }
        if (FONT_UTF8[font] && ch >= 0x80)
        {
            s[n++] = (char) (0xc0 | ch >> 6);
            s[n++] = (char) (0x80 | (ch & 0x3f));
        }
        else
        {
            s[n++] = (char) ch;
        }
    }
    s[n++] = '"';
    s[n] = 0;
    add(s);
}

void Screen::flush(int64_t nowUS)
{
    if (!canDraw())
    {
        return;
    }
    port->write((const uint8_t*) buf, used);
    used = 0;
    replies = 0;
    pendingCount = 1;
    if (tracking)
    {
        pendingCount = 3;
        send("get tch0");
        send("get tch1");
    }
    send("get dim");
    waiting = true;
    sentUS  = nowUS;
}

bool Screen::nextTouch(Touch& t)
{
    if (tHead == tTail)
    {
        return false;
    }
    t = touches[tTail];
    tTail = (tTail + 1) % 8;
    if (t.y < BAR_Y) t.x = lx(t.x); // ecran -> logique
    return true;
}
