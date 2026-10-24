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
  char out[512];
  Effect fx;
  Rig() : fx(Effect::None) {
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
    fx = handle_command(line, kPin, s, sess, st, out, sizeof(out));
    return out;
  }
  bool is(const char* line, const char* reply) { return strcmp(run(line), reply) == 0; }
};

static void test_help_and_unknown() {
  Rig r;
  CHECK(r.is("help", "cmds: status, history [N|clear], weeks [N], pin <code>, glow <0-100>, open <1-100>, hours <0-15/24>, hold <5-120>, dusk, dark <V>, light <V>, preview, defaults"));
  CHECK(r.fx == Effect::None);
  r.run("pin 2468");
  CHECK(r.is("frobnicate", "? unknown command - send help"));
  CHECK(r.fx == Effect::None);
  CHECK(r.is("HELP", "cmds: status, history [N|clear], weeks [N], pin <code>, glow <0-100>, open <1-100>, hours <0-15/24>, hold <5-120>, dusk, dark <V>, light <V>, preview, defaults"));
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
  CHECK(strncmp(q.run("status"), "Little Library\n", 15) == 0);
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
  Settings s;
  char out[512];
  format_status(st, s, out, sizeof(out));
  CHECK(strcmp(out,
               "Little Library\n"
               "sky: DARK  panel 0.84V (dark<1.20 light>3.00)\n"
               "battery: 3.90V 65% normal\n"
               "lights: 20% door closed\n"
               "set: glow 20% open 70% hours all-night hold 20s\n"
               "visits: today 3, yesterday 7, total 41\n"
               "temp 9C, up 3d04h12m, last reset: power-on\n") == 0);
  st.reset_reason = kResetDog;
  st.settings_unsaved = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings\ntemp 9C, up 3d04h12m, last reset: watchdog\n") != NULL);
  st.history_unsaved = true;
  st.save_failed = true;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: settings, history\nlast save failed\ntemp") != NULL);
  st.settings_unsaved = false;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "total 41\nunsaved: history\nlast save failed\ntemp") != NULL);
  st.history_unsaved = false;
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
  s.glow_hours = 0;
  format_status(st, s, out, sizeof(out));
  CHECK(strstr(out, "hours door-only hold") != NULL);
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
  CHECK(strncmp(r.out, "Little Library\n", 15) == 0);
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
  st.settings_unsaved = st.history_unsaved = st.save_failed = true;
  s.glow_hours = 15;
  handle_command("status", kPin, s, sess, st, big, sizeof(big));
  CHECK(strlen(big) < kReplyMax);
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
  test_rejects_messy_input();
  test_dusk_calibrates();
  test_status_format();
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
  return check_report();
}
