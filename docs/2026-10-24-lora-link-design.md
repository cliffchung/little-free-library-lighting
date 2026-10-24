# LoRa link to Home Assistant: design

Date: 2026-10-24. Status: approved for build.

The owner ordered the parts:
- **Library:** the Seeed **XIAO nRF52840 & Wio-SX1262 kit**.
- **House:** a 2-pack of **"ESP32 LoRa V4"** boards (ESP32-S3, SX1262, 863–928 MHz, 16 MB flash). They are probably Heltec WiFi LoRa 32 V4 boards or clones; check the silkscreen when they arrive.

What the owner asked for:
- "Include LoRa support for connectivity … I'll plan on connecting that to my ESPHome setup."
- Door open/close notifications in Home Assistant, instead of a separate Z-Wave sensor.

## Goals

- The light reports to Home Assistant over LoRa through an ESPHome bridge at the house. Each report carries:
  - door open/closed, and left open
  - visits today and visits total
  - battery voltage and tier, panel voltage, light level
  - whether its clock is set
- **Door changes reach Home Assistant within about a second.** Every report is acknowledged, and unacknowledged reports are retried.
- **Heartbeats** every 15 minutes, so Home Assistant can mark the light offline when they stop.
- **The bridge's acknowledgement carries the local time.** The light's clock sets itself and stays in sync, so the `time` phone command becomes a fallback.
- **The radio stays asleep** except for a send and a short receive window. Target: about 1 mAh a day for LoRa in total, against about 540 mAh a night for the lights.
- **The light still works with no radio and no bridge.** If the radio is missing or fails to start, LoRa is off and everything else behaves as today.

## Non-goals and anti-goals

- No LoRaWAN, no The Things Network, no cloud, no Meshtastic.
- No commands from the house beyond the acknowledgement and the time. Settings stay on the phone, behind the PIN.
- **Anti-goal:** the radio listening continuously, or held in standby. Either costs several mA, and that would wreck the solar budget.
- **Anti-goal:** blocking `loop()`. Radio operations are interrupt- and flag-driven. The 8 s watchdog must never be at risk.

## Hardware and pins (library)

Taken from Seeed's Wio-SX1262 pin map (Meshtastic kit variant). The radio board takes:

| Signal | XIAO pin |
|---|---|
| DIO1 | D1 |
| RST | D2 |
| BUSY | D3 |
| NSS | D4 |
| RF_SW (receive enable) | D5 |
| SCK | D8 |
| MISO | D9 |
| MOSI | D10 |

It is powered from 3V3 and GND. It has a TCXO driven from DIO3 at 1.8 V, and DIO2 acts as the RF switch. The antenna attaches through an IPEX connector.

That leaves D0, D6 and D7 free, so **the light's pins move:**
- `kPanelPin` = D0 (unchanged)
- `kDoorPin` = **D6** (was D1)
- `kPwmPin` = **D7** (was D2)

Update the comments, the README pin map and any tests that name pins. D6 and D7 are P1.11 and P1.12. They are free GPIO, since Serial1 is unused. HwPWM0 can drive D7.

## Radio settings (both ends identical)

| Setting | Value |
|---|---|
| Frequency | 903.9 MHz (clear of the owner's 915.9 MHz pergola remote) |
| Modulation | LoRa, explicit header, CRC on |
| Bandwidth | 125 kHz |
| Spreading factor | 9 |
| Coding rate | 4/5 |
| Preamble | 8 symbols |
| Sync word | private: RadioLib `0x12`, which equals ESPHome's default `[0x14, 0x24]` |
| Light's TX power | +14 dBm |
| Bridge's TX power | `pa_power: 0`, because its front-end amplifier adds gain and 40 ft needs none |

- Library side: RadioLib **7.7.1** (published 2026-05-31), class `SX1262`.
  - `begin(903.9, 125.0, 9, 5, 0x12, 14, 8, 1.8, false)`
  - `setDio2AsRfSwitch(true)`
  - `setRfSwitchPins(D5, RADIOLIB_NC)`
  - `setCRC(true)`
- Pin RadioLib in the README install steps, and in `build.sh` if the CLI can (`arduino-cli lib install RadioLib@7.7.1`).

## Protocol: `firmware/little_free_library/lfl_lora.h`

The header is shared by the light and the ESPHome bridge, which uses it through `esphome: includes:`.
- Pure, header-only, C++11.
- No Arduino and no STL in its core API; plain arrays plus a length. It must compile on the nRF52 core (gcc, C++11), on ESP-IDF in ESPHome (C++17 or later) and on the host.
- Little-endian fields, written byte by byte, never through struct casts.

**Authentication:**
- A 16-byte shared key.
- Every packet ends with an 8-byte **SipHash-2-4** tag over all the bytes before it.
- Reject a packet if its magic, version or length is wrong, or if the tag doesn't match.
- Write SipHash once in `lfl_lora.h` and test it against the reference vectors.

**Uplink** (light to house), fixed 32 bytes: 24 bytes of fields, then the tag.

| Bytes | Field |
|---|---|
| 0 | magic `0x4C` ('L') |
| 1 | version `1` |
| 2 | reason: 1 boot, 2 heartbeat, 3 door change, 4 left open, 5 manual (`lora send`) |
| 3 | flags: bit0 door open, bit1 door left open (stuck), bit2 clock set, bit3 sky dark, bit4 any save pending |
| 4–5 | seq (uint16, +1 for every transmission, including retries) |
| 6–9 | boot id (uint32, random at boot from the nRF RNG) |
| 10 | battery tier (0–3) |
| 11 | light level % |
| 12–13 | battery mV |
| 14–15 | panel mV |
| 16–17 | visits today |
| 18–21 | visits total |
| 22–23 | clock minutes mod 65536 (std minutes since the epoch; 0 when the clock is not set) |
| 24–31 | SipHash tag |

**Downlink** (house to light), the acknowledgement, fixed 24 bytes: 16 bytes of fields, then the tag.

| Bytes | Field |
|---|---|
| 0 | magic `0x48` ('H') |
| 1 | version `1` |
| 2 | type `0x81` (ack) |
| 3 | flags: bit0 time valid |
| 4–5 | echoed seq |
| 6–9 | echoed boot id |
| 10–15 | local wall-clock time: year−2000, month, day, hour, minute, second |
| 16–23 | SipHash tag |

**Replay protection:**
- The light accepts an ack only if both its seq and its boot id match the uplink it is waiting on.
- The bridge drops uplinks whose seq is not newer than the last one for the same boot id, using 16-bit wraparound compare. It still re-acks duplicates, so the light stops retrying.
- A new boot id resets that tracking. When the bridge's own time is valid and the uplink says its clock is set, the bridge also drops uplinks whose clock minutes are more than 15 minutes from its own. That stops replays of an old boot's packets.
- Document this as the limit of the protection: low stakes, one-way data.

**Functions** (names are suggestions; keep them pure and testable):
- `encode_uplink(const UplinkFields&, const uint8_t key[16], uint8_t out[32])`
- `bool decode_uplink(const uint8_t* buf, size_t len, const uint8_t key[16], UplinkFields*)`
- `encode_ack(...)` and `bool decode_ack(..., AckFields*)`
- `siphash24(...)`
- the bridge-side duplicate/replay check

## Light-side link logic (pure state machine, host-tested)

**When to send:**
- 10 s after boot (reason boot).
- On every debounced door change (reason door change), and when the door becomes stuck open (reason left open).
- Every 15 min (`kHeartbeatMs = 900000`). This becomes 60 min while the battery tier is Off.
- On `lora send` from the phone.

**Rate limit:**
- At least 2 s between transmissions.
- A door change inside that gap is sent when the gap ends, with the newest state. Never queue stale states.
- Every transmission is built fresh from the current state, with a new seq.

**Acknowledgement and retry:**
- After each transmission, open a receive window of 1.5 s from TX done.
- If no matching ack arrives, retry up to 3 times, after 3, 9 and 27 s plus 0–1 s of random jitter. Each retry is a fresh state with a new seq.
- A newer door event cancels the pending retries and sends at once, subject to the rate limit.
- After the last retry fails, count a failure and wait for the next scheduled reason.

**Time sync:**
- A valid ack with the time-valid flag converts its wall-clock fields to std seconds. Extend `lfl_visits.h` with a seconds-resolution `std_from_local`.
- Call `Controller::set_clock` when the clock is not set, or when the difference is at least 2 s. At most once per hour unless the clock is not set.
- This dates untimed visits, exactly like the phone `time` command.

**Stats for the phone:**
- whether the radio is present
- sends, acks and failures
- the last ack's age, RSSI and SNR
- the last time sync

**After any send or receive, the radio goes to sleep.** The radio is also put to sleep right after `begin()` at boot.

## Sketch duties

- **Radio driver:**
  - SPI on D8–D10, the RadioLib `SX1262` with NSS D4, DIO1 D1, RST D2 and BUSY D3, plus the settings above.
  - A DIO1 interrupt only sets a flag. `loop()` services it with `startTransmit`, then `finishTransmit`, then `startReceive` with timeout, then `readData`, then `sleep()`. Nothing blocks.
- **If `begin()` fails:**
  - record the error code
  - set LoRa off for this boot
  - make sure nothing else touches SPI or those pins
- **Building uplinks:** `kLoraKey[16]` is a constant beside `kSettingsPin`, with a "CHANGE before flashing; same key in the bridge's secrets" comment. The boot id comes from the nRF RNG through `sd_rand_application_vector_get` (the SoftDevice is on).
- **BLE:**
  - `status` gets a line: `lora: ok, ack 3m ago -71dBm` / `lora: no reply yet` / `lora: off (no radio, err -2)`.
  - A new `lora` command (no PIN) shows the counters.
  - `lora send` needs the PIN and sends a manual report.
  - Update `help` and the README commands table.
- **Power:** the radio only wakes for a send and its receive window.
  - The estimated budget goes in the README. A 32-byte uplink at SF9 takes about 0.25 s of air time at about 45 mA, plus up to 1.5 s of receive at about 5 mA (DC-DC regulator). That is about 20 mAs per report, and at roughly 100–150 reports a day under 1 mAh a day, or under 0.2% of a night's lights.
  - Sleep is under 5 µA, Seeed's kit figure.
  - End the receive window as soon as the ack arrives.

## ESPHome bridge: `esphome/library-bridge.yaml` (new, in the repo)

- **Device:**
  - ESP32-S3, `board: esp32-s3-devkitc-1`, `flash_size: 8MB` (safe on a 16 MB part)
  - ESP-IDF framework
  - API with `!secret esphome_api_encryption_key`, OTA with `!secret esphome_ota_pass`, WiFi with `!secret wifi_ssid` / `wifi_password`
  - the time from `platform: homeassistant`
  - `includes:` pointing at `../firmware/little_free_library/lfl_lora.h`
  - the key from `!secret lfl_lora_key`, given as a substitution string that the lambdas turn into a byte array
- **Radio:** `spi` (CLK GPIO9, MOSI GPIO10, MISO GPIO11) and the `sx126x` block:
  - `hw_version: sx1262`
  - pins CS GPIO8, RST GPIO12, BUSY GPIO13, DIO1 GPIO14
  - `rf_switch: true`, `tcxo_voltage: 1_8V`
  - the settings above, `rx_start: true`
  - `on_packet` decodes, checks and publishes, then replies with `sx126x.send_packet` (the ack, with the HA time when valid)
- **The V4 front end must be powered at boot:**
  - GPIO7 HIGH: FEM power (VFEM_Ctrl)
  - GPIO2 HIGH: FEM chip enable (CSD)
  - GPIO36 LOW: Vext on (OLED and antenna boost)
  - V4.3 (KCT8103L, the default): GPIO5 LOW, so receive goes through the LNA
  - V4.2 (GC1109): GPIO46 LOW, so the PA is in bypass
  - Put the revision choice in `substitutions:` with a comment saying how to tell the revisions apart (the version printed on the board). Set these GPIO switches up before the radio.
- **Entities**, all names starting `Library`:
  - binary sensors: `door` (device_class door), `door left open` (problem), `online` (connectivity; on while the last valid uplink is under 40 min old, re-checked every minute), `clock set`
  - sensors: `battery` (V), `battery level` (%, from the same curve as the firmware's `battery_percent`, or send it), `panel` (V), `light level` (%), `visits today`, `visits total`, `RSSI` (dBm), `SNR` (dB), and `last report` (timestamp)
  - text sensor: `battery tier`
  - diagnostic counters for rejected and duplicate packets
- **No display component** (the screen stays dark). Leave `bluetooth_proxy:` commented out, with a note saying it can be enabled.
- **Validation:**
  - Run `esphome config` against a scratch secrets file. Never touch `/Users/cliffchung/workspace/esphome/config/secrets.yaml`.
  - If time allows, also `esphome compile` in the background from a scratch copy, so the lambdas and the include actually compile.

## Tests (host)

- **`test_lora.cpp`:**
  - SipHash-2-4 against the reference vectors
  - uplink and ack encode/decode round trips, plus every rejection (bad magic, bad version, bad length, one flipped bit, wrong key)
  - the bridge's replay and duplicate rules, including seq wraparound
  - the light's state machine: boot send at 10 s, the heartbeat interval and the Off-tier interval, rate limiting that sends the newest state, retry timing with the jitter bounds, a newer event cancelling retries, failure counting, and time sync (first set, the 2 s threshold, the hourly cap, an invalid-time ack, an ack for the wrong seq or boot)
- **The existing suites keep passing**, with the pin change reflected. `build.sh` compiles both boards with RadioLib installed.

## Docs

- **README:**
  - the pin map, and the LoRa section: wiring, radio, protocol summary, bridge setup, key setup, HA entities, an example notification automation, power
  - the commands table
  - the bench checklist: check that the bridge shows `Library online` and door changes before sealing
- **Do not edit `docs/build-guide.html`.** The controller updates it in another branch.
