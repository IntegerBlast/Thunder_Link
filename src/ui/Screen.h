/*
 * Liaison avec l'ecran Nextion, sans dependance materielle.
 *
 * Les commandes de dessin partent par petits paquets, chacun suivi d'une lecture
 * ("get dim") : la reponse prouve que l'ecran a tout execute et qu'il est vivant.
 * Le paquet suivant attend cette reponse. Un appui n'attend donc jamais plus que
 * le dessin d'un paquet.
 *
 * Vitesse : l'ecran demarre a 115200 bauds ; une fois pret, il passe a fastBaud
 * ("baud=", oublie a la mise hors tension). Si la liaison rapide ne repond pas
 * deux fois de suite, on reste a 115200. Au redemarrage, "baud=115200" est
 * d'abord envoye a la vitesse rapide (au cas ou l'ecran y serait encore).
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include "Fonts.h"

class Port
{
public:
    virtual int  read() = 0; // -1 : rien
    virtual void write(const uint8_t* data, size_t n) = 0;
    // Vitesse de la liaison (l'ecran demarre toujours a 115200) ; drain() attend
    // que tout soit parti avant d'en changer.
    virtual void setBaud(uint32_t) {}
    virtual void drain() {}
};

class Screen
{
public:
    struct Touch { int x, y; bool down; };

    void begin(Port* p);

    // A appeler en boucle. Vrai si l'ecran vient de (re)demarrer : tout est a
    // redessiner.
    bool poll(int64_t nowUS);

    bool ready() const { return state == READY; }
    // Prochain paquet accepte ?
    bool canDraw() const { return state == READY && !waiting && now >= settleUS; }
    // Place restante dans le paquet en cours.
    size_t room() const { return PACKET - used; }

    static int textWidth(int font, const char* utf8);

    // Mise a l'echelle : l'interface est dessinee sur 16..658 (ancienne place laissee
    // au STOP) et etiree sur toute la largeur, 16..784. Le texte garde sa taille, les
    // cercles restent ronds ; la barre d'etat (y >= 446) et les fonds plein ecran ne
    // bougent pas. Les appuis sont ramenes dans l'autre sens.
    static constexpr int LEFT = 16, LOG_W = 642, PHYS_W = 768, BAR_Y = 446, LOG_RIGHT = 664;
    static int sx(int x) { return x <= LEFT ? x : LEFT + ((x - LEFT) * PHYS_W + LOG_W / 2) / LOG_W; }
    static int lx(int x) { return x <= LEFT ? x : LEFT + ((x - LEFT) * LOG_W + PHYS_W / 2) / PHYS_W; }
    static bool scaled(int x, int w, int y) { return y < BAR_Y && x + w <= LOG_RIGHT; }
    void fill(int x, int y, int w, int h, uint16_t color);
    // Un texte trop large est coupe proprement (et compte).
    void text(int x, int y, int w, int h, int font, uint16_t color, uint16_t bg, const char* utf8, bool center = true);
    void line(int x0, int y0, int x1, int y1, uint16_t color);
    void frame(int x, int y, int w, int h, uint16_t color);
    void disc(int x, int y, int r, uint16_t color);
    void circle(int x, int y, int r, uint16_t color);
    void flush(int64_t nowUS);

    bool nextTouch(Touch& t);
    // Position actuelle du doigt, demandee avec chaque paquet si tracking.
    void track(bool on) { tracking = on; if (!on) fingerValid = false; }
    bool finger(int& x, int& y) const { x = fy < BAR_Y ? lx(fx) : fx; y = fy; return fingerValid; }

    uint32_t errors = 0;
    uint32_t clipped  = 0;
    uint32_t overflow = 0; // commandes perdues : toujours 0
    uint32_t restarts = 0;
    uint32_t rxBytes  = 0;
    uint32_t replyOK  = 0;
    static constexpr uint32_t SLOW_BAUD = 115200;
    uint32_t fastBaud = 921600;  // 0 : rester a 115200
    uint32_t baud() const { return curBaud; }
    bool fastGivenUp() const { return fastFails >= 2; }
    int stateCode() const { return state; }

    static constexpr size_t PACKET = 480;
    static constexpr size_t MAX_CMD = 160;

private:
    enum State { RESET, BOOT, READY };
    void send(const char* s);
    void add(const char* s);
    void message();
    void restart(int64_t nowUS);
    void listen(int64_t nowUS);

    Port*   port = nullptr;
    State   state = RESET;
    bool    waiting = false, justReady = false;
    int64_t bootTimeoutUS = 3000000, probeUS = 0;
    int64_t sentUS = 0, stateUS = 0, readyUS = 0;
    int64_t now = 0;
    char    buf[PACKET + 8];
    size_t  used = 0;
    uint8_t rx[64];
    size_t  rxLen = 0;
    bool    tracking = false, fingerValid = false;
    int     fx = 0, fy = 0, pending[3], pendingCount = 0, replies = 0;
    Touch   touches[8];
    int     tHead = 0, tTail = 0;
    bool    sawReady = false;
    uint32_t curBaud = SLOW_BAUD;
    int64_t settleUS = 0;         // apres un changement de vitesse
    int64_t fastAtUS = 0;         // bascule prevue (0 : aucune)
    uint32_t okAtReady = 0;
    bool    fastConfirmed = false; // une reponse recue a la vitesse rapide
    int     fastFails = 0;
    void    setBaud(uint32_t b) { if (b != curBaud) { port->drain(); port->setBaud(b); curBaud = b; } }
};
