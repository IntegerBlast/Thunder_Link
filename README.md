# Thunder Link

**Tesla coil interrupter on ESP32, with a 7 inch Nextion touch screen.**
Up to 6 coils driven through optical fiber: Transient mode, live MIDI (USB and DIN socket),
MIDI file player (internal memory and microSD card), **notes of a song split across several coils**,
**QCW coil driving** (ontime and buck ramp), a web control page,
and a PC program that works as a MIDI bridge and updates the interrupter.

*[Version française](README.fr.md)*

<p align="center">
  <img src="docs/photos/3579.jpg" alt="The open Thunder Link interrupter: orange case, 7 inch touch screen on the MIDI PRO desk" height="420">
  <img src="docs/photos/3581.jpg" alt="A running Tesla coil driven by Thunder Link: large purple sparks" height="420">
</p>

## Quick start (Windows, nothing to compile)

**First time?** The [**Getting started**](docs/GETTING_STARTED.md) guide goes through these steps one by one, in detail,
up to the first note played.

1. **Download `ThunderLink.exe`** from the [Releases](https://github.com/IntegerBlast/Thunder_Link/releases/latest).
   If the board does not show up as a COM port: [CP210x USB driver](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers).
2. **Flash the ESP32**: plug it in over USB, start `ThunderLink.exe`, choose its port, click
   **UPDATE THE INTERRUPTER** then accept the **full installation** (about 3 minutes).
3. **Prepare the screen** (once): copy `Syntherrupter_Nextion_NX8048P070_011.tft`, taken from
   [this Syntherrupter zip](https://github.com/MMMZZZZ/Syntherrupter/releases/download/v4.3.0-beta.4/Syntherrupter_Firmwares_v4.3.0-beta.4.zip),
   alone on a FAT32 microSD card, insert it into the Nextion screen and power it up.
4. **Wire**, powered off and without any coil. The ESP32 signals are **3.3 V**: never 5 V on a
   GPIO pin; all grounds are connected.

   [![Wiring diagram: the ESP32 and what connects to each pin](docs/images/wiring.png)](docs/Wiring_diagrams.pdf)

   **→ [Complete wiring diagrams (PDF)](docs/Wiring_diagrams.pdf)**: one page per circuit, with the parts
   (outputs to the fiber transmitters, screen and power supply, MIDI DIN socket, emergency stop). In short:

   | ESP32 | Connect to |
   |---|---|
   | 5V/VIN and GND | 5 V 2 A power supply, and the screen's +5V / GND |
   | GPIO17 and GPIO16 | Screen RX and TX (crossed wires) |
   | GPIO34 | Emergency stop: 3V3 → mushroom button (NC contact) → 1 kΩ → GPIO34, with 10 kΩ and 100 nF to GND. **Required**: without it, the screen stays on "E-STOP OPEN" |
   | GPIO18, 19, 21, 22, 23, 27 | Outputs 1 to 6: NPN transistor (1 kΩ on the base, 10 kΩ base–ground) → optical fiber transmitter |

5. **Power up**: the banner shows "READY". To play from the PC, install
   [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html) (virtual MIDI driver, free),
   click CONNECT in `ThunderLink.exe`, then choose the "Thunder Link" MIDI output in your music software.

Next: [first steps on the screen](docs/USAGE.md) and, **before any coil**, the
[emergency stop](docs/Emergency_stop_guide.pdf) tests. The installed MIDI memory holds 12 public domain pieces (Bach, Beethoven,
Pachelbel, Grieg, Joplin…, list in [`tools/midi_public.txt`](tools/midi_public.txt)).
**To add your own songs, the simplest way**: copy `.mid` files onto a microSD card (`MIDI` folder)
and insert it into the interrupter's microSD reader ([module guide](docs/SD_module_guide.pdf)). You can also put them
in the internal memory: [Installation § 7](docs/INSTALLATION.md#7-midi-memory-optional).

## The prototype

<p align="center">
  <img src="docs/photos/3574.jpg" alt="The open interrupter, home page on the screen" width="32%">
  <img src="docs/photos/3575.jpg" alt="MIDI PRO desk: ontime and envelope faders, LIVE / PRESET and ALL / INDIVIDUAL switches" width="58%">
</p>

*The prototype under test, coils disconnected: version 1.8.164 (screen still in French), 4 coils in use; home page, then the MIDI PRO desk
while a song is playing. In these photos the physical emergency stop was not wired yet ("E-STOP DÉSACTIVÉ"
at the top of the screen); it is enabled in the published sources.*

![Home, Transient, MIDI PRO desk and coils](docs/images/apercu.png)

*Pictures produced by the interface simulation (`test/apercu.py`): the screen's real fonts differ a little.*

---

> [!WARNING]
> **A Tesla coil can kill.** This project drives high voltage, high current devices.
> It comes with no warranty at all (see the license). The software limits ontime and duty, but it does not
> replace a **physical emergency stop that cuts the power**. Do all tests
> **with the coils disconnected**, with an oscilloscope or LEDs, before connecting a coil.
> Read [`docs/SAFETY.md`](docs/SAFETY.md).

## What the interrupter does

- **6 optical fiber outputs** (4 or 6 coils in use, your choice), each coil wired to the output
  of your choice.
- **One limit profile per coil**: min and max ontime, min offtime, max duty, number of voices, MIDI channels.
- **Coil by coil arming** (long press); at power-up everything is disarmed and the ontime is 0.
- **Transient**: ontime, frequency (1 to 1000 Hz), cycles per burst, pause between bursts.
- **Live MIDI** over USB (with the PC program) or through a **DIN** socket: channels → coils matrix,
  per-instrument envelopes, personal envelopes USER 1 to 6, **SIMPLE** or **PRO** desk, ontime per coil.
- **Notes split across coils**: the song is broken down note by note and each note goes to one coil
  (LOW / MID / HIGH ranges, or notes assigned by hand on the PRO desk grid;
  see [Notes split across coils](#notes-split-across-coils) below).
- **QCW mode**: a QCW coil driven on two outputs, the driver's ontime and the buck ramp PWM
  (see [QCW mode](#qcw-mode) below).
- **MIDI file player** from the internal memory (about 2.4 MB) and from a microSD card: A–Z list, playlist, loop, shuffle,
  per-song settings (channels, tracks), touch progress bar.
- **Web page** over Wi-Fi: `THUNDER-LINK` network for a phone (captive portal), or joining the home
  router for a desktop PC. You can adjust and monitor there; **you cannot arm from it**.
- **PC program `ThunderLink.exe`** (Windows): creates the "Thunder Link" MIDI output for your music
  software and sends it to the board over USB; **UPDATE THE INTERRUPTER** button (settings backup,
  writing, verification) and full installation of a new board.
- **On-screen help**: wiring diagrams drawn from the program's pins, and a manual.

## Notes split across coils

New in **1.9.175**. Thunder Link **breaks the MIDI file down note by note and spreads the notes over several
coils**: a chord played by a single instrument can sound on three coils at once, one note each, instead of
landing whole on the same coil.

- **Ranges** (SETTINGS > COILS, RANGE column): each coil gets a range, ALL, LOW, MID or HIGH. When a
  channel goes to several coils, each note goes to **a single** coil of its range (the least busy one). The
  boundaries between low, mid and high follow the lowest and highest notes of the song. Only armed coils receive
  notes. Everything on ALL: every coil of the channel plays everything.
- **PRO desk note grid** (MIDI page): one row per note; played notes scroll by in the colour of the coil playing
  them (stripes when several). Drag a finger to pick notes, then tap a coil's card to give them to it: they take
  priority over the ranges. Tapping the same coil again puts them back on AUTO.

<p align="center">
  <img src="docs/images/midi_pro.png" alt="MIDI PRO desk: coil cards at the top, ONTIME fader, note grid from C2 to B5 with notes assigned to coils in colour, and a note scrolling in the colour of coil 2" width="70%">
</p>

## QCW mode

New in **1.9**. A **QCW** coil (Quasi Continuous Wave, ramped coil: long, straight, "sword" like sparks)
is not driven with short pulses: during a shot of several milliseconds, the driver stays on and the bridge
voltage ramps up thanks to a **buck** converter placed in front of it. Thunder Link drives both at once.
The shot's shape and its values follow **Finn Hammer**'s QCW ramp generator
(`QCW_ramp_generator.ino`, 2019), rewritten for the ESP32.

<p align="center">
  <img src="docs/photos/1.jpg" alt="Test with Marco Lab's QCW coil, driven by Thunder Link in QCW mode: long branched discharge above the toroid" height="460">
  <img src="docs/photos/3638.jpg" alt="The QCW driving interface on the Thunder Link interrupter: shot shape, WICK, ONTIME, AMPLITUDE, FALL, SHOTS/S faders, armed QCW coil" height="300">
</p>

*Test with **Marco Lab**'s QCW coil, and the QCW driving interface on the interrupter during the tests (development version
1.8.172+, screen in French: the "TIRS …" diagnostic line has been removed since; physical emergency stop not wired yet on this
prototype, "E-STOP DÉSACTIVÉ").*

**▶ [Video of the test with Marco Lab's QCW coil (YouTube)](https://youtu.be/UjSodGeG3q0)**

<p align="center">
  <img src="docs/images/qcw.png" alt="QCW page: shot shape (buck in orange, ontime below), five faders WICK, ONTIME, AMPLITUDE, FALL, SHOTS/S, FIRE button and connections" width="70%">
</p>

**Turning it on**: SETTINGS > MODE > **QCW**, all coils disarmed (the choice is saved).
Coil 2 becomes the QCW and the home page's MIDI tile becomes **QCW**.

| Output (default) | Signal | To |
|---|---|---|
| Output 2 (GPIO19), coil 2 | **Ontime**: high during the whole shot | Driver enable (for example UD2.7), through fiber |
| Output 3 (GPIO21), coil 3 | **Buck PWM**, 31.25 kHz, duty cycle = ramp level | Buck control, **to be filtered on the buck side** (like Finn Hammer's circuit) |

Coil 3 can no longer be armed ("BUCK QCW" under it); the other coils stay normal. Both outputs
follow SETTINGS > COILS > OUTPUT, and the QCW page shows on the right the output and GPIO of the ontime and of the buck.

**A shot** (drawn at the top of the page, buck in orange, ontime below):

1. the buck starts at the **WICK** level for 2 ms (arc ignition);
2. the ontime goes high 1 ms after the start of the shot;
3. the buck ramps from WICK to WICK + AMPLITUDE (**rise**);
4. then goes back down to 0 (**fall**);
5. the ontime goes low 1 ms after the end of the fall.

**The five faders**

| Fader | Role | Range |
|---|---|---|
| WICK | Buck level before the ramp | 1 to 50 / 255 (shown in % of the PWM) |
| ONTIME | Shot length (WICK + rise + fall) | 3 to 23.6 ms, in steps of 0.2 ms |
| AMPLITUDE | Ramp height above WICK | peak WICK + AMPLITUDE at most 253 / 255; **0 at power-up** |
| FALL | Fall length in % of the rise | 5 to 100 %, in steps of 5; 20 % at start, like Finn Hammer |
| SHOTS/S | Rate while running | 1 to 25 shots per second |

FALL changes the split between rise and fall, not the ontime: the rise adjusts so that the shot keeps the
length set by ONTIME. The page also shows the buck **peak** and the **duty** (ontime × rate).

**Playing**: long press on the QCW coil to arm it, then **FIRE** for a single shot, or the **triangle** to fire
SHOTS/S times per second. The QCW only receives its shots: neither Transient nor MIDI on its two outputs.

**Protections specific to QCW mode** (`src/Config.h`, `src/engine/Qcw.h`):

- ceilings checked at the start of each shot: ontime **23.6 ms**, rise **18 ms**, peak **253 / 255**,
  WICK **50 / 255**, at least **40 ms** between two shots (25 per second);
- the **coil profiles do not apply** to the QCW (their 1000 µs ceiling stays the one of the other coils):
  choose WICK, AMPLITUDE and ONTIME according to your buck and bridge, starting low;
- disarming, or any stop cause (emergency stop, screen lost…), cuts **both outputs at once, even in the middle
  of a shot**;
- the buck PWM is sent in chunks of about 2 ms, renewed while the coil is armed: if the program stops,
  the buck falls back to 0 at the latest at the end of the chunk; a shot that does not end is stopped by a
  safety net (pins at 0) 20 ms after its latest possible end.

Tested with Marco Lab's QCW coil and its buck, FALL fader included: it works well.

## Project status

Version **1.9**, with QCW mode (above). Thunder Link has been **tested on a running Tesla coil** and everything works: profiles,
channel assignment from the songs, Transient mode, envelopes. Tested 1.30 m from the sparks, without any
problem, with good shielding of the enclosure (video soon on YouTube).

QCW mode tested with Marco Lab's QCW coil and its buck.

Also tested on the board: saving profiles, MIDI from the PC, internal memory player,
MIDI PRO desk and USER envelopes, web page (phone, and desktop PC through the router), update and installation
with `ThunderLink.exe`, **microSD card** player, outputs checked with an oscilloscope.

Not done yet or not tested yet:

| Topic | Status |
|---|---|
| Notes split across coils (ranges, PRO desk grid) | Tested in simulation, **not yet on a board** |
| Physical emergency stop (GPIO34) | Enabled in these sources, **not tested yet** on a board |
| Project's own Nextion screen file | Not done yet: Syntherrupter's is used |

## Hardware

| Part | Model used |
|---|---|
| Board | ESP32 DevKit (ESP32-WROOM, ESP32-D0WD-V3, **4 MB** flash, CP2102 USB) |
| Screen | Nextion **NX8048P070_011R** (7 inch, 800 × 480, resistive touch) |
| Outputs | 6 optical fiber transmitters (HFBR-1414 or IF-E96) through NPN transistors |
| MIDI DIN | 6N138 optocoupler |
| Emergency stop | Mushroom button with **two NC contacts** |
| Power supply | 5 V 2 A |

Pins: outputs **18, 19, 21, 22, 23, 27** · screen **16** (RX) / **17** (TX) · MIDI DIN **32** ·
emergency stop **34** · microSD 14, 13, 35, 4. Everything is in [`src/Config.h`](src/Config.h)
and in the wiring diagrams.

## Documentation

| Document | Content |
|---|---|
| [Getting started](docs/GETTING_STARTED.md) | Step by step with `ThunderLink.exe`, no compiling: flashing, screen, wiring, first tests |
| [Installation](docs/INSTALLATION.md) | Hardware, wiring, Nextion screen, compiling, flashing, MIDI memory |
| [Usage](docs/USAGE.md) | First steps, screen pages, modes, web page, stops |
| [PC software](docs/PC_SOFTWARE.md) | MIDI bridge and interrupter update (`pont/`) |
| [Safety](docs/SAFETY.md) | The program's protections and what they do not do |
| [Development](docs/DEVELOPMENT.md) | Architecture, PC simulation, version number, interface pictures |
| [Wiring diagrams (PDF)](docs/Wiring_diagrams.pdf) | Six diagrams: overview, outputs, screen, MIDI, emergency stop, microSD |
| [Emergency stop guide (PDF)](docs/Emergency_stop_guide.pdf) | Wiring, multimeter check, tests |
| [Interface guide (PDF)](docs/Interface_guide.pdf) | Every screen page, annotated |
| [microSD module guide (PDF)](docs/SD_module_guide.pdf) | Wiring and check of the player's microSD module |

The same documents in French are in [`docs/fr/`](docs/fr/).

## Compiling it yourself

1. Wire according to [`docs/Wiring_diagrams.pdf`](docs/Wiring_diagrams.pdf), **without any coil**.
2. Load the Syntherrupter v4.3.0-beta.4 screen file onto the Nextion (the screen's microSD card).
3. Compile and flash with arduino-cli (**esp32 core 3.3.0**; 4.0.0 does not compile):
   ```
   python tools/version.py
   arduino-cli compile --fqbn esp32:esp32:esp32 --upload -p COM3 .
   ```
4. Optional: build the MIDI memory with your files (`tools/midi_memoire.py`) and write it at `0x1A0000`.
5. Wire and test the emergency stop ([guide](docs/Emergency_stop_guide.pdf)) before any coil.

Details, variants and pitfalls are in [`docs/INSTALLATION.md`](docs/INSTALLATION.md).

## Repository layout

```
thunderlink.ino     Arduino sketch (core 1: signal; core 0: screen, web, monitoring)
partitions.csv      partition table (program, settings, MIDI memory)
src/                interrupter firmware
  engine/             pulse engine, MIDI synthesis, limiter, QCW shots
  safety/             arming, stops, monitoring
  ui/                 interface drawn on the Nextion screen, on-screen help
  player/             MIDI file player
  net/                Wi-Fi and web page
  config/             profiles and settings in flash
  hal/                RMT outputs, MIDI DIN input
pont/               PC program (Python): MIDI bridge, interrupter update
test/               PC simulation (g++, clang++ or zig)
tools/              version number, MIDI memory builder
docs/               documentation and PDF guides (French in docs/fr/)
proto/              screen measurement bench
```

Code comments are in French.

## License

[Mozilla Public License 2.0](LICENSE). Credits and third-party components: [`NOTICE.md`](NOTICE.md).

Thunder Link by **@CreatyBin**, based on [Syntherrupter](https://github.com/MMMZZZZ/Syntherrupter)
by Max Zuidberg. QCW mode after Finn Hammer's ramp generator.
