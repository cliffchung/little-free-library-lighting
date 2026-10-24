# Little Free Library lights

A solar-powered, Bluetooth-adjustable LED glow for an outdoor Little Free Library. It glows softly
once it is dark, brightens when someone opens the door, then eases back down. No WiFi, no outlet.

Build guide: BUILD_GUIDE_URL

Design and reasoning: [docs/2026-10-23-little-free-library-lights-design.md](docs/2026-10-23-little-free-library-lights-design.md)

## Pin map (Seeed XIAO nRF52840)

| Pin | Use | Circuit |
|---|---|---|
| D0 / A0 | Panel voltage (also the darkness sensor) | panel+ -> 1 MOhm -> A0 -> 470 kOhm -> GND, 100 nF across the 470 kOhm. 9 V in -> 2.88 V at the pin |
| D1 | Door contact | 100 kOhm pull-up to 3V3, 100 nF to GND, contact to GND. Closed door = LOW |
| D2 | LED PWM | to the MOSFET module SIG; module GND to battery - |
| VBAT (onboard) | Battery voltage | the XIAO's built-in divider; VBAT_ENABLE is held LOW so the ADC pin never sees raw battery voltage |
| BAT+ / BAT- pads | Power | straight to the cell holder |

## Flashing from the Arduino IDE

1. In Preferences, add this to Additional boards manager URLs:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Boards Manager: install **Seeed nRF52 Boards** 1.1.13. Do **not** pick the "mbed-enabled" one.
3. Select the board **Seeed XIAO nRF52840**.
4. On Apple Silicon, run `softwareupdate --install-rosetta --agree-to-license` once first. The
   core's compiler is Intel-only.
5. Open `firmware/little_free_library/little_free_library.ino` and change `kSettingsPin`
   (the PIN you will type from your phone to change settings).
6. Plug in USB and upload. You can leave the battery connected: the XIAO is designed to run with a
   cell attached while on USB, and its onboard charger will also top up the cells at 50 mA while USB
   is plugged in, which is harmless.

## Using it from your phone

Install **Bluefruit Connect** (Adafruit), connect to **Little Library**, open **UART**, and type
commands. `status` and `help` work without a PIN. Everything else needs `pin <code>` first; the
unlock lasts for that connection only. After 3 wrong PINs the phone is disconnected, and from then on
(even after reconnecting) only one `pin` try is accepted per minute until a correct one.

| Command | What it does |
|---|---|
| `status` | Sky, panel and battery voltage, light level, door, settings, visit counts, temperature, uptime |
| `help` | List the commands |
| `pin <code>` | Unlock settings for this connection |
| `glow <0-100>` | Night glow brightness, percent (default 20) |
| `open <1-100>` | Brightness while the door is open (default 70) |
| `hours <0-15\|24>` | Glow hours after dusk: 0 = door-only, 1-15 = that many hours, 24 = all night (default) |
| `hold <5-120>` | Seconds to stay bright after the door closes (default 20) |
| `dusk` | Calibrate darkness from the current panel reading (see below) |
| `dark <V>` | Panel voltage below which it counts as dark (default 1.2) |
| `light <V>` | Panel voltage above which it counts as light (default 3.0); must be at least 0.3 V above dark |
| `preview` | Play 10 s of glow, then 5 s of open brightness |
| `defaults` | Restore factory settings |

Settings are saved and survive power loss.

## On-site calibration

Stand at the library at the moment you want the lights to come on in the evening, connect, send
`pin <code>`, then `dusk`. It stores the current panel reading as the dark threshold and sets the
light threshold 1.5 V above it. Use `preview` to check the glow and open levels.

## Battery tiers

The light protects the cells by backing off as the battery drops (it needs to recover a little
higher before stepping back up, so it will not flap):

| Tier | Enter below | Leave above | Effect |
|---|---|---|---|
| Normal | | | as configured |
| Saver | 3.60 V | 3.68 V | glow limited to 3 h after dusk |
| Door-only | 3.50 V | 3.58 V | no glow; the door still lights |
| Off | 3.40 V | 3.55 V | no LEDs; Bluetooth stays on |

## For developers

`firmware/build.sh` runs the host unit tests (`firmware/run_tests.sh`, plain g++) and then compiles
the sketch with `arduino-cli` for `Seeeduino:nrf52:xiaonRF52840`. Set `ARDUINO_CLI` to override the
arduino-cli path, and `ARDUINO_CLI_CONFIG` to pass a `--config-file`. All decisions live in the
header-only `lfl_logic.h` and `lfl_commands.h`; the `.ino` only does pins, ADC, PWM, Bluetooth,
storage, the watchdog and timing.
