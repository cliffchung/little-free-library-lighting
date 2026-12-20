# Little Free Pokemon Center: full reference

The setup overview is in the [README](../README.md). This page is the full reference: every phone
command, the visit history, calibration, the LoRa protocol and the Home Assistant entities.

A solar-powered, Bluetooth-adjustable LED glow for an outdoor Little Free Library. It glows softly
once it is dark, brightens when someone opens the door, then eases back down. No WiFi, no outlet.
A LoRa radio reports the door, the visits and the battery to Home Assistant through a small ESPHome
bridge at the house (see LoRa link); the light works the same without it.

Build guide: the [README](../README.md), with every diagram. The same guide as one web page: https://claude.ai/artifact/Dzuv25URMMSovV9tUuxwPP (private; source in docs/build-guide.html)

Design and reasoning: [2026-10-23-little-free-library-lights-design.md](2026-10-23-little-free-library-lights-design.md),
LoRa link: [2026-10-24-lora-link-design.md](2026-10-24-lora-link-design.md)

## Pin map (Seeed XIAO nRF52840)

| Pin | Use | Circuit |
|---|---|---|
| D0 / A0 | Panel voltage (also the darkness sensor) | panel+ -> 1 MOhm -> A0 -> two 1 MOhm in parallel (500 kOhm) -> GND, 100 nF across them. 9 V in -> 3.0 V at the pin (the ADC's top) |
| D1 | LoRa DIO1 (interrupt) | Wio-SX1262 board |
| D2 | LoRa RST | Wio-SX1262 board |
| D3 | LoRa BUSY | Wio-SX1262 board |
| D4 | LoRa NSS (chip select) | Wio-SX1262 board |
| D5 | LoRa RF_SW (receive enable) | Wio-SX1262 board |
| D6 | Door contact | 100 kOhm pull-up to 3V3, 100 nF to GND, contact to GND. Contact closed = LOW; `door shut` learns which way a shut door leaves it |
| D7 | LED PWM | to the MOSFET driver's In pin; its GND and V+ go to the ground and + buses |
| D8 / D9 / D10 | LoRa SPI: SCK / MISO / MOSI | Wio-SX1262 board, which also takes 3V3 and GND |
| VBAT (onboard) | Battery voltage | the XIAO's built-in divider; VBAT_ENABLE is held LOW so the ADC pin never sees raw battery voltage |
| BAT+ / BAT- pads | Power | to the small board's + and ground buses, which the charger's LIPO (through the 2 A fuse) and GND pins feed |

The [README's wiring section](../README.md#wiring) has a picture of every wire, with each board's pins in printed order. Before wiring, cut the charger's THERM jumper (for the thermistor) and the MOSFET driver's On jumper (its power LED would otherwise run all the time).

The door and the LED driver moved to D6 and D7 to make room for the radio (they were on D1 and D2
before the LoRa link). D6 and D7 are P1.11 and P1.12, the XIAO's TX and RX, free since nothing uses
Serial1.

## Flashing from the Arduino IDE

1. In Preferences, add this to Additional boards manager URLs:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Boards Manager: install **Seeed nRF52 Boards** 1.1.13. Do **not** pick the "mbed-enabled" one.
3. Select the board that matches yours: **Seeed XIAO nRF52840** or **Seeed XIAO nRF52840 Sense**.
   Either works. On the Sense, the firmware keeps the motion sensor and microphone switched off.
4. On Apple Silicon, run `softwareupdate --install-rosetta --agree-to-license` once first. The
   core's compiler is Intel-only.
5. Library Manager: install **RadioLib** version **7.7.1** exactly (the version this was built
   and tested with; later ones may change the API).
6. Copy `firmware/little_free_library/lfl_secrets.example.h` to `lfl_secrets.h` (git-ignored) and
   set `kSettingsPin` (the PIN you will type from your phone to change settings) and `kLoraKey`
   (see The LoRa key). Without it the sketch builds with the example's values, with a warning.
7. Plug in USB and upload. You can leave the battery connected: the XIAO is designed to run with a
   cell attached while on USB, and its onboard charger will also top up the cells at 50 mA while USB
   is plugged in, which is harmless.

## Using it from your phone

Install **Bluefruit Connect** (Adafruit), connect to **Little Free Pokemon Center**, open **UART**, and type
commands (tip: in the UART settings, set the display mode to Text, or each 20-byte packet gets its own row). Do not tap "pair" or "bond": the light refuses pairing, and Bluefruit Connect's UART
does not need it. `status`, `history`, `weeks`, `visits`, `when`, `time` (to read the clock), `lora` and `help` work without a PIN. A connection with no traffic is dropped
after 3 minutes (30 seconds if the UART was never opened). Everything else needs `pin <code>` first; the
unlock lasts for that connection only. After 3 wrong PINs the phone is disconnected, and from then on
(even after reconnecting) only one `pin` try is accepted per minute until a correct one.

| Command | What it does |
|---|---|
| `status` | Sky, panel and battery voltage, light level, door, settings, visit counts, anything not yet saved, the clock, the LoRa link, temperature, uptime and what caused the last reset (power-on, reset pin, watchdog, software, other) |
| `history` | Today and the last 7 days: visits, visits after dark, battery low-high, then totals (see Visit history) |
| `history <1-364>` | 7 days starting that many days ago (`history 8` = days 8-14 ago) |
| `weeks` / `weeks <1-52>` | The same, added up per week, 8 weeks at a time (week 1 = the last 7 full days) |
| `history clear` | Erase the log, its totals and the visit times (needs the PIN) |
| `visits` / `visits <1-9999>` | Timed visits, newest first, 20 a page: date, time, how long the door was open, after dark (see Visit times) |
| `when` / `when <1-365>` | Popular hours and weekdays over the last 30 days (or that many), with the typical stay; needs the clock |
| `when all` | The same from the lifetime hour and weekday counts (no clock needed) |
| `time` | Show the light's clock |
| `time YYYY-MM-DD HH:MM` | Set the clock to local time, 24-hour (needs the PIN). With the LoRa bridge running the clock sets itself; this is the fallback |
| `lora` | The LoRa link: whether the radio is fitted, reports sent, acknowledged and failed, the last acknowledgement's age, signal (RSSI) and SNR, and the last clock sync (see LoRa link) |
| `lora send` | Send a report to the house now (needs the PIN) |
| `power` | Charge state, draw, energy used today, runway with no sun (estimates) |
| `energy [N]` | Energy used today and on each of the last N days (1-7, default 3) |
| `help` | List the commands |
| `pin <code>` | Unlock settings for this connection |
| `glow <0-100>` | Night glow brightness, percent (default 20) |
| `open <1-100>` | Brightness while the door is open (default 70) |
| `hours <0-15\|24>` | Glow hours after dusk: 0 = door-only, 1-15 = that many hours, 24 = all night (default) |
| `hold <5-120>` | Seconds to stay bright after the door closes (default 20) |
| `timeout <1-60>` | Minutes the door may stay open before it counts as left open: the strip goes back to the glow, and the light reports it (default 5; `timeout 0` restores the default) |
| `strip <0-1500>` | The strip's current at full brightness, mA, for the energy estimates (0 = the 300 mA default). Kept by `defaults` |
| `dusk` | Calibrate darkness from the current panel reading (see below); refused if the panel reads above 3.7 V |
| `dark <V>` | Panel voltage below which it counts as dark (default 1.2) |
| `light <V>` | Panel voltage above which it counts as light (default 3.0, at most 4.0); must be at least 0.3 V above dark and must stay below the panel reading at grey midday, or dawn is never seen |
| `preview` | Play 10 s of glow, then 5 s of open brightness |
| `door shut` | Send while the door is shut. Learns whether your contact is closed then (most are) or open (a reversed contact, shown in `status`), so either kind works. With a reversed contact a cut wire reads as a shut door. `defaults` keeps it |
| `defaults` | Restore factory settings |
| `update now` | Save, disconnect and restart into Bluetooth update mode (see Updating over Bluetooth) |

Settings changes are written to flash after the phone disconnects, never during a connection. An
idle connection is dropped after 3 minutes; one that keeps sending is dropped once a save has been
waiting 10 minutes (after the reply in progress has gone out), so a save never waits longer than
that. Until then `status` shows `unsaved: settings`, and a power cut before the save loses the
change. The visit history is saved the same way after each dawn. If a save fails, `status` shows
`LAST SAVE FAILED` and the light tries again after 10 minutes, then 20, 40 and so on, up to once a
day, so a failing flash is not worn further. The PIN lockout resets on power loss.

## Updating over Bluetooth

New firmware can go on from a phone at the library, no laptop or USB cable:

1. Build it as usual (`build.sh`, or Verify in the Arduino IDE). The build folder holds
   `little_free_library.ino.zip` next to the `.hex`: that zip is the update. Put it on the phone.
2. At the library, connect with Bluefruit Connect, send `pin <code>`, then `update now`. The light
   saves anything pending, drops the connection, turns the strip off and restarts into the
   bootloader, which advertises as **AdaDFU**.
3. Force-quit Bluefruit Connect (while it stays connected, AdaDFU does not advertise). Open
   **nRF Connect** (Nordic, free), connect to AdaDFU, tap DFU and pick the zip itself. It takes
   about a minute; the light then restarts on the new firmware with its settings and history.

What it took on the bench (December 2026, iPhone, Seeed bootloader 0.6.2):

- **nRF Connect, not Bluefruit Connect.** Bluefruit Connect's update module refuses this bootloader
  ("legacy bootloader ... not compatible").
- **The USB cable unplugged**, so the board runs on its battery. With USB plugged in, two tries
  failed at about 50% ("operation failed"); unplugged, it went through with nRF Connect's default
  settings (Packet Receipt Notifications 12). At the library there is no cable anyway.
- **Keep the phone awake** during the transfer (one of the failed tries may have slept).

A failed transfer leaves no app, so the board stays in its bootloader and the light stays off: it
needs a USB upload (it shows up as the XIAO-SENSE drive). Whether it can be retried over Bluetooth
from there is not yet tested. Power-cycling the board in update mode, before a transfer starts,
leaves it without updating. The 8 s watchdog keeps running in the bootloader, which feeds it: the
board waited in update mode for over 5 minutes without a reset.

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

- **The clock sets itself** from Home Assistant's local time when the LoRa bridge answers a
  report (the first one goes out 10 s after boot), and is corrected when it is 2 s or more off, at
  most once an hour. Between answers it keeps time with its 32 kHz crystal, which drifts about
  2 seconds a day. Without the bridge, set it from the phone: `pin <code>`, then
  `time 2026-10-24 19:42` (local time, 24-hour). `time` on its own shows the clock.
- **Daylight saving is automatic**, with the US rules (second Sunday of March to the first Sunday
  of November). Elsewhere, set `kUsDst` to `false` at the top of `lfl_visits.h` and the clock stays
  on standard time all year. The clock is stored as standard time, so setting it in summer or
  winter gives the same result.
- **A restart loses the clock** (it lives in RAM). `status` then shows `clock: NOT SET` until the
  bridge answers the boot report; without the bridge, send `time` again. Visits that happen before the clock is set are still timed once you set it, as long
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

1. Hold the magnet against the door contact and send `pin <code>`, then `door shut`. Pull the
   magnet away: `status` should say `door OPEN`.
2. Compare the `status` battery and panel volts with a multimeter and adjust `kVbatRatio` /
   `kPanelRatio` at the top of the sketch.
3. Read the panel at grey midday and at midnight, and check both against the dark/light thresholds.
4. Watch a full dusk fade, and the glow at about 3.6 V and about 4.1 V battery. If the bottom of a
   fade steps or dies, use the fallback: `HwPWM0.setClockDiv(PWM_PRESCALER_PRESCALER_DIV_4)`
   (about 1 kHz) and add a 100 kOhm pull-down on the driver's In pin if the board lacks one.
5. Measure the current with the LEDs off. Cut the MOSFET driver's On jumper first (on its back):
   otherwise its green power LED draws current day and night.
6. Power-cycle and confirm the settings persist.
7. Do one USB upload while this firmware is running.
8. Check the LoRa link with the bridge running: `status` shows `lora: OK, ack ... ago`, Home
   Assistant shows `Library Online` on, and opening and closing the door turns `Library Door` on
   and off within about a second. Check it again in place before sealing: the box and the post
   change the signal (`lora` shows its RSSI; anything above about -110 dBm at SF9 is fine).
9. Send `pin <code>` then `history clear`, so the bench-test door openings don't count.
10. Last, check the clock: with the bridge, `status` already shows it (from Home Assistant).
   Without it, set it: `time YYYY-MM-DD HH:MM`. Then disconnect so the clear gets saved. Without the
   bridge, set the clock again after any restart (`status` shows `clock: NOT SET`).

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

## Power and energy estimates

The light has no current sensor, and no free pin for the charger's CHG and PGOOD outputs, so none of
this is measured. It is **modelled** from what the light does and **inferred** from two voltages, and
it is good enough to see trends and to size the battery, not to bill anyone.

- **Draw** = 1 mA (the MCU, the sleeping radio, the charger's idle current) + the PWM duty × the
  strip's current at full duty. The strip's current is the one number you set: `strip <mA>`. It
  starts at 300 mA, a guess.
- **Energy** is the draw summed over time, in mAh and in Wh (draw × the battery voltage). A "day"
  runs dawn to dawn, the same day as the visit history. The last seven complete days are kept in RAM
  only, so a restart forgets them.
- **Hours lit** is the time the output was on.
- **Runway** is the usable charge (the battery percentage, less the 3% below the Off tier, of a
  37.2 Wh pack) divided by the average Wh per day: how many days it would last with **no sun at
  all**. It needs a full day or six hours of today to have a pace to go on; until then it reads `?`.
- **Charge state** is `charging` while the panel is held above the battery (the charger parks the
  panel near 4.3 V when it draws current), `full` once the battery is at 4.18 V, or at 4.15 V and no
  longer rising over ten minutes, and `discharging` otherwise. A change has to hold two minutes, so
  a passing cloud does not flip it. The first few minutes after boot are `unknown`.

`power` shows all of it, and `energy [N]` shows today and the last N days. Both work without the PIN.

**Calibrating the strip's current** (once, with the strip wired as it will live): set `glow 100`,
put a multimeter in series with the strip's supply, read the mA, send `strip <that number>`, then set
`glow` back. Without a meter: note the battery percentage at dusk and again at dawn on a night with no
charging, multiply the drop by 0.372 Wh per percent, and scale `strip` by (measured Wh - baseline)
/ (`energy` Wh - baseline) until `energy 1` agrees. `defaults` keeps the strip current, as it keeps
the door polarity. A solar-harvest estimate is deliberately not included: the panel's voltage says
little about its current.

## LoRa link to Home Assistant

The light reports over LoRa to an ESPHome bridge at the house, which puts it in Home Assistant:
the door (within about a second of a change), a door left open, visits today and in total,
battery voltage, level and tier, panel voltage, light level, and whether the light's clock is
set. The bridge answers every report, and its answer carries Home Assistant's local time, which
keeps the light's clock set. There is no LoRaWAN, no cloud, and nothing the house can change:
settings stay on the phone, behind the PIN. Without the radio or the bridge, the light works
exactly as before (`status` says why LoRa is off).

### Hardware

- **Light:** the Seeed XIAO nRF52840 & Wio-SX1262 kit. The radio board takes D1-D5 and D8-D10
  (see the pin map), 3V3 and GND, with its antenna on the IPEX connector. Its TCXO runs from DIO3
  at 1.8 V, and DIO2 switches the antenna for transmit.
- **House:** an "ESP32 LoRa V4" board (ESP32-S3 and SX1262; probably a Heltec WiFi LoRa 32 V4 or a
  clone, so check the silkscreen), on USB power. Fit its antenna before it ever transmits.

### Radio

Both ends use 903.9 MHz (clear of the 915.9 MHz pergola remote), LoRa, 125 kHz, SF9, CR 4/5,
8 preamble symbols, explicit header, CRC on, and the private sync word (RadioLib `0x12`, which
is ESPHome's `[0x14, 0x24]`). The light transmits at +14 dBm. The bridge uses `pa_power: 0`,
because its front-end amplifier adds gain and 40 ft needs none.

### What goes over the air

The format is in `firmware/little_free_library/lfl_lora.h`, which both ends compile.

- **A report** (40 bytes, about 0.3 s on air) goes out 10 s after boot, on every door change,
  when the door is found left open (after the `timeout`, 5 minutes by default), on every battery tier change, every 15
  minutes as a heartbeat (hourly once the last report sent said the Off tier, since the bridge
  sizes its online window from that report), and on `lora send`. Each one is built fresh: why it
  was sent, the door, the flags, a seq, a random boot id, the battery tier, the light level, the
  battery and panel millivolts, visits today and in total, the clock, and the estimates (charge
  state, draw, energy used today, runway, minutes lit). After 65,536 reports
  in one boot the seq comes round again, and the light picks a new boot id with it.
- **The acknowledgement:** after each report the light listens for 1.5 s for the bridge's 24-byte
  answer, which echoes the report's seq and boot id and carries the local time. With no answer the
  light tries again after 3, 9 and 27 s, plus up to 1 s of jitter, each time with the current state
  and a new seq. A newer door change, left open, tier change or `lora send` replaces those
  retries. Transmissions start at least 2 s apart,
  and a door change inside that gap goes out when it ends, with the newest state. So a quick open
  and close inside 2 s of another report can show only as closed (the visit still counts).
- **Versions:** the report is version 2 (40 bytes). The bridge still understands version 1 (32
  bytes, no estimates), but a version 1 bridge rejects version 2, so **flash the bridge first**,
  then the light.
- **Authentication:** every packet ends with an 8-byte SipHash-2-4 tag, keyed with a shared 16-byte
  key. Anything else is rejected. The bridge also ignores a repeated or older seq from the same boot
  (it still acknowledges it), and, when both clocks are known, a report whose clock is more than 15
  minutes off its own. That report is acknowledged too, so its time can fix the light's clock.
- **The limit of that protection:** a recorded report from an earlier boot, sent before the
  clock was set, can be replayed to the bridge and shown until the light next reports. The data is
  one-way and low-stakes, and nothing the house sends changes a setting.

### The LoRa key

`kLoraKey` (beside `kSettingsPin` in `lfl_secrets.h`) and the bridge's `lfl_lora_key` secret must
hold the same 16 bytes. The header writes them as a C array. The secret is the same bytes in the
same order, as 32 hex digits in quotes, with no `0x`, commas or spaces. For the example's key:

```c
constexpr uint8_t kLoraKey[lfl::kLoraKeyLen] = {0x2c, 0xb2, 0x9e, 0x09, 0xe3, 0xb1, 0x8a, 0x91,
                                                0x59, 0xb0, 0x69, 0x21, 0x5e, 0x42, 0x36, 0x62};
```

```yaml
lfl_lora_key: "2cb29e09e3b18a9159b069215e423662"
```

That key is in this repo, so make your own, in `lfl_secrets.h`, before flashing:

- `openssl rand -hex 16` prints a new one as the 32 hex digits for the secret.
- `echo <those digits> | sed 's/../0x&, /g; s/, $//'` turns it into the bytes for the sketch.
- This prints the sketch's key in the secret's format:

  ```sh
  sed -n '/kLoraKey\[/,/};/p' firmware/little_free_library/lfl_secrets.h |
    grep -o '0x[0-9a-fA-F]\{2\}' | sed 's/0x//' | tr -d '\n'; echo
  ```

With different keys, the light keeps showing `lora: NO REPLY YET` and the bridge's
`Library Rejected packets` counts up.

### The bridge

`esphome/library-bridge.yaml` (ESP-IDF; checked with ESPHome 2026.3.1) includes `lfl_battery.h`,
`lfl_visits.h` and `lfl_lora.h` from the firmware folder by relative path, so build it from this
repo's `esphome/` folder:

1. Put a `secrets.yaml` next to it (git-ignored) with `wifi_ssid`, `wifi_password`,
   `esphome_api_encryption_key`, `esphome_ota_pass` and `lfl_lora_key`. One way is to symlink
   your ESPHome config's secrets file and add the key there: with this repo beside that `config`
   folder, `ln -s ../../config/secrets.yaml esphome/secrets.yaml`.
2. Check the front-end revision printed on the board. V4.3 (KCT8103L) is the default; for a V4.2
   (GC1109), set `fem_select_pin: GPIO46` under `substitutions:`. The config powers the front end
   (GPIO7 and GPIO2 high, Vext on with GPIO36 low) before the radio starts.
3. `cd esphome && esphome run library-bridge.yaml` (over USB the first time, OTA after that), then
   add it in Home Assistant (Settings > Devices & services > ESPHome) with the API key.

The bridge listens all the time, since it is on USB power. It answers 100 ms after a report ends,
so the light's receiver is on by then. ESPHome's send blocks for the 0.2 s the answer takes on air,
which can log a "took a long time" warning. The board's OLED shows the link at a glance: whether
the library is online, its door and battery, the last report's SNR, today's visits and the age of
the last report, plus a count of rejected packets when there are any. It runs at low contrast, and
the PRG button switches it off and on. The receiver's RSSI is not shown: ESPHome's `sx126x`
component reports it as 0 dBm, so use the light's `lora` command for signal strength.
`bluetooth_proxy:` is in the
config, commented out, if you want the board to be a Bluetooth proxy too.

### In Home Assistant

The device is **Library**. Home Assistant picks the entity ids when it first sees the device;
these are the ids it will normally choose:

| Entity | Name | What |
|---|---|---|
| `binary_sensor.library_door` | Library Door | open or closed |
| `binary_sensor.library_door_left_open` | Library Door left open | problem: open longer than the `timeout` (5 minutes by default) |
| `binary_sensor.library_online` | Library Online | on while the last report is under 40 minutes old (130 when that report said the Off tier); checked every minute |
| `binary_sensor.library_clock_set` | Library Clock set | diagnostic |
| `sensor.library_battery` | Library Battery | V |
| `sensor.library_battery_level` | Library Battery level | %, from the same curve as `status` |
| `sensor.library_battery_tier` | Library Battery tier | normal, saver, door-only or off |
| `sensor.library_panel` | Library Panel | V |
| `sensor.library_light_level` | Library Light level | the LEDs, % |
| `text_sensor.library_charge_state` | Library Charge state | charging, full, discharging or unknown (estimate) |
| `sensor.library_estimated_draw` | Library Estimated draw | mA (estimate) |
| `sensor.library_energy_used_today` | Library Energy used today | Wh since dawn (estimate) |
| `sensor.library_hours_lit_today` | Library Hours lit today | h since dawn |
| `sensor.library_runway_with_no_sun` | Library Runway with no sun | days (estimate; unknown until a day is watched) |
| `sensor.library_visits_today` | Library Visits today | since dawn |
| `sensor.library_visits_total` | Library Visits total | since the last `history clear` |
| `sensor.library_rssi` | Library RSSI | dBm, of the last report (diagnostic) |
| `sensor.library_snr` | Library SNR | dB, of the last report (diagnostic) |
| `sensor.library_last_report` | Library Last report | timestamp of the last report published |
| `sensor.library_rejected_packets` | Library Rejected packets | bad tag, length or clock, since the bridge started (diagnostic) |
| `sensor.library_duplicate_packets` | Library Duplicate packets | repeated or older seq (diagnostic) |

This sends a notification when someone opens the door, and another when the door is left open or
the light stops reporting:

```yaml
- alias: Library door opened
  triggers:
    - trigger: state
      entity_id: binary_sensor.library_door
      from: "off"
      to: "on"
  actions:
    - action: notify.mobile_app_your_phone
      data:
        message: Someone opened the Little Free Library.
- alias: Library needs a look
  triggers:
    - trigger: state
      entity_id: binary_sensor.library_door_left_open
      from: "off"
      to: "on"
    - trigger: state
      entity_id: binary_sensor.library_online
      from: "on"
      to: "off"
  actions:
    - action: notify.mobile_app_your_phone
      data:
        message: >-
          {{ 'The library door has been left open.'
             if trigger.entity_id == 'binary_sensor.library_door_left_open'
             else 'The library light has stopped reporting.' }}
```

`from: "off"` and `from: "on"` keep a bridge restart (unknown, then a state) from sending one.

### On the phone

`status` has a LoRa line:

- `lora: OK, ack 3m ago -71dBm`: the last acknowledgement, and its signal.
- `lora: NO REPLY YET`: the radio works, but nothing has been acknowledged since boot.
- `lora: OFF (no radio, err -2)`: no radio board answered at boot. `OFF (radio failed, err N)` is
  RadioLib's error from starting it, or the last one before the light gave up after 8 radio errors
  in a row.
- `lora: OFF (radio hung)`: the watchdog restarted the light in the middle of a radio call (the
  radio held its BUSY line high, or the D3 wire is loose), so this boot leaves LoRa off. The next
  restart for any other reason (power, the reset button, a USB upload) tries the radio again.

Whenever the light gives up on the radio it resets it and puts it to sleep first, so a broken or
stuck radio does not keep drawing current.

`lora` shows the counters, the last acknowledgement and the last clock sync. `lora send` (PIN)
sends a report now.

### Power

The radio sleeps (under 5 µA, Seeed's figure for the kit) except for a report and its listening
window. A report is about 0.3 s of transmit at about 45 mA, plus up to 1.5 s of receive at about
5 mA (DC-DC regulator). That is about 20 mAs at most, and usually less: the window closes when the
acknowledgement arrives, about 0.3 s in. At 100-150 reports a day (96 heartbeats, plus two per
visit) that is under 1 mAh a day, under 0.2% of a night's lights (about 540 mAh). With the bridge
down, every report goes unanswered: 4 transmissions and 4 full windows, about 75 mAs a report,
about 2 mAh a day (0.4% of a night's lights), less in the Off tier. During an exchange the
light's loop also wakes every 2 ms instead of every 50, and skips battery readings (the transmit
current would sag them) and flash saves.

## For developers

`firmware/build.sh` runs the host unit tests (`firmware/run_tests.sh`, plain g++), installs
RadioLib 7.7.1 if it is missing, and then compiles the sketch with `arduino-cli` for
`Seeeduino:nrf52:xiaonRF52840` and `Seeeduino:nrf52:xiaonRF52840Sense`. Set `ARDUINO_CLI` to
override the arduino-cli path, and `ARDUINO_CLI_CONFIG` to pass a `--config-file`. All decisions
live in the header-only `lfl_logic.h`, `lfl_battery.h`, `lfl_history.h`, `lfl_visits.h`,
`lfl_commands.h` and `lfl_link.h` (the light's side of the LoRa link), the packet format in
`lfl_lora.h` (shared with the bridge), and the flash file logic in `lfl_visfile.h`; the `.ino` only
does pins, ADC, PWM, Bluetooth, the radio driver, the watchdog, timing and the InternalFS adapter.
Visit times design: [2026-10-24-visit-times-design.md](2026-10-24-visit-times-design.md).
LoRa design: [2026-10-24-lora-link-design.md](2026-10-24-lora-link-design.md).

`test_lora` checks SipHash-2-4 against the reference vectors, both packet formats byte for byte
(tags computed separately with OpenSSL), every rejection, the bridge's replay rules and the light's
link timing. To check the bridge config without your real secrets, copy `esphome/` and the three
headers it includes to a scratch folder, with a `secrets.yaml` of dummy values, and run
`esphome config library-bridge.yaml` there.

`test_visfile` runs `lfl_visfile.h` on the core's own LittleFS (`lfs.c`, built with its asserts
on), which corrupts a file shrunk in place. Nothing in the firmware ever truncates a file, and
this test keeps it that way. It needs the lfs source:
`run_tests.sh` uses the Arduino IDE's copy of the core
(`~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/libraries/Adafruit_LittleFS/src/littlefs`)
if it is installed, or the directory in `LFS_SRC`; without either it prints
`skipped test_visfile` and runs the rest.
