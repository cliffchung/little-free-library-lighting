# Little Free Library lights

A solar-powered, Bluetooth-adjustable LED glow for an outdoor Little Free Library. It glows softly
once it is dark, brightens when someone opens the door, then eases back down. No WiFi, no outlet.

Build guide: https://claude.ai/artifact/Dzuv25URMMSovV9tUuxwPP (private; source in docs/build-guide.html)

Design and reasoning: [docs/2026-10-23-little-free-library-lights-design.md](docs/2026-10-23-little-free-library-lights-design.md)

## Pin map (Seeed XIAO nRF52840)

| Pin | Use | Circuit |
|---|---|---|
| D0 / A0 | Panel voltage (also the darkness sensor) | panel+ -> 1 MOhm -> A0 -> 470 kOhm -> GND, 100 nF across the 470 kOhm. 9 V in -> 2.88 V at the pin |
| D1 | Door contact | 100 kOhm pull-up to 3V3, 100 nF to GND, contact to GND. Closed door = LOW |
| D2 | LED PWM | to the MOSFET driver's In pin; its GND and V+ go to the ground and + buses |
| VBAT (onboard) | Battery voltage | the XIAO's built-in divider; VBAT_ENABLE is held LOW so the ADC pin never sees raw battery voltage |
| BAT+ / BAT- pads | Power | to the small board's + and ground buses, which the charger's LIPO (through the 2 A fuse) and GND pins feed |

The build guide (`docs/build-guide.html`) has a picture of every wire, with each board's pins in printed order. Before wiring, cut the charger's THERM jumper (for the thermistor) and the MOSFET driver's On jumper (its power LED would otherwise run all the time).

## Flashing from the Arduino IDE

1. In Preferences, add this to Additional boards manager URLs:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Boards Manager: install **Seeed nRF52 Boards** 1.1.13. Do **not** pick the "mbed-enabled" one.
3. Select the board that matches yours: **Seeed XIAO nRF52840** or **Seeed XIAO nRF52840 Sense**.
   Either works. On the Sense, the firmware keeps the motion sensor and microphone switched off.
4. On Apple Silicon, run `softwareupdate --install-rosetta --agree-to-license` once first. The
   core's compiler is Intel-only.
5. Open `firmware/little_free_library/little_free_library.ino` and change `kSettingsPin`
   (the PIN you will type from your phone to change settings).
6. Plug in USB and upload. You can leave the battery connected: the XIAO is designed to run with a
   cell attached while on USB, and its onboard charger will also top up the cells at 50 mA while USB
   is plugged in, which is harmless.

## Using it from your phone

Install **Bluefruit Connect** (Adafruit), connect to **Little Library**, open **UART**, and type
commands. Do not tap "pair" or "bond": the light refuses pairing, and Bluefruit Connect's UART
does not need it. `status`, `history`, `weeks`, `visits`, `when`, `time` (to read the clock) and `help` work without a PIN. A connection with no traffic is dropped
after 3 minutes (30 seconds if the UART was never opened). Everything else needs `pin <code>` first; the
unlock lasts for that connection only. After 3 wrong PINs the phone is disconnected, and from then on
(even after reconnecting) only one `pin` try is accepted per minute until a correct one.

| Command | What it does |
|---|---|
| `status` | Sky, panel and battery voltage, light level, door, settings, visit counts, anything not yet saved, the clock, temperature, uptime and what caused the last reset (power-on, reset pin, watchdog, software, other) |
| `history` | Today and the last 7 days: visits, visits after dark, battery low-high, then totals (see Visit history) |
| `history <1-364>` | 7 days starting that many days ago (`history 8` = days 8-14 ago) |
| `weeks` / `weeks <1-52>` | The same, added up per week, 8 weeks at a time (week 1 = the last 7 full days) |
| `history clear` | Erase the log, its totals and the visit times (needs the PIN) |
| `visits` / `visits <1-9999>` | Timed visits, newest first, 20 a page: date, time, how long the door was open, after dark (see Visit times) |
| `when` / `when <1-365>` | Popular hours and weekdays over the last 30 days (or that many), with the typical stay; needs the clock |
| `when all` | The same from the lifetime hour and weekday counts (no clock needed) |
| `time` | Show the light's clock |
| `time YYYY-MM-DD HH:MM` | Set the clock to local time, 24-hour (needs the PIN) |
| `help` | List the commands |
| `pin <code>` | Unlock settings for this connection |
| `glow <0-100>` | Night glow brightness, percent (default 20) |
| `open <1-100>` | Brightness while the door is open (default 70) |
| `hours <0-15\|24>` | Glow hours after dusk: 0 = door-only, 1-15 = that many hours, 24 = all night (default) |
| `hold <5-120>` | Seconds to stay bright after the door closes (default 20) |
| `dusk` | Calibrate darkness from the current panel reading (see below); refused if the panel reads above 3.7 V |
| `dark <V>` | Panel voltage below which it counts as dark (default 1.2) |
| `light <V>` | Panel voltage above which it counts as light (default 3.0, at most 4.0); must be at least 0.3 V above dark and must stay below the panel reading at grey midday, or dawn is never seen |
| `preview` | Play 10 s of glow, then 5 s of open brightness |
| `defaults` | Restore factory settings |

Settings changes are written to flash after the phone disconnects, never during a connection. An
idle connection is dropped after 3 minutes; one that keeps sending is dropped once a save has been
waiting 10 minutes (after the reply in progress has gone out), so a save never waits longer than
that. Until then `status` shows `unsaved: settings`, and a power cut before the save loses the
change. The visit history is saved the same way after each dawn. If a save fails, `status` shows
`last save failed` and the light tries again after 10 minutes, then 20, 40 and so on, up to once a
day, so a failing flash is not worn further. The PIN lockout resets on power loss.

## Visit history

The light keeps a log of the last 364 days (52 weeks) in its own flash, so you can see how the
library gets used whenever you are in Bluetooth range. No network, no PIN needed to read it:

```
today: 5 visits, 1 after dark, 3.92-4.05V
-1: 14 visits, 3 after dark, 3.71-4.12V
-2: 9 visits, 0 after dark, 3.62-4.15V saver
-3: 11 visits, 2 after dark, 3.80-4.16V partial
total: 1234 visits (210 after dark), 57 days, 2 days with a restart
```

- **A day runs dawn to dawn**: the daylight hours plus the evening after them, the same way the
  `status` visit counts roll over. A "dawn" less than 12 hours into a day (a shadow or a dark cloud
  over the panel at noon) does not start a new one; after a restart, the next dawn always does.
- **The numbers count days logged, not calendar days.** `-1` is the last full day the light saw.
  The day records carry no dates (`visits` and `when` do, once the clock is set; see Visit
  times), and a day when it had no power (a flat battery, the box opened) leaves no record at
  all; the day it comes back shows `partial`. After an outage, `-5` can be more than 5 days ago.
- **A visit** is the door opening after being shut for at least 3 seconds. Daytime visits count
  too; "after dark" is the part of them while the sky read dark.
- **Battery** is the lowest and highest reading that day, skipping readings taken while the door
  light was on (the load sags them). A tier name (`saver`, `door-only`, `off`) means the battery got
  that low that day. Watch the high number in winter: if it stops reaching about 4.1 V, the panel is
  not keeping up.
- **partial** marks a day that began with a restart or a `history clear`. **no dawn** marks a day
  that was closed after 30 hours without a dawn, for example with snow or leaves on the panel.
- **total** counts every visit since the last `history clear`, including days old enough to have
  dropped out of the log. "Days with a restart" counts days that began with one (several restarts
  in one day count once), so you can tell when a day's numbers are short; `status` shows what caused
  the most recent one.
- **Saving**: the log is written once a day, after dawn and only while no phone is connected, and
  after `history clear`. A restart loses the visits since the last save. The file is rewritten in
  place in one step and read back to check it, but a power cut in the middle of a save can still
  corrupt the flash. Usually the light then starts over with default settings and an empty log,
  but some cuts leave a file that LittleFS asserts on while reading it at boot: the light then
  restarts every few seconds, dark, until it is reflashed over USB with the flash erased. Saves
  are short and run about twice a day, so a cut has to land in a window of well under a second.
  Saving only once a day keeps flash wear negligible.

These choices (dawn-to-dawn days, the 12 hour minimum, 364 days, the 30 hour fallback, one save a
day) are constants at the top of `lfl_history.h`.

## Visit times

Every visit the history counts also gets its local date and time, to the minute, so you can see
the popular hours and weekdays:

```
visits 1-20 of 312, newest first:
Sat 10-24 19:42 2m10s dark
Sat 10-24 16:05 45s
Fri 10-23 21:30 10m+ dark
```

```
when, last 30 days: 212 visits
 0              0
...
19 ############ 23
...
Mo 12 Tu 9 We 14 Th 11 Fr 20 Sa 31 Su 28
busiest: 19-20h, Sat
typical stay 40s
```

- **Set the clock** from the phone: `pin <code>`, then `time 2026-10-24 19:42` (local time,
  24-hour). The light has no network; it keeps time with its 32 kHz crystal, which drifts about
  2 seconds a day. `time` on its own shows the clock.
- **Daylight saving is automatic**, with the US rules (second Sunday of March to the first Sunday
  of November). Elsewhere, set `kUsDst` to `false` at the top of `lfl_visits.h` and the clock stays
  on standard time all year. The clock is stored as standard time, so setting it in summer or
  winter gives the same result.
- **A restart loses the clock** (it lives in RAM). `status` then shows `clock: not set`; send
  `time` again. Visits that happen before the clock is set are still timed once you set it, as long
  as the light has not restarted in between: `visits` says how many are waiting, and the reply to
  `time` says how many it dated. Setting the clock again later only affects visits not yet dated.
- **Each visit** records its start (local date and time, to the minute), how long the door stayed
  open (in 5 second steps; `10m+` means it was left open and the light stopped counting), and
  `dark` if the sky read dark at the time. A door reopened within 3 seconds of closing is not a
  new visit, and adds nothing to the last one.
- **Retention**: the newest 1024 to 2048 visits are kept in flash (when the file reaches 2048, a
  new file with the newest 1024 is written, checked and swapped in). The lifetime hour and weekday counts behind `when all` keep growing
  until `history clear`, so they cover every timed visit, including ones dropped from the list.
- **`when`** looks at the last 30 days by default, `when 7` at the last week, up to `when 365`. If
  the timed visits do not reach back that far, the first line says when they start. The typical
  stay is the median, leaving out doors left open. `when all` uses the lifetime counts and works
  without the clock.
- **Saving**: visit times are written with the history, once a day after dawn while no phone is
  connected, or sooner after 384 unsaved visits. A restart loses the ones not yet saved, like the
  history. `status` shows `unsaved: visit times` while a save is due. On days with visits the
  light writes two files, so the flash directory page is erased twice a day instead of once:
  about 13 years of wear.
- **`history clear` touches two files that save independently** (the daily history and the
  visit times). A restart before both are saved can leave them out of step: one cleared, the
  other not. The next `history clear` puts them back in step.

## On-site calibration

Stand at the library at the moment you want the lights to come on in the evening, connect, send
`pin <code>`, then `dusk`. It stores the current panel reading as the dark threshold and sets the
light threshold 1.5 V above it (capped at 4.0 V, because the charger holds the panel near 4.3 V while charging). The lights come on 3 or more minutes after the sky passes the dusk threshold, on purpose, so a passing headlight does not trigger them. Use `preview` to check the glow and open levels.

## Before you seal the box

1. Compare the `status` battery and panel volts with a multimeter and adjust `kVbatRatio` /
   `kPanelRatio` at the top of the sketch.
2. Read the panel at grey midday and at midnight, and check both against the dark/light thresholds.
3. Watch a full dusk fade, and the glow at about 3.6 V and about 4.1 V battery. If the bottom of a
   fade steps or dies, use the fallback: `HwPWM0.setClockDiv(PWM_PRESCALER_PRESCALER_DIV_4)`
   (about 1 kHz) and add a 100 kOhm pull-down on the driver's In pin if the board lacks one.
4. Measure the current with the LEDs off. Cut the MOSFET driver's On jumper first (on its back):
   otherwise its green power LED draws current day and night.
5. Power-cycle and confirm the settings persist.
6. Do one USB upload while this firmware is running.
7. Send `pin <code>` then `history clear`, so the bench-test door openings don't count.
8. Last, set the clock: `time YYYY-MM-DD HH:MM`, then disconnect so the clear gets saved. Set the
   clock again after any restart (`status` shows `clock: not set`).

The firmware runs an 8 s watchdog that survives the USB 1200-baud reset, so a *different* sketch
uploaded that way inherits it and reboots every 8 seconds until you press reset.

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
header-only `lfl_logic.h`, `lfl_history.h`, `lfl_visits.h` and `lfl_commands.h`, and the flash file
logic in `lfl_visfile.h`; the `.ino` only does pins, ADC, PWM, Bluetooth, the watchdog, timing and
the InternalFS adapter. Visit times design: [docs/2026-10-24-visit-times-design.md](docs/2026-10-24-visit-times-design.md).

`test_visfile` runs `lfl_visfile.h` on the core's own LittleFS (`lfs.c`, built with its asserts
on), which corrupts a file shrunk in place. Nothing in the firmware ever truncates a file, and
this test keeps it that way. It needs the lfs source:
`run_tests.sh` uses the Arduino IDE's copy of the core
(`~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/libraries/Adafruit_LittleFS/src/littlefs`)
if it is installed, or the directory in `LFS_SRC`; without either it prints
`skipped test_visfile` and runs the rest.
