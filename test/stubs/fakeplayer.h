// Lecteur simule.
#pragma once
#include "../../src/player/Player.h"
static Player::Card fakeCard = Player::NO_CARD;
static Player::State fakePlay = Player::IDLE;
static int fakeCur = -1, plScan = 0, plPlay = 0, plPause = 0, plResume = 0, plStop = 0;
static const char* fakeProblem = "";
static uint32_t fakeCount = 12;
void Player::begin() {}
void Player::requestScan() { plScan++; fakeCard = Player::READY; }
void Player::play(uint32_t i) { plPlay++; fakeCur = (int) i; fakePlay = Player::PLAYING; }
void Player::pause() { plPause++; if (fakePlay == Player::PLAYING) fakePlay = Player::PAUSED; }
void Player::resume() { plResume++; if (fakePlay == Player::PAUSED) fakePlay = Player::PLAYING; }
void Player::stop() { plStop++; fakePlay = Player::IDLE; fakeCur = -1; }
static int plSeek = -1;
void Player::seek(uint32_t s) { plSeek = (int) s; }
Player::Card Player::card() { return fakeCard; }
static uint32_t fakeMem = 0;
uint32_t Player::memory() { return fakeMem; }
uint32_t Player::count() { return fakeMem + (fakeCard == READY ? fakeCount : 0); }
const char* Player::name(uint32_t i)
{
    static const char* const N[] = {"Bach - Toccata.mid", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "Caf\xc3\xa9.mid", "\xff\xfe.mid", "a.midi", "b.mid", "c.mid", "d.mid", "e.mid", "f.mid", "g.mid", "zz.mid"};
    if (i < fakeMem) return i % 2 ? "Tetris (Good)" : "Axel F";
    i -= fakeMem;
    return i < count() - fakeMem ? N[i] : "";
}
Player::State Player::state() { return fakePlay; }
int Player::current() { return fakeCur; }
uint32_t Player::positionS() { return fakeCur >= 0 ? 75 : 0; }
uint32_t Player::durationS() { return fakeCur >= 0 ? 3725 : 0; }
const char* Player::problem() { return fakeProblem; }
void Player::drain(int64_t) {}
static int infoAsked = -1;
void Player::requestInfo(uint32_t i) { infoAsked = (int) i; }
bool Player::infoReady(uint32_t i) { return infoAsked == (int) i; }
static uint8_t fakeMap[16] = {};
static int mapPushes = 0;
uint32_t Player::infoTracks() { return 4; }
const Smf::TrackInfo& Player::infoTrack(uint32_t i)
{
    // Piste 0 sans note (tempo), puis melodie (canal 1), basse (canal 4), batterie (canal 10).
    static const Smf::TrackInfo T[4] = {{"Tempo", 0, 0}, {"Melodie", 120, 1}, {"Basse", 7, 1 << 3}, {"", 40, 1 << 9}};
    return T[i < 4 ? i : 0];
}
void Player::setTrackMap(const uint8_t* m) { mapPushes++; for (int i = 0; i < 16; i++) fakeMap[i] = m ? m[i] : 0; }
