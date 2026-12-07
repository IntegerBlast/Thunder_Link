# Getting started with ThunderLink.exe

This guide goes from the parts in their boxes to a first note played on a coil, **without compiling anything**:
everything goes through `ThunderLink.exe`, provided ready-made in the Releases. You need a **Windows** PC.

> **A Tesla coil can kill.** Steps 1 to 9 are done **without any coil connected**. A coil is only connected
> at step 11, after the emergency stop has been wired and tested. Also read [`SAFETY.md`](SAFETY.md).

## The steps

1. [Gather the parts](#1-gather-the-parts)
2. [Download ThunderLink.exe](#2-download-thunderlinkexe)
3. [Connect the ESP32 board to the PC](#3-connect-the-esp32-board-to-the-pc)
4. [Install the firmware on the board](#4-install-the-firmware-on-the-board)
5. [Prepare the Nextion screen](#5-prepare-the-nextion-screen)
6. [Wire, powered off](#6-wire-powered-off)
7. [First power-up](#7-first-power-up)
8. [Test the emergency stop](#8-test-the-emergency-stop)
9. [Set up the coils and check the outputs](#9-set-up-the-coils-and-check-the-outputs)
10. [Play MIDI from the PC](#10-play-midi-from-the-pc)
11. [Connect a coil](#11-connect-a-coil)
12. [Later: updating](#12-later-updating)

---

## 1. Gather the parts

| Part | Model | What for |
|---|---|---|
| ESP32 board | DevKit ESP32-WROOM, **4 MB flash**, CP2102 USB | The interrupter's brain |
| Screen | Nextion **NX8048P070_011R** (7 inch) | The whole interface |
| Power supply | **5 V 2 A** | The screen draws too much for the PC's USB |
| Outputs | 1 to 6 × NPN transistor (BC337 or 2N2222) + fiber transmitter (HFBR-1414 or IF-E96), resistors | One channel per coil |
| Emergency stop | Mushroom button with **two NC contacts**, 1 kΩ and 10 kΩ resistors, 100 nF capacitor | **Required** |
| USB cable | A **data** cable (not a charge-only cable) | Flashing and playing from the PC |
| microSD card | FAT32 | Loading the screen file (step 5) |

Optional: MIDI DIN socket (6N138 optocoupler), microSD module for the MIDI file player.
Values and diagrams are in [`Wiring_diagrams.pdf`](Wiring_diagrams.pdf).

## 2. Download ThunderLink.exe

1. Open the repository's [Releases](https://github.com/IntegerBlast/Thunder_Link/releases/latest) page.
2. Download **`ThunderLink.exe`** (under "Assets").
3. Put it wherever you like: there is **nothing to install**, it runs directly.

The exe contains the interrupter firmware of its version and a MIDI memory of **12 public domain pieces**.

## 3. Connect the ESP32 board to the PC

1. Plug **the bare board** (nothing wired to it) into the PC with the USB cable.
2. Open Windows' **Device Manager**, "Ports (COM & LPT)" section: a
   **"Silicon Labs CP210x … (COMx)"** line must appear. Note the **COMx** number.
3. Nothing shows up?
   - try another USB cable (many cables only charge) and another USB port;
   - install Silicon Labs' **CP210x driver**:
     <https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers>, then plug the board in again.

## 4. Install the firmware on the board

1. Close any other program that could use the COM port (serial monitor, Arduino…).
2. Start **`ThunderLink.exe`** and choose the board's **COMx** port.
3. Click **UPDATE THE INTERRUPTER**.
4. When asked, answer **Yes**: the version provided with the exe will be installed.
5. On a new board, Thunder Link offers the **full installation**: **accept**.
   It first backs up the whole board, then writes and verifies the firmware, the partition table and the
   MIDI memory. Allow **about 3 minutes**. **Do not unplug the board while it is writing.**
6. At the end, the board restarts by itself.

A backup of the board is kept in `%APPDATA%\PontMIDI\sauvegardes`.

## 5. Prepare the Nextion screen

To do **only once**: the screen needs a file that provides its fonts.

1. Download [`Syntherrupter_Firmwares_v4.3.0-beta.4.zip`](https://github.com/MMMZZZZ/Syntherrupter/releases/download/v4.3.0-beta.4/Syntherrupter_Firmwares_v4.3.0-beta.4.zip).
2. Extract **`Syntherrupter_Nextion_NX8048P070_011.tft`** from it.
3. Copy it **alone** onto a **FAT32** formatted microSD card.
4. Screen **powered off**: insert the card into the screen's card slot, then power it with 5 V.
5. Wait for the end of the update shown on the screen.
6. Power off, **remove the microSD card**.

## 6. Wire, powered off

Wire everything **with the power off, the USB cable unplugged, and no coil**. Two rules:
the ESP32 signals are **3.3 V** (never 5 V on a GPIO pin), and **all grounds are connected**.

[![Wiring overview](images/wiring.png)](Wiring_diagrams.pdf)

In this order, following [`Wiring_diagrams.pdf`](Wiring_diagrams.pdf):

1. **Power supply and screen** (page 3 of the PDF): 5 V 2 A supply to the screen's +5V and GND, and to the
   ESP32's **5V/VIN** pin and a **GND**. **Crossed** data wires: ESP32 GPIO17 → screen RX
   (yellow wire), GPIO16 ← screen TX (blue wire).
2. **Emergency stop** (page 5, and [`Emergency_stop_guide.pdf`](Emergency_stop_guide.pdf)): 3V3 → the button's NC
   contact no. 1 → 1 kΩ → **GPIO34**, with 10 kΩ and 100 nF from GPIO34 to GND. NC contact no. 2 cuts the fiber
   transmitters' +5 V. Without this wiring, the screen stays blocked on "E-STOP OPEN": this is on purpose.
3. **Outputs** (page 2): for each coil, GPIO → 1 kΩ → transistor base, 10 kΩ between base and ground;
   collector → fiber transmitter LED → resistor (47 Ω for an HFBR-1414, 100 Ω for an IF-E96) → transmitters'
   +5 V. Outputs 1 to 6: **GPIO 18, 19, 21, 22, 23, 27**.
4. Optional: MIDI DIN socket (page 4) and microSD module (page 6, [`SD_module_guide.pdf`](SD_module_guide.pdf)).

The same diagrams are shown on the screen: **SETTINGS > WIRING**.

## 7. First power-up

Still **without any coil**. Switch on the 5 V supply; the USB cable can stay plugged in.

- At power-up, **all coils are disarmed** and the ontime is **0**.
- The top banner must show **READY**.

| What the screen shows | What to do |
|---|---|
| **READY** | All good, go to step 8 |
| **E-STOP OPEN** | Button pressed, not wired or wire broken: check step 6.2 again |
| **SCREEN LOST** | TX/RX wires swapped or loose, screen not powered |
| Black or silent screen | Screen file of step 5 missing; also try an ESP32 reset, then a complete power cut |

A red message is **acknowledged** by tapping it, once its cause is gone.

## 8. Test the emergency stop

Before any coil, do the tests of page 3 of [`Emergency_stop_guide.pdf`](Emergency_stop_guide.pdf):

1. Button released: **READY** banner. Arm a coil (step 9), start Transient at 10 µs.
2. **Press the button**: red "E-STOP OPEN" banner, all coils disarmed, no more pulses.
3. Button pressed: arming is refused ("Cause still present").
4. Release, tap the red banner to acknowledge, re-arm, restart: **nothing restarts by itself**.
5. Unplug the GPIO34 wire while running: same stop.
6. Contact no. 2: button pressed, no more light in the fibers.

## 9. Set up the coils and check the outputs

1. **SETTINGS > COILS**: for each coil, choose a **profile** (it sets its limits: max ontime, max duty…)
   and check its **OUTPUT**, the physical output it is wired to. The starting "Careful" profile is
   deliberately low. All coils must be disarmed to save.
2. Go back to Home, open **TRANSIENT**.
3. **Arm** a coil: **hold its number for 0.8 s** (a yellow bar fills up; solid green = armed).
   A short press disarms it.
4. Set the **ontime to 10 µs** and a low frequency, then tap the **green triangle**.
5. Check with an **oscilloscope** (or an LED) on each transistor's collector: pulses of the right
   width, on the right channel, and nothing at power-up.
6. Tap the **yellow bars** to stop.

## 10. Play MIDI from the PC

1. Install **loopMIDI** (free for non-commercial use):
   <https://www.tobias-erichsen.de/software/loopmidi.html>. It provides the virtual MIDI output's driver;
   it does not need to be running afterwards.
2. Start **`ThunderLink.exe` before** the music software. Source: "Thunder Link (created by the bridge)";
   port: the board's; click **CONNECT**.
3. In the music software, choose the **"Thunder Link"** MIDI output (if it was already open, restart it).
4. On the interrupter: **MIDI** page, arm the coils, set the **ontime in %**, tap the **green triangle**.
5. Nothing plays? The MIDI page and the Thunder Link window tell what is missing: no MIDI, not started,
   not armed, ontime at 0…

Without a PC: the **PLAYER** page plays the 12 installed pieces (short press on a title).

### Adding your own songs

The simplest way: **a microSD card**.

1. Wire the microSD module (page 6 of [`Wiring_diagrams.pdf`](Wiring_diagrams.pdf),
   [`SD_module_guide.pdf`](SD_module_guide.pdf)).
2. On the PC, format a microSD card of 32 GB at most as **FAT32**, create a **`MIDI`** folder at the root
   and copy your **`.mid`** files into it (formats 0 and 1; short names, preferably without accents).
3. Insert the card into the module, open **PLAYER**: the card's titles (**SD**) come after those
   of the memory (**MEM**). If the list does not show them, tap **SEARCH**.

Another way, without a microSD module: write your files into the interrupter's internal memory
([Installation § 7](INSTALLATION.md#7-midi-memory-optional), with Python and esptool).

## 11. Connect a coil

Only when all of this is true:

1. emergency stop wired and step 8 tests passed (button, unplugged wire, second contact);
2. a profile chosen for each coil, each coil on the right output;
3. outputs checked at step 9;
4. enclosure **shielded**, away from the sparks.

First test in **Transient**, **low** ontime, mushroom button **within reach**. The web page's STOP is a
convenience, not a safety device.

## 12. Later: updating

1. Download the new `ThunderLink.exe` from the Releases.
2. Coils disconnected, click **UPDATE THE INTERRUPTER**, answer **Yes**.
3. Only the firmware is rewritten: **settings and MIDI memory are kept** (and backed up first).

## Going further

- [Usage](USAGE.md): all the screen pages, QCW mode, the web page.
- [`Interface_guide.pdf`](Interface_guide.pdf): every screen page, annotated.
- [PC software](PC_SOFTWARE.md) and [Installation](INSTALLATION.md) (compiling yourself, troubleshooting).
