// Wi-Fi simule.
#pragma once
#include <string.h>
#include "../../src/net/Net.h"
static Net::State fakeNet = Net::OFF;
static Net::Mode fakeMode = Net::AP;
static Net::Scan fakeScan = Net::IDLE;
static char fakeBox[33] = "", fakePass[64] = "";
static int netOn = 0, netOff = 0, netNew = 0, netScan = 0, netBox = 0;
void Net::requestOn() { netOn++; fakeNet = Net::ON; }
void Net::requestOff() { netOff++; fakeNet = Net::OFF; }
void Net::requestNewPassword() { netNew++; }
void Net::requestMode(Mode m) { fakeMode = m; }
void Net::requestScan() { netScan++; fakeScan = Net::DONE; }
void Net::requestBox(const char* s, const char* p) { netBox++; strcpy(fakeBox, s); strcpy(fakePass, p); fakeMode = Net::BOX; }
Net::State Net::state() { return fakeNet; }
Net::Mode Net::mode() { return fakeMode; }
const char* Net::password() { return "WWWWMMMM2345"; }
bool Net::hasBox() { return fakeBox[0]; }
const char* Net::network() { return fakeMode == AP ? SSID : fakeBox; }
const char* Net::address() { return fakeNet == ON ? (fakeMode == AP ? "http://192.168.4.1" : "http://192.168.100.200") : "-"; }
uint32_t Net::clients() { return 2; }
Net::Scan Net::scan() { return fakeScan; }
uint32_t Net::scanCount() { return 8; }
const char* Net::scanName(uint32_t i)
{
    // Noms hostiles compris : 32 caracteres larges, accents, guillemets, UTF-8 casse.
    static const char* const N[] = {"Livebox-1234", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "Caf\xc3\xa9 \"libre\" \\", "\xc3", "\xff\xfe\xe9", "\xf0\x9f\x98\x80 emoji", "ouvert", "der"};
    return i < 8 ? N[i] : "";
}
bool Net::scanSecure(uint32_t i) { return i != 6; }
int Net::scanLevel(uint32_t) { return -67; }
