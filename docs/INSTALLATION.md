# Installation

From bare hardware to an interrupter that boots. **Everything is done with the coils disconnected.**

1. [Hardware](#1-hardware)
2. [Wiring](#2-wiring)
3. [Nextion screen](#3-nextion-screen)
4. [Software to install](#4-software-to-install)
5. [Compiling](#5-compiling)
6. [Flashing the board](#6-flashing-the-board)
7. [MIDI memory (optional)](#7-midi-memory-optional)
8. [First power-up](#8-first-power-up)
9. [Troubleshooting](#9-troubleshooting)

---

## 1. Hardware

| Part | Model used | Notes |
|---|---|---|
| ESP32 board | DevKit ESP32-WROOM (ESP32-D0WD-V3) | **4 MB of flash minimum** (the partition table uses all of it); USB through CP2102 |
| Screen | Nextion NX8048P070_011R | 7 inch, 800 × 480, resistive touch |
| Outputs | 6 × NPN transistor (BC337, 2N2222) + fiber transmitter (HFBR-1414 or IF-E96) | One channel per coil |
| MIDI DIN input | 6N138 optocoupler, 1N4148 diode, resistors | Optional |
| Emergency stop | Mushroom button with **two NC contacts** | The first one informs the ESP32, the second one cuts the transmitters' 5 V |
| Power supply | 5 V 2 A | The 7 inch screen draws too much for the PC's USB |
| microSD module | 3.3 V SPI module, 2 × 10 k | Optional: MIDI file player on a card (see `SD_module_guide.pdf`) |

## 2. Wiring

[![Wiring overview](images/wiring.png)](Wiring_diagrams.pdf)

The complete diagrams are in [`Wiring_diagrams.pdf`](Wiring_diagrams.pdf) (six diagrams) and, for the emergency
stop, in [`Emergency_stop_guide.pdf`](Emergency_stop_guide.pdf). The same diagrams are shown on
the screen: SETTINGS > WIRING. The pins come from [`src/Config.h`](../src/Config.h).

| Function | ESP32 pin |
|---|---|
| Outputs 1 to 6 | GPIO 18, 19, 21, 22, 23, 27 |
| Nextion screen | GPIO 17 (TX) → screen RX, GPIO 16 (RX) ← screen TX |
| MIDI DIN (6N138 output) | GPIO 32 |
| Emergency stop | GPIO 34 |
| microSD (player) | SCK 14, MOSI 13, MISO 35, CS 4 |

Rules to follow:

- The ESP32 signals are **3.3 V**: never 5 V on a GPIO pin. All grounds are connected.
- **Outputs**: GPIO → 1 kΩ → transistor base, and **10 kΩ between base and ground** (LED off at boot
  and while flashing). Collector → transmitter LED → resistor → +5 V. High level = LED on = pulse.
  LED resistor: 47 Ω for an HFBR-1414 (60 mA), 100 Ω for an IF-E96 (30 mA).
- **The transmitters' +5 V goes through the emergency stop's second contact.**
- **Emergency stop**: 3.3 V → NC contact no. 1 → 1 kΩ → GPIO34, with 10 kΩ and 100 nF to ground.
  Closed = run; open or broken wire = stop. GPIO 34 and 35 have no internal pull.
- **Screen**: crossed wires (TX to RX). Separate **5 V 2 A** supply, not the 5 V of the ESP32 powered by the PC's USB;
  it can also power the ESP32 through its 5V/VIN pin (the USB cable can stay plugged in).
- **MIDI DIN**: socket pin 4 → 220 Ω → 6N138 anode (2); pin 5 → cathode (3); 1N4148 reversed
  between 2 and 3. Output (6) → GPIO32 with 1 kΩ to 3.3 V; pin 7 → 4.7 kΩ to ground; VCC (8) at 3.3 V;
  100 nF between 8 and 5.

Before any coil: oscilloscope on each transistor's collector, TRANSIENT page, ontime 10 µs. You must
see pulses of the right width on the right channel, and nothing at power-up or while flashing.

## 3. Nextion screen

The program draws the whole interface itself, but it relies on the fonts of an existing screen
file: the one of **Syntherrupter v4.3.0-beta.4** (MPL-2.0 license). A screen file of Thunder Link's own
is not done yet.

1. Download `Syntherrupter_Firmwares_v4.3.0-beta.4.zip` from
   <https://github.com/MMMZZZZ/Syntherrupter/releases/tag/v4.3.0-beta.4>.
2. Extract **`Syntherrupter_Nextion_NX8048P070_011.tft`** from it (for an NX8048P070_011R).
3. Copy it **alone** onto a FAT32 formatted microSD card.
4. Screen powered off: insert the card, power up, wait for the end of the update shown.
5. Power off, remove the card, power up again.

Only the NX8048P070_011R has been tested. The other 800 × 480 screens (5 or 7 inch) have a file in the same
zip, but they have not been tested.

## 4. Software to install

- Silicon Labs **CP210x USB driver** (otherwise the board does not show up as a COM port):
  <https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers>
- **arduino-cli** (<https://arduino.github.io/arduino-cli/>) or **Arduino IDE 2**, with Espressif's
  **esp32** core, **version 3.3.0**. 4.0.0 does not compile the project
  (`'PERIPH_RMT_MODULE' was not declared` in `src/hal/RMTOut.cpp`).
  ```
  arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
  arduino-cli core install esp32:esp32@3.3.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
  ```
- **Python 3** (3.12 used) for the version number, the MIDI memory, the PC program and the simulation.
- **Git**, to get the sources and compute the version number.

No extra Arduino library: everything comes from the esp32 core (WiFi, Preferences, DNSServer, ESPmDNS…).

## 5. Compiling

Arduino requires the folder to have the sketch's name: clone into a **`thunderlink`** folder.

```
git clone https://github.com/IntegerBlast/Thunder_Link.git thunderlink
cd thunderlink
python tools/version.py
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir build .
```

- `tools/version.py` writes `src/Version.h` (number shown on the screen, on the web page and in the guides).
  Run it again before each compilation; without it, the version shown ends with `.0`.
- `partitions.csv`, next to the sketch, is picked up automatically by the esp32 core. It reserves:

| Partition | Address | Size | Contents |
|---|---|---|---|
| nvs | 0x9000 | 20 KB | Wi-Fi (mode, router) |
| otadata | 0xE000 | 8 KB | Boot selector |
| app0 | 0x10000 | 1.5 MB | Program |
| synthcfg | 0x190000 | 64 KB | Settings (profiles, coils, channels, envelopes…) |
| midi | 0x1A0000 | 2.375 MB | MIDI memory |

- With **Arduino IDE 2**: open `thunderlink.ino`, "ESP32 Dev Module" board, 4 MB flash size, then
  Upload. Run `python tools/version.py` first.

### Tests without an emergency stop button

In these sources the physical emergency stop is **enabled** (`#define ESTOP_FITTED 1` in `src/Config.h`):
without a wired button, the interrupter stays blocked on "E-STOP OPEN", on purpose. For a bench test **without
any coil**, `ESTOP_FITTED 0` ignores it; the screen then shows "E-STOP DISABLED" all the time.
Set it back to 1 before connecting a coil.

## 6. Flashing the board

Close any program holding the COM port (Thunder Link, serial monitor) before flashing.

**New board, with arduino-cli**: writes the bootloader, the partition table, the boot selector and the
program.
```
arduino-cli upload --fqbn esp32:esp32:esp32 -p COM3 --input-dir build .
```
(replace `COM3` with the board's port: `arduino-cli board list`).

**With the PC program**: `ThunderLink.exe` can update the program alone while keeping settings and MIDI
memory, and install a new board. See [`PC_SOFTWARE.md`](PC_SOFTWARE.md).

**By hand, with esptool** (update of the program alone, settings and MIDI memory kept):
```
esptool --chip esp32 --port COM3 write-flash 0x10000 build/thunderlink.ino.bin
```
Only write the program alone to a board that already has **this** partition table.

## 7. MIDI memory (optional)

> **The simplest way to add songs**: copy the `.mid` files onto a FAT32 microSD card (`MIDI` folder)
> and insert it into the interrupter's microSD module (see `SD_module_guide.pdf`). This section is only for
> filling the internal memory.

The player plays `.mid` files stored in the `midi` partition (2.375 MB, 200 titles at most).
No MIDI file is provided in the repository: use your own (the published `ThunderLink.exe` installs 12 public domain pieces).

```
python tools/midi_memoire.py "C:/path/to/my midi files"
esptool --chip esp32 --port COM3 --baud 230400 write-flash 0x1A0000 firmware/midi_memoire.bin
```

- Subfolders are scanned. Each file is read back by the player's code; unreadable
  or duplicate files are left out.
- `--sans NAME.mid` leaves a file out; `tools/midi_ecartes.txt` lists the files always left out.
- `--garder LIST.txt` keeps only the titles of a list (`firmware/midi_memoire.txt` edited by hand).
- The program and the settings are not touched. Format: [`src/player/MidiPack.h`](../src/player/MidiPack.h).

Without MIDI memory, the player is simply empty. Files on a microSD card are added to it
(see `SD_module_guide.pdf`).

## 8. First power-up

- Everything is **disarmed** and the ontime is **0**. The settings start from the "Careful" profile.
- The banner at the top must show **READY**. In red: a stop (see [`USAGE.md`](USAGE.md#stops)).
- Do the tests of page 3 of [`Emergency_stop_guide.pdf`](Emergency_stop_guide.pdf): button pressed, wire
  unplugged, acknowledging, re-arming.
- Choose a profile for each coil (SETTINGS > COILS), then check the outputs with an oscilloscope.

## 9. Troubleshooting

| Symptom | Lead |
|---|---|
| No "Silicon Labs" COM port | Charge-only USB cable (try a data cable), other USB port, CP210x driver |
| esptool: silent flash, `ff`/`ffff` ID | On one board, the memory only answered if **GPIO12 was grounded** at boot (GPIO12 selects the flash voltage): try a GPIO12 – GND wire |
| Screen silent after flashing | Once, the screen stayed silent until a complete power cut: first try an ESP32 reset, then cut everything |
| "SCREEN LOST" | TX/RX wires swapped or loose, screen not powered, wrong screen file |
| "E-STOP OPEN" at boot | Button not wired or pressed, broken wire; see [Tests without a button](#tests-without-an-emergency-stop-button) |
| Nothing received on DIN (DIN counter at 0 on the MIDI page) | Swap pins 4 and 5 of the DIN socket |
| The board restarts when opening the COM port | A program asserts the RTS line; Thunder Link's PC program never does |
