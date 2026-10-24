// Little Free Library lights: Seeed XIAO nRF52840, Seeed nRF52 core 1.1.13 (non-mbed).
// All decisions live in lfl_logic.h / lfl_commands.h (host-tested). This file only does
// pins, ADC, PWM, BLE, flash storage (settings, history, visit times), the watchdog and timing.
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
const uint32_t kAdvCheckEveryMs = 5000;
const size_t kLineMax = 63;
const char kCfgPath[] = "/lfl.cfg";
const char kLogPath[] = "/lfl.log";
const char kVisPath[] = "/lfl.vis";
const uint32_t kVisChunk = 64;  // visit codes staged or read back at a time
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
// Flash writes wait for service_flash(): no connection, advertising stopped.
bool g_settings_dirty = false;
bool g_history_dirty = false;
bool g_times_dirty = false;          // the unsaved visit times are due to be appended
bool g_times_clear_pending = false;  // `history clear`: /lfl.vis goes back to a bare header

// /lfl.vis as the reader and the next save see it.
uint32_t g_vis_records = 0;    // whole records listed (0 at once after `history clear`)
bool g_vis_header_ok = false;  // false: missing or bad header, the next save rewrites the file
uint32_t g_vis_keep[lfl::kVisitFileKeep];  // 4 KB: the records a compaction keeps
uint32_t g_vis_chunk[kVisChunk];           // codes staged for a write or read back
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
bool write_whole_file(const char* path, const void* data, size_t n);
bool read_whole_file(const char* path, void* data, size_t n);
void load_visits();
bool read_visit_records(uint32_t first, uint32_t* out, uint32_t n);
bool save_times();
bool write_times(bool rewrite, bool compact, uint32_t keep, uint32_t n);
bool verify_times(bool rewrite, bool compact, uint32_t keep, uint32_t n);
bool clear_times_file();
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

// The `visits` and `when` commands' view of the timed visits, newest first: the RAM codes not
// yet saved, then /lfl.vis from its end.
class VisitReader : public lfl::VisitSource {
 public:
  uint32_t count() const { return g_controller.visit_book().unsaved_count() + g_vis_records; }
  uint32_t read(uint32_t first, uint32_t* out, uint32_t n) const {
    const lfl::VisitBook& book = g_controller.visit_book();
    uint32_t ram = book.unsaved_count();
    uint32_t got = 0;
    for (; got < n && first + got < ram; ++got) out[got] = book.unsaved_newest(first + got);
    uint32_t back = first + got - ram;  // file records to skip, counted from the newest
    if (got == n || back >= g_vis_records) return got;
    uint32_t m = n - got;
    if (m > g_vis_records - back) m = g_vis_records - back;
    // The m records before those, oldest first in the file, then reversed to newest first.
    if (!read_visit_records(g_vis_records - back - m, out + got, m)) return got;
    for (uint32_t i = got, j = got + m - 1; i < j; ++i, --j) {
      uint32_t t = out[i];
      out[i] = out[j];
      out[j] = t;
    }
    return got + m;
  }
};
VisitReader g_visit_reader;

static_assert(lfl::kResetPinReset == POWER_RESETREAS_RESETPIN_Msk, "RESETREAS bit");
static_assert(lfl::kResetDog == POWER_RESETREAS_DOG_Msk, "RESETREAS bit");
static_assert(lfl::kResetSoftware == POWER_RESETREAS_SREQ_Msk, "RESETREAS bit");

void setup() {
  // The core's init() has already read NRF_POWER->RESETREAS and cleared it before setup().
  g_reset_reason = readResetReason();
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
  if (g_fs_ok) load_visits();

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

  service_uart(now);
  if (g_controller.take_history_save()) g_history_dirty = true;  // dawn, or `history clear`
  if (g_controller.take_times_save()) g_times_dirty = true;      // dawn, or the buffer 3/4 full
  if (g_controller.take_times_clear()) {                         // `history clear`
    g_times_clear_pending = true;
    g_vis_records = 0;  // reads as empty now; truncated at the next quiet moment
  }
  service_flash(now);
  if (now - g_last_adv_check_ms >= kAdvCheckEveryMs) check_advertising(now);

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
  lfl::Stored st;
  if (read_whole_file(kCfgPath, &st, sizeof(st)) && lfl::decode(st, &loaded)) {
    g_settings = loaded;
  } else {
    g_settings = lfl::Settings();
  }
}

// Writes, then reads back and decodes; a mismatch counts as a failed save.
bool save_settings() {
  if (!g_fs_ok) return false;
  lfl::Stored st = lfl::encode(g_settings);
  if (!write_whole_file(kCfgPath, &st, sizeof(st))) return false;
  lfl::Stored back;
  lfl::Settings check;
  return read_whole_file(kCfgPath, &back, sizeof(back)) && memcmp(&back, &st, sizeof(st)) == 0 &&
         lfl::decode(back, &check);
}

// A missing or bad file leaves the fresh, empty history. A good one counts as a restart.
void load_history(uint32_t now) {
  if (read_whole_file(kLogPath, &g_log_file, sizeof(g_log_file)) &&
      lfl::history_valid(g_log_file)) {
    g_controller.restore_history(g_log_file.log, now);
  }
}

bool save_history() {
  if (!g_fs_ok) return false;
  lfl::encode_history(g_controller.history().log(), &g_log_file);
  uint32_t crc = g_log_file.crc;
  if (!write_whole_file(kLogPath, &g_log_file, sizeof(g_log_file))) return false;
  // Read back into the same buffer: a valid file with the same CRC holds the same bytes.
  return read_whole_file(kLogPath, &g_log_file, sizeof(g_log_file)) &&
         lfl::history_valid(g_log_file) && g_log_file.crc == crc;
}

// Rewrites the file in place (open, seek to 0, write, truncate to size): one LittleFS metadata
// commit per save, where remove-and-recreate or a temp file plus a rename take several. This is
// not power-safe: the core's flash layer erases a whole 4 KB page to rewrite any 128-byte block,
// the directory's included, so a power cut mid-save can corrupt the file system (if it then fails
// to mount, InternalFS.begin() erases and reformats it, losing settings and history). Saves are
// rare and short to keep that window small.
bool write_whole_file(const char* path, const void* data, size_t n) {
  File f = InternalFS.open(path, FILE_O_WRITE);  // creates it if missing; positioned at the end
  if (!f) return false;
  bool ok = f.seek(0) && f.write((const uint8_t*)data, n) == n && f.truncate(n);
  f.close();
  return ok;
}

// Reads a file that must be exactly n bytes long. Right after a save this can be served from the
// flash layer's RAM cache, so a good read-back is not proof the bytes reached the flash.
bool read_whole_file(const char* path, void* data, size_t n) {
  File f = InternalFS.open(path, FILE_O_READ);
  if (!f) return false;
  bool ok = f.size() == n && f.read(data, (uint16_t)n) == (int)n;
  f.close();
  return ok;
}

// At boot, and after a failed save. A missing file or a bad header counts as empty, and the
// next save writes a fresh one. A partial record at the end (a cut-off write) is ignored; the
// next save writes over it.
void load_visits() {
  g_vis_records = 0;
  g_vis_header_ok = false;
  File f = InternalFS.open(kVisPath, FILE_O_READ);
  if (!f) return;
  lfl::VisitFileHeader h;
  uint32_t size = f.size();
  if (size >= sizeof(h) && f.read(&h, sizeof(h)) == (int)sizeof(h) &&
      lfl::visit_header_valid(h)) {
    g_vis_records = lfl::visit_file_records(size);
    g_vis_header_ok = true;
  }
  f.close();
}

// n records of /lfl.vis from record `first` (0 = the oldest), in file order. n <= 1024.
bool read_visit_records(uint32_t first, uint32_t* out, uint32_t n) {
  File f = InternalFS.open(kVisPath, FILE_O_READ);
  if (!f) return false;
  uint32_t bytes = n * sizeof(uint32_t);
  bool ok = f.seek(sizeof(lfl::VisitFileHeader) + first * sizeof(uint32_t)) &&
            f.read(out, (uint16_t)bytes) == (int)bytes;
  f.close();
  return ok;
}

// Appends the unsaved visit times to /lfl.vis, oldest first, and reads them back; only a
// verified write takes them out of RAM. An append that would pass kVisitFileMax records
// rewrites the file in place with the newest kVisitFileKeep plus the new ones instead (once
// every 1024 or more visits), and a file with no good header is rewritten from its header.
bool save_times() {
  if (!g_fs_ok) return false;
  uint32_t n = g_controller.visit_book().unsaved_count();
  if (n == 0) return true;
  uint32_t keep = g_vis_header_ok ? g_vis_records : 0;  // existing records that stay
  bool rewrite = !g_vis_header_ok;
  bool compact = g_vis_header_ok && keep + n > lfl::kVisitFileMax;
  if (compact) {
    keep = lfl::kVisitFileKeep;
    if (!read_visit_records(g_vis_records - keep, g_vis_keep, keep)) return false;
    rewrite = true;
  }
  if (!write_times(rewrite, compact, keep, n) || !verify_times(rewrite, compact, keep, n)) {
    // Learn what the file holds now. If the write did land (the size says so), step back so the
    // retry writes over the new codes instead of appending them twice.
    load_visits();
    if (g_vis_header_ok && g_vis_records == keep + n) g_vis_records = keep;
    return false;
  }
  g_vis_records = keep + n;
  g_vis_header_ok = true;
  g_controller.mark_times_saved(n);
  return true;
}

// One open, write and close: a single LittleFS commit, like write_whole_file.
bool write_times(bool rewrite, bool compact, uint32_t keep, uint32_t n) {
  const lfl::VisitBook& book = g_controller.visit_book();
  const uint32_t head = sizeof(lfl::VisitFileHeader);
  File f = InternalFS.open(kVisPath, FILE_O_WRITE);  // creates it if missing
  if (!f) return false;
  bool ok;
  if (rewrite) {
    lfl::VisitFileHeader h = lfl::visit_file_header();
    ok = f.seek(0) && f.write((const uint8_t*)&h, head) == head;
    if (compact) ok = ok && f.write((const uint8_t*)g_vis_keep, keep * 4u) == keep * 4u;
  } else {
    ok = f.seek(head + keep * 4u);  // over any partial record a cut-off write left
  }
  for (uint32_t i = 0; ok && i < n; i += kVisChunk) {
    uint32_t m = n - i < kVisChunk ? n - i : kVisChunk;
    for (uint32_t k = 0; k < m; ++k) g_vis_chunk[k] = book.unsaved_oldest(i + k);
    ok = f.write((const uint8_t*)g_vis_chunk, m * 4u) == m * 4u;
  }
  ok = ok && f.truncate(head + (keep + n) * 4u);
  f.close();
  return ok;
}

// Reads back what write_times wrote: the header if it was rewritten, the kept records of a
// compaction, and the new codes. Like read_whole_file, this can be served from the flash
// layer's RAM cache, so a match is not proof the bytes reached the flash.
bool verify_times(bool rewrite, bool compact, uint32_t keep, uint32_t n) {
  const lfl::VisitBook& book = g_controller.visit_book();
  const uint32_t head = sizeof(lfl::VisitFileHeader);
  File f = InternalFS.open(kVisPath, FILE_O_READ);
  if (!f) return false;
  bool ok = f.size() == head + (keep + n) * 4u;
  if (ok && rewrite) {
    lfl::VisitFileHeader h;
    ok = f.read(&h, head) == (int)head && lfl::visit_header_valid(h);
  }
  uint32_t total = compact ? keep + n : n;  // records to compare, ending at the end of the file
  ok = ok && f.seek(head + (keep + n - total) * 4u);
  for (uint32_t i = 0; ok && i < total; i += kVisChunk) {
    uint32_t m = total - i < kVisChunk ? total - i : kVisChunk;
    ok = f.read(g_vis_chunk, (uint16_t)(m * 4u)) == (int)(m * 4u);
    for (uint32_t k = 0; ok && k < m; ++k) {
      uint32_t j = compact ? i + k : keep + i + k;  // record index after the save
      uint32_t want = j < keep ? g_vis_keep[j] : book.unsaved_oldest(j - keep);
      ok = g_vis_chunk[k] == want;
    }
  }
  f.close();
  return ok;
}

// `history clear`: /lfl.vis back to its bare header, rewritten in place and read back.
bool clear_times_file() {
  if (!g_fs_ok) return false;
  lfl::VisitFileHeader h = lfl::visit_file_header();
  lfl::VisitFileHeader back;
  return write_whole_file(kVisPath, &h, sizeof(h)) &&
         read_whole_file(kVisPath, &back, sizeof(back)) && memcmp(&back, &h, sizeof(h)) == 0;
}

bool flash_dirty() {
  return g_settings_dirty || g_history_dirty || g_times_dirty || g_times_clear_pending;
}

// Pending saves run only with no connection and with advertising stopped: the core's
// flash_nrf5x_event_cb releases its semaphore on NRF_EVT_FLASH_OPERATION_ERROR as well, so a
// SoftDevice flash operation that fails under radio load would look like it succeeded. Settings
// changed from the phone are therefore written after it disconnects: an idle connection ends after
// 3 minutes, and a busy one is dropped once a save has waited 10 (see service_uart). A failed save
// stays pending and is retried after 10 minutes, then 20, 40 ... up to once a day.
void service_flash(uint32_t now) {
  if (!lfl::flash_save_due(flash_dirty(), Bluefruit.connected() > 0, g_save_failures, now,
                           g_save_failed_ms)) {
    return;
  }
  Bluefruit.Advertising.stop();
  delay(20);  // let the BLE task deliver a connection that raced the stop
  if (Bluefruit.connected() > 0) return;  // advertising restarts itself after it ends
  bool ok = true;
  if (g_settings_dirty) {
    if (save_settings()) g_settings_dirty = false;
    else ok = false;
  }
  if (g_history_dirty) {
    if (save_history()) g_history_dirty = false;
    else ok = false;
  }
  if (g_times_clear_pending) {
    if (clear_times_file()) {
      g_times_clear_pending = false;
      g_vis_records = 0;
      g_vis_header_ok = true;
    } else {
      ok = false;
    }
  }
  if (g_times_dirty && !g_times_clear_pending) {  // never append while a clear is pending
    if (save_times()) g_times_dirty = false;
    else ok = false;
  }
  if (ok) g_save_failures = 0;
  else if (g_save_failures < 255) ++g_save_failures;
  g_save_failed_ms = now;
  Bluefruit.Advertising.start(0);  // same interval and fast timeout as start_ble() set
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
  st.reset_reason = g_reset_reason;
  st.settings_unsaved = g_settings_dirty;
  st.history_unsaved = g_history_dirty;
  st.save_failed = g_save_failures > 0;
  st.history = &g_controller.history();
  st.visits_src = &g_visit_reader;
  st.clock_set = g_controller.clock_set();
  st.clock_std_s = g_controller.clock_std_s();
  st.untimed = g_controller.untimed();
  st.times_unsaved = g_times_dirty || g_times_clear_pending;
  return st;
}
