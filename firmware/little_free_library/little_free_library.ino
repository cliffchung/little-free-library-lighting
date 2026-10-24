// Little Free Library lights: Seeed XIAO nRF52840, Seeed nRF52 core 1.1.13 (non-mbed).
// All decisions live in lfl_logic.h / lfl_commands.h (host-tested). This file only does
// pins, ADC, PWM, BLE, settings storage, the watchdog and timing.
#include <bluefruit.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include "lfl_logic.h"
#include "lfl_commands.h"

using namespace Adafruit_LittleFS_Namespace;

#define LFL_DEBUG 0

// CHANGE before flashing: needed to change settings over Bluetooth
constexpr char kSettingsPin[] ="246813";
static_assert(lfl::pin_is_valid(kSettingsPin),
              "kSettingsPin must be 4-20 printable characters with no spaces");

// Pins (XIAO labels).
const uint8_t kPanelPin = D0;  // panel via 1M / 470k divider
const uint8_t kDoorPin = D1;   // external 100k pull-up to 3V3; HIGH = door open
const uint8_t kPwmPin = D2;    // MOSFET module SIG

// Divider ratios. Calibrate against a multimeter if readings are off.
const float kPanelRatio = (1000.0f + 470.0f) / 470.0f;
const float kVbatRatio = 1510.0f / 510.0f;

const uint32_t kPanelEveryMs = 5000;
const uint32_t kBatteryEveryMs = 30000;
const size_t kLineMax = 63;
const char kCfgPath[] = "/lfl.cfg";
const char kLogPath[] = "/lfl.log";
const char kLogTmpPath[] = "/lfl.log.tmp";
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

lfl::HistoryStored g_log_file;  // ~3 KB, too big for the loop task's stack

bool g_fs_ok = false;
uint32_t g_now = 0;
uint32_t g_connected_ms = 0;
uint32_t g_last_rx_ms = 0;

uint64_t g_ticks64 = 0;
uint32_t g_last_panel_ms = 0;
uint32_t g_last_battery_ms = 0;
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

void setup() {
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

  start_ble();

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
  if (now - g_last_battery_ms >= kBatteryEveryMs) read_battery(now);
  if (g_controller.take_history_save()) save_history();  // once a day, at dawn

  service_uart(now);

  write_pwm(g_controller.tick(now));
  delay(g_controller.fading() ? 20 : 50);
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
  File f = InternalFS.open(kCfgPath, FILE_O_READ);
  if (f) {
    lfl::Stored st;
    int n = f.read(&st, sizeof(st));
    f.close();
    if (n == (int)sizeof(st) && lfl::decode(st, &loaded)) {
      g_settings = loaded;
      return;
    }
  }
  g_settings = lfl::Settings();
}

bool save_settings() {
  if (!g_fs_ok) return false;
  lfl::Stored st = lfl::encode(g_settings);
  InternalFS.remove(kCfgPath);
  File f = InternalFS.open(kCfgPath, FILE_O_WRITE);
  if (!f) return false;
  size_t n = f.write((const uint8_t*)&st, sizeof(st));
  f.close();
  return n == sizeof(st);
}

// A missing or bad file leaves the fresh, empty history. A good one counts as a restart.
void load_history(uint32_t now) {
  File f = InternalFS.open(kLogPath, FILE_O_READ);
  if (!f) return;
  int n = f.read(&g_log_file, sizeof(g_log_file));
  f.close();
  if (n == (int)sizeof(g_log_file) && lfl::history_valid(g_log_file)) {
    g_controller.restore_history(g_log_file.log, now);
  }
}

// Write a new file, then rename it over the old one: LittleFS replaces it in one power-safe
// step, so a power cut mid-save keeps yesterday's log instead of losing all of it.
bool save_history() {
  if (!g_fs_ok) return false;
  lfl::encode_history(g_controller.history().log(), &g_log_file);
  InternalFS.remove(kLogTmpPath);  // FILE_O_WRITE appends, so start from no file
  File f = InternalFS.open(kLogTmpPath, FILE_O_WRITE);
  if (!f) return false;
  size_t n = f.write((const uint8_t*)&g_log_file, sizeof(g_log_file));
  f.close();
  if (n != sizeof(g_log_file)) return false;
  return InternalFS.rename(kLogTmpPath, kLogPath);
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
  Bluefruit.setName("Little Library");
  // setName() leaves the GAP Device Name writable by any peer; make it read-only.
  ble_gap_conn_sec_mode_t name_mode;
  BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&name_mode);
  sd_ble_gap_device_name_set(&name_mode, (const uint8_t*)"Little Library", 14);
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
  lfl::Effect fx = lfl::handle_line(line, kSettingsPin, g_settings, g_session, g_pin_guard, now,
                                    make_status(), reply, sizeof(reply));
  if (fx == lfl::Effect::SettingsChanged) {
    bool saved = save_settings();
    g_controller.set_settings(g_settings);
    if (!saved) {
      size_t len = strlen(reply);
      snprintf(reply + len, sizeof(reply) - len, " (not saved)");
    }
  } else if (fx == lfl::Effect::Preview) {
    g_controller.start_preview(now);
  } else if (fx == lfl::Effect::ClearHistory) {
    g_controller.clear_history(now);
    g_controller.take_history_save();  // saved right here, so the reply can say if it failed
    if (!save_history()) {
      size_t len = strlen(reply);
      snprintf(reply + len, sizeof(reply) - len, " (not saved)");
    }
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
  size_t n = g_reply_len - g_reply_pos;
  if (n > room) n = room;
  if (n > 20) n = 20;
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
  st.door_open = g_controller.door_open();
  st.door_stuck = g_controller.door_stuck();
  st.visits = g_controller.visits();
  st.temp_c = readCPUTemperature();
  st.uptime_s = lfl::uptime_s_from_ticks(g_ticks64);
  st.history = &g_controller.history();
  return st;
}
