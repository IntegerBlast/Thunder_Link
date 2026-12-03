#include "Net.h"
#include "WebAuth.h"
#include "WebBridge.h"
#include "WebPage.h"
#include "../engine/Engine.h"
#include "../player/Player.h"
#include "../safety/Safety.h"
#include <Arduino.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WiFi.h>
#include "esp_http_server.h"
#include "esp_random.h"
#include "esp_timer.h"

static constexpr uint32_t JOIN_TIMEOUT_MS = 20000;

static volatile Net::State netState = Net::OFF;
static volatile Net::Mode  netMode  = Net::AP;
static volatile Net::Mode  wantMode = Net::AP;
static volatile bool wantOn = false, wantNew = false, wantScan = false;
static char code[WebAuth::CODE_LEN + 1] = "";
static char boxSsid[33] = "", boxPass[64] = "";
static char addr[40] = "-";
static WebAuth auth;
static httpd_handle_t server = nullptr;

// Demande de box deposee par l'interface.
static portMUX_TYPE netMux = portMUX_INITIALIZER_UNLOCKED;
static char newSsid[33], newPass[64];
static bool newBox = false;

struct Found { char name[33]; bool secure; int8_t level; };
static Found found[Net::MAX_SCAN];
static volatile uint32_t foundCount = 0;
static volatile Net::Scan scanState = Net::IDLE;

// Sans caracteres ambigus (0/O, 1/I...).
static void randomText(char* out, size_t n, const char* set)
{
    size_t m = strlen(set);
    for (size_t i = 0; i < n; i++)
    {
        out[i] = set[esp_random() % m];
    }
    out[n] = 0;
}

// ------------------------------------------------------------------- serveur
static esp_err_t sendText(httpd_req_t* r, const char* status, const char* text)
{
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_sendstr(r, text);
}

// Portail captif (reseau propre seulement). Sans Internet, Android garde les donnees
// mobiles et n'atteint pas 192.168.4.1. Tous les noms menent ici (DNS) et toute
// adresse inconnue (tests de connexion : /generate_204, /hotspot-detect.html...)
// renvoie vers la page : le telephone propose « Se connecter au reseau » et l'ouvre.
static DNSServer dns;

static esp_err_t onMissing(httpd_req_t* r, httpd_err_code_t)
{
    if (netMode != Net::AP)
    {
        httpd_resp_send_err(r, HTTPD_404_NOT_FOUND, "absent");
        return ESP_FAIL;
    }
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_send(r, nullptr, 0);
    return ESP_OK;
}

static esp_err_t onPage(httpd_req_t* r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
    httpd_resp_send_chunk(r, WEB_PAGE_HEAD, HTTPD_RESP_USE_STRLEN);
    // Reseau propre : le code a deja ouvert le Wi-Fi, le jeton est dans la page.
    // Box : rien, la page demande le code.
    if (netMode == Net::AP)
    {
        httpd_resp_send_chunk(r, auth.sessionToken(), HTTPD_RESP_USE_STRLEN);
    }
    httpd_resp_send_chunk(r, WEB_PAGE_TAIL, HTTPD_RESP_USE_STRLEN);
    return httpd_resp_send_chunk(r, nullptr, 0);
}

static bool authorized(httpd_req_t* r)
{
    char t[24] = "";
    return httpd_req_get_hdr_value_str(r, "X-Token", t, sizeof(t)) == ESP_OK && auth.allowed(t);
}

// Corps de la requete, taille bornee. -1 en cas d'erreur.
static int readBody(httpd_req_t* r, char* body, size_t max)
{
    if (r->content_len == 0 || r->content_len >= max)
    {
        return -1;
    }
    size_t n = 0;
    while (n < r->content_len)
    {
        int k = httpd_req_recv(r, body + n, r->content_len - n);
        if (k <= 0)
        {
            return -1;
        }
        n += (size_t) k;
    }
    return (int) n;
}

static esp_err_t onLogin(httpd_req_t* r)
{
    char body[40];
    int n = readBody(r, body, sizeof(body));
    switch (auth.login(body, n < 0 ? 0 : (size_t) n, esp_timer_get_time()))
    {
        case WebAuth::OK:     return sendText(r, "200 OK", auth.sessionToken());
        case WebAuth::LOCKED: return sendText(r, "429 Too Many Requests", "attendre 30 s");
        default:              return sendText(r, "403 Forbidden", "code");
    }
}

static esp_err_t onState(httpd_req_t* r)
{
    if (!authorized(r))
    {
        return sendText(r, "403 Forbidden", "jeton");
    }
    // Une seule tache serveur ; dans le tas (pris au premier usage) : la memoire fixe est comptee.
    static char* buf = (char*) malloc(WebBridge::JSON_MAX);
    static WebState* sp = (WebState*) malloc(sizeof(WebState));
    if (!buf || !sp)
    {
        return sendText(r, "503 Service Unavailable", "memoire");
    }
    WebState& s = *sp;
    WebBridge::getState(s);
    size_t n = WebBridge::json(s, buf, WebBridge::JSON_MAX);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, buf, n);
}

// Liste des titres (memoire puis carte), envoyee par morceaux : {"mem":M,"names":[...]}
static esp_err_t onSongs(httpd_req_t* r)
{
    if (!authorized(r))
    {
        return sendText(r, "403 Forbidden", "jeton");
    }
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    static const size_t SZ = 1024;
    static char* buf = (char*) malloc(SZ); // une seule tache serveur, dans le tas
    if (!buf)
    {
        return sendText(r, "503 Service Unavailable", "memoire");
    }
    uint32_t n = Player::count();
    size_t k = (size_t) snprintf(buf, SZ, "{\"mem\":%u,\"names\":[", (unsigned) Player::memory());
    for (uint32_t i = 0; i < n; i++)
    {
        char q[300];
        if (!WebBridge::jsonString(Player::name(i), Player::NAME_LEN + 1, q, sizeof(q))) strcpy(q, "\"?\"");
        if (k + strlen(q) + 4 > SZ)
        {
            if (httpd_resp_send_chunk(r, buf, k) != ESP_OK) return ESP_FAIL;
            k = 0;
        }
        k += (size_t) snprintf(buf + k, SZ - k, "%s%s", i ? "," : "", q);
    }
    k += (size_t) snprintf(buf + k, SZ - k, "]}");
    httpd_resp_send_chunk(r, buf, k);
    return httpd_resp_send_chunk(r, nullptr, 0);
}

static esp_err_t onSet(httpd_req_t* r)
{
    if (!authorized(r))
    {
        return sendText(r, "403 Forbidden", "jeton");
    }
    char body[96];
    int n = readBody(r, body, sizeof(body));
    WebCommand c;
    if (n < 0 || !WebBridge::parse(body, (size_t) n, c))
    {
        return sendText(r, "400 Bad Request", "commande");
    }
    return WebBridge::post(c) ? sendText(r, "200 OK", "ok") : sendText(r, "503 Service Unavailable", "plein");
}

// Arret : toujours accepte, sans jeton. Au pire, quelqu'un arrete.
static esp_err_t onStop(httpd_req_t* r)
{
    Safety::trip(Safety::WEB_STOP);
    Engine::stop();
    return sendText(r, "200 OK", "stop");
}

static httpd_uri_t route(const char* uri, httpd_method_t m, esp_err_t (*h)(httpd_req_t*))
{
    httpd_uri_t u = {};
    u.uri     = uri;
    u.method  = m;
    u.handler = h;
    return u;
}

static bool startServer()
{
    char token[WebAuth::TOKEN_LEN + 1];
    randomText(token, WebAuth::TOKEN_LEN, "abcdefghijkmnopqrstuvwxyz23456789");
    auth.begin(code, token);

    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.core_id           = 0;
    c.task_priority     = 2;
    c.stack_size        = 6144;
    c.max_open_sockets  = 4;
    c.max_uri_handlers  = 8;
    c.lru_purge_enable  = true;
    // Un client lent ne bloque pas les autres longtemps.
    c.recv_wait_timeout = 1;
    c.send_wait_timeout = 1;
    if (httpd_start(&server, &c) != ESP_OK)
    {
        server = nullptr;
        return false;
    }
    const httpd_uri_t uris[] = {
        route("/", HTTP_GET, onPage),
        route("/api/state", HTTP_GET, onState),
        route("/api/songs", HTTP_GET, onSongs),
        route("/api/login", HTTP_POST, onLogin),
        route("/api/set", HTTP_POST, onSet),
        route("/api/stop", HTTP_POST, onStop),
    };
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, onMissing);
    bool ok = true;
    for (const httpd_uri_t& u : uris)
    {
        ok &= httpd_register_uri_handler(server, &u) == ESP_OK;
    }
    return ok;
}

// ---------------------------------------------------------------------- Wi-Fi
static void stopAll()
{
    MDNS.end();
    dns.stop();
    if (server)
    {
        httpd_stop(server);
        server = nullptr;
    }
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    strcpy(addr, "-");
}

static bool startAP()
{
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(Net::SSID, code, 6, 0, 2))
    {
        return false;
    }
    strcpy(addr, "http://192.168.4.1");
    dns.start(53, "*", WiFi.softAPIP()); // portail captif (voir onMissing)
    return startServer();
}

static bool startBox()
{
    if (!boxSsid[0])
    {
        return false;
    }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(boxSsid, boxPass);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED)
    {
        if (!wantOn || millis() - t0 > JOIN_TIMEOUT_MS)
        {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    snprintf(addr, sizeof(addr), "http://%s", WiFi.localIP().toString().c_str());
    MDNS.begin("interrupteur"); // http://interrupteur.local, facultatif
    return startServer();
}

static void doScan()
{
    scanState = Net::SCANNING;
    foundCount = 0;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    uint32_t k = 0;
    // Deja tries par niveau ; doublons et noms vides ecartes.
    for (int i = 0; i < n && k < Net::MAX_SCAN; i++)
    {
        String s = WiFi.SSID(i);
        if (!s.length() || s.length() > 32)
        {
            continue;
        }
        bool dup = false;
        for (uint32_t j = 0; j < k; j++)
        {
            dup |= s == found[j].name;
        }
        if (dup)
        {
            continue;
        }
        strcpy(found[k].name, s.c_str());
        found[k].secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN && WiFi.encryptionType(i) != WIFI_AUTH_WEP;
        found[k].level  = (int8_t) WiFi.RSSI(i);
        k++;
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    foundCount = k;
    scanState  = Net::DONE;
}

static void save(const char* key, const char* value)
{
    Preferences p;
    if (p.begin("inter", false))
    {
        p.putString(key, value);
        p.end();
    }
}

static void netTask(void*)
{
    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (Safety::armedMask())
        {
            continue; // aucune ecriture en flash bobine armee
        }

        bool restart = false;
        if (wantNew || (wantOn && !code[0]))
        {
            wantNew = false;
            randomText(code, WebAuth::CODE_LEN, "ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
            save("wifi", code);
            restart = true;
        }
        bool box = false;
        portENTER_CRITICAL(&netMux);
        if (newBox)
        {
            newBox = false;
            box = true;
            memcpy(boxSsid, newSsid, sizeof(boxSsid));
            memcpy(boxPass, newPass, sizeof(boxPass));
            memset(newPass, 0, sizeof(newPass));
        }
        portEXIT_CRITICAL(&netMux);
        if (box)
        {
            save("boxssid", boxSsid);
            save("boxpass", boxPass);
            wantMode = Net::BOX;
            restart  = true;
        }
        if (wantMode != netMode)
        {
            netMode = wantMode;
            Preferences p;
            if (p.begin("inter", false))
            {
                p.putUChar("mode", netMode);
                p.end();
            }
            restart = true;
        }
        if (restart && netState == Net::ON)
        {
            netState = Net::STOPPING;
            stopAll();
            netState = Net::OFF; // relance avec les nouveaux reglages ci-dessous
        }
        if (wantScan)
        {
            wantScan = false;
            if (netState == Net::OFF || netState == Net::FAILED)
            {
                doScan();
            }
        }

        if (wantOn && netState == Net::FAILED)
        {
            netState = Net::OFF; // nouvel essai demande
        }
        if (wantOn && netState == Net::OFF)
        {
            netState = Net::STARTING;
            WiFi.persistent(false);
            bool ok = netMode == Net::AP ? startAP() : startBox();
            if (!ok)
            {
                stopAll();
            }
            netState = ok ? Net::ON : wantOn ? Net::FAILED : Net::OFF;
            wantOn   = ok;
        }
        else if (!wantOn && netState == Net::ON)
        {
            netState = Net::STOPPING;
            stopAll();
            netState = Net::OFF;
        }
        else if (netState == Net::ON && netMode == Net::BOX && WiFi.status() == WL_CONNECTED)
        {
            // L'adresse peut changer apres une reconnexion.
            char a[40];
            snprintf(a, sizeof(a), "http://%s", WiFi.localIP().toString().c_str());
            if (strcmp(a, addr))
            {
                strcpy(addr, a);
            }
        }
    }
}

void Net::begin()
{
    Preferences p;
    if (p.begin("inter", true))
    {
        String c = p.getString("wifi", ""), s = p.getString("boxssid", ""), w = p.getString("boxpass", "");
        uint8_t m = p.getUChar("mode", AP);
        p.end();
        if (c.length() == WebAuth::CODE_LEN) strcpy(code, c.c_str());
        if (s.length() && s.length() <= 32 && w.length() >= 8 && w.length() <= 63)
        {
            strcpy(boxSsid, s.c_str());
            strcpy(boxPass, w.c_str());
        }
        netMode = wantMode = (m == BOX && boxSsid[0]) ? BOX : AP;
    }
    xTaskCreatePinnedToCore(netTask, "net", 5120, nullptr, 1, nullptr, 0);
}

void Net::requestOn()          { wantOn = true; }
void Net::requestOff()         { wantOn = false; }
void Net::requestNewPassword() { wantNew = true; }
void Net::requestMode(Mode m)  { wantMode = m; }
void Net::requestScan()        { scanState = SCANNING; wantScan = true; }
void Net::requestBox(const char* ssid, const char* pass)
{
    portENTER_CRITICAL(&netMux);
    strncpy(newSsid, ssid, sizeof(newSsid) - 1);
    strncpy(newPass, pass, sizeof(newPass) - 1);
    newSsid[sizeof(newSsid) - 1] = newPass[sizeof(newPass) - 1] = 0;
    newBox = true;
    portEXIT_CRITICAL(&netMux);
}

Net::State Net::state()         { return netState; }
Net::Mode  Net::mode()          { return wantMode; }
const char* Net::password()     { return code; }
bool Net::hasBox()              { return boxSsid[0] != 0; }
const char* Net::network()      { return wantMode == AP ? SSID : boxSsid; }
const char* Net::address()      { return netState == ON ? addr : "-"; }
uint32_t Net::clients()         { return netState == ON && netMode == AP ? WiFi.softAPgetStationNum() : 0; }
Net::Scan Net::scan()           { return scanState; }
uint32_t Net::scanCount()       { return scanState == DONE ? foundCount : 0; }
const char* Net::scanName(uint32_t i) { return i < foundCount ? found[i].name : ""; }
bool Net::scanSecure(uint32_t i)      { return i < foundCount && found[i].secure; }
int  Net::scanLevel(uint32_t i)       { return i < foundCount ? found[i].level : -127; }
