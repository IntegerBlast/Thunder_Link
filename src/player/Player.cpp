#include "Player.h"
#include "PlayerCore.h"
#include "MidiPack.h"
#include "../Config.h"
#include "../engine/Engine.h"
#include <Arduino.h>
#include <FS.h>
#include <SD.h>
#include <SPI.h>
#include "esp_partition.h"
#include "esp_timer.h"

static SPIClass spi(HSPI);
static PlayerCore core;
static volatile Player::Card cardState = Player::NO_CARD;
static volatile Player::State shown = Player::IDLE;
static volatile int playing = -1;
static volatile uint32_t posS = 0, lenS = 0;
// Liste : d'abord les fichiers en memoire, puis ceux de la carte.
static PackEntry mem[MidiPack::MAX];
static volatile uint32_t memCount = 0, sdCount = 0;
// Liste de la carte : reservee au premier passage (tas), pas en memoire fixe.
typedef char SdName[Player::NAME_LEN + 1];
typedef char SdPath[Player::NAME_LEN + 8];
static SdName* sdNames = nullptr;
static SdPath* sdPaths = nullptr;
static const char* memIndex = nullptr; // index du paquet, lu en place dans la flash
static esp_partition_mmap_handle_t memMap;
static const char* volatile trouble = "";

enum Req : uint8_t { R_NONE, R_SCAN, R_PLAY, R_PAUSE, R_RESUME, R_STOP, R_SEEK };
static volatile Req req = R_NONE;
static volatile uint32_t reqIndex = 0, reqSeekS = 0;
static void letGo() { vTaskDelay(1); } // pendant un saut : laisse tourner le reste
static volatile int infoWant = -1, infoDone = -1;
static Smf::TrackInfo infoT[16];
static volatile uint32_t infoN = 0;

class FileSource : public SmfSource
{
public:
    File f;
    int read(uint32_t pos, uint8_t* buf, uint32_t n) override
    {
        if (!f || !f.seek(pos)) return -1;
        return (int) f.read(buf, n);
    }
    uint32_t size() override { return f ? (uint32_t) f.size() : 0; }
};

class FlashSource : public SmfSource
{
public:
    const esp_partition_t* part = nullptr;
    int read(uint32_t pos, uint8_t* buf, uint32_t n) override
    {
        if (!part || pos >= part->size) return -1;
        if (n > part->size - pos) n = part->size - pos;
        return esp_partition_read(part, pos, buf, n) == ESP_OK ? (int) n : -1;
    }
    uint32_t size() override { return part ? part->size : 0; }
};

static FileSource fileSource;
static FlashSource flash;
static SubSource memSource;

static bool isMidi(const char* n)
{
    size_t l = strlen(n);
    return (l > 4 && !strcasecmp(n + l - 4, ".mid")) || (l > 5 && !strcasecmp(n + l - 5, ".midi"));
}

static void closeFile()
{
    core.stop();
    playing = -1;
    if (fileSource.f) fileSource.f.close();
}

static void unmount()
{
    if (fileSource.f) fileSource.f.close();
    SD.end();
    sdCount = 0;
    cardState = Player::NO_CARD;
}

static void scan()
{
    if (core.state() == PlayerCore::PLAYING)
    {
        return; // la recherche bloquerait la lecture
    }
    // Un fichier de la carte en cours : arrete (la liste change). La memoire continue.
    if (playing >= (int) memCount) closeFile();
    sdCount = 0;
    cardState = Player::SCANNING;
    SD.end();
    spi.end();
    spi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    if (!sdNames)
    {
        sdNames = (SdName*) calloc(Player::MAX_SD, sizeof(SdName));
        sdPaths = (SdPath*) calloc(Player::MAX_SD, sizeof(SdPath));
        if (!sdNames || !sdPaths)
        {
            free(sdNames); free(sdPaths);
            sdNames = nullptr; sdPaths = nullptr;
            trouble = "Not enough memory";
            cardState = Player::NO_CARD;
            return;
        }
    }
    if (!SD.begin(PIN_SD_CS, spi, 10000000, "/sd", 2))
    {
        trouble = memCount ? "" : "No SD card";
        unmount();
        return;
    }
    uint32_t k = 0;
    for (const char* dir : {"/", "/midi"})
    {
        File d = SD.open(dir);
        if (!d || !d.isDirectory()) continue;
        for (File f = d.openNextFile(); f && k < Player::MAX_SD; f = d.openNextFile())
        {
            const char* n = f.name();
            if (!f.isDirectory() && n[0] != '.' && isMidi(n) && strlen(n) <= Player::NAME_LEN)
            {
                strcpy(sdNames[k], n);
                snprintf(sdPaths[k], sizeof(sdPaths[k]), "%s/%s", strcmp(dir, "/") ? dir : "", n);
                k++;
            }
            f.close();
        }
        d.close();
    }
    for (uint32_t i = 1; i < k; i++)
    {
        for (uint32_t j = i; j > 0 && strcasecmp(sdNames[j - 1], sdNames[j]) > 0; j--)
        {
            SdName a;
            SdPath b;
            memcpy(a, sdNames[j], sizeof(a)); memcpy(sdNames[j], sdNames[j - 1], sizeof(a)); memcpy(sdNames[j - 1], a, sizeof(a));
            memcpy(b, sdPaths[j], sizeof(b)); memcpy(sdPaths[j], sdPaths[j - 1], sizeof(b)); memcpy(sdPaths[j - 1], b, sizeof(b));
        }
    }
    sdCount = k;
    trouble = (k || memCount) ? "" : "No .mid file";
    cardState = Player::READY;
}

static void startFile(uint32_t i)
{
    closeFile();
    SmfSource* src;
    if (i < memCount)
    {
        memSource.base = &flash;
        memSource.start = mem[i].start;
        memSource.length = mem[i].length;
        src = &memSource;
    }
    else if (cardState == Player::READY && i - memCount < sdCount)
    {
        fileSource.f = SD.open(sdPaths[i - memCount]);
        if (!fileSource.f)
        {
            trouble = "Card removed?";
            unmount();
            return;
        }
        src = &fileSource;
    }
    else
    {
        return;
    }
    if (!core.start(src, esp_timer_get_time()))
    {
        trouble = core.error() == Smf::READ ? "Cannot play" : "MIDI file not recognized";
        return;
    }
    trouble = "";
    playing = (int) i;
    lenS = (uint32_t) (core.durationUS() / 1000000);
}

static void scanStart(uint32_t i);
static void scanStep(bool playing);

static void playerTask(void*)
{
    while (true)
    {
        int64_t now = esp_timer_get_time();
        Req r = req;
        req = R_NONE;
        switch (r)
        {
            case R_SCAN:   scan(); break;
            case R_PLAY:   startFile(reqIndex); break;
            case R_PAUSE:  core.pause(now); break;
            case R_RESUME:
                if (Engine::isRunning(Engine::MIDI)) core.resume(now);
                else trouble = "Start MIDI mode first";
                break;
            case R_STOP:   core.stop(); playing = -1; break;
            case R_SEEK:
                if (!core.seek((int64_t) reqSeekS * 1000000, esp_timer_get_time(), letGo) && core.state() == PlayerCore::FAILED)
                {
                    trouble = "Cannot play";
                }
                break;
            default: break;
        }
        int w = infoWant;
        if (w >= 0)
        {
            infoWant = -1;
            scanStart((uint32_t) w);
        }
        // Analyse des pistes : avance aussi pendant une lecture, par petits morceaux.
        scanStep(core.state() == PlayerCore::PLAYING);
        // Mode MIDI arrete (STOP, arret, autre mode) : pause, jamais de reprise seule.
        if (core.state() == PlayerCore::PLAYING && !Engine::isRunning(Engine::MIDI))
        {
            core.pause(now);
            trouble = "Paused: MIDI mode stopped";
        }
        core.produce(now);
        // Registres des bobines : frontieres calees sur le morceau en cours (en pause compris).
        const bool loaded = core.state() == PlayerCore::PLAYING || core.state() == PlayerCore::PAUSED;
        Engine::setSongRange(loaded ? core.noteLo() : 0, loaded ? core.noteHi() : 0);
        if (core.state() == PlayerCore::FAILED && playing >= 0)
        {
            if (playing >= (int) memCount)
            {
                trouble = "Card removed?";
                unmount();
            }
            else
            {
                trouble = "Memory unreadable";
            }
            playing = -1;
        }
        posS  = (uint32_t) (core.positionUS(now) / 1000000);
        shown = (Player::State) core.state();
        vTaskDelay(pdMS_TO_TICKS(core.state() == PlayerCore::PLAYING ? 5 : 20));
    }
}

// Analyse des pistes d'un titre, par petits morceaux (voir playerTask).
static TrackScan scanner;
static SubSource scanSub;
static FileSource scanFile;
static volatile int scanIdx = -1;

static void scanStart(uint32_t i)
{
    if (scanFile.f) scanFile.f.close();
    scanIdx = -1;
    infoN = 0;
    SmfSource* src = nullptr;
    if (i < memCount)
    {
        scanSub.base = &flash;
        scanSub.start = mem[i].start;
        scanSub.length = mem[i].length;
        src = &scanSub;
    }
    else if (cardState == Player::READY && sdPaths && i - memCount < sdCount)
    {
        scanFile.f = SD.open(sdPaths[i - memCount]);
        src = scanFile.f ? &scanFile : nullptr;
    }
    if (!src || !scanner.start(src, infoT, 16))
    {
        if (scanFile.f) scanFile.f.close();
        infoDone = (int) i; // rien a montrer (illisible)
        return;
    }
    scanIdx = (int) i;
}

// Fait avancer l'analyse en cours.
static void scanStep(bool playing)
{
    int i = scanIdx;
    if (i < 0) return;
    // Pendant une lecture : peu a la fois, la file du lecteur passe d'abord.
    if (scanner.step(playing ? 150 : 5000))
    {
        if (scanFile.f) scanFile.f.close();
        infoN = scanner.count();
        scanIdx = -1;
        infoDone = i;
    }
}

void Player::begin()
{
    pinMode(PIN_SD_CS, INPUT_PULLUP); // carte muette tant qu'on ne s'en sert pas
    flash.part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t) 0x40, "midi");
    const void* p = nullptr;
    // Index (12,8 Ko au plus) lu en place : les noms ne prennent pas de memoire vive.
    if (flash.part && esp_partition_mmap(flash.part, 0, 0x10000, ESP_PARTITION_MMAP_DATA, &p, &memMap) == ESP_OK)
    {
        memIndex = (const char*) p;
        memCount = MidiPack::read(flash, mem, MidiPack::MAX);
    }
    xTaskCreatePinnedToCore(playerTask, "player", 6144, nullptr, 1, nullptr, 0);
}

void Player::requestScan()          { req = R_SCAN; }
void Player::requestInfo(uint32_t i) { infoDone = -1; infoWant = (int) i; }
bool Player::infoReady(uint32_t i)   { return infoDone == (int) i; }
uint32_t Player::infoTracks()        { return infoN; }
const Smf::TrackInfo& Player::infoTrack(uint32_t i) { return infoT[i < 16 ? i : 0]; }
void Player::setTrackMap(const uint8_t* m) { core.setTrackMap(m); }
void Player::play(uint32_t index)   { reqIndex = index; req = R_PLAY; }
void Player::pause()                { req = R_PAUSE; }
void Player::resume()               { req = R_RESUME; }
void Player::stop()                 { req = R_STOP; }
void Player::seek(uint32_t s)       { reqSeekS = s; req = R_SEEK; }
Player::Card Player::card()         { return cardState; }
uint32_t Player::memory()           { return memCount; }
uint32_t Player::count()            { return memCount + (cardState == READY ? sdCount : 0); }
const char* Player::name(uint32_t i)
{
    if (i < memCount) return memIndex + mem[i].nameAt;
    i -= memCount;
    return cardState == READY && sdNames && i < sdCount ? sdNames[i] : "";
}
Player::State Player::state()       { return shown; }
int Player::current()               { return playing; }
uint32_t Player::positionS()        { return posS; }
uint32_t Player::durationS()        { return playing >= 0 ? lenS : 0; }
const char* Player::problem()       { return trouble; }

void Player::drain(int64_t nowUS)
{
    core.consume(nowUS, [nowUS](uint8_t b) { Engine::midiByte(Engine::SDCARD, b, nowUS); });
}
