# Little Free Library lights — design

2026-10-23 · status: approved direction (user: "let's go that direction")

## Intent

The user is building a Little Free Library that stands outside, too far from the house for an
outlet. They want it to feel welcoming at night: a soft, warm glow once it's dark, brighter when
someone opens the door to browse, then easing back down. It is ambiance, not a floodlight. It must
survive Seattle rain and winters with no WiFi and no maintenance beyond the occasional battery
swap.

## Goals

- Glow automatically from dusk. Brighten when the door opens, hold briefly after it closes, then
  fade back down.
- Run entirely on solar through a Seattle December, and degrade gracefully (shorter glow, then
  door-only) instead of going dark.
- Make every decision locally. Nothing depends on WiFi, Home Assistant or the internet.
- Be adjustable from a phone at the library over Bluetooth, without opening the sealed box.
- Cost about $100 in parts.

## Non-goals

- Home Assistant integration or remote monitoring from the house (the signal is unreliable out there).
- Color effects, animations, addressable LEDs.
- Lighting the area around the library. The light stays inside the cabinet.

## Anti-goals (a failure even if it "works")

- Glare, a harsh cool-white light, or visible LED dots reflecting in the glass door.
- Flicker, visible steps when fading, or on/off cycling at dusk.
- Lights blazing all night because the door was left ajar.
- A dead battery every few weeks in winter, or a deep-discharged, ruined cell.
- Strangers on the sidewalk being able to change settings over Bluetooth.

## Constraints

- Solar only, single Li-ion cell system (~2 Wh/day budget). User rejected the ~$270 12V design as too expensive.
- Seattle: ~1 peak-sun-hour/day average in December, frequent grey weeks, nights near or below
  freezing on clear days, constant damp.
- The user has a classic Arduino Nano. It is NOT used: it needs 5V, which would mean a boost
  converter and about a third more energy.

## Hardware (decided)

| Function | Part |
|---|---|
| Controller | Seeed XIAO nRF52840 (plain, not Sense), powered from the cell via its BAT pads |
| Charger | Adafruit bq24074 solar charger (#4755), 1A default charge, 10k NTC on the cells (TS input) for cold/heat cutoff |
| Panel | 6V, 5–6W mono. Also serves as the darkness sensor |
| Battery | 2× protected 18650 (3000–3500 mAh) in a 2-slot parallel holder, ~25 Wh |
| Lights | 5V COB strip, 2700K, CRI 90+, 0.5–1 m, driven directly off the cell (under-driven) |
| LED switch | D4184 MOSFET module (low side) |
| Door | Wired magnetic alarm contact, closed when the door is closed |
| Enclosure | IP65 box ~115×90×55 mm, PG7 glands facing down, silica gel |

### Pin map (XIAO labels)

| Pin | Use | Circuit |
|---|---|---|
| D0 / A0 | Panel voltage (darkness) | panel+ → 1 MΩ → A0 → 470 kΩ → GND, 100 nF across the 470 kΩ. 9 V in → 2.88 V at the pin |
| D1 | Door contact | 100 kΩ pull-up to 3V3, 100 nF to GND, contact to GND. Closed door = LOW |
| D2 | LED PWM | → MOSFET module SIG; module GND to battery − |
| VBAT (onboard) | Battery voltage | XIAO's built-in divider; VBAT_ENABLE held LOW permanently (~3 µA) so the ADC pin never sees raw VBAT |
| BAT+ / BAT− pads | Power | straight to the cell holder |

Power wiring: cells → (a) bq24074 BAT, (b) XIAO BAT pads, (c) strip + through a 2A inline fuse. Strip − →
MOSFET → cell −. Panel → bq24074 solar input, and panel+ also to the A0 divider. All grounds are common
(the bq24074 is a ground-referenced linear charger).

## Behavior (decided)

All times and levels are defaults and can be changed over Bluetooth.

| Situation | Light |
|---|---|
| Daylight | Off. The door does nothing |
| Dusk detected | Fade up to **glow** (20% perceived ≈ 0.1 W) over 60 s |
| Door opens (while dark) | Fade to **open** (70%) over 0.4 s |
| Door closes | Hold 20 s, then fade to glow over 3 s |
| Door open > 10 min | Fade back to glow, and stay there until the door closes (latched) |
| Glow hours elapse | Fade out over 60 s. The door still brightens. `hours`: 0 = door-only, 1–15 = hours after dusk, 24 = all night (default) |
| Dawn detected | Fade out over 60 s |

**Darkness** comes from the smoothed panel voltage. It is two thresholds, not one: dark below
1.2 V for 3 min continuously; light above 3.0 V for 5 min continuously. The first reading after
boot decides immediately, against the midpoint. A `dusk` command, run at the library at the moment
the user likes, sets dark = the current reading and light = dark + 1.5 V. The panel faces the sky,
so the library's own glow can't fool it. The dwell times reject headlights and flashlights.

**Battery tiers** (smoothed cell voltage, not updated while the door light is on, because of the
load sag). Recovery thresholds are higher, so it can't flap between tiers:

| Tier | Enter below | Leave above | Effect |
|---|---|---|---|
| Normal | — | — | as configured |
| Saver | 3.60 V | 3.68 V | glow limited to 3 h after dusk |
| Door-only | 3.50 V | 3.58 V | no glow; the door still lights |
| Off | 3.40 V | 3.55 V | no LEDs; keep BLE alive slowly |

**Brightness math:**
1. Perceived level L (0–1) → linear light with a 2.2 gamma.
2. Compensate for the battery voltage, because the strip is direct-driven: duty = lin × (3.5 − 2.7)/(Vbat − 2.7), capped at 1. Brightness therefore stays steady from 4.2 V down to 3.5 V, then dims gracefully below that.
3. Fades are linear in perceived space, updated at 50 Hz.

When the level is 0, PWM is fully stopped so the high-speed clock can sleep.

**Visit counter:** counts door opens after the door has been closed for at least 3 s. "Since dawn"
rolls into "yesterday" at each dawn, and there is a lifetime total. There's no clock without WiFi,
so dawn is the day boundary.

## Firmware (decided)

- Arduino, Seeed nRF52 core (non-mbed, Adafruit-based) 1.1.13, Bluefruit library. FQBN
  `Seeeduino:nrf52:xiaonRF52840`.
- **Logic** is pure, header-only C++ (`lfl_logic.h`): dark detector, door tracker, battery tiers,
  planner, fader and brightness math. It has no Arduino includes and is unit-tested on the Mac with
  g++. **Glue** (`.ino`): pins, ADC, PWM, BLE, settings storage, watchdog, sleep.
- **Loop:** door poll every 50 ms (20 ms while fading), panel ADC every 5 s, battery every 30 s,
  then `delay()`. The core's tickless idle makes the delay a sleep. The target average is about
  1 mA. USB Serial is used only when `LFL_DEBUG` is set.
- **Watchdog:** 8 s, keeps running in sleep, fed every loop.
- **BLE:** Nordic UART service, device name "Little Library". It advertises fast for 30 s after
  boot or disconnect, then every ~1.3 s, at +4 dBm. The phone app is Bluefruit Connect (UART).
  Text commands: `status`, `help`, and the PIN-gated ones `pin <code>`, `glow <0-100>`,
  `open <0-100>`, `hours <0-15|24>`, `hold <5-120>`, `dusk`, `dark <V>`, `light <V>`, `preview`,
  `defaults`. The PIN is a constant at the top of the sketch, and the user changes it before
  flashing. The unlock lasts for that connection only.
- **Settings** persist in InternalFS (LittleFS) as one versioned, checksummed struct. A bad or
  missing file falls back to the defaults.

## Verification

- Host unit tests for every logic rule above, including hysteresis, dwell, the stuck-open latch, the
  glow-hours expiry, the battery tiers with recovery, the compensation clamp, fade progress, and the
  counter rollover at dawn.
- The sketch compiles for `Seeeduino:nrf52:xiaonRF52840` with zero warnings from our files.
- On the bench (the user): measure the sleep current; check that the door, glow and open levels look
  right; run `dusk` on site.

## Calls I made (for the user to overrule)

- The panel is the darkness sensor instead of a separate light sensor, so there's one less hole to seal.
- Strip direct-drive with voltage compensation, instead of a 5V boost converter.
- A PIN-gated BLE UART, instead of pairing, for simplicity in a generic phone app.
- Default glow all night. The battery tiers trim it in winter automatically.
- The door doesn't light anything in daylight.

## Left to the builder

- Strip length and where the second run goes (depends on the shelf layout).
- The exact panel mount (roof or post bracket). It should face south, tilted ~60°, with no shade at midday.
