# Little Free Library Lighting

A solar-powered LED glow for an outdoor Little Free Library. It glows softly once it is dark,
brightens when someone opens the door, then eases back down. It reports the door, visits and
battery over LoRa to Home Assistant. There is no WiFi at the library and no outlet, and the lights
never depend on the network.

On Bluetooth the light shows up as **Little Free Pokemon Center**.

```
 LIBRARY (front yard)                                   HOUSE

 solar panel -> charger -> battery pack
     |                         |
     | (also the dark sensor)  v
     +-----> A0        XIAO nRF52840 + Wio-SX1262 ~~~ LoRa 903.9 MHz ~~~> Heltec ESP32 LoRa V4
 door contact -> D6          |                                           (ESPHome "library-bridge")
                             +-> D7 PWM -> MOSFET -> LED strip                    |
                             |                                                   WiFi
 phone <-- Bluetooth --------+                                                     v
 (Bluefruit Connect)                                                       Home Assistant
```

| Piece | What it does |
|---|---|
| **Light** (`firmware/`) | Arduino sketch for the Seeed XIAO nRF52840 (plain or Sense). Decides everything locally: dusk and dawn from the panel voltage, glow, door brightening, battery tiers, visit log, LoRa reports. About 1 mA average. |
| **Bridge** (`esphome/library-bridge.yaml`) | ESPHome config for a Heltec WiFi LoRa 32 V4 (ESP32-S3 + SX1262) at the house. Hears each report, checks its signature, publishes it to Home Assistant, and answers with Home Assistant's local time, which keeps the light's clock set. |
| **Phone** | Bluefruit Connect, UART tab. Settings, status, visit history and calibration, behind a PIN. |
| **Home Assistant** | Door, door left open, online, battery, panel, light level, visits, signal strength. See the [entity table](docs/reference.md#in-home-assistant). |

## Parts

| Part | Notes |
|---|---|
| Seeed XIAO nRF52840 & Wio-SX1262 kit | The light's brain and radio (LoRa antenna from the kit). The plain and Sense boards both work. The radio takes D1-D5 and D8-D10. |
| Adafruit bq24074 solar charger (#4755) | Cut its THERM jumper to use the thermistor (#372) on the cells, so it will not charge them when frozen. |
| Adafruit Li-ion pack 10,050 mAh (#5035) | 3x18650, protected, plugs into the charger. |
| Waveshare 6 V 5 W panel | Also the dark sensor, through a 1 MΩ / 470 kΩ divider on A0. |
| BTF 5 V 2700 K COB strip + AO3406 MOSFET driver (#5648) | Driven straight off the cell, PWM from D7. Cut the driver's On jumper. |
| Door contact | Any 2-wire reed contact. The firmware learns which way it switches (`door shut`). |
| Heltec WiFi LoRa 32 V4 | The bridge, at the house on USB power, with its two antennas (915 MHz LoRa and 2.4 GHz WiFi). |
| 2 A fuse, IP65 box, glands, wire | See the build guide. |

The wiring, with every wire numbered and each board's pins in printed order, is in the
[build guide](docs/build-guide.html) (open it in a browser). The pin map is in the
[reference](docs/reference.md#pin-map-seeed-xiao-nrf52840).

## Quick start

### 1. Build and flash the light

Needs Arduino IDE (or `arduino-cli`), the **Seeed nRF52 Boards 1.1.13** core (not the "mbed"
one), **RadioLib 7.7.1** exactly, and on Apple Silicon Rosetta
(`softwareupdate --install-rosetta --agree-to-license`), because the core's compiler is Intel-only.

1. Open `firmware/little_free_library/little_free_library.ino` and set your own `kSettingsPin` and
   `kLoraKey` (`openssl rand -hex 16` makes a key; the [reference](docs/reference.md#the-lora-key)
   shows the byte format). The values in this repo are placeholders. Do not commit your real ones.
2. Pick the board that matches yours (**Seeed XIAO nRF52840** or **... Sense**; `arduino-cli board list`
   tells you) and upload.
3. If the serial upload times out, flash by file instead. Double-tap the XIAO's reset button
   until a `XIAO-SENSE` (or `XIAO-BOOT`) drive appears, then copy a UF2 onto it:

   ```sh
   python3 -I ~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/tools/uf2conv/uf2conv.py \
     -c -f 0xADA52840 -o lfl.uf2 path/to/little_free_library.ino.hex
   cp -X lfl.uf2 /Volumes/XIAO-SENSE/      # a "copy failed" message at the end is normal: it rebooted
   ```

4. Connect with Bluefruit Connect to **Little Free Pokemon Center**, open UART and send `status`.
   `pin <your pin>` unlocks settings.

`firmware/build.sh` runs the host tests (about 2,800 checks, plain g++), then compiles both boards.

### 2. Build and flash the bridge

```sh
cd esphome
ln -s ../../config/secrets.yaml secrets.yaml     # or write your own secrets.yaml
esphome run library-bridge.yaml                   # USB the first time, OTA after that
```

`secrets.yaml` needs `wifi_ssid`, `wifi_password`, `esphome_api_encryption_key`,
`esphome_ota_pass` and `lfl_lora_key` (the same 16 bytes as the light's `kLoraKey`, as 32 hex
digits). Fit **both antennas before powering it**: the long one on the LoRa connector, the short
one on the WiFi connector. Look at the revision printed on the board: for a **V4.2** set
`fem_select_pin: GPIO46` in `substitutions:`; V4.3 is the default (`GPIO5`).

### 3. Add it to Home Assistant

Settings > Devices & services. The bridge appears under *Discovered* as **Library**; click Add
and paste the `esphome_api_encryption_key` when asked. Then run `lora send` from the phone
(after `pin`) and check that `status` shows `lora: ok, ack ... ago` and that **Library Online** is on.

### 4. Check it in place

Work through the [checklist in the reference](docs/reference.md#before-you-seal-the-box)
before sealing the box: door polarity, battery and panel calibration, dusk calibration, current
draw with the LEDs off, the LoRa signal where the library actually stands, then `history clear`.

## Everyday use

- **Phone:** `status`, `history`, `weeks`, `visits`, `when`, `lora` and `help` need no PIN.
  `glow`, `open`, `hours`, `hold`, `dusk`, `dark`, `light`, `preview`, `time`, `door shut` and
  `defaults` need `pin <code>` first. Every command is in the [reference](docs/reference.md).
- **Battery tiers** (backs off to protect the cells): Saver below 3.60 V, door-only below 3.50 V,
  off below 3.40 V.
- **Clock:** set automatically by the bridge. Without it, `time YYYY-MM-DD HH:MM`.

## Status and known issues

- Bench-tested on 2026-10-25 with the light and the bridge side by side: reports are
  acknowledged at about -56 dBm, SNR 11.8 dB. The real test is the 40 ft to the library, still to
  do. The LEDs, panel, charger and door contact are **not wired yet**, so their behavior is
  covered only by the host tests.
- **Found on hardware:** RadioLib's transmit fails from a sleeping radio, so the firmware wakes it
  into standby before every send or receive (fixed).
- **Known risk:** a power cut in the middle of a flash save can corrupt the file system and
  boot-loop the board until it is reflashed with the flash erased. Saves are short and happen about
  twice a day.
- Serial uploads are flaky on this board; the UF2 copy above always works.

## Repo map

| Path | What |
|---|---|
| `firmware/little_free_library/` | The sketch and its header-only logic (`lfl_logic.h`, `lfl_commands.h`, `lfl_link.h`, `lfl_lora.h`, ...) |
| `firmware/test/`, `firmware/run_tests.sh`, `firmware/build.sh` | Host unit tests and the compile check |
| `esphome/library-bridge.yaml` | The Home Assistant bridge |
| `docs/reference.md` | Full reference: commands, history, calibration, LoRa protocol, entities |
| `docs/build-guide.html` | Illustrated wiring and build guide |
| `docs/2026-10-2*` | Design notes and specs |
