# Safety

> **A Tesla coil can kill**, through the high output voltage as well as through the mains-powered primary
> circuit. This software comes **with no warranty at all** (MPL-2.0 license, sections 6 and 7). The protections
> below limit what the interrupter asks of the coil; they do not make a coil safe.

## What the program guarantees

**Arming**

- At power-up, all coils are **disarmed** and the ontime is **0**.
- A coil is armed **only on the screen**, with a long press (0.8 s). The web page cannot arm,
  acknowledge or start.
- A disarmed coil receives **no** pulse, whatever the source (Transient, MIDI, player).
- Changing the profile, the physical output or the number of coils in use requires disarmed coils.

**Ceilings** (`src/Config.h`, can only be changed at compile time)

| Ceiling | Value |
|---|---|
| Maximum ontime | 1000 µs |
| Minimum offtime | 10 µs |
| Maximum duty | 20 % |
| Minimum ontime (shorter: dropped) | 2 µs |

Each coil also has the limits of its **profile** (min and max ontime, min offtime, max duty, voices), always
brought below these ceilings. The duty is checked over a **sliding window**: over any 100 ms period,
the total ontime does not exceed the maximum duty. Beyond that, the ontime is reduced (duty shown in yellow).

**QCW mode**

In QCW mode (SETTINGS > MODE > QCW), the QCW coil has its own ceilings, instead of the ones above and of the
profiles (`src/Config.h`, checked at the start of each shot):

| QCW ceiling | Value |
|---|---|
| Ontime of a shot | 23.6 ms |
| Ramp rise | 18 ms |
| Buck peak (WICK + AMPLITUDE) | 253 / 255 |
| WICK | 50 / 255 |
| Gap between two shots | at least 40 ms (25 shots per second) |

- **The profiles do not apply to the QCW**: a shot lasts milliseconds, well beyond the 1000 µs ceiling
  of the other coils. Choose WICK, AMPLITUDE and ONTIME according to your buck and bridge, starting low
  (AMPLITUDE is 0 at power-up).
- The QCW must be armed on the screen; the buck output (coil 3) is never armed. Changing mode requires
  disarmed coils.
- Disarming or any stop cause cuts **both outputs at once**, even in the middle of a shot.
- The buck PWM is sent in chunks of about 2 ms, renewed only while the QCW is armed: if the program
  stops, the buck falls back to 0 at the latest at the end of the chunk. A shot that does not end is stopped by a
  safety net (pins at 0) 20 ms after its latest possible end (`src/engine/Qcw.h`).

The output itself (`src/engine/Output.cpp`) does the checks again, last: any ontime above the
ceiling is brought back to the ceiling, and the minimum offtime is always respected.

**Stops**

Each cause cuts the outputs, disarms **all** coils and stays latched (`src/safety/Safety.h`):

| Cause | Trigger |
|---|---|
| E-STOP OPEN | Emergency stop contact open or wire broken (filtered over 3 ms) |
| SCREEN LOST | The screen has not answered for 0.75 s |
| SCREEN STOP | EMERGENCY STOP tile |
| WEB STOP | Web page STOP |
| ENGINE STALLED | The pulse engine has not reported for 100 ms |

Then nothing restarts by itself: the cause must be gone, then you must **acknowledge on the screen**, **re-arm**
each coil and **start again**.

MIDI notes are also cut if a stream that was sending Active Sensing goes silent (cable unplugged).

**Output hardware**

The pulses are produced by the ESP32's RMT peripheral, which **always** ends a pulse at the
idle level, even if the program crashes or during a flash write (`src/hal/RMTOut.h`). The
10 kΩ resistor between base and ground of each transistor keeps the transmitters off at boot and
while flashing.

## What the program does not do

- **It does not cut the power.** The mushroom button must have a **second contact** that cuts the optical
  transmitters' +5 V; also plan for cutting the coil's power supply.
- **The web page's STOP is a convenience, not a safety device**: near a coil, Wi-Fi can drop.
- **Shield the enclosure.** It worked without any problem 1.30 m from the sparks of a running coil, with
  good shielding; without shielding, this is not guaranteed.
- **It does not know your coil.** The profile limits must be chosen according to your bridge, your IGBTs and
  your primary; the starting "Careful" profile is not a guarantee.

## The physical emergency stop

- NC contact between 3.3 V and GPIO34 (1 kΩ in series, 10 kΩ and 100 nF to ground): closed = run,
  open or broken wire = stop.
- **Enabled in these sources** (`#define ESTOP_FITTED 1`). `ESTOP_FITTED 0` ignores it, for bench tests
  without any coil; the screen then shows "E-STOP DISABLED" all the time.
- Wiring, multimeter check and tests: [`Emergency_stop_guide.pdf`](Emergency_stop_guide.pdf).
  To be done again after any wiring change.

## Before connecting a coil

1. Emergency stop wired, `ESTOP_FITTED 1`, the guide's tests passed (button pressed, wire unplugged, second contact).
2. Profiles set for each coil, each coil wired to the right output (SETTINGS > COILS).
3. Outputs checked with an oscilloscope, coils disconnected: right width, right channel, nothing at boot or
   while flashing.
4. First test at low ontime, in Transient, button within reach.
