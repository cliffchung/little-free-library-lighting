// Little Free Library lights: Seeed XIAO nRF52840, Seeed nRF52 core 1.1.13 (non-mbed), with the
// Wio-SX1262 LoRa board (RadioLib 7.7.1). All decisions live in lfl_logic.h / lfl_commands.h /
// lfl_link.h (host-tested). This file only does pins, ADC, PWM, BLE, the LoRa radio, flash
// storage (settings, history, visit times), the watchdog and timing.
#include <bluefruit.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include <SPI.h>
#include <RadioLib.h>
#include "lfl_logic.h"
#include "lfl_commands.h"
#include "lfl_link.h"
#include "lfl_visfile.h"

using namespace Adafruit_LittleFS_Namespace;

#define LFL_DEBUG 0

// The PIN and the LoRa key live in lfl_secrets.h, beside this sketch and git-ignored: copy
// lfl_secrets.example.h to it and set your own. Without it the sketch builds with the example's
// PIN and its LoRa key, which is public (it is in this repo), and says so with a warning.
#if __has_include("lfl_secrets.h")
#include "lfl_secrets.h"
#else
#warning "lfl_secrets.h is missing: building with the example PIN and the public example LoRa key"
#include "lfl_secrets.example.h"
#endif
static_assert(lfl::pin_is_valid(kSettingsPin),
              "kSettingsPin must be 4-20 printable characters with no spaces");
// The Bluetooth name. It rides in the scan response, so 29 characters is the most that fits.
constexpr char kBleName[] = "Little Free Pokemon Center";
static_assert(sizeof(kBleName) - 1 <= 29, "kBleName must fit the 31-byte scan response");

// Pins (XIAO labels).
const uint8_t kPanelPin = D0;  // panel via 1M / 500k divider (two 1M in parallel)
const uint8_t kDoorPin = D6;   // external 100k pull-up to 3V3; HIGH = contact open
const uint8_t kPwmPin = D7;    // MOSFET module SIG
// The Wio-SX1262, on the XIAO's default SPI (D8 SCK, D9 MISO, D10 MOSI).
const uint8_t kLoraDio1Pin = D1;
const uint8_t kLoraRstPin = D2;
const uint8_t kLoraBusyPin = D3;
const uint8_t kLoraNssPin = D4;
const uint8_t kLoraRxEnPin = D5;  // RF_SW: high to receive (DIO2 switches transmit)

// LoRa settings, the same in the bridge (esphome/library-bridge.yaml).
const float kLoraMhz = 903.9f;    // clear of the 915.9 MHz pergola remote
const float kLoraKhz = 125.0f;
const uint8_t kLoraSf = 9;
const uint8_t kLoraCr = 5;        // 4/5
const uint8_t kLoraSync = 0x12;   // private: ESPHome's [0x14, 0x24]
const int8_t kLoraDbm = 14;
const uint16_t kLoraPreamble = 8;
const float kLoraTcxoV = 1.8f;    // the board's TCXO, powered from DIO3

// Divider ratios. Calibrate against a multimeter if readings are off.
const float kPanelRatio = (1000.0f + 500.0f) / 500.0f;  // 3.0: the ADC's 3.0 V is 9.0 V at the panel
const float kVbatRatio = 1510.0f / 510.0f;

const uint32_t kPanelEveryMs = 5000;
const uint32_t kBatteryEveryMs = 30000;
const uint32_t kAdvCheckEveryMs = 5000;
const size_t kLineMax = 63;
const char kCfgPath[] = "/lfl.cfg";
const char kLogPath[] = "/lfl.log";
const uint32_t kPwmToken = ((uint32_t)'L' << 24) | ((uint32_t)'F' << 16) | ((uint32_t)'L' << 8) | 'P';  // "LFLP"
const uint16_t kPwmMax = 4095;

BLEUart bleuart;
lfl::Settings g_settings;
lfl::Controller g_controller(g_settings);
lfl::Session g_session;
lfl::PinGuard g_pin_guard;  // survives reconnects
lfl::TickClock g_clock;

// Set by the BLE callbacks (another task), applied in loop().
volatile bool g_session_reset = false;
volatile uint16_t g_conn = BLE_CONN_HANDLE_INVALID;

char g_line[kLineMax + 1];
size_t g_line_len = 0;
bool g_line_overflow = false;

// One outgoing reply at a time, sent a notify chunk per loop (never blocks the loop).
char g_reply[lfl::kReplyMax + 2];
size_t g_reply_len = 0;
size_t g_reply_pos = 0;
bool g_disconnect_after_reply = false;
bool g_update_pending = false;  // `update now`: restart into Bluetooth DFU once it is safe

lfl::HistoryStored g_log_file;  // ~3 KB, too big for the loop task's stack

bool g_fs_ok = false;
// Flash writes wait for service_flash(): no connection, advertising stopped.
bool g_settings_dirty = false;
bool g_history_dirty = false;
bool g_times_dirty = false;  // the unsaved visit times are due to be written to /lfl.vis

// InternalFS as lfl_visfile.h wants it.
struct InternalFsAdapter {
  typedef Adafruit_LittleFS_Namespace::File File;
  File open_read(const char* path) { return InternalFS.open(path, FILE_O_READ); }
  File open_write(const char* path) { return InternalFS.open(path, FILE_O_WRITE); }
  bool exists(const char* path) { return InternalFS.exists(path); }
  bool remove(const char* path) { return InternalFS.remove(path); }
  bool rename(const char* from, const char* to) { return InternalFS.rename(from, to); }
};
InternalFsAdapter g_fs;
// /lfl.vis, and the timed visits newest first for `visits` and `when`. Touch the file only
// while g_fs_ok.
lfl::VisitFile<InternalFsAdapter> g_vis(g_fs, g_controller.visit_book());
uint8_t g_save_failures = 0;   // failed saves in a row; sets the retry backoff
uint32_t g_save_failed_ms = 0;
uint32_t g_save_held_ms = 0;    // follows now while no save is held up by a connection
uint32_t g_reset_reason = 0;
uint32_t g_now = 0;
uint32_t g_connected_ms = 0;
uint32_t g_last_rx_ms = 0;

uint64_t g_ticks64 = 0;
uint32_t g_last_panel_ms = 0;
uint32_t g_last_battery_ms = 0;
uint32_t g_last_adv_check_ms = 0;
uint16_t g_last_counts = 0;

uint32_t update_now();
void start_watchdog();
void feed_watchdog();
float read_volts(uint8_t pin, float ratio);
void read_panel(uint32_t now);
void read_battery(uint32_t now);
void load_settings();
bool save_settings();
void load_history(uint32_t now);
bool save_history();
bool save_times();
bool flash_dirty();
void service_flash(uint32_t now);
bool save_held_up(bool connected, uint32_t now);
void check_advertising(uint32_t now);
void write_pwm(float level);
void start_ble();
void connect_cb(uint16_t conn_handle);
void ble_event_cb(ble_evt_t* evt);
void disconnect_cb(uint16_t conn_handle, uint8_t reason);
void apply_session_reset();
void service_uart(uint32_t now);
void send_reply_chunk();
void queue_reply(const char* text);
void process_line(const char* line, uint32_t now);
lfl::StatusView make_status();
bool radio_hung_at_reset();
void start_lora();
bool radio_answers();
void radio_give_up(bool radiolib_started);
void save_pending(uint32_t now);
void service_update(uint32_t now);
void park_lora_pins();
uint32_t random_boot_id();
void lora_isr();
void service_lora(uint32_t now);
lfl::RadioCmd lora_interrupt(const lfl::LightState& st, uint32_t now);
void run_lora(lfl::RadioCmd cmd, uint32_t now);
lfl::LightState make_light_state();

// RadioLib's Arduino HAL with two changes. millis() comes from the tick count, since the core's
// millis() wraps at 4,194,304,000 ms and would trip RadioLib's timeouts once every 48.5 days.
// delay() feeds the watchdog: RadioLib only delays inside loops it bounds (findChip's 10 tries,
// reset()'s 1 s), and its search can outlast 8 s. yield() does not: RadioLib also spins on BUSY
// with yield() and no timeout at all (after SetTx in launchMode(), and after the calibration in
// begin()), so a radio that latches BUSY high, or a loose D3 contact, would hang loop() for good.
// There the watchdog must fire; g_radio_busy tells the next boot to leave LoRa off.
class LoraHal : public ArduinoHal {
 public:
  RadioLibTime_t millis() override { return update_now(); }
  void delay(RadioLibTime_t ms) override {
    feed_watchdog();
    ::delay(ms);
    feed_watchdog();
  }
};

// {kRadioBusyMagic, ~kRadioBusyMagic} while a radio call runs, in RAM that a watchdog reset
// leaves alone. Not GPREGRET2: the nRF52840's retained registers are cleared by a watchdog reset
// (product spec, reset behavior table); only RESETREAS and RAM come through. This orphan .noinit
// section lands after .bss (startup code clears .bss only, and the heap starts after it), above
// the RAM that Seeed's bootloader 0.6.2 initializes on every boot (0x20008000-0x2000CE28).
const uint32_t kRadioBusyMagic = 0x4C464C52u;  // "LFLR"
// GCC 9 (this core's compiler) ignores __attribute__((noinit)), which put the flag in .bss, cleared
// on every boot. The section is named explicitly and marked NOBITS: the trailing "@" starts an ARM
// assembler comment, hiding the flags GCC appends, so the section is neither loaded nor zeroed.
__attribute__((section(".noinit,\"aw\",%nobits@"))) volatile uint32_t g_radio_busy[2];
bool g_radio_hung = false;  // the watchdog reset the board during a radio call: LoRa off

// Marks a radio call in flight for as long as it lives (radio_hung_at_reset() reads it).
struct RadioBusy {
  RadioBusy() {
    g_radio_busy[0] = kRadioBusyMagic;
    g_radio_busy[1] = ~kRadioBusyMagic;
  }
  ~RadioBusy() {
    g_radio_busy[0] = 0;
    g_radio_busy[1] = 0;
  }
};
LoraHal g_lora_hal;
Module g_lora_mod(&g_lora_hal, kLoraNssPin, kLoraDio1Pin, kLoraRstPin, kLoraBusyPin);
SX1262 g_radio(&g_lora_mod);
lfl::LoraLink g_link;
volatile bool g_lora_irq = false;  // set by the DIO1 interrupt, serviced in loop()
uint8_t g_lora_rx[lfl::kUplinkLen];
// DIO1 rises on TX done, and in a receive on a packet, the timeout, or a CRC or header error.
const RadioLibIrqFlags_t kLoraRxIrqs =
    (1UL << RADIOLIB_IRQ_RX_DONE) | (1UL << RADIOLIB_IRQ_TIMEOUT) |
    (1UL << RADIOLIB_IRQ_CRC_ERR) | (1UL << RADIOLIB_IRQ_HEADER_ERR);

static_assert(lfl::kResetPinReset == POWER_RESETREAS_RESETPIN_Msk, "RESETREAS bit");
static_assert(lfl::kResetDog == POWER_RESETREAS_DOG_Msk, "RESETREAS bit");
static_assert(lfl::kResetSoftware == POWER_RESETREAS_SREQ_Msk, "RESETREAS bit");
static_assert(lfl::kLoraNoChip == RADIOLIB_ERR_CHIP_NOT_FOUND, "RadioLib status code");
static_assert(lfl::kLoraTxTimeout == RADIOLIB_ERR_TX_TIMEOUT, "RadioLib status code");
static_assert(lfl::kLoraRxTimeout == RADIOLIB_ERR_RX_TIMEOUT, "RadioLib status code");

void setup() {
  // The core's init() has already read NRF_POWER->RESETREAS and cleared it before setup().
  g_reset_reason = readResetReason();
  g_radio_hung = radio_hung_at_reset();  // before anything else touches g_radio_busy
#if LFL_DEBUG
  Serial.begin(115200);
#endif
  // The variant's initVariant() drives VBAT_ENABLE HIGH, which would expose the ADC pin to
  // the raw battery. Hold it LOW for good and never set it HIGH.
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);

#if defined(TARGET_SEEED_XIAO_NRF52840_SENSE)
  // The Sense's IMU and microphone are powered straight from these GPIOs, which initVariant()
  // leaves floating. Drive them LOW so both stay fully off.
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
  pinMode(PIN_PDM_PWR, OUTPUT);
  digitalWrite(PIN_PDM_PWR, LOW);
#endif

  start_watchdog();  // first, so a hang in InternalFS/Bluefruit init also reboots

  pinMode(kDoorPin, INPUT);

  analogCalibrateOffset();  // once, before the first ADC read
  analogReference(AR_INTERNAL_3_0);
  analogReadResolution(12);
  analogOversampling(8);
  analogSampleTime(40);

  HwPWM0.takeOwnership(kPwmToken);
  HwPWM0.setResolution(12);  // 16 MHz / 4096 = ~3.9 kHz, flicker-free
  HwPWM0.addPin(kPwmPin);

  g_fs_ok = InternalFS.begin();
  if (g_fs_ok) load_settings();
  g_controller.set_settings(g_settings);
  if (g_fs_ok) load_history(update_now());
  if (g_fs_ok) g_vis.load();

  start_ble();
  start_lora();  // after Bluefruit: the boot id comes from the SoftDevice's RNG

  uint32_t now = update_now();
  g_controller.on_door(digitalRead(kDoorPin) == HIGH, now);
  read_panel(now);
  read_battery(now);
}

void loop() {
  feed_watchdog();
  uint32_t now = update_now();

  g_controller.on_door(digitalRead(kDoorPin) == HIGH, now);
  if (now - g_last_panel_ms >= kPanelEveryMs) read_panel(now);
  // Not during a LoRa exchange: the radio's current would sag the reading.
  if (now - g_last_battery_ms >= kBatteryEveryMs && !g_link.busy()) read_battery(now);

  service_uart(now);
  if (g_controller.take_history_save()) g_history_dirty = true;  // dawn, or `history clear`
  if (g_controller.take_times_save()) g_times_dirty = true;      // dawn, or the buffer 3/4 full
  if (g_controller.take_times_clear()) g_vis.begin_clear();      // reads as empty at once
  service_lora(now);
  service_flash(now);
  service_update(now);
  if (now - g_last_adv_check_ms >= kAdvCheckEveryMs) check_advertising(now);

  write_pwm(g_controller.tick(now));
  // Short sleeps during a LoRa exchange, so the ack window opens within ~2 ms of TX done.
  delay(g_link.busy() ? 2 : (g_controller.fading() ? 20 : 50));
}

// millis() on this core wraps at 4,194,304,000 ms, not 2^32, so build "now" from the raw
// 1024 Hz tick count instead and never call millis().
uint32_t update_now() {
  g_ticks64 = g_clock.extend(xTaskGetTickCount());
  g_now = lfl::ms_from_ticks(g_ticks64);
  return g_now;
}

void start_watchdog() {
  // 8 s, keeps counting in sleep, pauses under the debugger.
  NRF_WDT->CONFIG = (WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos) |
                    (WDT_CONFIG_HALT_Pause << WDT_CONFIG_HALT_Pos);
  NRF_WDT->CRV = 8UL * 32768UL;
  NRF_WDT->RREN = WDT_RREN_RR0_Enabled << WDT_RREN_RR0_Pos;
  NRF_WDT->TASKS_START = 1;
}

void feed_watchdog() { NRF_WDT->RR[0] = WDT_RR_RR_Reload; }

float read_volts(uint8_t pin, float ratio) {
  return ((float)analogRead(pin) / 4095.0f) * 3.0f * ratio;
}

void read_panel(uint32_t now) {
  g_last_panel_ms = now;
  g_controller.on_panel(read_volts(kPanelPin, kPanelRatio), now);
}

void read_battery(uint32_t now) {
  g_last_battery_ms = now;
  g_controller.on_battery(read_volts(PIN_VBAT, kVbatRatio), now);
}

void load_settings() {
  lfl::Settings loaded;
  lfl::Stored st;
  if (lfl::read_whole_file(g_fs, kCfgPath, &st, sizeof(st)) && lfl::decode(st, &loaded)) {
    g_settings = loaded;
  } else {
    g_settings = lfl::Settings();
  }
}

// Writes, then reads back and decodes; a mismatch counts as a failed save.
bool save_settings() {
  if (!g_fs_ok) return false;
  lfl::Stored st = lfl::encode(g_settings);
  if (!lfl::write_whole_file(g_fs, kCfgPath, &st, sizeof(st))) return false;
  lfl::Stored back;
  lfl::Settings check;
  return lfl::read_whole_file(g_fs, kCfgPath, &back, sizeof(back)) &&
         memcmp(&back, &st, sizeof(st)) == 0 &&
         lfl::decode(back, &check);
}

// A missing or bad file leaves the fresh, empty history. A good one counts as a restart.
void load_history(uint32_t now) {
  if (lfl::read_whole_file(g_fs, kLogPath, &g_log_file, sizeof(g_log_file)) &&
      lfl::history_valid(g_log_file)) {
    g_controller.restore_history(g_log_file.log, now);
  }
}

bool save_history() {
  if (!g_fs_ok) return false;
  lfl::encode_history(g_controller.history().log(), &g_log_file);
  uint32_t crc = g_log_file.crc;
  if (!lfl::write_whole_file(g_fs, kLogPath, &g_log_file, sizeof(g_log_file))) return false;
  // Read back into the same buffer: a valid file with the same CRC holds the same bytes.
  return lfl::read_whole_file(g_fs, kLogPath, &g_log_file, sizeof(g_log_file)) &&
         lfl::history_valid(g_log_file) && g_log_file.crc == crc;
}

// The unsaved visit times, appended to /lfl.vis and read back; only then do they leave RAM.
bool save_times() {
  uint32_t saved = 0;
  if (!g_fs_ok || !g_vis.save(&saved)) return false;
  g_controller.mark_times_saved(saved);
  return true;
}

bool flash_dirty() {
  return g_settings_dirty || g_history_dirty || g_times_dirty || g_vis.clear_pending();
}

// Pending saves run only with no connection and with advertising stopped: the core's
// flash_nrf5x_event_cb releases its semaphore on NRF_EVT_FLASH_OPERATION_ERROR as well, so a
// SoftDevice flash operation that fails under radio load would look like it succeeded. Settings
// changed from the phone are therefore written after it disconnects: an idle connection ends after
// 3 minutes, and a busy one is dropped once a save has waited 10 (see service_uart). A failed save
// stays pending and is retried after 10 minutes, then 20, 40 ... up to once a day.
// A save also waits for any LoRa exchange to end: it can hold the loop for a few hundred ms of
// page erases, and the ack window must open right after TX done.
void service_flash(uint32_t now) {
  if (g_link.busy()) return;
  if (!lfl::flash_save_due(flash_dirty(), Bluefruit.connected() > 0, g_save_failures, now,
                           g_save_failed_ms)) {
    return;
  }
  Bluefruit.Advertising.stop();
  delay(20);  // let the BLE task deliver a connection that raced the stop
  if (Bluefruit.connected() > 0) return;  // advertising restarts itself after it ends
  save_pending(now);
  Bluefruit.Advertising.start(0);  // same interval and fast timeout as start_ble() set
}

// Writes whatever is waiting. Only with no connection and advertising stopped (see above).
void save_pending(uint32_t now) {
  bool ok = true;
  if (g_settings_dirty) {
    if (save_settings()) g_settings_dirty = false;
    else ok = false;
  }
  if (g_history_dirty) {
    if (save_history()) g_history_dirty = false;
    else ok = false;
  }
  if (g_vis.clear_pending() && (!g_fs_ok || !g_vis.finish_clear())) ok = false;
  if (g_times_dirty && !g_vis.clear_pending()) {  // never append while a clear is pending
    if (save_times()) g_times_dirty = false;
    else ok = false;
  }
  if (ok) g_save_failures = 0;
  else if (g_save_failures < 255) ++g_save_failures;
  g_save_failed_ms = now;
}

// `update now`: once the reply is out, the phone has gone and no LoRa exchange is running, save
// anything pending, turn the strip off, put the radio to sleep, and restart into the bootloader's
// Bluetooth DFU mode (it advertises as AdaDFU). The 8 s watchdog keeps running there; the
// bootloader feeds it, as it does during a USB upload. Power-cycling the board leaves DFU mode.
void service_update(uint32_t now) {
  if (!g_update_pending || g_reply_pos < g_reply_len || g_link.busy()) return;
  if (Bluefruit.connected() > 0) return;  // service_uart disconnects once the reply is out
  Bluefruit.Advertising.stop();
  delay(20);  // let the BLE task deliver a connection that raced the stop
  if (Bluefruit.connected() > 0) return;
  if (flash_dirty()) save_pending(now);
  HwPWM0.stop();
  pinMode(kPwmPin, OUTPUT);
  digitalWrite(kPwmPin, LOW);
  if (g_link.on()) radio_give_up(true);
  feed_watchdog();
  // Through the SoftDevice, which owns the POWER peripheral while it runs.
  sd_power_gpregret_clr(0, 0xFF);
  sd_power_gpregret_set(0, 0xA8);  // the bootloader's "OTA DFU" magic (the core's enterOTADfu)
  NVIC_SystemReset();
}

// True while a save is due and only the connection stops it. Otherwise g_save_held_ms follows
// now, so now - g_save_held_ms is how long a save has been held up.
bool save_held_up(bool connected, uint32_t now) {
  bool held = connected &&
              lfl::flash_save_due(flash_dirty(), false, g_save_failures, now, g_save_failed_ms);
  if (!held) g_save_held_ms = now;
  return held;
}

// Advertising can stay off if the restart after a save failed; bring it back.
void check_advertising(uint32_t now) {
  g_last_adv_check_ms = now;
  if (Bluefruit.connected() == 0 && !Bluefruit.Advertising.isRunning()) {
    Bluefruit.Advertising.start(0);
  }
}

void write_pwm(float level) {
  float duty = lfl::perceived_to_duty(level, g_controller.battery_v());
  uint16_t counts = (uint16_t)lroundf(duty * (float)kPwmMax);
  if (counts == g_last_counts) return;
  g_last_counts = counts;
  if (counts == 0) {
    HwPWM0.stop();  // lets the high-speed clock sleep
  } else {
    HwPWM0.writePin(kPwmPin, counts);  // also (re)starts the sequence
  }
}

void start_ble() {
  Bluefruit.autoConnLed(false);  // must precede begin(); the blue LED wastes power
  Bluefruit.begin();
  Bluefruit.setTxPower(4);
  Bluefruit.setName(kBleName);
  // setName() leaves the GAP Device Name writable by any peer; make it read-only.
  ble_gap_conn_sec_mode_t name_mode;
  BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&name_mode);
  sd_ble_gap_device_name_set(&name_mode, (const uint8_t*)kBleName, sizeof(kBleName) - 1);
  Bluefruit.setEventCallback(ble_event_cb);
  Bluefruit.Periph.setConnectCallback(connect_cb);
  Bluefruit.Periph.setDisconnectCallback(disconnect_cb);
  bleuart.begin();

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(bleuart);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(32, 2056);  // 0.625 ms units: 20 ms fast, ~1.3 s slow
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);
}

// Refuse pairing: bonds would write to the same flash pages as /lfl.cfg without any PIN.
// Bluefruit's own handler runs first (it only replies with its parameters); no keys have been
// exchanged yet when we drop the link here.
void ble_event_cb(ble_evt_t* evt) {
  if (evt->header.evt_id == BLE_GAP_EVT_SEC_PARAMS_REQUEST) {
    sd_ble_gap_disconnect(evt->evt.gap_evt.conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
  }
}

void connect_cb(uint16_t conn_handle) {
  g_conn = conn_handle;
  g_session_reset = true;
}

void disconnect_cb(uint16_t conn_handle, uint8_t reason) {
  (void)conn_handle;
  (void)reason;
  g_conn = BLE_CONN_HANDLE_INVALID;
  g_session_reset = true;
}

// New or lost connection: forget everything the previous one left behind.
void apply_session_reset() {
  g_session_reset = false;
  bleuart.flush();
  g_session = lfl::Session();
  g_line_len = 0;
  g_line_overflow = false;
  g_reply_len = 0;
  g_reply_pos = 0;
  g_disconnect_after_reply = false;
  g_connected_ms = g_now;
  g_last_rx_ms = g_now;
}

// At most one complete line per loop, and one notify chunk per loop.
void service_uart(uint32_t now) {
  if (g_session_reset) apply_session_reset();
  uint16_t live = g_conn;
  if (live != BLE_CONN_HANDLE_INVALID &&
      lfl::idle_disconnect(now, g_connected_ms, g_last_rx_ms, bleuart.notifyEnabled())) {
    g_last_rx_ms = now;  // do not re-issue every loop while the disconnect completes
    g_connected_ms = now;
    Bluefruit.disconnect(live);
    return;
  }
  bool held = save_held_up(live != BLE_CONN_HANDLE_INVALID, now);
  if (lfl::save_wait_disconnect(held, now, g_save_held_ms, g_reply_pos < g_reply_len)) {
    g_save_held_ms = now;  // do not re-issue every loop while the disconnect completes
    Bluefruit.disconnect(live);
    return;
  }
  if (g_reply_pos < g_reply_len) {  // still sending: take no new line
    send_reply_chunk();
    return;
  }
  if (g_disconnect_after_reply) {
    g_disconnect_after_reply = false;
    uint16_t conn = g_conn;
    if (conn != BLE_CONN_HANDLE_INVALID) Bluefruit.disconnect(conn);
    return;
  }
  while (bleuart.available()) {
    if (g_session_reset) {
      apply_session_reset();
      return;
    }
    int c = bleuart.read();
    if (c < 0) break;
    g_last_rx_ms = now;
    if (c == '\r' || c == '\n') {
      bool had_line = false;
      if (g_line_overflow) {
        queue_reply("line too long");
        had_line = true;
      } else if (g_line_len > 0) {
        g_line[g_line_len] = '\0';
        process_line(g_line, now);
        had_line = true;
      }
      g_line_len = 0;
      g_line_overflow = false;
      if (had_line) return;
    } else if (g_line_len < kLineMax) {
      g_line[g_line_len++] = (char)c;
    } else {
      g_line_overflow = true;
    }
  }
}

void process_line(const char* line, uint32_t now) {
  static char reply[lfl::kReplyMax];
  uint32_t clock_std_s = 0;
  lfl::Effect fx = lfl::handle_line(line, kSettingsPin, g_settings, g_session, g_pin_guard, now,
                                    make_status(), reply, sizeof(reply), &clock_std_s);
  if (fx == lfl::Effect::SettingsChanged) {
    g_controller.set_settings(g_settings);
    g_settings_dirty = true;  // written once the phone disconnects (service_flash)
  } else if (fx == lfl::Effect::Preview) {
    g_controller.start_preview(now);
  } else if (fx == lfl::Effect::ClearHistory) {
    g_controller.clear_history(now);  // saved with the next quiet moment, like settings
  } else if (fx == lfl::Effect::SetClock) {
    g_controller.set_clock(clock_std_s);  // in RAM only: a restart loses it
    g_link.clock_set_by_phone();          // the next LoRa ack may correct it
  } else if (fx == lfl::Effect::LoraSend) {
    g_link.request_send(now);
  } else if (fx == lfl::Effect::EnterUpdate) {
    g_update_pending = true;  // service_update restarts once the reply is out
    g_disconnect_after_reply = true;
  }
  queue_reply(reply);
  if (lfl::should_disconnect(g_session)) g_disconnect_after_reply = true;
}

void queue_reply(const char* text) {
  size_t len = strlen(text);
  if (len > sizeof(g_reply) - 2) len = sizeof(g_reply) - 2;
  memcpy(g_reply, text, len);
  g_reply[len++] = '\n';
  g_reply_len = len;
  g_reply_pos = 0;
}

void send_reply_chunk() {
  uint16_t conn = g_conn;
  if (conn == BLE_CONN_HANDLE_INVALID || !bleuart.notifyEnabled()) return;
  BLEConnection* c = Bluefruit.Connection(conn);
  if (c == NULL) return;
  size_t room = c->getMtu() > 3 ? (size_t)c->getMtu() - 3 : 20;
  if (room > 20) room = 20;
  size_t n = lfl::reply_chunk_len(g_reply + g_reply_pos, g_reply_len - g_reply_pos, room);
  size_t sent = bleuart.write((const uint8_t*)g_reply + g_reply_pos, n);
  g_reply_pos += sent;  // 0 means the stack was busy: retry the same chunk next loop
}

lfl::StatusView make_status() {
  lfl::StatusView st;
  st.dark_known = g_controller.dark_known();
  st.dark = g_controller.dark();
  st.panel_v = g_controller.panel_v();
  st.battery_v = g_controller.battery_v();
  st.tier = g_controller.tier();
  st.level = g_controller.level();
  st.energy = &g_controller.energy();
  st.door_open = g_controller.door_open();
  st.door_stuck = g_controller.door_stuck();
  st.door_pin_high = g_controller.door_pin_high();
  st.visits = g_controller.visits();
  st.temp_c = readCPUTemperature();
  st.uptime_s = lfl::uptime_s_from_ticks(g_ticks64);
  st.reset_reason = g_reset_reason;
  st.settings_unsaved = g_settings_dirty;
  st.history_unsaved = g_history_dirty;
  st.save_failed = g_save_failures > 0;
  st.history = &g_controller.history();
  st.visits_src = &g_vis;
  st.clock_set = g_controller.clock_set();
  st.clock_std_s = g_controller.clock_std_s();
  st.untimed = g_controller.untimed();
  st.times_unsaved = g_times_dirty || g_vis.clear_pending();
  st.lora = g_link.view();
  return st;
}

// Reads and clears g_radio_busy. True when the watchdog reset the board while it was set.
bool radio_hung_at_reset() {
  bool busy = g_radio_busy[0] == kRadioBusyMagic && g_radio_busy[1] == ~kRadioBusyMagic;
  g_radio_busy[0] = 0;
  g_radio_busy[1] = 0;
  return busy && (g_reset_reason & POWER_RESETREAS_DOG_Msk) != 0;
}

// The radio, once at boot, then straight to sleep. A board that does not answer, a failed
// begin(), or a radio that hung the last boot leaves LoRa off for this boot: the chip is put to
// sleep (radio_give_up) and nothing touches SPI or the radio's pins again.
void start_lora() {
  if (g_radio_hung) {
    radio_give_up(false);
    g_link.start(false, lfl::kLoraHung, random_boot_id(), kLoraKey, update_now());
    return;
  }
  RadioBusy busy;  // begin() has an unbounded wait (see LoraHal)
  int16_t err = lfl::kLoraNoChip;
  bool answered = radio_answers();
  bool ok = false;
  if (answered) {
    g_radio.setRfSwitchPins(kLoraRxEnPin, RADIOLIB_NC);
    err = g_radio.begin(kLoraMhz, kLoraKhz, kLoraSf, kLoraCr, kLoraSync, kLoraDbm, kLoraPreamble,
                        kLoraTcxoV, false);  // false: the DC-DC regulator, not the LDO
    if (err == RADIOLIB_ERR_NONE) err = g_radio.setDio2AsRfSwitch(true);
    if (err == RADIOLIB_ERR_NONE) err = g_radio.setCRC(true);  // LoRa: any length means on
    if (err == RADIOLIB_ERR_NONE) err = g_radio.sleep();
    ok = err == RADIOLIB_ERR_NONE;
  }
  if (!ok) radio_give_up(answered);
  g_link.start(ok, err, random_boot_id(), kLoraKey, update_now());
}

// True when an SX126x answers: after a reset pulse its version register (0x0320) reads "SX126".
// With no board fitted RadioLib's own search keeps retrying for 10-20 s; this gives up within
// about 150 ms, so a light without its radio still starts at once. SPI stays begun.
bool radio_answers() {
  pinMode(kLoraNssPin, OUTPUT);
  digitalWrite(kLoraNssPin, HIGH);
  pinMode(kLoraBusyPin, INPUT);
  pinMode(kLoraRstPin, OUTPUT);
  digitalWrite(kLoraRstPin, LOW);
  delay(2);
  digitalWrite(kLoraRstPin, HIGH);
  SPI.begin();
  bool found = false;
  for (int attempt = 0; attempt < 5 && !found; ++attempt) {
    delay(10);  // the chip starts up in about 3.5 ms, BUSY high meanwhile
    for (int ms = 0; ms < 20 && digitalRead(kLoraBusyPin) == HIGH; ++ms) delay(1);
    if (digitalRead(kLoraBusyPin) == HIGH) continue;
    char version[5];
    SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
    digitalWrite(kLoraNssPin, LOW);
    SPI.transfer(0x1D);  // ReadRegister 0x0320, then the status byte
    SPI.transfer(0x03);
    SPI.transfer(0x20);
    SPI.transfer(0x00);
    for (size_t i = 0; i < sizeof(version); ++i) version[i] = (char)SPI.transfer(0x00);
    digitalWrite(kLoraNssPin, HIGH);
    SPI.endTransaction();
    found = memcmp(version, "SX126", sizeof(version)) == 0;
  }
  return found;
}

// Every path that gives up on the radio ends here, so an SX1262 is never left awake: one in
// standby draws about 0.6 mA (some 14 mAh a day), one asleep under 1 uA. First a reset pulse, so
// the chip is in standby whatever it was doing (latched busy included), then at most 30 ms for
// it to start up and BUSY to fall, then one SetSleep: RadioLib's sleep() if RadioLib started,
// else the raw command (0x84, 0x00). Not sleep() and then a raw SetSleep back to back: the second
// command's NSS edge would wake a chip the first had put to sleep, and be lost in its wake-up.
// Harmless with no board fitted.
void radio_give_up(bool radiolib_started) {
  pinMode(kLoraNssPin, OUTPUT);
  digitalWrite(kLoraNssPin, HIGH);
  pinMode(kLoraBusyPin, INPUT);
  pinMode(kLoraRstPin, OUTPUT);
  digitalWrite(kLoraRstPin, LOW);
  delay(2);
  digitalWrite(kLoraRstPin, HIGH);
  delay(10);  // BUSY is high while it starts up, about 3.5 ms
  for (int ms = 0; ms < 20 && digitalRead(kLoraBusyPin) == HIGH; ++ms) delay(1);
  SPI.begin();  // a no-op unless RadioLib's search ended it
  if (radiolib_started) {
    g_radio.sleep();
    g_radio.clearDio1Action();
  } else {
    SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
    digitalWrite(kLoraNssPin, LOW);
    SPI.transfer(0x84);  // SetSleep
    SPI.transfer(0x00);  // cold start, no RTC wake-up
    digitalWrite(kLoraNssPin, HIGH);
    SPI.endTransaction();
    delay(1);
  }
  SPI.end();
  park_lora_pins();
}

// The radio's pins once LoRa is off: NSS high (low would wake the chip), RST high, RF_SW low,
// SCK and MOSI low (no floating inputs on the radio), MISO, BUSY and DIO1 back to their reset
// state (input, disconnected). With no board fitted, driven pins with nothing on them draw
// nothing.
void park_lora_pins() {
  pinMode(kLoraNssPin, OUTPUT);
  digitalWrite(kLoraNssPin, HIGH);
  pinMode(kLoraRstPin, OUTPUT);
  digitalWrite(kLoraRstPin, HIGH);
  pinMode(kLoraRxEnPin, OUTPUT);
  digitalWrite(kLoraRxEnPin, LOW);
  pinMode(PIN_SPI_SCK, OUTPUT);
  digitalWrite(PIN_SPI_SCK, LOW);
  pinMode(PIN_SPI_MOSI, OUTPUT);
  digitalWrite(PIN_SPI_MOSI, LOW);
  const uint8_t inputs[] = {PIN_SPI_MISO, kLoraBusyPin, kLoraDio1Pin};
  for (size_t i = 0; i < sizeof(inputs); ++i) {
    nrf_gpio_cfg_default(digitalPinToPinName(inputs[i]));
  }
}

// A random boot id from the SoftDevice's RNG (it owns the RNG peripheral once Bluefruit has
// started). Its pool can be short just after begin(): retry for up to 100 ms. Should that ever
// fail, the device id and the tick count make a poor but working fallback.
uint32_t random_boot_id() {
  uint8_t b[4] = {0, 0, 0, 0};
  uint32_t rc = NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES;
  for (int i = 0; i < 100 && rc == NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES; ++i) {
    rc = sd_rand_application_vector_get(b, sizeof(b));
    if (rc == NRF_ERROR_SOC_RAND_NOT_ENOUGH_VALUES) delay(1);
  }
  uint32_t id = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
                ((uint32_t)b[3] << 24);
  if (rc != NRF_SUCCESS) id ^= NRF_FICR->DEVICEID[0] ^ (uint32_t)g_ticks64;
  return id;
}

// The only thing the interrupt does. Attached just for an exchange: an armed GPIOTE input
// channel keeps a high-frequency clock running, which would cost far more than the radio's sleep.
void lora_isr() { g_lora_irq = true; }

// LoRa, flag-driven: the link (lfl_link.h) says what to do; this does it and reports back.
void service_lora(uint32_t now) {
  if (!g_link.on()) return;
  lfl::LightState st = make_light_state();
  lfl::RadioCmd cmd = lfl::RadioCmd::None;
  if (g_lora_irq) {
    g_lora_irq = false;
    cmd = lora_interrupt(st, now);
  }
  if (cmd == lfl::RadioCmd::None) cmd = g_link.poll(st, now);
  run_lora(cmd, now);
  uint32_t std_s = 0;
  if (g_link.take_clock(&std_s)) g_controller.set_clock(std_s);  // dates waiting visits too
}

lfl::RadioCmd lora_interrupt(const lfl::LightState& st, uint32_t now) {
  RadioBusy busy;
  if (g_link.transmitting()) {
    int16_t rc = g_radio.finishTransmit();
    return rc == RADIOLIB_ERR_NONE ? g_link.on_tx_done(now) : g_link.on_radio_error(rc, now);
  }
  if (!g_link.receiving()) return lfl::RadioCmd::None;  // a stray edge
  uint32_t irq = g_radio.getIrqFlags();
  if ((irq & RADIOLIB_SX126X_IRQ_RX_DONE) && !(irq & RADIOLIB_SX126X_IRQ_CRC_ERR)) {
    size_t len = g_radio.getPacketLength();
    int16_t rc = g_radio.readData(g_lora_rx, len < sizeof(g_lora_rx) ? len : sizeof(g_lora_rx));
    if (rc == RADIOLIB_ERR_NONE) {
      return g_link.on_packet(g_lora_rx, len, g_radio.getRSSI(), g_radio.getSNR(), st, now);
    }
  }
  return g_link.on_rx_end(now);
}

void run_lora(lfl::RadioCmd cmd, uint32_t now) {
  if (cmd == lfl::RadioCmd::None) return;
  RadioBusy busy;
  int16_t rc = RADIOLIB_ERR_NONE;
  // The radio sleeps between uses, and RadioLib's start*() reads the chip's modem type first, which
  // is garbage while it sleeps (startTransmit() then fails with -1). Wake it into standby first.
  if (cmd == lfl::RadioCmd::Transmit || cmd == lfl::RadioCmd::Receive) rc = g_radio.standby();
  if (rc != RADIOLIB_ERR_NONE) {
    // fall through to the error handling below with nothing started
  } else if (cmd == lfl::RadioCmd::Transmit) {
    g_lora_irq = false;
    g_radio.setDio1Action(lora_isr);
    rc = g_radio.startTransmit(g_link.packet(), lfl::kUplinkLen);
  } else if (cmd == lfl::RadioCmd::Receive) {
    RadioLibTime_t us = (RadioLibTime_t)g_link.receive_ms() * 1000u;
    rc = g_radio.startReceive((uint32_t)g_radio.calculateRxTimeout(us),
                              RADIOLIB_IRQ_RX_DEFAULT_FLAGS, kLoraRxIrqs);
  }
  if (rc != RADIOLIB_ERR_NONE) cmd = g_link.on_radio_error(rc, now);
  if (cmd == lfl::RadioCmd::Sleep) {
    rc = g_radio.finishReceive();  // standby, interrupt flags cleared
    int16_t slept = g_radio.sleep();
    if (rc == RADIOLIB_ERR_NONE) rc = slept;
    g_radio.clearDio1Action();
    g_lora_irq = false;
    // One error too many (this can be the sleep itself) comes back as a Shutdown.
    if (rc != RADIOLIB_ERR_NONE) cmd = g_link.on_radio_error(rc, now);
  }
  if (cmd == lfl::RadioCmd::Shutdown) {  // the link gave up: once more, and for good
    radio_give_up(true);
    g_lora_irq = false;
  }
}

// What the next LoRa report would say, read fresh.
lfl::LightState make_light_state() {
  lfl::LightState st;
  st.door_open = g_controller.door_open();
  st.door_stuck = g_controller.door_stuck();
  st.dark = g_controller.dark_known() && g_controller.dark();
  st.save_pending = flash_dirty();
  st.clock_set = g_controller.clock_set();
  st.clock_std_s = g_controller.clock_std_s();
  st.tier = (uint8_t)g_controller.tier();
  st.light_pct = lfl::level_percent(g_controller.level());
  lfl::fill_energy(&st, g_controller.energy(), g_controller.battery_v());
  st.battery_mv = lfl::millivolts(g_controller.battery_v());
  st.panel_mv = lfl::millivolts(g_controller.panel_v());
  lfl::Visits v = g_controller.visits();
  st.visits_today = lfl::clamp16(v.today);
  st.visits_total = v.total;
  return st;
}
