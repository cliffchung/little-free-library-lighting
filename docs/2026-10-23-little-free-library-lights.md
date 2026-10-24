# Little Free Library Lights Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Firmware for a solar XIAO nRF52840 that glows an LED strip at dusk, brightens it when the library door opens, and is tuned over Bluetooth.

**Architecture:** All behavior lives in pure, header-only C++11 (`lfl_logic.h`, `lfl_commands.h`) with no Arduino includes, unit-tested on the Mac with the system compiler. A thin Arduino sketch (`little_free_library.ino`) reads the pins and ADC, drives the PWM, and runs the BLE UART, settings storage and watchdog. It calls into the logic once per loop.

**Tech Stack:** Arduino on the Seeed nRF52 core 1.1.13 (non-mbed, Adafruit-based), Bluefruit52Lib, InternalFileSystem (LittleFS). Host tests use plain C++11 with a tiny check macro, no framework.

**Spec:** `docs/2026-10-23-little-free-library-lights-design.md`. Read it first: behavior tables, thresholds, pin map.

## Global Constraints

- Repo: `/Users/cliffchung/workspace/esphome/little-free-library` (git, branch `main`). All paths below are relative to it.
- **C++11 only.** The target compiles with `-std=gnu++11 -fno-exceptions -fno-rtti`. No C++14 or later: constexpr functions with loops, `auto` return types, generic lambdas, `std::make_unique` and digit separators are all out. A struct with default member initializers is not an aggregate in C++11, so never brace-init `Settings{...}`. Host tests compile with `-std=c++11 -Wall -Wextra -Werror -Wdouble-promotion`.
- Use `float`, never `double`: float literals end in `f`, and use `powf`/`fabsf`. There's no heap allocation, no `String`, and no STL containers.
- All time math is `uint32_t` milliseconds compared by unsigned subtraction (`now - t >= d`), so it is correct across the 49.7-day `millis()` wrap.
- Namespace `lfl`. Constants are `kCamelCase`, types are `CamelCase`, functions and methods are `snake_case`.
- Spec values are exact: glow 20%, open 70%, glow_hours 24 (= all night), hold 20 s, dark_v 1.2 V, light_v 3.0 V; dark dwell 3 min, light dwell 5 min; fades 60 s (dusk, dawn, glow-hours end, tier change), 0.4 s (door open), 3 s (after the hold); stuck-open 10 min; saver glow 3 h; gamma 2.2; compensation design 3.5 V, knee 2.7 V; tiers enter/leave Saver 3.60/3.68, DoorOnly 3.50/3.58, Off 3.40/3.55.
- The sketch must declare every function before its first use. The verification build here has no ctags, so the IDE's auto-prototypes don't exist.
- Never add `BLEDfu` (OTA update over BLE). Anyone on the sidewalk could flash the board.

## Review Focus

1. **`millis()` wrap.** Every timer (dwell, hold, stuck, glow hours, preview, fade) must behave identically when `now` crosses 0xFFFFFFFF. Owner: Task 1, `test_timers_survive_millis_wrap`.
2. **Panel noise straddling a threshold.** Readings flickering around `dark_v` must never produce dusk; only an unbroken 3 min below counts. Owner: Task 1, `test_dark_needs_unbroken_dwell`.
3. **Battery sag during the door light.** The ~1 A door-open load drops the cell voltage. Those readings must not push the tier down. Owner: Task 1, `test_battery_ignored_while_door_bright`.
4. **Corrupt or old settings in flash.** Bad magic, version, size, CRC or out-of-range values must load defaults and never crash. Owner: Task 1, `test_decode_rejects_corruption`.
5. **Messy phone input.** CRLF endings, uppercase, extra spaces, non-numbers (`glow abc`), numbers with trailing junk (`glow 3x`) and out-of-range values must reply with an error and leave the settings untouched. Owner: Task 2, `test_rejects_messy_input`.

---

### Task 1: Behavior logic (`lfl_logic.h`) with host tests

**Files:**
- Create: `firmware/little_free_library/lfl_logic.h`
- Create: `firmware/test/check.h` (CHECK / CHECK_NEAR macros, failure counter, `int check_report()` returning the process exit code)
- Create: `firmware/test/test_logic.cpp`
- Create: `firmware/run_tests.sh`. It compiles each `firmware/test/test_*.cpp` with `c++ -std=c++11 -Wall -Wextra -Werror -Wdouble-promotion -I firmware/little_free_library` into a temp dir, runs each one, and exits nonzero on any failure. It must work from any working directory.
- Create: `.gitignore` (build outputs, `.DS_Store`)

**Interfaces — Produces (exact):**
```cpp
namespace lfl {
// time and behavior constants named per Global Constraints:
// kSecond kMinute kHour kDarkDwellMs kLightDwellMs kPanelSmoothing(=0.2f)
// kDebounceMs(=60) kStuckOpenMs kVisitClosedMs(=3000) kFadeDuskMs kFadeOpenMs
// kFadeCloseMs kSaverGlowMs kPreviewGlowMs(=10 s) kPreviewOpenMs(=5 s)
// kGamma kDesignV kKneeV kAllNight(=24)

struct Settings { uint8_t glow_pct = 20; uint8_t open_pct = 70; uint8_t glow_hours = kAllNight;
                  uint8_t hold_s = 20; float dark_v = 1.2f; float light_v = 3.0f; };
bool valid(const Settings& s);   // glow 0-100, open 1-100, hours 0-15 or 24, hold 5-120,
                                 // dark_v >= 0.1, light_v <= 9.0, light_v >= dark_v + 0.3

float perceived_to_duty(float level, float vbat);  // 0..1
uint8_t battery_percent(float vbat);               // 0..100
enum class Tier : uint8_t { Normal, Saver, DoorOnly, Off };
const char* tier_name(Tier t);                     // "normal" "saver" "door-only" "off"
enum class Edge : uint8_t { None, Dusk, Dawn };

class Fader       { public: void set_target(float level, uint32_t fade_ms, uint32_t now_ms);
                    float update(uint32_t now_ms); float level() const; float target() const; bool fading() const; };
class DarkDetector{ public: Edge update(float panel_v, uint32_t now_ms, float dark_v, float light_v);
                    bool known() const; bool dark() const; float smoothed() const; };
class DoorTracker { public: bool update(bool raw_open, uint32_t now_ms, uint32_t hold_ms); // true once per counted visit
                    bool open() const; bool stuck() const; bool wants_bright() const; };
class BatteryTiers{ public: Tier update(float vbat); Tier tier() const; bool known() const; };

float target_level(const Settings& s, bool dark, uint32_t ms_since_dusk, bool door_bright, Tier tier);

struct Visits { uint32_t today = 0; uint32_t yesterday = 0; uint32_t total = 0; };

class Controller { public:
  explicit Controller(const Settings& s);
  void set_settings(const Settings& s);  const Settings& settings() const;
  void on_panel(float panel_v, uint32_t now_ms);
  void on_battery(float vbat, uint32_t now_ms);   // ignored while the door light is wanted, except the first sample
  void on_door(bool raw_open, uint32_t now_ms);
  void start_preview(uint32_t now_ms);
  float tick(uint32_t now_ms);                    // current perceived level 0..1
  bool dark_known() const; bool dark() const; float panel_v() const; float battery_v() const; Tier tier() const;
  bool door_open() const; bool door_stuck() const; bool fading() const; float level() const;
  const Visits& visits() const; };

struct Stored { uint32_t magic; uint16_t version; uint16_t size; Settings s; uint32_t crc; };
const uint32_t kStoredMagic = 0x4C464C31u;  // "LFL1"
const uint16_t kStoredVersion = 1;
uint32_t crc32(const void* data, size_t n);   // standard reflected CRC-32 (poly 0xEDB88320)
Stored encode(const Settings& s);
bool decode(const Stored& st, Settings* out);  // false on any mismatch or !valid(); *out untouched then
}
```

**Rules the tests pin.** The spec has the full behavior table.
- `perceived_to_duty`: clamp level to 0..1; level ≤ 0 → 0. lin = level^2.2. k = (3.5 − 2.7) / max(vbat − 2.7, 0.05). Return min(1, lin·k).
- `battery_percent`: piecewise linear over (V, %) = (3.30,0) (3.40,3) (3.50,6) (3.60,12) (3.65,20) (3.70,30) (3.75,40) (3.80,50) (3.90,65) (4.00,80) (4.10,90) (4.20,100), clamped at both ends.
- `Fader`: linear from the level at `set_target` time to the target over `fade_ms`. A `fade_ms` of 0 jumps. Re-targeting mid-fade starts from the current level.
- `DarkDetector`: EMA `smoothed = smoothed + 0.2·(v − smoothed)`, seeded with the first sample. The first sample decides immediately against `(dark_v + light_v)/2` and returns `Dusk` if dark, `None` if light. After that, dark needs smoothed < dark_v continuously for ≥ 3 min. Light needs smoothed > light_v continuously for ≥ 5 min. Any sample breaking the condition restarts its timer.
- `DoorTracker`: the first call sets the state with no debounce and no visit. After that, a raw change must hold for ≥ 60 ms to be accepted. While open: `wants_bright = !stuck`, and stuck becomes true at ≥ 10 min open. On an accepted close: stuck clears and the hold runs until close + hold_ms. A visit is counted (update returns true) when the door is accepted open after being closed for ≥ 3 s. The boot state counts as "closed since the first call".
- `BatteryTiers`: the first call places directly by enter thresholds. After that it worsens straight to the worst tier whose enter threshold v is below. It improves one tier at a time, repeatedly within the same call, while v > the current tier's leave threshold.
- `target_level`: Off or !dark → 0. door_bright → open_pct/100. Glow allowed: DoorOnly → never. glow_hours 0 → never. Normal → 24 means always, else ms_since_dusk < hours·1 h. Saver → like Normal but the limit is min(configured limit, 3 h). Glow → glow_pct/100, else 0.
- `Controller`:
  - On a Dusk edge it stamps the dusk time. On a Dawn edge it sets yesterday = today, today = 0.
  - Each counted visit adds 1 to today and to total, day or night.
  - Preview overrides the target: glow for 10 s, then open for 5 s, regardless of dark or tier. It then ends.
  - The fade length is picked when the target changes. Door light coming on (or a preview step) → 0.4 s. Door light just ended → 3 s. Anything else → 60 s.

- [ ] **Step 1: Write `check.h`, `run_tests.sh` and the failing tests in `test_logic.cpp`.** Every test is a `static void test_x()` called from `main`, which returns `check_report()`. The required tests and assertions follow:
  - `test_duty_curve`: duty(0, 3.5)=0. duty(1, 3.5)=1. duty(0.2, 3.5)≈0.0290 (±0.0005). duty(0.2, 4.1)≈0.0166 (±0.0005). duty(1, 4.2)≈0.5333 (±0.001). duty(1, 3.3)=1 (clamped). duty(1.5, 3.5)=1. duty(−1, 3.5)=0.
  - `test_battery_percent`: 4.25→100, 4.20→100, 3.80→50, 3.725→35, 3.30→0, 3.0→0.
  - `test_fader_linear_and_retarget`: set_target(1, 1000, 0) → update(500)≈0.5, update(1000)=1, fading false. Then set_target(0, 1000, 1000) and set_target(1, 1000, 1250) → update(1250)≈0.75.
  - `test_dark_first_sample_decides`: a fresh detector with update(0.5) → Dusk and dark(). A fresh one with update(5.0) → None and !dark().
  - `test_dark_needs_unbroken_dwell`: start light at 5.0, then feed 0.0 every 5 s. Dusk arrives only once smoothed has stayed < 1.2 for 3 min. Feeding 9.0 once mid-dwell restarts the wait, so no Dusk at the original deadline.
  - `test_dawn_needs_five_minutes`: start dark, feed 9.0 every 5 s. No Dawn before 5 min of smoothed > 3.0; Dawn after.
  - `test_door_debounce_and_visit`: first update(false, 0). A raw open for 40 ms then a close is ignored, with no visit. An open held 60 ms is accepted, returns true once, and wants_bright. A second open 1 s after a close returns false (closed < 3 s).
  - `test_door_hold_then_release`: close at t → wants_bright until t+20 000, false at t+20 001 (hold 20 s).
  - `test_door_stuck_latch`: open for 10 min → stuck and !wants_bright. On close: !stuck, wants_bright for the hold.
  - `test_tiers_hysteresis`: 3.65 → Normal (first). 3.59 → Saver. 3.62 → Saver. 3.69 → Normal. 3.45 → DoorOnly (skips straight down). 3.39 → Off. 3.56 → DoorOnly (one step only, because 3.56 < 3.58). 4.0 → Normal.
  - `test_target_level_table`: one CHECK per row of the `target_level` rules, including Saver with hours 24 at 2 h → glow and at 3 h → 0, and Saver with hours 2 at 2.5 h → 0.
  - `test_controller_evening`: on_battery(4.0, 0), on_panel(0.5, 0) → the first tick targets glow 0.2 with a 60 s fade. A door open → 0.7 in 0.4 s. After the close plus the 20 s hold → back to 0.2 over 3 s. A visit is counted. A Dawn edge rolls today into yesterday.
  - `test_controller_preview`: in daylight, start_preview(t) → glow for 10 s, then open, then 0 after 15 s.
  - `test_battery_ignored_while_door_bright`: Normal at 3.70. Door open, then on_battery(3.30) → tier still Normal. After the hold ends, on_battery(3.30) → Off.
  - `test_timers_survive_millis_wrap`: repeat the dwell, hold and preview tests with a start time of 0xFFFFFFFF − 30 000.
  - `test_decode_rejects_corruption`: encode/decode round-trips defaults. Flipping any of magic, version, size, one setting byte (without fixing the CRC), or setting glow_pct=101 with a recomputed CRC → decode false, `*out` unchanged.
  - `test_crc32_known_vector`: crc32("123456789", 9) == 0xCBF43926.

- [ ] **Step 2: Run `firmware/run_tests.sh`.** Expected: compile failure (no `lfl_logic.h`).
- [ ] **Step 3: Implement `firmware/little_free_library/lfl_logic.h`** to the interfaces and rules above. It is header-only, so non-member functions are `inline`. It includes only `<stdint.h>`, `<stddef.h>`, `<string.h>` and `<math.h>`.
- [ ] **Step 4: Run `firmware/run_tests.sh`.** Expected: all checks pass, exit 0, no warnings.
- [ ] **Step 5: Commit** — `git add -A && git commit -m "feat: behavior logic with host tests"`

---

### Task 2: Bluetooth command handling (`lfl_commands.h`) with host tests

**Files:**
- Create: `firmware/little_free_library/lfl_commands.h`
- Create: `firmware/test/test_commands.cpp` (`run_tests.sh` already picks it up)

**Interfaces:**
- Consumes (Task 1): `Settings`, `valid`, `Tier`, `tier_name`, `Visits`, `battery_percent`, `kAllNight`.
- Produces:
```cpp
namespace lfl {
struct StatusView { bool dark_known; bool dark; float panel_v; float battery_v; Tier tier; float level;
                    bool door_open; bool door_stuck; Visits visits; float temp_c; uint32_t uptime_s; };
struct Session { bool unlocked = false; };
enum class Effect : uint8_t { None, SettingsChanged, Preview };
void format_status(const StatusView& st, const Settings& s, char* out, size_t out_n);
Effect handle_command(const char* line, const char* pin, Settings& s, Session& sess,
                      const StatusView& st, char* out, size_t out_n);
}
```

**Rules:**
- Trim surrounding whitespace, including CR/LF. Collapse runs of spaces. The verb is case-insensitive.
- Integers: all digits only. Volts: `strtof` with the whole token consumed.
- The output is always NUL-terminated and never overflows `out_n`.
- Settings change only when the result passes `valid()`. On failure, `s` is untouched.
- `status`/`s` and `help` work while locked. Every other command except `pin` replies with the locked message.

**Exact replies** (the tests compare whole strings):

| Input | Reply |
|---|---|
| `help` | `cmds: status, pin <code>, glow <0-100>, open <1-100>, hours <0-15/24>, hold <5-120>, dusk, dark <V>, light <V>, preview, defaults` |
| locked setter | `locked - send: pin <code>` |
| `pin` wrong / right | `wrong pin` / `unlocked` |
| `glow 35` | `glow 35%` |
| `glow 101` or `glow abc` | `glow must be 0-100` |
| `open 0` | `open must be 1-100` |
| `hours 24` / `hours 5` / `hours 0` | `hours all-night` / `hours 5` / `hours door-only` |
| `hours 16` | `hours must be 0-15 or 24` |
| `hold 30` / `hold 4` | `hold 30s` / `hold must be 5-120` |
| `dusk` (panel 0.84) | `dusk set: dark<0.84V light>2.34V` (light = dark + 1.5, capped at 9.0) |
| `dusk` before a panel reading | `no panel reading yet` |
| `dark 2.9` while light 3.0 | `light must be at least 0.3V above dark` |
| `dark 0.8` | `dark<0.80V` |
| `light 3.5` | `light>3.50V` |
| `preview` | `preview: 10s glow, 5s open` (Effect::Preview) |
| `defaults` | `defaults restored` |
| anything else | `? unknown command - send help` |

`format_status` writes exactly these lines, each `\n`-terminated:
```
Little Library
sky: DARK  panel 0.84V (dark<1.20 light>3.00)        <- LIGHT when !dark; "sky: ?" when !dark_known
battery: 3.90V 65% normal
lights: 20% door closed                              <- "door OPEN", or "door OPEN (stuck)"
set: glow 20% open 70% hours all-night hold 20s
visits: today 3, yesterday 7, total 41
temp 9C, up 3d04h12m
```
Percentages round to the nearest integer. Volts have 2 decimals. Temperature is a rounded integer.

- [ ] **Step 1: Write the failing tests** in `test_commands.cpp`:
  - `test_help_and_unknown`: the exact help reply, the unknown reply, and `Effect::None` for both.
  - `test_locked_until_pin`: `glow 35` before the pin → locked reply, settings unchanged. `pin 0000` → `wrong pin`. `pin 2468` → `unlocked`, and `glow 35` → `glow 35%` with `Effect::SettingsChanged` and s.glow_pct==35.
  - `test_each_setter`: every row of the reply table, as its own CHECK.
  - `test_rejects_messy_input`: `"  GLOW   40 \r\n"` → `glow 40%`. `glow 3x`, `glow -1`, `glow` and `light abc` → each one's error reply, settings unchanged.
  - `test_dusk_calibrates`: panel 0.84 → the exact reply, dark_v 0.84, light_v 2.34. Panel 8.0 → light_v capped at 9.0.
  - `test_status_format`: the full status string for the example values above.
  - `test_output_never_overflows`: `format_status` into an 8-byte buffer → strlen 7, and the canary byte after the buffer is untouched.
- [ ] **Step 2: Run `firmware/run_tests.sh`.** Expected: `test_commands` fails to compile.
- [ ] **Step 3: Implement `lfl_commands.h`** as header-only (`inline`), using `snprintf` and `<ctype.h>`/`<stdlib.h>`. There's no dynamic memory.
- [ ] **Step 4: Run `firmware/run_tests.sh`.** Expected: both test binaries pass.
- [ ] **Step 5: Commit** — `git commit -am "feat: BLE command handling"` (add the new files first).

---

### Task 3: Arduino sketch, build script, README

**Files:**
- Create: `firmware/little_free_library/little_free_library.ino`
- Create: `firmware/build.sh`. It runs `run_tests.sh`, then `"$ARDUINO_CLI" ${ARDUINO_CLI_CONFIG:+--config-file "$ARDUINO_CLI_CONFIG"} compile --fqbn Seeeduino:nrf52:xiaonRF52840 --warnings all firmware/little_free_library`. `ARDUINO_CLI` defaults to `/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli`.
- Create: `README.md`

**Interfaces — Consumes:** `Controller`, `perceived_to_duty`, `encode`/`decode`/`Stored`, `StatusView`, `Session`, `Effect`, `handle_command`, `battery_percent`.

**Pinned facts (verified against the installed core):**
- Pins: `D0` panel ADC, `D1` door input (`INPUT`, external 100k pull-up; HIGH = open), `D2` PWM.
- `PIN_VBAT` (32) reads the battery through the onboard divider. **Set `VBAT_ENABLE` (14) as OUTPUT LOW in `setup()` and never set it HIGH.** The variant's `initVariant()` sets it HIGH, which exposes the ADC pin to the raw battery.
- ADC: `analogReference(AR_INTERNAL_3_0)`, `analogReadResolution(12)`, `analogOversampling(8)`, `analogSampleTime(40)`. Volts = raw / 4095 × 3.0 × ratio. Panel ratio = (1000 + 470) / 470. VBAT ratio = 1510 / 510. Both are named constants with a "calibrate against a multimeter" comment.
- PWM: own `HwPWM0` with a 4-char token (`takeOwnership`), `setResolution(12)` (16 MHz / 4096 ≈ 3.9 kHz, flicker-free), `addPin(D2)`. Counts = lroundf(duty × 4095). Counts == 0 → `HwPWM0.stop()`. Otherwise `HwPWM0.writePin(D2, counts)`, which restarts it.
- BLE:
  - Call `Bluefruit.autoConnLed(false)` **before** `Bluefruit.begin()`. The blue LED wastes power and attracts attention.
  - Then `setTxPower(4)`, `setName("Little Library")` and a `BLEUart` service.
  - Advertise with flags, tx power, the UART service, and the name in the scan response. Use `restartOnDisconnect(true)`, `setInterval(32, 2056)`, `setFastTimeout(30)`, `start(0)`.
  - The connect and disconnect callbacks reset `Session` to locked.
  - Lines are ≤ 63 chars. Longer lines are discarded with the reply `line too long`. `\r` or `\n` ends a line.
- `const char kSettingsPin[] = "2468";` goes at the top, with the comment `// CHANGE before flashing: needed to change settings over Bluetooth`.
- Settings: `InternalFS.begin()`. Load `/lfl.cfg` into a `Stored`, falling back to defaults when it's missing or bad. On `Effect::SettingsChanged`: `InternalFS.remove`, then write the whole `Stored`, then `controller.set_settings`.
- Watchdog: 8 s, keeps running in sleep, paused under the debugger. Set `NRF_WDT->CONFIG`, `CRV = 8 * 32768`, `RREN` for RR0, `TASKS_START`. Feed `RR[0] = WDT_RR_RR_Reload` every loop.
- Loop:
  - `now = millis()`, then `controller.on_door(digitalRead(D1) == HIGH, now)`.
  - Panel every 5 s (and once in `setup`), battery every 30 s (and once in `setup`, before the first tick).
  - Service the UART, then `tick()` → duty → PWM.
  - `delay(controller.fading() ? 20 : 50)`.
- `#define LFL_DEBUG 0`. Serial is used only inside `#if LFL_DEBUG`.
- StatusView: `temp_c = readCPUTemperature()`, uptime from `millis()` with a wrap counter.

- [ ] **Step 1: Write the sketch and `build.sh`.**
- [ ] **Step 2: Compile.** Run `ARDUINO_CLI_CONFIG=/private/tmp/claude-501/-Users-cliffchung-workspace-esphome/918b292e-bddd-455d-90ce-f160f714f9fd/scratchpad/arduino/arduino-cli.yaml firmware/build.sh`. Expected: tests pass, then `Sketch uses …`, and exit 0. **Zero warnings whose path is in `firmware/little_free_library/`**. The newlib `_close is not implemented` linker warnings come from the libc and are expected. (That config points at a scratch core with a native arm64 GCC 13 and a stubbed ctags. The user's IDE will use the stock toolchain under Rosetta.)
- [ ] **Step 3: Write `README.md`.** It covers:
  - What the project is, plus a link line for the build guide (placeholder `BUILD_GUIDE_URL`, filled in later).
  - The pin map table from the spec.
  - Flashing from the Arduino IDE:
    - Add the board URL `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`.
    - Install **Seeed nRF52 Boards** 1.1.13, *not* the "mbed-enabled" one, and pick **Seeed XIAO nRF52840**.
    - On Apple Silicon, run `softwareupdate --install-rosetta --agree-to-license` first, because the core's compiler is Intel-only.
    - Change `kSettingsPin`.
    - Unplug the battery when USB is connected.
  - The phone: Bluefruit Connect → "Little Library" → UART, plus the command table from Task 2.
  - On-site calibration: send `dusk` at the moment you like.
  - The battery tiers.
  - `firmware/build.sh` for developers.
- [ ] **Step 4: Commit** — `git add -A && git commit -m "feat: XIAO sketch, build script, README"`

---

The build guide page (wiring and placement diagrams, parts list, waterproofing) is produced by the orchestrator as an Artifact in parallel with these tasks. It is not part of this plan's code.
