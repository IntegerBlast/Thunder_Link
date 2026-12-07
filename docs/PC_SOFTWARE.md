# PC software: MIDI bridge and interrupter update

The [`pont/`](../pont) folder holds the **Thunder Link** Windows program (`pont_midi.py`, built as
`ThunderLink.exe`). It does two things:

- **MIDI bridge**: it creates a "Thunder Link" MIDI output that your music software sees as an
  instrument, and sends its notes to the board over USB. It replaces Hairless MIDI and loopMIDI.
- **Interrupter update**: writes a new program while keeping settings and MIDI memory, or installs
  a new board.

The classic ESP32 cannot be a USB MIDI interface (its USB chip, the CP2102, is only a serial port):
hence this bridge.

## Installing

### The ready-made exe

Download `ThunderLink.exe` from the repository's Releases: no installer, it runs directly.
It contains the interrupter firmware of its version and can install a new board, with a MIDI memory of 12 public domain pieces.
For the MIDI output, also install **loopMIDI** (<https://www.tobias-erichsen.de/software/loopmidi.html>,
free for non-commercial use): if it is missing, Thunder Link offers to open that page. Flashing the
interrupter does not need loopMIDI.

### From the sources

```
pip install python-rtmidi pyserial esptool
python pont/pont_midi.py
```

The virtual MIDI output uses Tobias Erichsen's **teVirtualMIDI** driver, installed with **loopMIDI**
(<https://www.tobias-erichsen.de/software/loopmidi.html>, free for non-commercial use). Install
loopMIDI once; it does not need to be running afterwards.

### Building `ThunderLink.exe`

```
pip install pyinstaller python-rtmidi pyserial esptool
python pont/build.py --public     # exe to publish
python pont/build.py              # personal exe
```

For the Releases exe, `python tools/construire_exe.py --cli <path to arduino-cli>` does everything: compiling
with the esp32 3.3.0 core (no local paths in the binary), copying into `firmware/`, `build.py --public`,
then checking the exe (no loopMIDI, no user name, public MIDI memory only). The public MIDI memory
(`firmware/midi_public.bin`) is built with `python tools/midi_public.py`: the titles of
`tools/midi_public.txt`, taken from `firmware/midi_memoire.bin`. Result: `pont/dist/ThunderLink.exe`.

**`--public`** (exe to distribute): the loopMIDI installer is **not** included (the exe gives the download
link), the MIDI memory installed on a new board is `firmware/midi_public.bin` (public domain titles),
or **empty** if that file is missing, and
`build.py` refuses a program compiled with the emergency stop disabled (`ESTOP_FITTED 0`).

**Without `--public`** (personal use): `build.py` downloads the official loopMIDI 1.0.16.27 installer (SHA-256 hash checked) and
embeds it: if the driver is missing, the exe offers to install it (Tobias Erichsen's signature checked, administrator
rights requested). **An exe built this way contains that installer: do not redistribute it without
its author's agreement.**

The exe also embeds the interrupter firmware of its version. Before `build.py`, the `firmware/` folder must contain:

| File | Where it comes from |
|---|---|
| `Interrupteur_V2_thunderlink_<version>_app.bin` | `build/thunderlink.ino.bin` after compiling, renamed with the version given by `python tools/version.py` |
| `partitions_avec_midi.bin` | `build/thunderlink.ino.partitions.bin` |
| `bootloader.bin` | `build/thunderlink.ino.bootloader.bin` |
| `boot_app0.bin` | In the esp32 core: `…/Arduino15/packages/esp32/hardware/esp32/<version>/tools/partitions/boot_app0.bin` |
| `midi_memoire.bin` | `python tools/midi_memoire.py <folder>` (see [Installation § 7](INSTALLATION.md#7-midi-memory-optional)); not needed with `--public` |

`build.py` refuses to build if one is missing. The exe is copied to `pont/dist/`, to the project root
and into `docs/ThunderLink.zip`.

## Playing from the PC

1. Plug the board in over USB.
2. Start Thunder Link **before** the music software. Source: "Thunder Link (created by the bridge)"; port:
   the board's ("Silicon Labs CP210x"); CONNECT.
3. In the music software, MIDI output = **"Thunder Link"**. If it was already open, restart it so
   that it sees the new output.
4. On the interrupter: MIDI page, coils armed, ontime set, green triangle. The bridge window tells what is
   missing: "no coil armed", "not started", "PLAYING"…

Good to know:

- The "Thunder Link" output is write-only: no program can read it, so no MIDI loop.
  It exists as long as the bridge is connected.
- An existing input (MIDI keyboard, loopMIDI port) can also be used as a source.
- The DTR and RTS lines are never asserted: connecting or disconnecting **does not restart** the board.
- Disconnecting or closing the window cuts all notes; ALL NOTES OFF cuts them right away.
  This is not an emergency stop.
- Automatic reconnection (cable, MIDI port), and at the next start.
- 115200 baud serial link. Bridge settings: `%APPDATA%\PontMIDI\config.json`.

## Updating the interrupter

**UPDATE THE INTERRUPTER** button, serial port chosen, **coils disconnected**:

- "Yes" installs the version provided with the exe; "No" lets you choose a `.bin` file.
- The bridge disconnects, then: reading the MAC address, comparing the board's partition table
  with the expected one (different: refused, nothing is written), **settings backup** to
  `%APPDATA%\PontMIDI\sauvegardes`, writing of the program alone at `0x10000`, then verification.
- The MIDI memory and the settings are not touched. The interrupter restarts, all disarmed; the bridge reconnects.

**New board** (different table): Thunder Link offers the **full installation**. The whole board is
first backed up (4 MB), then bootloader, table, boot selector, program and MIDI memory are
written and verified; the settings start again from the "Careful" profile.

From the sources (without the exe), updating needs `pont/embed/partitions_avec_midi.bin` (copy of
`firmware/partitions_avec_midi.bin`, made by `build.py`); without a provided program, Thunder Link directly asks
for the `.bin` file to write. The full installation needs the other files in `pont/embed/`.

Close Thunder Link before flashing by other means (arduino-cli, esptool): only one program at a time
on the serial port.

## Tests without a board

```
python pont/test_pont.py
python pont/test_flasher.py
```
