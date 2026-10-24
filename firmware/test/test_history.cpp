#include "check.h"
#include <string.h>
#include "lfl_logic.h"

using namespace lfl;

static const uint32_t kWrap = 0xFFFFFFFFu;
static const uint32_t kDayMs = 24u * kHour;

static void visits(History& h, int n, bool dark) {
  for (int i = 0; i < n; ++i) h.on_visit(dark);
}

static void test_battery_code() {
  CHECK(battery_code(4.20f) == 170);
  CHECK(battery_code(3.71f) == 121);
  CHECK(battery_code(2.50f) == 1);   // 0 means "no reading", so the floor is 1
  CHECK(battery_code(1.00f) == 1);
  CHECK(battery_code(5.05f) == 255);
  CHECK(battery_code(9.00f) == 255);
  CHECK_NEAR(battery_from_code(121), 3.71f, 1e-5f);
  CHECK_NEAR(battery_from_code(battery_code(3.987f)), 3.99f, 1e-5f);
}

static void test_new_day_is_partial() {
  History h;
  CHECK(h.count() == 0);
  CHECK(h.today().visits == 0);
  CHECK(h.today().flags == kDayPartial);
  CHECK(h.today().vmin == 0 && h.today().vmax == 0);
  CHECK(h.log().days == 0 && h.log().restart_days == 0);
}

static void test_visits_and_dark_visits() {
  History h;
  visits(h, 3, false);
  visits(h, 2, true);
  CHECK(h.today().visits == 5);
  CHECK(h.today().dark_visits == 2);
  CHECK(h.log().total_visits == 5);
  CHECK(h.log().total_dark_visits == 2);
}

static void test_battery_range_and_worst_tier() {
  History h;
  h.on_battery(3.90f, Tier::Normal);
  h.on_battery(3.70f, Tier::Saver);
  h.on_battery(4.10f, Tier::Normal);
  h.on_battery(NAN, Tier::Off);  // ignored entirely
  CHECK(h.today().vmin == battery_code(3.70f));
  CHECK(h.today().vmax == battery_code(4.10f));
  CHECK(h.today().worst_tier == (uint8_t)Tier::Saver);
}

static void test_dawn_pushes_newest_first() {
  History h;
  visits(h, 1, false);
  CHECK(h.on_dawn(1000));  // a partial day rolls at any dawn
  visits(h, 2, false);
  CHECK(h.on_dawn(1000 + kDayMs));
  visits(h, 3, true);
  CHECK(h.on_dawn(1000 + 2 * kDayMs));
  CHECK(h.count() == 3);
  CHECK(h.day(1).visits == 3 && h.day(1).dark_visits == 3);
  CHECK(h.day(2).visits == 2);
  CHECK(h.day(3).visits == 1);
  CHECK(h.day(3).flags == kDayPartial);  // began at boot
  CHECK(h.day(1).flags == 0 && h.day(2).flags == 0);
  CHECK(h.today().visits == 0 && h.today().flags == 0);
  CHECK(h.log().days == 3);
  CHECK(h.log().total_visits == 6);
  CHECK(h.day(0).visits == 0 && h.day(4).visits == 0);  // out of range reads as an empty day
}

static void test_capacity_drops_oldest() {
  History h;
  for (uint32_t i = 0; i < kHistoryDays + 5; ++i) {
    visits(h, (int)(i % 50), false);
    h.on_dawn(i * kDayMs);  // wraps uint32_t past day 49: still 24 h apart
  }
  CHECK(h.count() == kHistoryDays);
  CHECK(h.log().days == kHistoryDays + 5);
  CHECK(h.day(1).visits == (kHistoryDays + 4) % 50);  // newest
  CHECK(h.day(kHistoryDays).visits == 5 % 50);        // oldest kept: days 0-4 dropped
}

static void test_counters_saturate() {
  History h;
  visits(h, 70000, true);
  CHECK(h.today().visits == 0xFFFFu);
  CHECK(h.today().dark_visits == 0xFFFFu);
  CHECK(h.log().total_visits == 70000u);
  HistoryLog full;
  full.total_visits = 0xFFFFFFFFu;
  full.total_dark_visits = 0xFFFFFFFFu;
  full.days = 0xFFFFFFFFu;
  full.restart_days = 0xFFFFu;
  History g;
  g.restore(full, 0);
  g.on_visit(true);
  g.on_dawn(1);
  CHECK(g.log().total_visits == 0xFFFFFFFFu);
  CHECK(g.log().total_dark_visits == 0xFFFFFFFFu);
  CHECK(g.log().days == 0xFFFFFFFFu);
  CHECK(g.log().restart_days == 0xFFFFu);
}

static void test_no_dawn_closes_day_after_30h() {
  History h;
  visits(h, 4, true);
  CHECK(!h.check_day_length(kMaxDayMs - 1));
  CHECK(h.count() == 0);
  CHECK(h.check_day_length(kMaxDayMs));
  CHECK(h.count() == 1);
  CHECK(h.day(1).visits == 4);
  CHECK(h.day(1).flags == (kDayPartial | kDayNoDawn));
  CHECK(h.today().flags == 0);
  CHECK(!h.check_day_length(2 * kMaxDayMs - 1));  // the new day started at 30 h
  CHECK(h.check_day_length(2 * kMaxDayMs));
  CHECK(h.day(1).flags == kDayNoDawn);
  uint32_t dawn = 2 * kMaxDayMs + 13u * kHour;
  CHECK(h.on_dawn(dawn));                         // a dawn restarts the 30 h clock too
  CHECK(!h.check_day_length(dawn + kMaxDayMs - 1));
  CHECK(h.check_day_length(dawn + kMaxDayMs));
}

static void test_no_dawn_across_wrap() {
  History h;
  uint32_t start = kWrap - 10u * kHour;
  h.clear(start);
  uint32_t almost = start + kMaxDayMs - 1u;
  CHECK(almost < start);  // the wrap was crossed
  CHECK(!h.check_day_length(almost));
  CHECK(h.check_day_length(almost + 1u));
  CHECK(h.count() == 1);
  CHECK(h.day(1).flags == (kDayPartial | kDayNoDawn));
}

static void test_clear() {
  History h;
  visits(h, 3, true);
  h.on_battery(3.9f, Tier::Saver);
  h.on_dawn(10);
  visits(h, 2, false);
  h.clear(20);
  CHECK(h.count() == 0);
  CHECK(h.log().total_visits == 0 && h.log().total_dark_visits == 0);
  CHECK(h.log().days == 0 && h.log().restart_days == 0);
  CHECK(h.today().visits == 0 && h.today().vmin == 0 && h.today().worst_tier == 0);
  CHECK(h.today().flags == kDayPartial);
  CHECK(!h.check_day_length(20 + kMaxDayMs - 1));
  CHECK(h.check_day_length(20 + kMaxDayMs));
}

static void test_restore_counts_restart() {
  History h;
  visits(h, 5, false);
  h.on_dawn(10);
  visits(h, 7, true);
  h.on_dawn(10 + kDayMs);
  visits(h, 9, false);  // the day in progress is lost on a restart
  History r;
  r.restore(h.log(), 500);
  CHECK(r.count() == 2);
  CHECK(r.day(1).visits == 7 && r.day(2).visits == 5);
  CHECK(r.log().restart_days == 1);
  CHECK(r.log().total_visits == 21);
  CHECK(r.today().visits == 0 && r.today().flags == kDayPartial);
  CHECK(!r.check_day_length(500 + kMaxDayMs - 1));
  r.restore(r.log(), 600);
  CHECK(r.log().restart_days == 2);
}

static void rehash(HistoryStored* st) {
  st->crc = crc32(st, sizeof(HistoryStored) - sizeof(uint32_t));
}

static void test_persist_round_trip_and_rejects() {
  History h;
  visits(h, 3, true);
  h.on_battery(3.8f, Tier::DoorOnly);
  h.on_dawn(10);
  visits(h, 1, false);
  h.on_dawn(10 + kDayMs);
  static HistoryStored st;
  encode_history(h.log(), &st);
  CHECK(st.magic == kHistoryMagic && st.version == kHistoryVersion);
  CHECK(st.size == sizeof(HistoryStored));
  CHECK(history_valid(st));
  History r;
  r.restore(st.log, 0);
  CHECK(r.count() == 2 && r.day(2).visits == 3 && r.day(2).worst_tier == (uint8_t)Tier::DoorOnly);

  static HistoryStored bad;
  bad = st;
  reinterpret_cast<uint8_t*>(&bad)[40] ^= 0x01;  // one flipped bit in a record
  CHECK(!history_valid(bad));
  CHECK(kHistoryVersion == 2);
  bad = st;
  bad.version = 1;  // a file from before the hour histogram: start fresh
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  bad.magic = kStoredMagic;  // the settings file is not a history file
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  bad.size = (uint16_t)(sizeof(HistoryStored) - 8);
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  memset(reinterpret_cast<uint8_t*>(&bad) + 1000, 0, sizeof(bad) - 1000);  // truncated file
  CHECK(!history_valid(bad));
  bad = st;
  bad.log.count = kHistoryDays + 1;
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  bad.log.rec[0].worst_tier = 4;
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  bad.log.rec[1].flags = 0x04;
  rehash(&bad);
  CHECK(!history_valid(bad));
  bad = st;
  bad.log.rec[0].dark_visits = (uint16_t)(bad.log.rec[0].visits + 1);
  rehash(&bad);
  CHECK(!history_valid(bad));
}

static void test_timed_visit_histogram() {
  History h;
  h.on_timed_visit(5, 19);
  h.on_timed_visit(5, 19);
  h.on_timed_visit(0, 0);
  h.on_timed_visit(6, 23);
  h.on_timed_visit(7, 3);   // out of range: ignored
  h.on_timed_visit(2, 24);
  CHECK(h.log().by_hour[5][19] == 2);
  CHECK(h.log().by_hour[0][0] == 1 && h.log().by_hour[6][23] == 1);
  uint32_t sum = 0;
  for (int w = 0; w < 7; ++w)
    for (int hr = 0; hr < 24; ++hr) sum += h.log().by_hour[w][hr];
  CHECK(sum == 4);
  CHECK(h.today().visits == 0 && h.log().total_visits == 0);  // counted by on_visit, not here
  HistoryLog full;
  full.by_hour[3][12] = 0xFFFEu;
  History g;
  g.restore(full, 0);
  g.on_timed_visit(3, 12);
  g.on_timed_visit(3, 12);  // saturates
  CHECK(g.log().by_hour[3][12] == 0xFFFFu);
  g.on_dawn(10);
  CHECK(g.log().by_hour[3][12] == 0xFFFFu);  // a rollover keeps it
  g.clear(20);
  CHECK(g.log().by_hour[3][12] == 0);
}

static void test_persist_histogram_round_trip() {
  History h;
  h.on_timed_visit(4, 21);
  h.on_timed_visit(6, 0);
  h.on_visit(true);
  h.on_dawn(10);
  static HistoryStored st;
  encode_history(h.log(), &st);
  CHECK(st.version == 2);
  CHECK(st.size == sizeof(HistoryStored));
  CHECK(history_valid(st));
  History r;
  r.restore(st.log, 0);
  CHECK(r.log().by_hour[4][21] == 1 && r.log().by_hour[6][0] == 1);
  CHECK(r.log().by_hour[0][0] == 0);
  static HistoryStored bad;
  bad = st;
  bad.log.by_hour[1][1] = 7;  // covered by the CRC
  CHECK(!history_valid(bad));
}

static void test_summarize_weeks() {
  History h;
  for (int d = 0; d < 10; ++d) {
    visits(h, d + 1, d % 2 == 0);
    h.on_battery(3.6f + 0.05f * (float)d, d == 4 ? Tier::Saver : Tier::Normal);
    h.on_dawn((uint32_t)d * kDayMs);
  }
  // day(1) is d=9 ... day(10) is d=0.
  Summary w1 = h.summarize(1, 7);  // d = 9..3
  CHECK(w1.days == 7);
  CHECK(w1.visits == 10 + 9 + 8 + 7 + 6 + 5 + 4);
  CHECK(w1.dark_visits == 9 + 7 + 5);  // d = 8, 6, 4
  CHECK(w1.vmin == battery_code(3.75f) && w1.vmax == battery_code(4.05f));
  CHECK(w1.worst_tier == (uint8_t)Tier::Saver);
  Summary w2 = h.summarize(8, 7);  // d = 2..0: only 3 days logged
  CHECK(w2.days == 3);
  CHECK(w2.visits == 3 + 2 + 1);
  CHECK(w2.flags == kDayPartial);  // d = 0 began at boot
  Summary none = h.summarize(11, 7);
  CHECK(none.days == 0 && none.visits == 0);
}

static void dawn_after_dark(Controller& c, uint32_t* t) {
  for (uint32_t end = *t + 6u * kMinute; *t <= end; *t += 5000u) c.on_panel(9.0f, *t);
}

static void test_controller_dawn_rolls_history() {
  Settings s;
  Controller c(s);
  c.on_battery(4.0f, 0);
  c.on_door(false, 0);
  c.on_panel(0.5f, 0);
  CHECK(c.dark());
  c.on_door(true, 10000);
  c.on_door(true, 10060);    // a visit after dark
  c.on_battery(3.3f, 11000);  // load sag while the door light is on: not logged
  c.on_door(false, 12000);
  c.on_door(false, 12060);
  CHECK(!c.take_history_save());
  uint32_t t = 100000;
  dawn_after_dark(c, &t);
  CHECK(!c.dark());
  CHECK(c.take_history_save());
  CHECK(!c.take_history_save());  // once per rollover
  const History& h = c.history();
  CHECK(h.count() == 1);
  CHECK(h.day(1).visits == 1 && h.day(1).dark_visits == 1);
  CHECK(h.day(1).vmin == battery_code(4.0f) && h.day(1).vmax == battery_code(4.0f));
  CHECK(h.day(1).worst_tier == (uint8_t)Tier::Normal);
  CHECK(c.visits().yesterday == 1 && c.visits().today == 0 && c.visits().total == 1);
  c.on_door(true, t + 10000);  // a daytime visit is not "after dark"
  c.on_door(true, t + 10060);
  CHECK(c.visits().today == 1 && c.visits().total == 2);
  CHECK(h.today().dark_visits == 0);
  c.on_door(false, t + 12000);
  c.on_door(false, t + 12060);
  c.on_battery(3.55f, t + 60000);  // door shut, hold over: accepted, drops to saver
  CHECK(h.today().worst_tier == (uint8_t)Tier::Saver);
  CHECK(h.today().vmin == battery_code(3.55f));
}

static void test_controller_no_dawn_saves() {
  Settings s;
  Controller c(s);
  c.on_panel(0.2f, 0);  // dark, and stays dark: snow on the panel
  uint32_t t = 0;
  while (!c.take_history_save()) {
    t += 5000u;
    c.on_panel(0.2f, t);
    if (t > 31u * kHour) break;
  }
  CHECK(t == kMaxDayMs);
  CHECK(c.history().count() == 1);
  CHECK(c.history().day(1).flags == (kDayPartial | kDayNoDawn));
}

static void test_controller_clear_and_restore() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.on_door(true, 5000);
  c.on_door(true, 5060);
  CHECK(c.visits().total == 1);
  c.clear_history(6000);
  CHECK(c.take_history_save());
  CHECK(c.visits().total == 0 && c.visits().today == 0);
  HistoryLog log;
  log.total_visits = 40;
  log.days = 3;
  log.count = 1;
  log.rec[0].visits = 12;
  c.restore_history(log, 7000);
  CHECK(!c.take_history_save());  // a restart is saved with the next rollover, not at boot
  CHECK(c.visits().total == 40 && c.visits().yesterday == 12);
  CHECK(c.history().log().restart_days == 1);
}

static void test_short_day_ignores_dawn() {
  History h;
  h.on_dawn(0);  // the partial boot day closes
  visits(h, 2, false);
  CHECK(!h.on_dawn(kMinDayMs - 1));  // under 12 h: not a new day
  CHECK(h.count() == 1);
  CHECK(h.today().visits == 2);
  CHECK(h.on_dawn(kMinDayMs));
  CHECK(h.count() == 2 && h.day(1).visits == 2);
}

static void test_late_dawn_after_fallback() {
  History h;
  h.on_dawn(0);
  CHECK(h.check_day_length(kMaxDayMs));  // no dawn for 30 h
  CHECK(h.count() == 2);
  visits(h, 1, true);
  CHECK(!h.on_dawn(kMaxDayMs + kHour));  // the late dawn an hour later is not a 1-hour day
  CHECK(h.count() == 2);
  CHECK(h.on_dawn(kMaxDayMs + kHour + kDayMs));
  CHECK(h.count() == 3 && h.day(1).visits == 1 && h.day(1).flags == 0);
}

static void test_partial_day_rolls_at_next_dawn() {
  History h;
  uint32_t boot = 3u * kHour;     // restarted at 3 am
  h.clear(boot);
  visits(h, 1, true);
  CHECK(h.on_dawn(boot + 4u * kHour));   // 7 am: only 4 h, but the day was partial
  CHECK(h.count() == 1 && h.day(1).flags == kDayPartial);
  CHECK(!h.on_dawn(boot + 8u * kHour));  // a full day now: another "dawn" at 11 am is ignored
}

static void test_controller_midday_shade_is_not_a_day() {
  Settings s;
  Controller c(s);
  c.on_panel(0.3f, 0);  // boot before dawn
  uint32_t t = 5000;
  dawn_after_dark(c, &t);  // 7 am-ish
  CHECK(c.take_history_save());
  CHECK(c.history().count() == 1);
  // Noon: something shades the panel long enough to read as dusk, then it clears.
  t += 5u * kHour;
  for (uint32_t end = t + 5u * kMinute; t <= end; t += 5000u) c.on_panel(0.3f, t);
  CHECK(c.dark());
  dawn_after_dark(c, &t);
  CHECK(!c.dark());
  CHECK(!c.take_history_save());
  CHECK(c.history().count() == 1);
  // Real dusk and dawn a day after the first dawn.
  t = 5000u + kDayMs - 6u * kHour;
  for (uint32_t end = t + 5u * kMinute; t <= end; t += 5000u) c.on_panel(0.3f, t);
  t = 5000u + kDayMs;
  dawn_after_dark(c, &t);
  CHECK(c.take_history_save());
  CHECK(c.history().count() == 2);
}

// Reviewer's sequence: a day that saw (and ignored) a dawn is not "no dawn" when the 30 h
// fallback closes it, and the next accepted dawn puts the days back on sunrise.
static void test_fallback_after_ignored_dawn_is_not_no_dawn() {
  History h;
  uint32_t t = 19u * kHour + 30u * kMinute;  // 19:30: a late dawn edge closes the (partial) day
  CHECK(h.on_dawn(t));
  uint32_t a = t;                             // day A starts 19:30
  CHECK(!h.on_dawn(a + 10u * kHour));         // 05:30 next morning: 10 h in, ignored
  CHECK(h.check_day_length(a + kMaxDayMs));   // 01:30: 30 h fallback
  CHECK(h.count() == 2);
  CHECK(h.day(1).flags == 0);                 // A saw a dawn: not "no dawn"
  uint32_t b = a + kMaxDayMs;                 // day B starts 01:30
  CHECK(!h.on_dawn(b + 4u * kHour));          // 05:30: 4 h in, ignored
  CHECK(!h.check_day_length(b + 28u * kHour - 1u));
  CHECK(h.on_dawn(b + 28u * kHour));          // 05:30 the next day: back on sunrise
  CHECK(h.count() == 3 && h.day(1).flags == 0);
  uint32_t c = b + 28u * kHour;
  CHECK(!h.check_day_length(c + kDayMs));
  CHECK(h.on_dawn(c + kDayMs));               // and every sunrise after
  CHECK(h.count() == 4 && h.day(1).flags == 0);
  // A day with no dawn edge at all still gets the flag.
  CHECK(h.check_day_length(c + kDayMs + kMaxDayMs));
  CHECK(h.day(1).flags == kDayNoDawn);
}

int main() {
  test_battery_code();
  test_new_day_is_partial();
  test_visits_and_dark_visits();
  test_battery_range_and_worst_tier();
  test_dawn_pushes_newest_first();
  test_capacity_drops_oldest();
  test_counters_saturate();
  test_no_dawn_closes_day_after_30h();
  test_no_dawn_across_wrap();
  test_clear();
  test_restore_counts_restart();
  test_persist_round_trip_and_rejects();
  test_summarize_weeks();
  test_timed_visit_histogram();
  test_persist_histogram_round_trip();
  test_controller_dawn_rolls_history();
  test_controller_no_dawn_saves();
  test_controller_clear_and_restore();
  test_short_day_ignores_dawn();
  test_late_dawn_after_fallback();
  test_partial_day_rolls_at_next_dawn();
  test_controller_midday_shade_is_not_a_day();
  test_fallback_after_ignored_dawn_is_not_no_dawn();
  return check_report();
}
