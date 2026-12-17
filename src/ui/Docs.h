/*
 * Help pages shown on the screen: wiring diagrams (drawn from the pins in
 * Config.h) and the user manual. Data only; UI draws them.
 * Screen font: Latin-1 (no Omega: "ohms", "k").
 */

#pragma once

#include <stdint.h>
#include "../Config.h"

namespace Docs
{
// Shapes of a diagram, in logical interface coordinates (x 16..658, y 70..380).
enum Kind : uint8_t { BOX, LINE, TEXT, HEAD };
// Colors: from the palette (ACC, TXT, MUT, ORG) or fixed (wires).
enum Col : uint8_t { ACC, TXT, MUT, ORG, RED, YEL, BLU, GRY, GRN };
// Special text arguments: ARG_OUTS = list of outputs; ARG_ESTOP = software state.
static constexpr int16_t ARG_NONE = -1, ARG_OUTS = -2, ARG_ESTOP = -3, ARG_SD = -4;

struct Shape
{
    uint8_t     kind, col;
    int16_t     x, y, w, h;   // LINE: from (x, y) to (x + w, y + h)
    const char* text;         // BOX: label at the top; TEXT / HEAD: one line (printf with a, b)
    int16_t     a, b;
};

struct Sheet
{
    const char*  title;
    const Shape* shapes;
    uint8_t      count;
};

// ------------------------------------------------------------------ wiring
static const Shape W_ALL[] = {
    {BOX, ACC, 262, 150, 140, 110, "ESP32", ARG_NONE, 0},
    {BOX, BLU, 24, 82, 150, 56, "Nextion screen", ARG_NONE, 0},
    {TEXT, MUT, 24, 140, 230, 0, "GPIO%d -> RX, GPIO%d <- TX", PIN_NEXTION_TX, PIN_NEXTION_RX},
    {BOX, BLU, 24, 222, 150, 56, "MIDI DIN socket", ARG_NONE, 0},
    {TEXT, MUT, 24, 280, 230, 0, "6N138 -> GPIO%d", PIN_MIDI_RX, 0},
    {BOX, GRN, 490, 82, 160, 56, "6 fibers: GPIO", ARG_NONE, 0},
    {TEXT, MUT, 476, 140, 182, 0, "%s", ARG_OUTS, 0},
    {BOX, RED, 490, 186, 160, 50, "Emergency stop", ARG_NONE, 0},
    {TEXT, MUT, 490, 238, 168, 0, "GPIO%d, NC contact", PIN_ESTOP, 0},
    {BOX, GRY, 490, 270, 160, 50, "microSD card", ARG_NONE, 0},
    {TEXT, MUT, 476, 322, 182, 0, "GPIO %s", ARG_SD, 0},
    {BOX, RED, 262, 300, 140, 50, "5 V 2 A supply", ARG_NONE, 0},
    {TEXT, MUT, 24, 352, 400, 0, "USB: PC (Thunder Link, updates)", ARG_NONE, 0},
    {LINE, YEL, 174, 110, 88, 62, nullptr, 0, 0},
    {LINE, BLU, 174, 250, 88, -20, nullptr, 0, 0},
    {LINE, GRN, 402, 172, 88, -62, nullptr, 0, 0},
    {LINE, RED, 402, 205, 88, 6, nullptr, 0, 0},
    {LINE, GRY, 402, 240, 88, 50, nullptr, 0, 0},
    {LINE, RED, 332, 260, 0, 40, nullptr, 0, 0},
};

static const Shape W_OUT[] = {
    {HEAD, ORG, 16, 72, 642, 0, "One channel per coil, six times:", ARG_NONE, 0},
    {TEXT, TXT, 16, 100, 642, 0, "GPIO -> 1 k -> base of an NPN transistor (BC337, 2N2222)", ARG_NONE, 0},
    {TEXT, TXT, 16, 128, 642, 0, "10 k base to ground: LED off at power-up and while flashing", ARG_NONE, 0},
    {TEXT, TXT, 16, 156, 642, 0, "Collector -> fiber transmitter LED -> LED resistor -> +5 V", ARG_NONE, 0},
    {TEXT, RED, 16, 184, 642, 0, "Transmitters' +5 V through the e-stop's 2nd contact", ARG_NONE, 0},
    {TEXT, TXT, 16, 212, 642, 0, "LED resistor: HFBR-1414 47 ohms (60 mA); IF-E96 100 ohms (30 mA)", ARG_NONE, 0},
    {TEXT, TXT, 16, 240, 642, 0, "High level = LED on = pulse", ARG_NONE, 0},
    {HEAD, ORG, 16, 276, 642, 0, "Pins:", ARG_NONE, 0},
    {TEXT, GRN, 16, 304, 200, 0, "Output 1: GPIO%d", 1, PIN_OUTPUTS[0]},
    {TEXT, GRN, 230, 304, 200, 0, "Output 2: GPIO%d", 2, PIN_OUTPUTS[1]},
    {TEXT, GRN, 444, 304, 200, 0, "Output 3: GPIO%d", 3, PIN_OUTPUTS[2]},
    {TEXT, GRN, 16, 332, 200, 0, "Output 4: GPIO%d", 4, PIN_OUTPUTS[3]},
    {TEXT, GRN, 230, 332, 200, 0, "Output 5: GPIO%d", 5, PIN_OUTPUTS[4]},
    {TEXT, GRN, 444, 332, 200, 0, "Output 6: GPIO%d", 6, PIN_OUTPUTS[5]},
};

static const Shape W_SCREEN[] = {
    {BOX, ACC, 24, 82, 190, 180, "ESP32", ARG_NONE, 0},
    {TEXT, RED, 34, 116, 170, 0, "5V / VIN", ARG_NONE, 0},
    {TEXT, TXT, 34, 151, 170, 0, "GND", ARG_NONE, 0},
    {TEXT, YEL, 34, 186, 170, 0, "GPIO%d (TX)", PIN_NEXTION_TX, 0},
    {TEXT, BLU, 34, 221, 170, 0, "GPIO%d (RX)", PIN_NEXTION_RX, 0},
    {BOX, BLU, 444, 82, 190, 180, "Nextion screen", ARG_NONE, 0},
    {TEXT, RED, 454, 116, 170, 0, "+5V (red)", ARG_NONE, 0},
    {TEXT, TXT, 454, 151, 170, 0, "GND (black)", ARG_NONE, 0},
    {TEXT, YEL, 454, 186, 170, 0, "RX (yellow)", ARG_NONE, 0},
    {TEXT, BLU, 454, 221, 170, 0, "TX (blue)", ARG_NONE, 0},
    {LINE, RED, 214, 130, 230, 0, nullptr, 0, 0},
    {LINE, GRY, 214, 165, 230, 0, nullptr, 0, 0},
    {LINE, YEL, 214, 200, 230, 0, nullptr, 0, 0},
    {LINE, BLU, 214, 235, 230, 0, nullptr, 0, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Crossed wires: TX of one to RX of the other.", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, "Separate 5 V 2 A supply: the screen draws 0.5 A.", ARG_NONE, 0},
    {TEXT, TXT, 16, 336, 642, 0, "Screen silent for 0.75 s: SCREEN LOST, everything stops.", ARG_NONE, 0},
};

static const Shape W_MIDI[] = {
    {BOX, BLU, 24, 82, 130, 90, "DIN socket", ARG_NONE, 0},
    {TEXT, TXT, 34, 112, 110, 0, "pin 4", ARG_NONE, 0},
    {TEXT, TXT, 34, 140, 110, 0, "pin 5", ARG_NONE, 0},
    {LINE, BLU, 154, 126, 96, 0, nullptr, 0, 0},
    {LINE, GRY, 154, 154, 96, 0, nullptr, 0, 0},
    {BOX, ACC, 250, 82, 150, 90, "6N138", ARG_NONE, 0},
    {LINE, BLU, 400, 126, 80, 0, nullptr, 0, 0},
    {BOX, ACC, 480, 82, 160, 90, "ESP32", ARG_NONE, 0},
    {TEXT, BLU, 490, 126, 140, 0, "GPIO%d", PIN_MIDI_RX, 0},
    {TEXT, TXT, 16, 196, 642, 0, "4 -> 220 ohms -> anode (2); 5 -> cathode (3)", ARG_NONE, 0},
    {TEXT, TXT, 16, 224, 642, 0, "1N4148 diode reversed across 2 and 3", ARG_NONE, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Output (6) -> GPIO%d, and 1 k to 3V3", PIN_MIDI_RX, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Pin 7 -> 4.7 k to ground; VCC (8) 3V3, GND (5)", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, "100 nF between 8 and 5, close to the 6N138", ARG_NONE, 0},
    {TEXT, ORG, 16, 336, 642, 0, "Nothing received (DIN at 0 on the MIDI page): swap 4 and 5", ARG_NONE, 0},
};

static const Shape W_ESTOP[] = {
    {BOX, RED, 24, 82, 200, 100, "Mushroom button", ARG_NONE, 0},
    {TEXT, TXT, 34, 112, 180, 0, "NC contact 1", ARG_NONE, 0},
    {TEXT, RED, 34, 144, 180, 0, "NC contact 2", ARG_NONE, 0},
    {LINE, YEL, 224, 126, 76, 0, nullptr, 0, 0},
    {BOX, ACC, 300, 82, 170, 70, "1 k, 10 k, 100 nF", ARG_NONE, 0},
    {LINE, YEL, 470, 126, 50, 0, nullptr, 0, 0},
    {BOX, ACC, 520, 82, 120, 70, "ESP32", ARG_NONE, 0},
    {TEXT, YEL, 530, 112, 100, 0, "GPIO%d", PIN_ESTOP, 0},
    {LINE, RED, 224, 158, 76, 34, nullptr, 0, 0},
    {TEXT, RED, 310, 180, 348, 0, "cuts the transmitters' +5 V", ARG_NONE, 0},
    {TEXT, TXT, 16, 224, 642, 0, "3V3 -> NC 1 -> 1 k -> GPIO%d; 10 k and 100 nF to ground", PIN_ESTOP, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Closed = run. Open or broken wire = stop, all disarmed.", ARG_NONE, 0},
    {TEXT, TXT, 16, 280, 642, 0, "After a stop: close, acknowledge, re-arm each coil.", ARG_NONE, 0},
    {TEXT, RED, 16, 316, 642, 0, "Software: %s", ARG_ESTOP, 0},
};

static const Shape W_SD[] = {
    {HEAD, ORG, 16, 72, 642, 0, "3.3 V microSD module (MIDI file player)", ARG_NONE, 0},
    {TEXT, TXT, 16, 104, 642, 0, "SCK -> GPIO%d", PIN_SD_SCK, 0},
    {TEXT, TXT, 16, 132, 642, 0, "MOSI -> GPIO%d", PIN_SD_MOSI, 0},
    {TEXT, YEL, 16, 160, 642, 0, "MISO -> GPIO%d, and 10 k to 3V3 (required)", PIN_SD_MISO, 0},
    {TEXT, TXT, 16, 188, 642, 0, "CS -> GPIO%d, and 10 k to 3V3", PIN_SD_CS, 0},
    {TEXT, TXT, 16, 216, 642, 0, "VCC 3V3, common GND; 100 nF + 10 µF near the module", ARG_NONE, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Wires shorter than 15 cm.", ARG_NONE, 0},
    {TEXT, TXT, 16, 280, 642, 0, "FAT32 card, 32 GB at most.", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, ".mid files at the root or in the midi folder.", ARG_NONE, 0},
    {TEXT, MUT, 16, 344, 642, 0, "Details: SD_module_guide.pdf", ARG_NONE, 0},
};

#define DOCS_N(a) (uint8_t) (sizeof(a) / sizeof(a[0]))
static const Sheet WIRING[] = {
    {"Overview", W_ALL, DOCS_N(W_ALL)},
    {"Outputs to the fibers", W_OUT, DOCS_N(W_OUT)},
    {"Nextion screen", W_SCREEN, DOCS_N(W_SCREEN)},
    {"MIDI: DIN socket", W_MIDI, DOCS_N(W_MIDI)},
    {"Emergency stop", W_ESTOP, DOCS_N(W_ESTOP)},
    {"microSD card", W_SD, DOCS_N(W_SD)},
};
static constexpr int WIRING_COUNT = (int) (sizeof(WIRING) / sizeof(WIRING[0]));

// ------------------------------------------------------------------ manual
// Title, then text: \n = new paragraph. Wrapped automatically to the width.
struct Page { const char* title; const char* text; };
static const Page MANUAL[] = {
    {"Principle",
     "Thunder Link drives up to 6 Tesla coils through optical fiber.\n"
     "1. Choose the profile of each coil (Settings > Coils): it sets its limits.\n"
     "2. Arm the coils you want: hold their number for 0.8 s.\n"
     "3. Set the ontime (Transient or MIDI), then start with the green triangle.\n"
     "Only armed coils fire. At power-up everything is disarmed and the ontime is 0. "
     "A short press on an armed coil disarms it at once.\n"
     "Never connect a coil without the physical emergency stop wired and enabled."},
    {"Home",
     "TRANSIENT, MIDI, PLAYER: the three ways to play.\n"
     "SETTINGS: coils, profiles, Wi-Fi, colors, wiring, documentation.\n"
     "STATUS: mode and run state; load gauge (most loaded coil / its limit) and armed gauge. "
     "Tap: start or stop the mode shown.\n"
     "EMERGENCY STOP: cuts everything and disarms; acknowledge, then re-arm.\n"
     "At the bottom, the coils: green armed, red disarmed, purple playing; below, the real duty and the notes."},
    {"Stops and messages",
     "The message at the top gives the status. Red: a stop; tap it to acknowledge, once the cause is removed.\n"
     "Causes: E-STOP OPEN, SCREEN LOST, SCREEN STOP, WEB STOP, ENGINE STALLED.\n"
     "After a stop nothing restarts by itself: remove the cause, acknowledge, re-arm each coil, restart.\n"
     "Saving anything (profiles, names, settings) requires disarmed coils.\n"
     "Ceilings: 1000 µs ontime, 20 % duty, whatever the profile."},
    {"Transient",
     "ONTIME, FREQUENCY (1 to 1000 Hz), CYCLES per burst (0 = continuous), PAUSE between bursts.\n"
     "- and +: one step; held, they repeat. The slider can be tapped or dragged.\n"
     "Coil: short press = set it alone (again = all); long press = arm or disarm.\n"
     "Under each coil: the ontime it will really play, according to its profile.\n"
     "Duty in yellow: the request exceeds the limit, the ontime is reduced automatically."},
    {"MIDI",
     "Inputs: USB (ThunderLink.exe on the PC), DIN socket, and the player.\n"
     "ONTIME in % of each coil's maximum. CHANNELS: which channel plays on which coil. "
     "ENVELOPES: AUTO or USE (instrument), NEW ENVELOPE: faders, checked coils "
     "live, SAVE = USER envelope in the list (can be deleted).\n"
     "Card of each coil: number (gauge while playing), notes received, ontime and frequency played.\n"
     "Above the cards: why nothing plays (no MIDI, not started, not armed, ontime at 0).\n"
     "Settings > MODE: PRO = ontime fader and note grid (see the PRO board page).\n"
     "Channels, envelopes and instrument are saved automatically."},
    {"QCW",
     "Settings > MODE > QCW (coils disarmed): coil 2 becomes a QCW. Its output gives the ontime "
     "(driver), coil 3's output the buck PWM (31.25 kHz, filtered on the buck side); coil 3 can no longer be armed. "
     "The MIDI tile becomes QCW.\n"
     "One shot (Finn Hammer's ramp): buck at WICK for 2 ms, ontime from 1 ms, ramp from WICK to WICK + AMPLITUDE, "
     "fall to 0, ontime off 1 ms later. ONTIME: length of the shot. FALL: length of the fall in % "
     "of the rise (20 % like Hammer); the rise adjusts, the ontime does not change.\n"
     "Connections on the right: ONTIME and BUCK, output and GPIO (COILS > OUTPUT).\n"
     "Long press on QCW: arm. FIRE: one shot. Triangle: SHOTS/S shots per second.\n"
     "Ceilings: 23.6 ms ontime, 25 shots/s. Coil profiles do not apply to the QCW."},
    {"Player",
     "Songs in MEMORY, then those on the SD card. Short press: play. Long press: song settings.\n"
     "Left box: playlist, with the play order (order of the taps). At the end of a playlist song, the next one starts.\n"
     "Progress bar: tap or drag to jump to a position.\n"
     "At the bottom: MIDI, loop, shuffle, A-Z, previous, play / pause, next.\n"
     "Loop: single song repeated, or playlist restarted. Shuffle: no repeats."},
    {"Song settings",
     "Channels -> coils grid specific to the song (otherwise it follows the CHANNELS page).\n"
     "trk. row: tracks of each channel; tap it to see their names.\n"
     "TRACKS: tap a track to choose its channel (1 to 16), the original one, or MUTED.\n"
     "GENERAL: back to the CHANNELS page. SAVE: coils disarmed. PLAY: play this song.\n"
     "Changes are heard at once if the song is playing."},
    {"Ranges",
     "SETTINGS > COILS, RANGE column: ALL, LOW, MID or HIGH, depending on what the coil plays best "
     "(tap to change, coils disarmed).\n"
     "When a channel goes to several coils and one of them has a range, each note goes to ONE coil of its "
     "range instead of all of them: chords are split, low notes to the low coils, high notes to the high ones. "
     "Two coils with the same range share its notes; an ALL coil takes any note.\n"
     "Boundaries: from the lowest to the highest note of the song (drums excluded), in equal parts, "
     "one per range present. Live MIDI: notes heard since the start.\n"
     "Everything on ALL: each coil of the channel plays all its notes, as before.\n"
     "A note given to a coil on the PRO board comes before the ranges."},
    {"PRO board",
     "SETTINGS > MODE > PRO. Left: ONTIME. Right, one row per note (low at the bottom), "
     "over the span of the song played, otherwise C2 to B5.\n"
     "Played notes scroll in the color of their coil: 1 blue, 2 orange, 3 purple, 4 teal, "
     "5 pink, 6 yellow; several armed coils on a note: stripes; none: gray.\n"
     "Slide on the grid to choose notes, then tap a card: they go to that coil only, whatever "
     "their channel. All already on that coil: they go back to AUTO (the usual split).\n"
     "Disarmed coil: its notes are silent. Drums, muted channels and SIMPLE mode: not affected."},
    {"Settings",
     "COILS: name (tap it), output, profile, range and limits of each coil; 4 or 6 coils in use.\n"
     "PROFILES: min and max ontime, min offtime, max duty, voices, channels; create, duplicate, delete.\n"
     "WI-FI: THUNDER-LINK network for the phone, or the desktop PC's router.\n"
     "COLORS: six palettes; the coil colors never change.\n"
     "WIRING: connection diagrams. DOCUMENTATION: this manual.\n"
     "MODE: SIMPLE or PRO MIDI desk, or QCW (see the QCW page)."},
    {"Web page",
     "Phone: SETTINGS > WI-FI, PHONE mode, Turn on. Join THUNDER-LINK with the code shown, "
     "then tap \"Sign in to network\".\n"
     "Desktop PC: ROUTER mode; open the address shown, type the code.\n"
     "It shows the status and the coils, sets the Transient and the MIDI ontime, and manages the music.\n"
     "Not possible from the page: arm, acknowledge, start. Its STOP is a convenience, not a safety device."},
};
static constexpr int MANUAL_COUNT = (int) (sizeof(MANUAL) / sizeof(MANUAL[0]));
}
