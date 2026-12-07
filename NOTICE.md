# Notices and credits

Thunder Link is distributed under the **Mozilla Public License 2.0** (file [`LICENSE`](LICENSE)).

## Syntherrupter

Thunder Link started from **Syntherrupter**, by Max Zuidberg (MMMZZZZ),
<https://github.com/MMMZZZZ/Syntherrupter>, under the **MPL-2.0** license.

- A first version (v1) was a port of Syntherrupter to the ESP32. The current version (v2) is
  a complete rewrite; Syntherrupter was used as a reference for the organization of the interface.
- Some files of `src/hal/` come from that port and keep their original header
  (for example `src/hal/Buffer.h`, author Max Zuidberg).
- `src/ui/Fonts.h` holds the font order and the character widths read from Syntherrupter's
  **v4.3.0-beta.4** Nextion screen file. The interface is displayed with that screen file,
  which is not included here: see [`docs/INSTALLATION.md`](docs/INSTALLATION.md).

## QCW mode: Finn Hammer's ramp generator

The QCW shot's shape and its values (2 ms WICK, ontime shifted by 1 ms, ramp then fall at one fifth of the
rise, buck PWM around 31 kHz) follow **Finn Hammer**'s QCW ramp generator
(`QCW_ramp_generator.ino`, 2019). Thunder Link's code is written for the ESP32 (`src/engine/Qcw.cpp`);
Finn Hammer's sketch is not included in this repository.

## PC program (`pont/`)

The bridge's code is provided; the following items are not in the repository and keep their own license:

- **teVirtualMIDI / loopMIDI**, by Tobias Erichsen (<https://www.tobias-erichsen.de/software/loopmidi.html>):
  virtual MIDI port driver, free for non-commercial use, **to be installed by the user**.
  Without `--public`, `pont/build.py` downloads its official installer and embeds it in the exe: such an exe
  is for personal use, **do not redistribute it** without the agreement of loopMIDI's author.
- **esptool** (Espressif, GPL-2.0-or-later), **python-rtmidi** (MIT), **pyserial** (BSD-3-Clause),
  **PyInstaller**: installed by `pip`; embedded in the built exe (see below).
- Silicon Labs **CP210x** USB driver: to be downloaded from Silicon Labs, not included.

## Contents of the published `ThunderLink.exe` (Releases)

Built by `python pont/build.py --public` (PyInstaller). It contains:

- the bridge's code (this repository, MPL-2.0) and the interrupter firmware compiled from this repository;
- **esptool** (Espressif, GPL-2.0-or-later): <https://github.com/espressif/esptool>;
- **python-rtmidi** and RtMidi (MIT): <https://github.com/SpotlightKid/python-rtmidi>;
- **pyserial** (BSD-3-Clause): <https://github.com/pyserial/pyserial>;
- the **Python** interpreter (PSF license) and Tcl/Tk (BSD-style license);
- the ESP32 bootloader (Espressif's Arduino ESP32 core, Apache-2.0).

It does **not** contain the loopMIDI installer (to be downloaded from its author).

## MIDI files

The repository contains no MIDI file. The published `ThunderLink.exe` installs 12 MIDI files of public domain
compositions: Bach, Beethoven, Pachelbel, Grieg, Joplin, Strauss and traditional tunes (list in
[`tools/midi_public.txt`](tools/midi_public.txt)). The compositions are free; the author of each
`.mid` transcription is not known: if you are the author and would like a credit or its removal,
open an issue.

`tools/midi_memoire.py` builds the interrupter's MIDI memory from your own files; make sure
you have the right to use them.
