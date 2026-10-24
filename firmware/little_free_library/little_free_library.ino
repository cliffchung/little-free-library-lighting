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
const char kSettingsPin[] = "246813";

// Pins (XIAO labels).
const uint8_t kPanelPin = D0;  // panel via 1M / 470k divider
const uint8_t kDoorPin = D1;   // external 100k pull-up to 3V3; HIGH = door open
const uint8_t kPwmPin = D2;    // MOSFET module SIG

// Divider ratios. Calibrate against a multimeter if readings are off.
const float kPanelRatio = (1000.0f + 470.0f) / 470.0f;
const float kVbatRatio = 1510.0f / 510.0f;

const uint32_t kPanelEveryMs = 5000;
const uint32_t kBatteryEveryMs = 30000;
const uint32_t kPinLockoutMs = 30000;
const size_t kLineMax = 63;
const char kCfgPath[] = "/lfl.cfg";
const uint32_t kPwmToken = 0x4C464C50u;  // "LFLP"
const uint16_t kPwmMax = 4095;

BLEUart bleuart;
lfl::Settings g_settings;
lfl::Controller g_controller(g_settings);
lfl::Session g_session;

// Set by the BLE callbacks (another task), applied in loop().
volatile bool g_session_reset = false;
volatile uint16_t g_conn = BLE_CONN_HANDLE_INVALID;

char g_line[kLineMax + 1];
size_t g_line_len = 0;
bool g_line_overflow = false;

bool g_lockout_active = false;
uint32_t g_lockout_ms = 0;

uint32_t g_last_panel_ms = 0;
uint32_t g_last_battery_ms = 0;
uint32_t g_prev_millis = 0;
uint32_t g_wraps = 0;
uint16_t g_last_counts = 0;

void start_watchdog();
void feed_watchdog();
float read_volts(uint8_t pin, float ratio);
void read_panel(uint32_t now);
void read_battery(uint32_t now);
void load_settings();
bool save_settings();
void write_pwm(float level);
void start_ble();
void connect_cb(uint16_t conn_handle);
void disconnect_cb(uint16_t conn_handle, uint8_t reason);
bool is_pin_command(const char* line);
void service_uart(uint32_t now);
void process_line(const char* line, uint32_t now);
void send_reply(const char* text);
lfl::StatusView make_status(uint32_t now);

void setup() {
#if LFL_DEBUG
  Serial.begin(115200);
#endif
  // The variant's initVariant() drives VBAT_ENABLE HIGH, which would expose the ADC pin to
  // the raw battery. Hold it LOW for good and never set it HIGH.
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);

  pinMode(kDoorPin, INPUT);
  pinMode(kPanelPin, INPUT);

  analogReference(AR_INTERNAL_3_0);
  analogReadResolution(12);
  analogOversampling(8);
  analogSampleTime(40);

  HwPWM0.takeOwnership(kPwmToken);
  HwPWM0.setResolution(12);  // 16 MHz / 4096 = ~3.9 kHz, flicker-free
  HwPWM0.addPin(kPwmPin);

  InternalFS.begin();
  load_settings();
  g_controller.set_settings(g_settings);

  start_ble();
  start_watchdog();

  uint32_t now = millis();
  g_prev_millis = now;
  g_controller.on_door(digitalRead(kDoorPin) == HIGH, now);
  read_panel(now);
  read_battery(now);
}

void loop() {
  feed_watchdog();
  uint32_t now = millis();
  if (now < g_prev_millis) ++g_wraps;
  g_prev_millis = now;

  g_controller.on_door(digitalRead(kDoorPin) == HIGH, now);
  if (now - g_last_panel_ms >= kPanelEveryMs) read_panel(now);
  if (now - g_last_battery_ms >= kBatteryEveryMs) read_battery(now);

  service_uart(now);

  write_pwm(g_controller.tick(now));
  delay(g_controller.fading() ? 20 : 50);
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
  lfl::Stored st = lfl::encode(g_settings);
  InternalFS.remove(kCfgPath);
  File f = InternalFS.open(kCfgPath, FILE_O_WRITE);
  if (!f) return false;
  size_t n = f.write((const uint8_t*)&st, sizeof(st));
  f.close();
  return n == sizeof(st);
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

// True when the line's first token is "pin" (case-insensitive).
bool is_pin_command(const char* line) {
  while (*line && isspace((unsigned char)*line)) ++line;
  const char* word = "pin";
  for (; *word; ++word, ++line) {
    if (tolower((unsigned char)*line) != *word) return false;
  }
  return *line == '\0' || isspace((unsigned char)*line);
}

void service_uart(uint32_t now) {
  if (g_session_reset) {
    g_session_reset = false;
    g_session = lfl::Session();
    g_line_len = 0;
    g_line_overflow = false;
  }
  while (bleuart.available()) {
    int c = bleuart.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      if (g_line_overflow) {
        send_reply("line too long");
      } else if (g_line_len > 0) {
        g_line[g_line_len] = '\0';
        process_line(g_line, now);
      }
      g_line_len = 0;
      g_line_overflow = false;
    } else if (g_line_len < kLineMax) {
      g_line[g_line_len++] = (char)c;
    } else {
      g_line_overflow = true;
    }
  }
}

void process_line(const char* line, uint32_t now) {
  if (g_lockout_active && (now - g_lockout_ms) >= kPinLockoutMs) g_lockout_active = false;
  if (g_lockout_active && is_pin_command(line)) {
    send_reply("too many tries - reconnect later");
    return;
  }

  char reply[400];
  lfl::Effect fx = lfl::handle_command(line, kSettingsPin, g_settings, g_session,
                                       make_status(now), reply, sizeof(reply));
  if (fx == lfl::Effect::SettingsChanged) {
    save_settings();
    g_controller.set_settings(g_settings);
  } else if (fx == lfl::Effect::Preview) {
    g_controller.start_preview(now);
  }
  send_reply(reply);

  if (g_session.wrong_pins >= lfl::kMaxWrongPins) {
    g_lockout_active = true;
    g_lockout_ms = now;
    uint16_t conn = g_conn;
    if (conn != BLE_CONN_HANDLE_INVALID) Bluefruit.disconnect(conn);
  }
}

// Sends text plus a newline in 20-byte pieces (the default ATT payload), pacing the radio.
void send_reply(const char* text) {
  size_t len = strlen(text);
  size_t pos = 0;
  while (pos <= len) {  // one extra byte: the trailing '\n'
    char chunk[20];
    size_t n = 0;
    while (n < sizeof(chunk) && pos <= len) {
      chunk[n++] = (pos < len) ? text[pos] : '\n';
      ++pos;
    }
    if (g_conn == BLE_CONN_HANDLE_INVALID) return;
    bleuart.write((const uint8_t*)chunk, n);
    feed_watchdog();
    delay(10);
  }
}

lfl::StatusView make_status(uint32_t now) {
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
  st.uptime_s = (uint32_t)((((uint64_t)g_wraps << 32) + now) / 1000u);
  return st;
}
