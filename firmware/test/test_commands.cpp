#include "check.h"
#include <string.h>
#include "lfl_logic.h"
#include "lfl_commands.h"

using namespace lfl;

static const char* kPin = "2468";

struct Rig {
  Settings s;
  Session sess;
  StatusView st;
  char out[kReplyMax];
  Effect fx;
  uint32_t clock;  // handle_command's clock_std_s out-parameter
  Rig() : fx(Effect::None), clock(0) {
    memset(&st, 0, sizeof(st));
    st.dark_known = true;
    st.dark = true;
    st.panel_v = 0.84f;
    st.battery_v = 3.90f;
    st.tier = Tier::Normal;
    st.level = 0.2f;
    out[0] = 0;
  }
  const char* run(const char* line) {
    fx = handle_command(line, kPin, s, sess, st, out, sizeof(out), &clock);
    return out;
  }
  bool is(const char* line, const char* reply) { return strcmp(run(line), reply) == 0; }
};

// Codes newest first, like the sketch's reader. Counts how often it is read.
struct ArraySource : public VisitSource {
  const uint32_t* codes;
  uint32_t n;
  mutable uint32_t reads;
  ArraySource(const uint32_t* c, uint32_t count) : codes(c), n(count), reads(0) {}
  uint32_t count() const { return n; }
  uint32_t read(uint32_t first, uint32_t* out, uint32_t m) const {
    ++reads;
    uint32_t got = 0;
    for (; got < m && first + got < n; ++got) out[got] = codes[first + got];
    return got;
  }
};

static bool starts(const char* s, const char* prefix) {
  return strncmp(s, prefix, strlen(prefix)) == 0;
}

static uint32_t at(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi, uint8_t dur,
                   bool dark) {
  return visit_code(std_from_local(y, m, d, h, mi), dur, dark);
}

static void test_help_and_unknown() {
  Rig r;
  CHECK(r.is("help", "cmds: status, history [N|clear], weeks [N], visits [N], when [days|all], time [YYYY-MM-DD HH:MM], lora [send], power, energy [N], pin <code>, glow <0-100>, open <1-100>, hours <0-15/24>, hold <5-120>, timeout <1-60>, strip <mA>, dusk, dark <V>, light <V>, preview, door shut, defaults, update now"));
  CHECK(r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(r.is("frobnicate", "? unknown command - send help"));
  CHECK(r.fx == Effect::None);
  CHECK(r.is("HELP", "cmds: status, history [N|clear], weeks [N], visits [N], when [days|all], time [YYYY-MM-DD HH:MM], lora [send], power, energy [N], pin <code>, glow <0-100>, open <1-100>, hours <0-15/24>, hold <5-120>, timeout <1-60>, strip <mA>, dusk, dark <V>, light <V>, preview, door shut, defaults, update now"));
}

static void test_locked_until_pin() {
  Rig r;
  CHECK(r.is("glow 35", "locked - send: pin <code>"));
  CHECK(r.s.glow_pct == 20);
  CHECK(r.fx == Effect::None);
  CHECK(r.is("pin 0000", "wrong pin"));
  CHECK(r.is("pin 24680", "wrong pin"));
  CHECK(!r.sess.unlocked);
  CHECK(r.is("pin 2468", "unlocked"));
  CHECK(r.is("glow 35", "glow 35%"));
  CHECK(r.fx == Effect::SettingsChanged);
  CHECK(r.s.glow_pct == 35);
  Rig q;
  CHECK(strncmp(q.run("status"), "Little Free Pokemon Center\n", 27) == 0);
  CHECK(q.is("preview", "locked - send: pin <code>"));
}

static void test_pin_lockout() {
  Rig r;
  CHECK(r.sess.wrong_pins == 0);
  CHECK(r.is("pin 0000", "wrong pin"));
  CHECK(r.is("pin", "wrong pin"));
  CHECK(r.sess.wrong_pins == 2);
  CHECK(r.is("pin 1111", "wrong pin"));  // the third wrong attempt still says wrong pin
  CHECK(r.sess.wrong_pins == 3);
  // Now locked out: even the right code is refused without being checked.
  CHECK(r.is("pin 2468", kTooManyTries));
  CHECK(!r.sess.unlocked);
  CHECK(r.is("pin 0000", kTooManyTries));
  CHECK(r.sess.wrong_pins == 3);
  CHECK(r.is("glow 35", "locked - send: pin <code>"));
  // A fresh session (new connection) starts clean; two misses then the right code works.
  Rig q;
  q.run("pin 1");
  q.run("pin 2");
  CHECK(q.is("pin 2468", "unlocked"));
}

static void test_each_setter() {
  Rig r;
  r.run("pin 2468");
  CHECK(r.is("glow 35", "glow 35%"));
  CHECK(r.is("glow 101", "glow must be 0-100"));
  CHECK(r.is("glow abc", "glow must be 0-100"));
  CHECK(r.is("open 0", "open must be 1-100"));
  CHECK(r.is("open 90", "open 90%"));
  CHECK(r.s.open_pct == 90);
  CHECK(r.is("hours 24", "hours all-night"));
  CHECK(r.is("hours 5", "hours 5"));
  CHECK(r.s.glow_hours == 5);
  CHECK(r.is("hours 0", "hours door-only"));
  CHECK(r.is("hours 16", "hours must be 0-15 or 24"));
  CHECK(r.s.glow_hours == 0);
  CHECK(r.is("hold 30", "hold 30s"));
  CHECK(r.s.hold_s == 30);
  CHECK(r.is("hold 4", "hold must be 5-120"));
  CHECK(r.s.hold_s == 30);
  CHECK(r.is("dark 2.9", "light must be at least 0.3V above dark"));
  CHECK(r.fx == Effect::None);
  CHECK_NEAR(r.s.dark_v, 1.2f, 1e-6f);
  CHECK(r.is("dark 0.8", "dark<0.80V"));
  CHECK(r.fx == Effect::SettingsChanged);
  CHECK_NEAR(r.s.dark_v, 0.8f, 1e-6f);
  CHECK(r.is("light 3.5", "light>3.50V"));
  CHECK_NEAR(r.s.light_v, 3.5f, 1e-6f);
  CHECK(r.is("preview", "preview: 10s glow, 5s open"));
  CHECK(r.fx == Effect::Preview);
  CHECK(r.is("defaults", "defaults restored"));
  CHECK(r.fx == Effect::SettingsChanged);
  CHECK(r.s.glow_pct == 20 && r.s.open_pct == 70 && r.s.hold_s == 20);
  CHECK(r.s.glow_hours == kAllNight);
}

static void test_door_shut_learns_the_contact() {
  Rig r;
  r.st.door_pin_high = true;
  CHECK(r.is("door shut", "locked - send: pin <code>"));
  CHECK(r.s.door_reversed == 0 && r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(r.is("door", "door shut - send it while the door is shut"));
  CHECK(r.fx == Effect::None);
  CHECK(r.is("door open", "door shut - send it while the door is shut"));
  CHECK(r.is("door shut now", "door shut - send it while the door is shut"));
  CHECK(r.s.door_reversed == 0);
  // The pin reads HIGH with the door shut: the contact is open then, so it is reversed.
  CHECK(r.is("DOOR SHUT", "door learned: contact open while shut (reversed)"));
  CHECK(r.fx == Effect::SettingsChanged && r.s.door_reversed == 1);
  CHECK(r.is("defaults", "defaults restored"));
  CHECK(r.s.door_reversed == 1);  // the wiring is not a preference
  r.st.door_pin_high = false;
  CHECK(r.is("door shut", "door learned: contact closed while shut"));
  CHECK(r.fx == Effect::SettingsChanged && r.s.door_reversed == 0);
}

static void test_rejects_messy_input() {
  Rig r;
  r.run("pin 2468");
  CHECK(r.is("  GLOW   40 \r\n", "glow 40%"));
  CHECK(r.s.glow_pct == 40);
  CHECK(r.is("glow 3x", "glow must be 0-100"));
  CHECK(r.is("glow -1", "glow must be 0-100"));
  CHECK(r.is("glow", "glow must be 0-100"));
  CHECK(r.s.glow_pct == 40);
  CHECK(r.is("light abc", "light must be at least 0.3V above dark"));
  CHECK_NEAR(r.s.light_v, 3.0f, 1e-6f);
  CHECK(r.fx == Effect::None);
}

static void test_dusk_calibrates() {
  Rig r;
  r.run("pin 2468");
  CHECK(r.is("dusk", "dusk set: dark<0.84V light>2.34V"));
  CHECK(r.fx == Effect::SettingsChanged);
  CHECK_NEAR(r.s.dark_v, 0.84f, 1e-5f);
  CHECK_NEAR(r.s.light_v, 2.34f, 1e-5f);
  // light is capped at kMaxDuskLightV (the charger holds the panel near ~4.3 V while charging).
  r.st.panel_v = 3.6f;
  CHECK(r.is("dusk", "dusk set: dark<3.60V light>4.00V"));
  CHECK_NEAR(r.s.light_v, 4.0f, 1e-6f);
  // Too bright to leave 0.3 V of gap under the cap: refuse and change nothing.
  Settings before = r.s;
  r.st.panel_v = 8.0f;
  CHECK(r.is("dusk", "too light to calibrate - try later"));
  CHECK(r.fx == Effect::None);
  CHECK_NEAR(r.s.dark_v, before.dark_v, 1e-6f);
  CHECK_NEAR(r.s.light_v, before.light_v, 1e-6f);
  // Manual light setter has the same cap.
  Rig m;
  m.run("pin 2468");
  CHECK(m.is("light 4.5", "light must be 4.00V or less"));
  CHECK(m.fx == Effect::None);
  CHECK_NEAR(m.s.light_v, 3.0f, 1e-6f);
  CHECK(m.is("light 4.0", "light>4.00V"));
  CHECK_NEAR(m.s.light_v, 4.0f, 1e-6f);
  CHECK(m.is("light 9", "light must be 4.00V or less"));
  r.st.panel_v = 0.0f;
  CHECK(r.is("dusk", "dusk set: dark<0.10V light>1.60V"));
  Rig q;
  q.run("pin 2468");
  q.st.dark_known = false;
  CHECK(q.is("dusk", "no panel reading yet"));
  CHECK(q.fx == Effect::None);
}

static void test_status_format() {
  StatusView st;
  memset(&st, 0, sizeof(st));
  st.dark_known = true;
  st.dark = true;
  st.panel_v = 0.84f;
  st.battery_v = 3.90f;
  st.tier = Tier::Normal;
  st.level = 0.2f;
  st.door_open = false;
  st.visits.today = 3;
  st.visits.yesterday = 7;
  st.visits.total = 41;
  st.temp_c = 9.2f;
  st.uptime_s = 274320u;
  st.lora.err = kLoraNoChip;
  Settings s;
  char out[512];
  format_status(st, s, out, sizeof(out));
  CHECK(strcmp(out,
               "Little Free Pokemon Center\n"
               "sky: DARK  panel 0.84V (dark<1.20 light>3.00)\n"
               "battery: 3.90V 65% NORMAL\n"
               "lights: 20% door CLOSED\n"
               "set: glow 20% open 70% hours all-night hold 20s\n"
               "visits: today 3, yesterday 7, total 41\n"
               "clock: NOT SET\n"
               "lora: OFF (no radio, err -2)\n"
               "temp 9C, up 3d04h12m, last reset: power-on\n") == 0);
  st.reset_reason = kResetDog;
  st.settings_unsaved = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings\nclock: NOT SET\nlora: OFF (no radio, err -2)\ntemp 9C, up 3d04h12m, last reset: watchdog\n") != NULL);
  st.history_unsaved = true;
  st.save_failed = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings, history\nLAST SAVE FAILED\nclock: NOT SET\nlora: OFF") != NULL);
  st.settings_unsaved = false;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: history\nLAST SAVE FAILED\nclock: NOT SET\nlora: OFF") != NULL);
  st.times_unsaved = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: history, visit times\nLAST SAVE FAILED\n") != NULL);
  st.settings_unsaved = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings, history, visit times\n") != NULL);
  st.history_unsaved = false;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings, visit times\n") != NULL);
  st.settings_unsaved = false;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: visit times\n") != NULL);
  st.times_unsaved = false;
  st.clock_set = true;
  st.clock_std_s = 57177720u;  // Sat 2026-10-24 19:42 daylight time
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "LAST SAVE FAILED\nclock: Sat 10-24 19:42\nlora: OFF") != NULL);
  st.clock_set = false;
  st.save_failed = false;
  st.reset_reason = 0;
  st.dark = false;
  st.door_open = true;
  st.door_stuck = true;
  s.glow_hours = 5;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "sky: LIGHT  panel") != NULL);
  CHECK(strstr(out, "door OPEN (stuck)\n") != NULL);
  CHECK(strstr(out, "hours 5 hold") != NULL);
  st.door_stuck = false;
  st.dark_known = false;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "sky: ?") != NULL);
  CHECK(strstr(out, "door OPEN\n") != NULL);
  s.door_reversed = 1;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "door OPEN (reversed contact)\n") != NULL);
  s.door_reversed = 0;
  s.glow_hours = 0;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "hours door-only hold") != NULL);
}

static LoraView lora_on() {
  LoraView v;
  memset(&v, 0, sizeof(v));
  v.on = true;
  return v;
}

// `timeout`: how long the door may stay open before it counts as left open.
static void test_timeout_command() {
  Rig r;
  CHECK(r.is("timeout 3", "locked - send: pin <code>"));
  r.sess.unlocked = true;
  CHECK(r.is("timeout 3", "timeout 3 min"));
  CHECK(r.fx == Effect::SettingsChanged && r.s.stuck_min == 3);
  CHECK(r.is("timeout 61", "timeout must be 1-60 min (0 = default)"));
  CHECK(r.is("timeout -1", "timeout must be 1-60 min (0 = default)"));
  CHECK(r.is("timeout", "timeout must be 1-60 min (0 = default)"));
  CHECK(r.s.stuck_min == 3 && r.fx == Effect::None);
  CHECK(r.is("timeout 0", "timeout default (5 min)"));
  CHECK(r.s.stuck_min == 0);
  r.run("timeout 20");
  CHECK(r.is("defaults", "defaults restored"));
  CHECK(r.s.stuck_min == 0);  // a preference, so `defaults` resets it
}


// `power`, `energy` and `strip`.
static void test_power_commands() {
  Rig r;
  CHECK(r.is("power", "no power data"));
  CHECK(r.is("energy", "no power data"));
  EnergyMeter m;
  m.set_strip_ma(300);
  r.st.energy = &m;
  r.st.battery_v = 3.90f;
  // A fresh meter: nothing watched yet.
  CHECK(starts(r.run("power"), "power (estimated: no current sensor)\ncharge: unknown\n"));
  CHECK(strstr(r.out, "draw: 1.0 mA now, avg ?\n") != NULL);
  CHECK(strstr(r.out, "rate: ? Wh/day, runway ?\n") != NULL);
  CHECK(strstr(r.out, "strip: 300 mA at full (default, send strip <mA>)") != NULL);
  // Seven hours at duty 0.2 (61 mA) with the sun off the panel.
  uint32_t t = 0;
  m.update(t, 0.2f, 3.90f, 0.1f);
  for (uint32_t done = 0; done < 7u * 3600u * 1000u; done += 1000) {
    t += 1000;
    m.update(t, 0.2f, 3.90f, 0.1f);
  }
  CHECK(starts(r.run("power"), "power (estimated: no current sensor)\ncharge: discharging\n"));
  CHECK(strstr(r.out, "draw: 61.0 mA now, avg 61.0 mA today\n") != NULL);
  CHECK(strstr(r.out, "today: 1.67 Wh, 427 mAh, lit 7.0 h\n") != NULL);
  CHECK(strstr(r.out, "rate: 5.71 Wh/day, runway 4.0 d with no sun\n") != NULL);
  CHECK(r.fx == Effect::None);
  CHECK(strlen(r.out) < kReplyMax);
  CHECK(strcmp(r.run("p"), r.out) == 0);
  // energy: today, then the days kept.
  CHECK(r.is("energy", "today: 1.67 Wh, avg 61.0 mA, lit 7.0 h\n(no complete day yet; a restart clears these)"));
  m.on_rollover();
  CHECK(starts(r.run("energy 1"), "today: 0.00 Wh, avg ?, lit 0.0 h\n-1d: 1.67 Wh, avg 61.0 mA, lit 7.0 h\n"));
  CHECK(strstr(r.out, "no complete day") == NULL);
  CHECK(r.is("energy 0", "energy <1-7>"));
  CHECK(r.is("energy 8", "energy <1-7>"));
  CHECK(r.is("energy x", "energy <1-7>"));
  // More days asked than kept: only the kept ones.
  CHECK(strstr(r.run("energy 7"), "-2d") == NULL);

  // strip needs the PIN, takes 0-1500, and 0 means the default.
  Rig q;
  CHECK(q.is("strip 250", "locked - send: pin <code>"));
  q.sess.unlocked = true;
  CHECK(q.is("strip 250", "strip 250 mA"));
  CHECK(q.fx == Effect::SettingsChanged && q.s.strip_ma == 250);
  CHECK(q.is("strip 1501", "strip must be 0-1500 mA (0 = default)"));
  CHECK(q.is("strip -1", "strip must be 0-1500 mA (0 = default)"));
  CHECK(q.is("strip", "strip must be 0-1500 mA (0 = default)"));
  CHECK(q.s.strip_ma == 250 && q.fx == Effect::None);
  CHECK(q.is("strip 0", "strip default (300 mA)"));
  CHECK(q.s.strip_ma == 0);
  // defaults keeps it: it describes the strip, not a preference.
  q.run("strip 400");
  q.run("glow 50");
  CHECK(q.is("defaults", "defaults restored"));
  CHECK(q.s.strip_ma == 400 && q.s.glow_pct == 20);
}

// Settings saved before strip_ma existed stored zero in what is now its place.
static void test_old_settings_file_still_loads() {
  Stored st;
  memset(static_cast<void*>(&st), 0, sizeof(st));
  Settings old;  // exactly what an older build saved: strip_ma was padding (zero)
  old.glow_pct = 35;
  st.magic = kStoredMagic;
  st.version = kStoredVersion;
  st.size = (uint16_t)sizeof(Stored);
  st.s = old;
  st.crc = stored_crc(st);
  Settings out;
  CHECK(decode(st, &out));
  CHECK(out.glow_pct == 35 && out.strip_ma == 0 && out.stuck_min == 0);
  CHECK(sizeof(Stored) == 4 + 2 + 2 + 16 + 4);
  // A new file with a strip current round-trips.
  Settings withstrip = old;
  withstrip.strip_ma = 275;
  Stored back = encode(withstrip);
  CHECK(decode(back, &out) && out.strip_ma == 275);
  withstrip.strip_ma = kMaxStripMa + 1;
  CHECK(!valid(withstrip));
}

static void test_status_lora_line() {
  StatusView st;
  memset(&st, 0, sizeof(st));
  Settings s;
  char out[512];
  st.lora.err = kLoraNoChip;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "\nlora: OFF (no radio, err -2)\ntemp") != NULL);
  st.lora.err = -707;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "\nlora: OFF (radio failed, err -707)\ntemp") != NULL);
  st.lora.err = kLoraHung;  // the watchdog reset the board during a radio call
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "\nlora: OFF (radio hung)\ntemp") != NULL);
  st.lora = lora_on();
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "\nlora: NO REPLY YET\ntemp") != NULL);
  st.lora.acked = true;
  st.lora.ack_age_s = 180;
  st.lora.rssi_dbm = -71;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "\nlora: OK, ack 3m ago -71dBm\ntemp") != NULL);
  st.lora.ack_age_s = 59;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "lora: OK, ack 59s ago -71dBm\n") != NULL);
  st.lora.ack_age_s = 3599;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "lora: OK, ack 59m ago -71dBm\n") != NULL);
  st.lora.ack_age_s = 3600;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "lora: OK, ack 1h ago -71dBm\n") != NULL);
  st.lora.ack_age_s = 47u * 3600u + 3599u;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "lora: OK, ack 47h ago -71dBm\n") != NULL);
  st.lora.ack_age_s = 48u * 3600u;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "lora: OK, ack 2d ago -71dBm\n") != NULL);
}

static void test_lora_command() {
  Rig r;
  r.st.lora.err = kLoraNoChip;
  CHECK(r.is("lora", "lora: OFF (no radio, err -2)\nsends 0, acks 0, failures 0"));
  CHECK(r.fx == Effect::None);
  r.st.lora.err = kLoraHung;
  CHECK(r.is("lora", "lora: OFF (radio hung)\nsends 0, acks 0, failures 0"));
  r.st.lora = lora_on();
  CHECK(r.is("LORA", "lora: NO REPLY YET\nsends 0, acks 0, failures 0\nclock sync: none yet"));
  r.st.lora.sends = 152;
  r.st.lora.acks = 149;
  r.st.lora.failures = 1;
  r.st.lora.acked = true;
  r.st.lora.ack_age_s = 200;
  r.st.lora.rssi_dbm = -71;
  r.st.lora.snr_db = 9.5f;
  r.st.lora.synced = true;
  r.st.lora.sync_age_s = 2520;
  CHECK(r.is("lora", "lora: OK, ack 3m ago -71dBm\nsends 152, acks 149, failures 1\n"
                     "last ack 3m ago: -71dBm, SNR 9.5dB\nclock sync 42m ago"));
  r.st.lora.radio_errors = 2;
  r.st.lora.snr_db = -12.4f;
  CHECK(r.is("lora", "lora: OK, ack 3m ago -71dBm\nsends 152, acks 149, failures 1, "
                     "radio errors 2\nlast ack 3m ago: -71dBm, SNR -12.4dB\nclock sync 42m ago"));
  // Turned itself off after radio errors: what it did before still shows.
  r.st.lora.on = false;
  r.st.lora.err = -705;
  CHECK(r.is("lora", "lora: OFF (radio failed, err -705)\nsends 152, acks 149, failures 1, "
                     "radio errors 2\nlast ack 3m ago: -71dBm, SNR -12.4dB"));
  CHECK(r.fx == Effect::None);
}

static void test_update_command() {
  Rig r;
  CHECK(r.is("update now", "locked - send: pin <code>"));
  CHECK(r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(strstr(r.run("update"), "update now - restarts into Bluetooth update mode") != NULL);
  CHECK(r.fx == Effect::None);
  CHECK(strstr(r.run("update later"), "update now - ") != NULL);
  CHECK(r.fx == Effect::None);
  CHECK(strstr(r.run("UPDATE NOW"), "update mode: saving, then restarting") != NULL);
  CHECK(r.fx == Effect::EnterUpdate);
}

static void test_lora_send() {
  Rig r;
  r.st.lora = lora_on();
  CHECK(r.is("lora send", "locked - send: pin <code>"));
  CHECK(r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(r.is("lora send", "lora: report queued"));
  CHECK(r.fx == Effect::LoraSend);
  CHECK(r.is("LORA  SEND", "lora: report queued"));
  CHECK(r.fx == Effect::LoraSend);
  CHECK(r.is("lora sendd", "lora or lora send"));
  CHECK(r.fx == Effect::None);
  CHECK(r.is("lora send now", "lora or lora send"));
  CHECK(r.fx == Effect::None);
  r.st.lora.on = false;
  r.st.lora.err = kLoraNoChip;
  CHECK(r.is("lora send", "lora: OFF (no radio, err -2)"));
  r.st.lora.err = kLoraHung;
  CHECK(r.is("lora send", "lora: OFF (radio hung)"));
  CHECK(r.fx == Effect::None);
  CHECK(r.fx == Effect::None);
  // Locked, a bad argument still says how to use it.
  Rig q;
  CHECK(q.is("lora x", "lora or lora send"));
}

static void test_output_never_overflows() {
  StatusView st;
  memset(&st, 0, sizeof(st));
  Settings s;
  char buf[9];
  memset(buf, 'X', sizeof(buf));
  format_status(st, s, buf, 8);
  CHECK(strlen(buf) == 7);
  CHECK(buf[8] == 'X');
  char tiny[4];
  memset(tiny, 'X', sizeof(tiny));
  Session sess;
  Settings s2;
  handle_command("help", "2468", s2, sess, st, tiny, 3);
  CHECK(strlen(tiny) == 2);
  CHECK(tiny[3] == 'X');
  handle_command("help", "2468", s2, sess, st, tiny, 0);
  CHECK(tiny[3] == 'X');
}

struct GRig {
  Settings s;
  PinGuard g;
  StatusView st;
  char out[512];
  GRig() { memset(&st, 0, sizeof(st)); out[0] = 0; }
  const char* run(Session& sess, const char* line, uint32_t now, Effect* fx = NULL) {
    Effect e = handle_line(line, kPin, s, sess, g, now, st, out, sizeof(out));
    if (fx) *fx = e;
    return out;
  }
  bool is(Session& sess, const char* line, uint32_t now, const char* reply) {
    return strcmp(run(sess, line, now), reply) == 0;
  }
};

static void test_pin_guard_survives_reconnect() {
  GRig r;
  Session a;
  CHECK(r.is(a, "pin 1", 1000, "wrong pin"));
  CHECK(r.is(a, "PIN 2", 2000, "wrong pin"));
  CHECK(r.is(a, "pin 3", 3000, "wrong pin"));
  CHECK(should_disconnect(a));
  Session b;  // simulated reconnect: fresh session, same guard
  CHECK(!should_disconnect(b));
  CHECK(r.is(b, "pin 2468", 4000, kTooManyTries));  // right code still refused
  CHECK(!b.unlocked);
  CHECK(r.is(b, "  pin   x", 5000, kTooManyTries));
  CHECK(r.is(b, "pinball", 5000, "locked - send: pin <code>"));  // not a pin line
  CHECK(r.is(b, "status", 5000, r.out));
  CHECK(strncmp(r.out, "Little Free Pokemon Center\n", 27) == 0);
  CHECK(r.is(b, "pin 2468", 3000 + 59999, kTooManyTries));
  Effect fx;
  r.run(b, "glow 5", 3000 + 59999, &fx);
  CHECK(fx == Effect::None);
  CHECK(r.is(b, "pin 2468", 3000 + 60000, "unlocked"));  // one try after 60 s
  CHECK(r.g.wrong() == 0);
}

static void test_pin_guard_cooldown_restarts_on_wrong() {
  GRig r;
  Session a;
  r.run(a, "pin 1", 0);
  r.run(a, "pin 2", 0);
  r.run(a, "pin 3", 0);
  Session b;
  CHECK(r.is(b, "pin 9", 60000, "wrong pin"));       // the one allowed try, wrong
  Session c;
  CHECK(r.is(c, "pin 2468", 60001, kTooManyTries));  // cooldown restarted
  CHECK(r.is(c, "pin 2468", 120000, "unlocked"));
}

static void test_pin_guard_correct_resets_and_wrap() {
  GRig r;
  Session a;
  r.run(a, "pin 1", 10, NULL);
  r.run(a, "pin 2", 10, NULL);
  CHECK(r.g.wrong() == 2);
  CHECK(r.is(a, "pin 2468", 10, "unlocked"));
  CHECK(r.g.wrong() == 0);
  // Already unlocked, a wrong pin still counts; unlocked-session right pin does not add.
  r.run(a, "pin 2468", 10, NULL);
  CHECK(r.g.wrong() == 0);
  // Cooldown across the 2^32 ms wrap.
  GRig w;
  Session s1;
  uint32_t t0 = 0xFFFFFFFFu - 1000u;
  w.run(s1, "pin 1", t0);
  w.run(s1, "pin 2", t0);
  w.run(s1, "pin 3", t0);
  Session s2;
  CHECK(w.is(s2, "pin 2468", t0 + 59999u, kTooManyTries));  // wraps past 0
  CHECK(w.is(s2, "pin 2468", t0 + 60000u, "unlocked"));
}

static void test_long_pin_line_does_not_reset_guard() {
  GRig r;
  Session a;
  r.run(a, "pin 1", 100);
  r.run(a, "pin 2", 100);
  CHECK(r.g.wrong() == 2);
  char longline[200];
  strcpy(longline, "pin ");
  for (int i = 4; i < 150; ++i) longline[i] = '9';
  longline[150] = 0;
  r.run(a, longline, 200);
  CHECK(r.g.wrong() == 2);  // neither reset nor counted
  // A right PIN on an already-unlocked session is not a "locked to unlocked" reset either.
  Session b;
  CHECK(r.is(b, "pin 2468", 300, "unlocked"));
  CHECK(r.g.wrong() == 0);
  r.run(b, "pin 7", 400);
  CHECK(r.g.wrong() == 1);
  r.run(b, "pin 2468", 500);
  CHECK(r.g.wrong() == 1);
}

static void test_idle_disconnect() {
  // Notifications on: 3 minutes without received data.
  CHECK(!idle_disconnect(1000u + 179999u, 1000u, 1000u, true));
  CHECK(idle_disconnect(1000u + 180000u, 1000u, 1000u, true));
  CHECK(!idle_disconnect(1000u + 300000u, 1000u, 1000u + 200000u, true));  // recent rx
  // Notifications never enabled: 30 s from connect.
  CHECK(!idle_disconnect(1000u + 29999u, 1000u, 1000u, false));
  CHECK(idle_disconnect(1000u + 30000u, 1000u, 1000u, false));
  // Across the 2^32 wrap.
  uint32_t t0 = 0xFFFFFFFFu - 100u;
  CHECK(!idle_disconnect(t0 + 29999u, t0, t0, false));
  CHECK(idle_disconnect(t0 + 30000u, t0, t0, false));
}

static void test_pin_text_check() {
  CHECK(pin_is_valid("246813"));
  CHECK(pin_is_valid("1234"));
  CHECK(!pin_is_valid("123"));
  CHECK(!pin_is_valid(""));
  CHECK(pin_is_valid("12345678901234567890"));    // 20
  CHECK(!pin_is_valid("123456789012345678901"));  // 21
  CHECK(!pin_is_valid("12 34"));
  CHECK(!pin_is_valid("12\t34"));
}

static uint32_t g_dawn_ms = 0;

static void fill_days(History& h, int days) {
  for (int d = 0; d < days; ++d) {
    for (int i = 0; i < d + 1; ++i) h.on_visit(i == 0);
    h.on_battery(3.70f + 0.01f * (float)d, Tier::Normal);
    g_dawn_ms += 24u * kHour;
    h.on_dawn(g_dawn_ms);
  }
}

static void test_history_command() {
  Rig r;
  History h;
  r.st.history = &h;
  // Readable without the PIN, like status.
  CHECK(r.is("history",
             "today: 0 visits, 0 after dark partial\n"
             "no full days yet\n"
             "total: 0 visits (0 after dark), 0 days, 0 days with a restart"));
  CHECK(r.fx == Effect::None);
  fill_days(h, 3);  // day(3) = 1 visit (partial), day(2) = 2, day(1) = 3
  h.on_visit(true);
  h.on_battery(3.80f, Tier::Saver);
  CHECK(r.is("h",
             "today: 1 visit, 1 after dark, 3.80-3.80V saver\n"
             "-1: 3 visits, 1 after dark, 3.72-3.72V\n"
             "-2: 2 visits, 1 after dark, 3.71-3.71V\n"
             "-3: 1 visit, 1 after dark, 3.70-3.70V partial\n"
             "total: 7 visits (4 after dark), 3 days, 0 days with a restart"));
  CHECK(r.is("HISTORY 2",
             "-2: 2 visits, 1 after dark, 3.71-3.71V\n"
             "-3: 1 visit, 1 after dark, 3.70-3.70V partial\n"
             "total: 7 visits (4 after dark), 3 days, 0 days with a restart"));
  CHECK(r.is("history 4",
             "only 3 days logged so far\n"
             "total: 7 visits (4 after dark), 3 days, 0 days with a restart"));
  CHECK(r.is("history 0", "history <1-364> or history clear"));
  CHECK(r.is("history 365", "history <1-364> or history clear"));
  CHECK(r.is("history x", "history <1-364> or history clear"));
  CHECK(r.is("history 1 2", "history <1-364> or history clear"));
}

static void test_history_pages_of_seven() {
  Rig r;
  History h;
  r.st.history = &h;
  fill_days(h, 20);
  r.run("history");
  CHECK(strstr(r.out, "\n-7: ") != NULL);
  CHECK(strstr(r.out, "\n-8: ") == NULL);
  r.run("history 8");
  CHECK(strncmp(r.out, "-8: ", 4) == 0);
  CHECK(strstr(r.out, "\n-14: ") != NULL);
  CHECK(strstr(r.out, "\n-15: ") == NULL);
  CHECK(strstr(r.out, "today") == NULL);
  r.run("history 18");  // only days 18-20 exist
  CHECK(strncmp(r.out, "-18: ", 5) == 0);
  CHECK(strstr(r.out, "\n-20: ") != NULL);
  CHECK(strstr(r.out, "\n-21: ") == NULL);
}

static void test_history_no_reading_and_no_dawn() {
  Rig r;
  History h;
  r.st.history = &h;
  h.on_visit(false);
  h.check_day_length(kMaxDayMs);
  CHECK(r.is("history 1",
             "-1: 1 visit, 0 after dark partial no dawn\n"
             "total: 1 visit (0 after dark), 1 day, 0 days with a restart"));
  HistoryLog log = h.log();
  log.rec[0].worst_tier = (uint8_t)Tier::DoorOnly;
  log.rec[0].vmin = battery_code(3.45f);
  log.rec[0].vmax = battery_code(3.52f);
  History g;
  g.restore(log, 0);
  r.st.history = &g;
  CHECK(r.is("history 1",
             "-1: 1 visit, 0 after dark, 3.45-3.52V door-only partial no dawn\n"
             "total: 1 visit (0 after dark), 1 day, 1 day with a restart"));
}

static void test_weeks_command() {
  Rig r;
  History h;
  r.st.history = &h;
  CHECK(r.is("weeks",
             "no full days yet\n"
             "total: 0 visits (0 after dark), 0 days, 0 days with a restart"));
  fill_days(h, 10);  // day(1) = 10 visits ... day(10) = 1 visit
  h.on_battery(3.0f, Tier::Off);  // today only: not in any week
  CHECK(r.is("weeks",
             "wk -1: 49 visits, 7 after dark, 3.73-3.79V\n"
             "wk -2: 6 visits, 3 after dark, 3.70-3.72V (3 days)\n"
             "total: 55 visits (10 after dark), 10 days, 0 days with a restart"));
  CHECK(r.is("weeks 2",
             "wk -2: 6 visits, 3 after dark, 3.70-3.72V (3 days)\n"
             "total: 55 visits (10 after dark), 10 days, 0 days with a restart"));
  CHECK(r.is("weeks 3",
             "only 10 days logged so far\n"
             "total: 55 visits (10 after dark), 10 days, 0 days with a restart"));
  CHECK(r.is("weeks 0", "weeks <1-52>"));
  CHECK(r.is("weeks 53", "weeks <1-52>"));
  CHECK(r.is("Weeks 1 x", "weeks <1-52>"));
  fill_days(h, 100);
  r.run("weeks");
  CHECK(strstr(r.out, "\nwk -8: ") != NULL);
  CHECK(strstr(r.out, "\nwk -9: ") == NULL);
  r.run("weeks 9");
  CHECK(strncmp(r.out, "wk -9: ", 7) == 0);
  CHECK(strstr(r.out, "\nwk -16: ") != NULL);  // days 106-110 of 110: 5 days
  CHECK(strstr(r.out, "(5 days)") != NULL);
}

static void test_history_clear_needs_pin() {
  Rig r;
  History h;
  r.st.history = &h;
  CHECK(r.is("history clear", "locked - send: pin <code>"));
  CHECK(r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(r.is("History CLEAR", "history cleared"));
  CHECK(r.fx == Effect::ClearHistory);
}

static void test_history_without_log() {
  Rig r;  // st.history is NULL
  CHECK(r.is("history", "no history"));
  CHECK(r.is("weeks", "no history"));
}

// The longest page any command can produce fits the buffer the sketch passes, untruncated.
static void test_history_pages_fit_reply_buffer() {
  static HistoryLog log;
  log.total_visits = 0xFFFFFFFFu;
  log.total_dark_visits = 0xFFFFFFFFu;
  log.days = 0xFFFFFFFFu;
  log.restart_days = 0xFFFEu;
  log.count = kHistoryDays;
  for (uint16_t i = 0; i < kHistoryDays; ++i) {
    DayRecord& d = log.rec[i];
    d.visits = 0xFFFFu;
    d.dark_visits = 0xFFFFu;
    d.vmin = 1;
    d.vmax = 255;
    d.worst_tier = (uint8_t)Tier::DoorOnly;
    d.flags = kDayPartial | kDayNoDawn;
  }
  static History h;
  h.restore(log, 0);
  for (int i = 0; i < 0x10000; ++i) h.on_visit(true);
  h.on_battery(2.0f, Tier::DoorOnly);
  h.on_battery(6.0f, Tier::DoorOnly);
  StatusView st;
  memset(&st, 0, sizeof(st));
  st.history = &h;
  Settings s;
  Session sess;
  static char big[4096];
  static char fit[kReplyMax];
  size_t longest = 0;
  char line[16];
  for (int page = 0; page <= kHistoryDays + 52; ++page) {
    if (page == 0) snprintf(line, sizeof(line), "history");
    else if (page <= kHistoryDays) snprintf(line, sizeof(line), "history %d", page);
    else snprintf(line, sizeof(line), "weeks %d", page - kHistoryDays);
    handle_command(line, kPin, s, sess, st, big, sizeof(big));
    handle_command(line, kPin, s, sess, st, fit, sizeof(fit));
    if (strlen(big) > longest) longest = strlen(big);
    CHECK(strcmp(big, fit) == 0);
  }
  handle_command("help", kPin, s, sess, st, big, sizeof(big));
  CHECK(strlen(big) < kReplyMax);
  st.dark_known = true;
  st.panel_v = 99.99f;
  st.battery_v = 99.99f;
  st.tier = Tier::DoorOnly;
  st.level = 1.0f;
  st.door_open = st.door_stuck = true;
  st.visits.today = st.visits.yesterday = st.visits.total = 0xFFFFFFFFu;
  st.temp_c = -40.0f;
  st.uptime_s = 0xFFFFFFFFu;
  st.reset_reason = kResetDog;
  st.settings_unsaved = st.history_unsaved = st.save_failed = st.times_unsaved = true;
  st.clock_set = true;
  st.clock_std_s = std_from_local(2055, 12, 31, 23, 59);
  s.glow_hours = 15;
  s.door_reversed = 1;
  st.lora.on = true;
  st.lora.acked = true;
  st.lora.ack_age_s = 0xFFFFFFFFu;
  st.lora.rssi_dbm = -32768;
  handle_command("status", kPin, s, sess, st, big, sizeof(big));
  CHECK(strlen(big) < kReplyMax);
  st.lora.sends = st.lora.acks = st.lora.failures = st.lora.radio_errors = 0xFFFFFFFFu;
  st.lora.snr_db = -1e30f;
  st.lora.synced = true;
  st.lora.sync_age_s = 0xFFFFFFFFu;
  handle_command("lora", kPin, s, sess, st, big, sizeof(big));
  handle_command("lora", kPin, s, sess, st, fit, sizeof(fit));
  CHECK(strcmp(big, fit) == 0 && strlen(big) < kReplyMax);
  printf("longest history/weeks page: %u of %u bytes\n", (unsigned)longest, (unsigned)kReplyMax);
}

static void test_reset_reason_names() {
  CHECK(strcmp(reset_reason_name(0), "power-on") == 0);
  CHECK(strcmp(reset_reason_name(kResetPinReset), "reset pin") == 0);
  CHECK(strcmp(reset_reason_name(kResetDog), "watchdog") == 0);
  CHECK(strcmp(reset_reason_name(kResetSoftware), "software") == 0);
  CHECK(strcmp(reset_reason_name(kResetDog | kResetPinReset), "watchdog") == 0);  // most telling bit
  CHECK(strcmp(reset_reason_name(kResetSoftware | kResetPinReset), "software") == 0);
  CHECK(strcmp(reset_reason_name(1u << 3), "other") == 0);    // CPU lockup
  CHECK(strcmp(reset_reason_name(1u << 16), "other") == 0);   // wake from System OFF
}

static void test_flash_save_due() {
  CHECK(!flash_save_due(false, false, 0, 0, 0));       // nothing to save
  CHECK(flash_save_due(true, false, 0, 0, 0));
  CHECK(!flash_save_due(true, true, 0, 0, 0));         // never while connected
  CHECK(!flash_save_due(true, false, 1, 1000 + kSaveRetryMs - 1, 1000));  // 1 failure: wait 10 min
  CHECK(flash_save_due(true, false, 1, 1000 + kSaveRetryMs, 1000));
  CHECK(!flash_save_due(true, false, 2, 1000 + 2 * kSaveRetryMs - 1, 1000));  // 2: 20 min
  CHECK(flash_save_due(true, false, 2, 1000 + 2 * kSaveRetryMs, 1000));
  uint32_t failed = 0xFFFFFFFFu - 1000u;                // retry timer across the wrap
  CHECK(!flash_save_due(true, false, 3, failed + 4u * kSaveRetryMs - 1u, failed));
  CHECK(flash_save_due(true, false, 3, failed + 4u * kSaveRetryMs, failed));
  CHECK(!flash_save_due(true, false, 255, failed + kSaveRetryMaxMs - 1u, failed));
  CHECK(flash_save_due(true, false, 255, failed + kSaveRetryMaxMs, failed));
}

static void test_save_retry_backoff() {
  CHECK(save_retry_ms(0) == 0);
  CHECK(save_retry_ms(1) == 10u * 60000u);
  CHECK(save_retry_ms(2) == 20u * 60000u);
  CHECK(save_retry_ms(3) == 40u * 60000u);
  CHECK(save_retry_ms(8) == 1280u * 60000u);
  CHECK(save_retry_ms(9) == 24u * 3600000u);   // capped at a day
  CHECK(save_retry_ms(10) == 24u * 3600000u);
  CHECK(save_retry_ms(255) == kSaveRetryMaxMs);
  // A save that fails forever: at most a few dozen flash attempts in the first week.
  uint32_t t = 0, attempts = 0;
  uint8_t failures = 0;
  for (uint32_t now = 0; now < 7u * 24u * 3600000u; now += 60000u) {
    if (flash_save_due(true, false, failures, now, t)) {
      ++attempts;
      t = now;
      if (failures < 255) ++failures;
    }
  }
  CHECK(attempts <= 16);
  printf("failing save, attempts in a week: %u\n", (unsigned)attempts);
}

static void test_save_wait_disconnect() {
  CHECK(!save_wait_disconnect(false, 10u * kSaveWaitMaxMs, 0, false));  // nothing held up
  CHECK(!save_wait_disconnect(true, kSaveWaitMaxMs - 1, 0, false));
  CHECK(save_wait_disconnect(true, kSaveWaitMaxMs, 0, false));
  CHECK(!save_wait_disconnect(true, kSaveWaitMaxMs, 0, true));   // let the reply finish first
  uint32_t since = 0xFFFFFFFFu - 5000u;                          // across the wrap
  CHECK(!save_wait_disconnect(true, since + kSaveWaitMaxMs - 1u, since, false));
  CHECK(save_wait_disconnect(true, since + kSaveWaitMaxMs, since, false));
}

static const char kNoClock[] = "clock not set - send: time YYYY-MM-DD HH:MM";
static const char kTimeUsage[] = "time YYYY-MM-DD HH:MM (24-hour)";

static void test_time_command() {
  Rig r;
  CHECK(r.is("time", kNoClock));
  CHECK(r.fx == Effect::None);
  r.st.clock_set = true;
  r.st.clock_std_s = 57177720u;
  CHECK(r.is("TIME", "clock: Sat 2026-10-24 19:42"));  // reading needs no PIN
  CHECK(r.fx == Effect::None);
  CHECK(r.is("time 2026-10-24 19:42", "locked - send: pin <code>"));
  CHECK(r.fx == Effect::None && r.clock == 0);
  r.run("pin 2468");
  CHECK(r.is("time 2026-10-24 19:42", "clock set: Sat 2026-10-24 19:42"));
  CHECK(r.fx == Effect::SetClock && r.clock == 57177720u);
  r.st.untimed = 3;
  CHECK(r.is("  Time  2026-2-3   7:05 ", "clock set: Tue 2026-02-03 07:05, dated 3 earlier visits"));
  CHECK(r.fx == Effect::SetClock && r.clock == std_from_local(2026, 2, 3, 7, 5));
  r.st.untimed = 1;
  CHECK(r.is("time 2028-02-29 23:59", "clock set: Tue 2028-02-29 23:59, dated 1 earlier visit"));
  CHECK(r.clock == std_from_local(2028, 2, 29, 23, 59));
  r.st.untimed = 0;
  CHECK(r.is("time 2025-01-01 0:00", "clock set: Wed 2025-01-01 00:00"));
  CHECK(r.clock == 0);
  CHECK(r.is("time 2055-12-31 23:59", "clock set: Fri 2055-12-31 23:59"));
  CHECK(r.is("time 2026-11-01 1:30", "clock set: Sun 2026-11-01 01:30"));  // reads as daylight
  CHECK(r.clock == std_from_local(2026, 11, 1, 0, 30) + 3600u);
  static const char* const kBad[] = {
      "time 2026-02-30 12:00", "time 2024-06-01 12:00", "time 2056-01-01 00:00",
      "time 2026-10-24 24:00", "time 2026-10-24 19",    "time 2026-10-24 19:",
      "time 2026-10-24 19:5",  "time 2026-10-24 19:42 x", "time 2026-10-24",
      "time 2027-02-29 08:00", "time 2026-02-29 08:00", "time 26-10-24 19:42",
      "time 02026-10-24 19:42", "time 2026-010-24 19:42", "time 2026-10-024 19:42",
      "time 2026-10-24 019:42", "time 2026-10-24 19:420", "time 2026-13-01 00:00",
      "time 2026-00-10 00:00", "time 2026-10-00 00:00", "time 2026-10-24 19:60",
      "time 2026/10/24 19:42", "time 2026-10-24 19.42", "time -2026-10-24 19:42",
      "time 2026-10-24 +9:42", "time 2026-10-24 :42",   "time 2026--24 19:42",
      "time x y",              "time 2026-10-24-1 19:42", "time 2026-10-24 19:42:00"};
  for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) {
    r.clock = 12345;
    bool ok = r.is(kBad[i], kTimeUsage) && r.fx == Effect::None && r.clock == 12345;
    if (!ok) printf("bad time accepted or wrong reply: \"%s\" -> \"%s\"\n", kBad[i], r.out);
    CHECK(ok);
  }
  // Locked, a malformed set is still refused as locked first.
  Rig q;
  CHECK(q.is("time 2026-02-30 12:00", "locked - send: pin <code>"));
  // Other commands still reject a second argument.
  q.run("pin 2468");
  CHECK(q.is("glow 3 4", "glow must be 0-100"));
  CHECK(q.is("hold 30 30", "hold must be 5-120"));
  // The default out-parameter is optional.
  Settings s2;
  Session sess;
  sess.unlocked = true;
  char out[64];
  CHECK(handle_command("time 2026-10-24 19:42", kPin, s2, sess, q.st, out, sizeof(out)) ==
        Effect::SetClock);
}

static void test_time_through_handle_line() {
  Settings s;
  PinGuard g;
  StatusView st;
  memset(&st, 0, sizeof(st));
  Session sess;
  char out[128];
  uint32_t clock = 0;
  handle_line("pin 2468", kPin, s, sess, g, 0, st, out, sizeof(out), &clock);
  CHECK(handle_line("time 2026-10-24 19:42", kPin, s, sess, g, 0, st, out, sizeof(out), &clock) ==
        Effect::SetClock);
  CHECK(clock == 57177720u);
  CHECK(handle_line("time 2026-10-24 19:43", kPin, s, sess, g, 0, st, out, sizeof(out)) ==
        Effect::SetClock);
}

static void test_visits_command() {
  Rig r;
  CHECK(r.is("visits", "no visit times"));
  CHECK(r.is("when", "no visit times"));
  CHECK(r.is("when all", "no visit times"));
  ArraySource none(NULL, 0);
  r.st.visits_src = &none;
  CHECK(r.is("visits", "no timed visits yet - set the clock: time YYYY-MM-DD HH:MM"));
  r.st.untimed = 4;
  CHECK(r.is("visits", "no timed visits yet - set the clock: time YYYY-MM-DD HH:MM"));
  r.st.clock_set = true;
  r.st.untimed = 0;
  CHECK(r.is("visits", "no timed visits yet"));
  CHECK(r.is("visits 2", "no timed visits yet"));
  static const uint32_t three[] = {at(2026, 10, 24, 19, 42, 26, true),
                                   at(2026, 10, 24, 16, 5, 9, false),
                                   at(2026, 10, 23, 21, 30, kVisitStuck, true)};
  ArraySource src(three, 3);
  r.st.visits_src = &src;
  const char* page =
      "visits 1-3 of 3, newest first:\n"
      "Sat 10-24 19:42 2m10s dark\n"
      "Sat 10-24 16:05 45s\n"
      "Fri 10-23 21:30 10m+ dark";
  CHECK(r.is("visits", page));
  CHECK(r.fx == Effect::None);
  CHECK(r.is("VISITS 1", page));
  r.st.untimed = 3;
  CHECK(strncmp(r.run("visits"), page, strlen(page)) == 0);
  CHECK(strcmp(r.out + strlen(page), "\n3 visits wait for the clock - send time") == 0);
  r.st.untimed = 1;
  r.run("visits");
  CHECK(strcmp(r.out + strlen(page), "\n1 visit waits for the clock - send time") == 0);
  r.st.untimed = 0;
  CHECK(r.is("visits 2", "only 1 page"));
  CHECK(r.is("visits 9999", "only 1 page"));
  CHECK(r.is("visits 0", "visits <1-9999>"));
  CHECK(r.is("visits 10000", "visits <1-9999>"));
  CHECK(r.is("visits x", "visits <1-9999>"));
  CHECK(r.is("visits 1 2", "visits <1-9999>"));
  // Every duration form, and an invalid code is skipped.
  static const uint32_t forms[] = {at(2026, 1, 5, 8, 3, 0, false), at(2026, 1, 5, 8, 2, 11, false),
                                   0u,
                                   at(2026, 1, 5, 8, 1, 12, false), at(2026, 1, 5, 8, 0, 13, true),
                                   at(2026, 1, 5, 7, 59, 126, false)};
  ArraySource fs(forms, 6);
  r.st.visits_src = &fs;
  CHECK(r.is("visits",
             "visits 1-6 of 6, newest first:\n"
             "Mon 01-05 08:03 0s\n"
             "Mon 01-05 08:02 55s\n"
             "Mon 01-05 08:01 1m00s\n"
             "Mon 01-05 08:00 1m05s dark\n"
             "Mon 01-05 07:59 10m30s"));
}

static void test_visits_pages() {
  Rig r;
  r.st.clock_set = true;
  static uint32_t codes[45];
  uint32_t t = std_from_local(2026, 10, 24, 19, 0);
  for (int i = 0; i < 45; ++i) codes[i] = visit_code(t - (uint32_t)i * 3600u, 1, false);
  ArraySource src(codes, 45);
  r.st.visits_src = &src;
  r.run("visits");
  CHECK(starts(r.out, "visits 1-20 of 45, newest first:\nSat 10-24 19:00 5s\nSat 10-24 18:00 5s\n"));
  int lines = 0;
  for (const char* p = r.out; *p; ++p) lines += (*p == '\n');
  CHECK(lines == 20);
  r.run("visits 2");
  CHECK(starts(r.out, "visits 21-40 of 45, newest first:\nFri 10-23 23:00 5s\n"));
  r.run("visits 3");
  CHECK(strcmp(r.out,
               "visits 41-45 of 45, newest first:\n"
               "Fri 10-23 03:00 5s\n"
               "Fri 10-23 02:00 5s\n"
               "Fri 10-23 01:00 5s\n"
               "Fri 10-23 00:00 5s\n"
               "Thu 10-22 23:00 5s") == 0);
  CHECK(r.is("visits 4", "only 3 pages"));
  // A full page with the footer fits the reply buffer.
  static uint32_t worst[40];
  for (int i = 0; i < 40; ++i) worst[i] = at(2055, 12, 31, 23, 59, 126, true);
  ArraySource w(worst, 40);
  r.st.visits_src = &w;
  r.st.untimed = 0xFFFFFFFFu;
  r.run("visits 2");
  CHECK(strlen(r.out) < kReplyMax - 1);
  CHECK(strstr(r.out, "\n4294967295 visits wait for the clock - send time") != NULL);
}

// The fixture: now is Sat 2026-10-24 20:00 daylight time.
static const uint32_t kWhen[] = {
    at(2026, 10, 24, 19, 42, 26, true),  at(2026, 10, 24, 19, 5, 9, false),
    at(2026, 10, 24, 16, 5, 9, false),   at(2026, 10, 23, 21, 30, kVisitStuck, true),
    at(2026, 10, 23, 19, 10, 6, false),  at(2026, 10, 21, 7, 15, 13, false),
    at(2026, 10, 12, 19, 55, 8, false),  at(2026, 10, 4, 12, 0, 4, false),
    at(2026, 9, 18, 19, 30, 10, false)};

static void when_rig(Rig& r, const ArraySource* src) {
  r.st.visits_src = src;
  r.st.clock_set = true;
  r.st.clock_std_s = std_from_local(2026, 10, 24, 20, 0);
}

static void test_when_command() {
  Rig r;
  ArraySource src(kWhen, 9);
  when_rig(r, &src);
  CHECK(r.is("when",
             "when, last 30 days: 8 visits\n"
             " 0              0\n"
             " 1              0\n"
             " 2              0\n"
             " 3              0\n"
             " 4              0\n"
             " 5              0\n"
             " 6              0\n"
             " 7 ###          1\n"
             " 8              0\n"
             " 9              0\n"
             "10              0\n"
             "11              0\n"
             "12 ###          1\n"
             "13              0\n"
             "14              0\n"
             "15              0\n"
             "16 ###          1\n"
             "17              0\n"
             "18              0\n"
             "19 ############ 4\n"
             "20              0\n"
             "21 ###          1\n"
             "22              0\n"
             "23              0\n"
             "Mo 1 Tu 0 We 1 Th 0 Fr 2 Sa 3 Su 1\n"
             "busiest: 19-20h, Sat\n"
             "typical stay 45s"));
  CHECK(r.fx == Effect::None);
  CHECK(src.reads >= 1);
  CHECK(r.is("when 30", r.out));
  CHECK(r.is("when 7",
             "when, last 7 days: 6 visits\n"
             " 0              0\n"
             " 1              0\n"
             " 2              0\n"
             " 3              0\n"
             " 4              0\n"
             " 5              0\n"
             " 6              0\n"
             " 7 ####         1\n"
             " 8              0\n"
             " 9              0\n"
             "10              0\n"
             "11              0\n"
             "12              0\n"
             "13              0\n"
             "14              0\n"
             "15              0\n"
             "16 ####         1\n"
             "17              0\n"
             "18              0\n"
             "19 ############ 3\n"
             "20              0\n"
             "21 ####         1\n"
             "22              0\n"
             "23              0\n"
             "Mo 0 Tu 0 We 1 Th 0 Fr 2 Sa 3 Su 0\n"
             "busiest: 19-20h, Sat\n"
             "typical stay 45s"));
  r.run("when 1");  // from Fri 20:00: the two Saturday evenings, Sat 16:05 and Fri 21:30
  CHECK(starts(r.out, "when, last 1 day: 4 visits\n"));
  CHECK(strstr(r.out, "\nMo 0 Tu 0 We 0 Th 0 Fr 1 Sa 3 Su 0\n") != NULL);
  CHECK(strstr(r.out, "\ntypical stay 45s") != NULL);  // 2m10s, 45s, 45s: the 10m+ is left out
  r.run("when 365");
  CHECK(starts(r.out, "when, last 365 days: 9 visits (timed visits start 37 days ago)\n"));
  CHECK(r.is("when 0", "when <1-365> or when all"));
  CHECK(r.is("when 366", "when <1-365> or when all"));
  CHECK(r.is("when x", "when <1-365> or when all"));
  CHECK(r.is("when 7 x", "when <1-365> or when all"));
  CHECK(r.is("when all x", "when <1-365> or when all"));
}

static void test_when_start_note_and_median() {
  Rig r;
  ArraySource three(kWhen, 3);  // the oldest is Sat 16:05, 3 h 55 min ago
  when_rig(r, &three);
  r.run("when");
  CHECK(starts(r.out, "when, last 30 days: 3 visits (timed visits start 1 day ago)\n"));
  ArraySource six(kWhen, 6);  // the oldest is Wed 07:15, 3 days 12 h 45 min ago
  when_rig(r, &six);
  r.run("when 7");
  CHECK(starts(r.out, "when, last 7 days: 6 visits (timed visits start 4 days ago)\n"));
  r.run("when 3");
  CHECK(starts(r.out, "when, last 3 days: 5 visits\n"));  // older records exist
  // An even count takes the lower middle: 30s, 45s, 1m05s, 2m10s -> 45s.
  static const uint32_t even[] = {kWhen[0], kWhen[1], kWhen[3], kWhen[4], kWhen[5]};
  ArraySource e(even, 5);
  when_rig(r, &e);
  r.run("when 7");
  CHECK(strstr(r.out, "\ntypical stay 45s") != NULL);
  // Only left-open visits: no typical stay.
  static const uint32_t stuck[] = {at(2026, 10, 24, 9, 0, kVisitStuck, false),
                                   at(2026, 10, 23, 9, 0, kVisitStuck, false)};
  ArraySource st(stuck, 2);
  when_rig(r, &st);
  r.run("when");
  CHECK(strstr(r.out, "typical stay") == NULL);
  CHECK(strstr(r.out, "\nbusiest: 9-10h, Fri") != NULL);  // a tie goes to the earliest
  // A record that is not a valid code is skipped.
  static const uint32_t holey[] = {kWhen[0], 0u, kWhen[1]};
  ArraySource h(holey, 3);
  when_rig(r, &h);
  r.run("when");
  CHECK(starts(r.out, "when, last 30 days: 2 visits (timed visits start 1 day ago)\n"));
}

static void test_when_needs_clock_and_empty() {
  Rig r;
  ArraySource src(kWhen, 9);
  when_rig(r, &src);
  ArraySource old(kWhen + 7, 2);  // Oct 4 and Sep 18 only
  r.st.visits_src = &old;
  CHECK(r.is("when 7", "no timed visits in the last 7 days"));
  CHECK(r.is("when 1", "no timed visits in the last 1 day"));
  ArraySource none(NULL, 0);
  r.st.visits_src = &none;
  CHECK(r.is("when", "no timed visits in the last 30 days"));
  r.st.visits_src = &src;
  r.st.clock_set = false;
  CHECK(r.is("when", kNoClock));
  CHECK(r.is("when 7", kNoClock));
  History h;
  r.st.history = &h;
  CHECK(r.is("when all", "no timed visits yet"));  // works without the clock
}

static void test_when_all() {
  Rig r;
  ArraySource none(NULL, 0);
  r.st.visits_src = &none;
  History h;
  r.st.history = &h;
  for (int i = 0; i < 3; ++i) h.on_timed_visit(5, 19);
  h.on_timed_visit(4, 21);
  h.on_timed_visit(0, 7);
  h.on_timed_visit(0, 7);
  CHECK(r.is("WHEN ALL",
             "when, all time: 6 visits\n"
             " 0              0\n"
             " 1              0\n"
             " 2              0\n"
             " 3              0\n"
             " 4              0\n"
             " 5              0\n"
             " 6              0\n"
             " 7 ########     2\n"
             " 8              0\n"
             " 9              0\n"
             "10              0\n"
             "11              0\n"
             "12              0\n"
             "13              0\n"
             "14              0\n"
             "15              0\n"
             "16              0\n"
             "17              0\n"
             "18              0\n"
             "19 ############ 3\n"
             "20              0\n"
             "21 ####         1\n"
             "22              0\n"
             "23              0\n"
             "Mo 2 Tu 0 We 0 Th 0 Fr 1 Sa 3 Su 0\n"
             "busiest: 19-20h, Sat"));
  h.on_timed_visit(0, 7);  // 7 h ties 19 h at 3 visits; Monday ties Saturday
  r.run("when all");
  CHECK(strstr(r.out, "\nbusiest: 7-8h, Mon") != NULL);
  h.on_timed_visit(6, 23);
  h.on_timed_visit(6, 23);
  h.on_timed_visit(6, 23);
  h.on_timed_visit(6, 23);
  r.run("when all");
  CHECK(strstr(r.out, "\nbusiest: 23-24h, Sun") != NULL);
  r.st.history = NULL;
  CHECK(r.is("when all", "no history"));
}

// The longest `when` replies fit the buffer the sketch passes, untruncated.
static void test_when_worst_case_size() {
  static HistoryLog log;
  for (int w = 0; w < 7; ++w)
    for (int hr = 0; hr < 24; ++hr) log.by_hour[w][hr] = 0xFFFFu;
  static History h;
  h.restore(log, 0);
  StatusView st;
  memset(&st, 0, sizeof(st));
  ArraySource none(NULL, 0);
  st.visits_src = &none;
  st.history = &h;
  Settings s;
  Session sess;
  static char big[4096];
  static char fit[kReplyMax];
  handle_command("when all", kPin, s, sess, st, big, sizeof(big));
  handle_command("when all", kPin, s, sess, st, fit, sizeof(fit));
  CHECK(strcmp(big, fit) == 0);
  CHECK(strlen(big) < kReplyMax - 1);
  CHECK(starts(big, "when, all time: 11009880 visits\n"));
  CHECK(strstr(big, "\nMo 1572840 Tu 1572840 ") != NULL);
  size_t longest = strlen(big);
  // A full file and RAM buffer (2560 codes) over 365 days, every hour busy, a start note and
  // the longest stay.
  static uint32_t codes[kVisitFileMax + kUnsavedMax];
  uint32_t now = std_from_local(2026, 10, 24, 20, 0);
  uint32_t n = kVisitFileMax + kUnsavedMax;
  for (uint32_t i = 0; i < n; ++i) {
    codes[i] = visit_code(now - 3600u - i * (363u * 86400u / n), (uint8_t)(i % 127u), true);
  }
  ArraySource full(codes, n);
  st.visits_src = &full;
  st.clock_set = true;
  st.clock_std_s = now;
  handle_command("when 365", kPin, s, sess, st, big, sizeof(big));
  handle_command("when 365", kPin, s, sess, st, fit, sizeof(fit));
  CHECK(strcmp(big, fit) == 0);
  CHECK(strlen(big) < kReplyMax - 1);
  CHECK(starts(big, "when, last 365 days: 2560 visits (timed visits start 363 days ago)\n"));
  CHECK(strstr(big, "\ntypical stay ") != NULL);
  CHECK(full.reads <= n / 32u + 1u);  // read in chunks, not one code at a time
  if (strlen(big) > longest) longest = strlen(big);
  printf("longest when reply: %u of %u bytes\n", (unsigned)longest, (unsigned)kReplyMax);
}

static void test_reply_chunks_end_at_lines() {
  const char* r = "sky: DARK\nbattery: 3.99V 79% NORMAL\n";
  CHECK(lfl::reply_chunk_len(r, strlen(r), 20) == 10);        // "sky: DARK\n": stops at the line end
  CHECK(lfl::reply_chunk_len(r + 10, strlen(r) - 10, 20) == 20);  // a long line still splits at 20
  CHECK(lfl::reply_chunk_len(r + 30, strlen(r) - 30, 20) == 6);   // "ORMAL\n"
  CHECK(lfl::reply_chunk_len("ab", 2, 20) == 2);
  CHECK(lfl::reply_chunk_len("\n", 1, 20) == 1);
  CHECK(lfl::reply_chunk_len("abc", 3, 0) == 0);
}

int main() {
  test_long_pin_line_does_not_reset_guard();
  test_idle_disconnect();
  test_pin_text_check();
  test_pin_guard_survives_reconnect();
  test_pin_guard_cooldown_restarts_on_wrong();
  test_pin_guard_correct_resets_and_wrap();
  test_help_and_unknown();
  test_locked_until_pin();
  test_pin_lockout();
  test_each_setter();
  test_door_shut_learns_the_contact();
  test_rejects_messy_input();
  test_dusk_calibrates();
  test_status_format();
  test_power_commands();
  test_timeout_command();
  test_old_settings_file_still_loads();
  test_status_lora_line();
  test_lora_command();
  test_lora_send();
  test_update_command();
  test_output_never_overflows();
  test_history_command();
  test_history_pages_of_seven();
  test_history_no_reading_and_no_dawn();
  test_weeks_command();
  test_history_clear_needs_pin();
  test_history_without_log();
  test_history_pages_fit_reply_buffer();
  test_reset_reason_names();
  test_flash_save_due();
  test_save_retry_backoff();
  test_save_wait_disconnect();
  test_time_command();
  test_time_through_handle_line();
  test_visits_command();
  test_visits_pages();
  test_when_command();
  test_when_start_note_and_median();
  test_when_needs_clock_and_empty();
  test_when_all();
  test_reply_chunks_end_at_lines();
  test_when_worst_case_size();
  return check_report();
}
