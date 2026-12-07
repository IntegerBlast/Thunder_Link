# Development

## Architecture

Arduino sketch (esp32 core **3.3.0**; 4.0.0 does not compile `src/hal/RMTOut.cpp`), dual-core ESP32:

- **Core 1, reserved for the signal**: engine loop and output interrupts. It never waits for the screen,
  Wi-Fi or flash.
- **Core 0**: Nextion interface, monitoring (emergency stop, screen, engine), player, Wi-Fi, saving.
- Interface → engine commands through a settings drop; engine state → interface through a copy. No data
  is modified on both sides.
- **Stop**: `Safety::trip(cause)`, callable from anywhere (including from an interrupt), cuts the pins and
  disarms everything.

| Folder | Contents |
|---|---|
| `src/engine/` | `Engine` (settings and MIDI → timed pulses), `Synth` (voices, envelopes, percussion), `Limiter` (limits and duty over a 100 ms sliding window), `Output` (pulse queue, final check), `Qcw` (QCW shot: ontime and buck PWM on two separate RMT channels), `MidiParser` |
| `src/safety/` | Arming, stop causes, acknowledging, physical outputs and coils in use |
| `src/hal/` | `RMTOut` (pulses through the RMT, direct register access), `MidiIn` (MIDI DIN decoded by MCPWM edge capture), `MIDIDecoder`, `Buffer` |
| `src/ui/` | `Screen` (Nextion link: acknowledged drawing packets, 115200 then 921600 baud), `UI` (pages), `Docs` (diagrams and manual shown on screen), `Fonts` (widths of the screen's fonts) |
| `src/player/` | `Smf` (MIDI files, formats 0 and 1), `PlayerCore` (timed playback: producer on core 0, consumer on core 1), `Player`, `MidiPack` (MIDI memory format) |
| `src/net/` | `Net` (access point or router, captive portal, mDNS `interrupteur.local`), `WebPage` (single page), `WebBridge` (no command to arm, acknowledge or start), `WebAuth` (code → token) |
| `src/config/` | `Settings` (profiles, coils, channels, envelopes, playlist…), `Store` (saving to flash: each write goes to the next slot, a power cut during a write loses nothing) |

The interface is **drawn by the ESP32** (`fill`, `line`, `xstr`… commands sent to the screen): the screen
file only provides the fonts. Each drawing packet is followed by a read whose answer
proves the screen is alive (it is also the "SCREEN LOST" watchdog).

The interface texts, the web page and the PC program are in English; the code comments are in French.

## PC simulation

The core of the program has no hardware dependency: it is compiled and tested on a PC, with fake screen,
flash, network and player (`test/stubs/`).

```
pip install ziglang          # if neither g++ nor clang++ is installed
python test/run_tests.py     # all tests
python test/run_tests.py ui  # only those whose name contains "ui"
```

| Test | What it checks |
|---|---|
| `test_core` | Outputs, limits, stop causes; random load with delayed interrupts |
| `test_midi` | From MIDI down to the pins: voices, envelopes, percussion |
| `test_player` | MIDI files (including randomly damaged ones), timing, queue to the engine |
| `test_settings` | Profiles and saving: power cut at every moment of a write, corrupted flash, conversion of old formats, no write with a coil armed |
| `test_web` | Valid and refused web commands, random bytes, code access, JSON |
| `test_ui` | All interface pages and the Transient engine, on a fake screen |
| `test_boot` | Screen start-up and switch to 921600 baud |

The test reports are in French ("TOUT EST BON" = all good, "ECHEC" = failure).

Useful variables:

- `UI_DUMP=ui.txt`: records what the interface sends to the screen; `python test/apercu.py ui.txt apercu.png folder`
  turns it into a picture of all the pages, and one picture per page in `folder`.
- `MIDI_IMAGE=firmware/midi_memoire.bin`: reads back a real MIDI memory.
- `REAL_SETTINGS=<backup>`: loads a settings backup read from a board.

## Version number

`FW_BASE` (in `src/Config.h`, for example `1.9`) followed by a build number: `1.9.172`.
`python tools/version.py` writes `src/Version.h` before each compilation. In this repository the build number
is the one of the published version, read from `tools/build.txt`.

The screen, the web page, the PC program and the PDF guides read this number.

## PDF guides

The guides of `docs/` are provided as PDF (French versions in `docs/fr/`); their generation scripts are not published.
Interface pictures, drawn by the simulation:

```
cd docs
set UI_DUMP=ui.txt && python ../test/run_tests.py ui
python ../test/apercu.py ui.txt apercu.png pages
```

## Screen bench

`proto/nextion_bench.py PORT [921600] [--touch seconds]` measures from the PC the drawing time and the touch
latency of the Nextion screen (connected through a USB-serial adapter).

## Contributing

- Keep core 1 free of any waiting (screen, flash, network).
- Any new pulse source goes through `Output` and the `Limiter`: no direct access to the pins.
- Never add a web command that arms, acknowledges or starts.
- Run `python test/run_tests.py` before each proposal; tests on a board are done with the coils disconnected.
