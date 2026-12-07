# Usage

The same manual, shorter, is on the screen: SETTINGS > DOCUMENTATION. Every screen page is
annotated in [`Interface_guide.pdf`](Interface_guide.pdf).

## The principle

Thunder Link drives up to 6 Tesla coils through optical fiber.

1. **Choose the profile** of each coil (SETTINGS > COILS): it sets its limits.
2. **Arm** the coils you want: hold their number for **0.8 s**.
3. **Set the ontime** (Transient or MIDI), then **start** with the green triangle.

Only armed coils fire. At power-up, everything is disarmed and the ontime is 0. A short press on an
armed coil disarms it at once.

**Never connect a coil without the physical emergency stop wired, enabled and tested.**

## Home

Six tiles:

| Tile | Role |
|---|---|
| TRANSIENT, MIDI, PLAYER | The three ways to play (in QCW mode, the MIDI tile becomes QCW) |
| SETTINGS | Coils, profiles, Wi-Fi, colors, mode (MIDI desk or QCW), wiring, documentation |
| STATUS | Mode and running state; "load" gauge (most loaded coil relative to its limit) and "armed" gauge. Tap: start or stop the mode shown |
| EMERGENCY STOP | Cuts everything and disarms; you then have to acknowledge and re-arm |

At the bottom, the coils: **green** armed, **red** disarmed, **purple** playing; below, the real duty and the notes.
The top banner gives the state (READY, or the cause of a stop in red).

## Transient

ONTIME, FREQUENCY (1 to 1000 Hz), CYCLES per burst (0 = continuous), PAUSE between bursts.

- `-` and `+`: one step; held, they repeat. The slider can be tapped or dragged.
- Coil: short press = set it alone (one more press = all); long press = arm or disarm.
- Under each coil: the ontime it will really play according to its profile.
- Duty in **yellow**: the request is above the limit, the ontime is reduced automatically.

## MIDI

Inputs: **USB** (with the [PC program](PC_SOFTWARE.md)), **DIN socket**, and the **player**.

- **ONTIME** in % of each coil's maximum.
- **CHANNELS**: which MIDI channel plays on which coil (16 channels × coils grid).
- **ENVELOPES**: AUTO (according to the song's instrument) or a forced shape (ORGAN, PIANO, PAD, STACCATO,
  BASS, LEGATO). NEW ENVELOPE: Amount, Attack, Decay, Sustain, Release faders, live test on
  the ticked coils; SAVE stores it in USER 1 to 6 (can be deleted).
- Card of each coil: number (gauge when it plays), notes received, ontime and frequency played.
- Above the cards: why nothing plays (no MIDI, not started, not armed, ontime at 0).
- **MIDI desk** (SETTINGS > MODE): SIMPLE, or **PRO** like a mixing desk — ontime and
  envelope faders, **LIVE / PRESET** and **ALL / INDIVIDUAL** switches (coil chosen on its card).
  The LIVE setting is not saved: it is cleared at power-up.
- Channels, envelopes and instrument are saved by themselves, 1.5 s after the last change.

## QCW

For a **QCW** (ramped) coil: SETTINGS > MODE > **QCW**, all coils disarmed. Coil 2 becomes
the QCW: its output (output 2, GPIO19 by default) gives the **ontime** to the driver, coil 3's (output 3,
GPIO21) the **buck PWM** at 31.25 kHz, to be filtered on the buck side. Coil 3 can no longer be armed ("BUCK QCW"); the
connections, which follow COILS > OUTPUT, are shown on the right of the QCW page.

A shot, after Finn Hammer's ramp generator: buck at the WICK level for 2 ms, ontime high at 1 ms,
rise from WICK to WICK + AMPLITUDE, fall to 0, ontime cut 1 ms later.

| Fader | Role |
|---|---|
| WICK | Buck level before the ramp (1 to 50 / 255) |
| ONTIME | Shot length, 3 to 23.6 ms |
| AMPLITUDE | Ramp height (peak at most 253 / 255); 0 at power-up |
| FALL | Fall length in % of the rise (5 to 100 %, 20 % at start); the ontime does not change |
| SHOTS/S | Rate while running, 1 to 25 shots per second |

- Long press on the QCW coil: arm. **FIRE**: a single shot. **Triangle**: SHOTS/S shots per second.
- At the top: the shot's shape (buck in orange, ontime below). On the right: buck peak, duty, connections.
- The coil profiles do not apply to the QCW; its ceilings are fixed (see [Safety](SAFETY.md), "QCW mode").
- Going back to SIMPLE or PRO (coils disarmed) gives coils 2 and 3 their normal roles back.

## Player

Plays the files of the **internal memory** (see [Installation § 7](INSTALLATION.md#7-midi-memory-optional))
then those of the **microSD card** (`MIDI` folder or root, module wired according to `SD_module_guide.pdf`).
To add songs, the simplest way is to copy `.mid` files onto the microSD card and insert it.

- Short press on a title: play it. Long press: song settings.
- Left box: **playlist**, with the play order number (order of the presses). At the end of a playlist
  title, the next one starts.
- Progress bar: tap or drag to go to a point.
- At the bottom: MIDI, loop, shuffle, A–Z, previous, play / pause, next.
  Loop: single title repeated, or playlist starting again. Shuffle: without repetition.

**Song settings**: channels → coils grid for this title (otherwise it follows the CHANNELS page); "trk."
row: tracks of each channel (tap it to show their names); TRACKS: choose a track's channel
(1 to 16), its original channel, or make it MUTED. SAVE requires disarmed coils. The changes
can be heard right away if the title is playing.

## Settings

| Page | Contents |
|---|---|
| COILS | Name (tap it), profile and limits of each coil; OUTPUT column: physical output of each coil; 4 or 6 coils in use |
| PROFILES | Min and max ontime, min offtime, max duty, voices, channels; create, duplicate, delete |
| WI-FI | THUNDER-LINK network for the phone, or router for a desktop PC |
| COLORS | Six palettes; the coil colors never change |
| MODE | SIMPLE or PRO MIDI desk, or QCW (see [QCW](#qcw)); coils disarmed to enter or leave QCW |
| WIRING | Connection diagrams, drawn from the program's pins |
| DOCUMENTATION | The manual |

Any saving (profiles, names, outputs, settings) requires **disarmed** coils.

## Web page

- **Phone**: SETTINGS > WI-FI, PHONE mode, TURN ON. Connect to the `THUNDER-LINK` network with the
  code shown, then tap "Sign in to network" (captive portal).
- **Desktop PC**: DESKTOP PC / ROUTER mode, choose the router; open the address shown (or `http://interrupteur.local`) and type
  the code.
- It shows the state and the coils, you can set Transient and the MIDI ontime, and manage the music (title, progress,
  playback, list, song settings). On PC, **Esc = STOP**.
- **Impossible from the page**: arming, acknowledging, starting. Its STOP is a convenience, not a safety device: near
  a coil, Wi-Fi can drop.

Wi-Fi is off by default.

## Stops

A stop cause cuts the outputs, **disarms all coils** and stays shown in red at the top of the screen.

| Message | Cause |
|---|---|
| E-STOP OPEN | Mushroom button pressed, or broken wire |
| SCREEN LOST | The screen has not answered for 0.75 s |
| SCREEN STOP | EMERGENCY STOP tile tapped |
| WEB STOP | Web page STOP |
| ENGINE STALLED | The pulse engine no longer answers |

After a stop, **nothing restarts by itself**:

1. remove the cause (release the button…);
2. tap the red banner to acknowledge;
3. re-arm each coil (long press);
4. start again with the green triangle.

Program ceilings, whatever the profile: **1000 µs of ontime, 20 % of duty**. See [`SAFETY.md`](SAFETY.md).
