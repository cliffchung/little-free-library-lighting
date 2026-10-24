#include "check.h"
#include <string.h>
#include "lfl_logic.h"

using namespace lfl;

// Wall-clock seconds since 2025-01-01 00:00, with no daylight-saving adjustment.
static uint32_t wall(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi) {
  return (uint32_t)epoch_day((int32_t)y, m, d) * kDayS + h * 3600u + mi * 60u;
}

static bool reads_as(uint32_t std_s, uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi) {
  LocalTime t = local_from_std(std_s);
  return t.year == y && t.month == m && t.day == d && t.hour == h && t.minute == mi;
}

static void test_civil_dates() {
  CHECK(days_from_civil(1970, 1, 1) == 0);
  CHECK(days_from_civil(2025, 1, 1) == kEpochCivilDays);
  CHECK(epoch_day(2025, 1, 1) == 0);
  CHECK(weekday_of(0) == 2);                   // 2025-01-01 was a Wednesday (Mon = 0)
  CHECK(epoch_day(2026, 10, 24) == 661);
  CHECK(weekday_of(661) == 5);                 // 2026-10-24 is a Saturday
  CHECK(weekday_of(epoch_day(2026, 3, 8)) == 6);  // DST starts on a Sunday
  CHECK(weekday_of(-1) == 1);                  // 2024-12-31, a Tuesday
  CHECK(days_in_month(2028, 2) == 29);
  CHECK(days_in_month(2026, 2) == 28);
  CHECK(days_in_month(2027, 2) == 28);
  CHECK(days_in_month(2100, 2) == 28);
  CHECK(days_in_month(2000, 2) == 29);
  CHECK(days_in_month(2026, 4) == 30 && days_in_month(2026, 12) == 31);
  CHECK(days_in_month(2026, 0) == 0 && days_in_month(2026, 13) == 0);
  CHECK(local_valid(2028, 2, 29, 0, 0));
  CHECK(!local_valid(2026, 2, 29, 0, 0));
  CHECK(!local_valid(2027, 2, 29, 0, 0));
  CHECK(local_valid(2025, 1, 1, 0, 0) && local_valid(2055, 12, 31, 23, 59));
  CHECK(!local_valid(2024, 12, 31, 23, 59) && !local_valid(2056, 1, 1, 0, 0));
  CHECK(!local_valid(2026, 10, 24, 24, 0) && !local_valid(2026, 10, 24, 23, 60));
  CHECK(!local_valid(2026, 13, 1, 0, 0) && !local_valid(2026, 0, 1, 0, 0));
  CHECK(!local_valid(2026, 4, 31, 0, 0) && !local_valid(2026, 4, 0, 0, 0));
  // Every day 2025-2056 round-trips, the dates run on one day at a time, and weekdays cycle.
  int32_t py = 2024;
  uint32_t pm = 12, pd = 31;
  bool ok = true;
  for (int32_t day = 0; day < epoch_day(2057, 1, 1); ++day) {
    int32_t y;
    uint32_t m, d;
    civil_from_days(day + kEpochCivilDays, &y, &m, &d);
    if (days_from_civil(y, m, d) - kEpochCivilDays != day) ok = false;
    bool next_day = (y == py && m == pm && d == pd + 1);
    bool next_month = (y == py && m == pm + 1 && d == 1 && pd == days_in_month(py, pm));
    bool next_year = (y == py + 1 && m == 1 && d == 1 && pm == 12 && pd == 31);
    if (!next_day && !next_month && !next_year) ok = false;
    if (weekday_of(day) != (uint8_t)((day + 2) % 7)) ok = false;
    py = y;
    pm = m;
    pd = d;
  }
  CHECK(ok);
  CHECK(py == 2056 && pm == 12 && pd == 31);
}

static void test_dst_dates() {
  CHECK(epoch_day(2026, 3, 8) == nth_sunday(2026, 3, 2));
  CHECK(epoch_day(2026, 11, 1) == nth_sunday(2026, 11, 1));
  CHECK(epoch_day(2027, 3, 14) == nth_sunday(2027, 3, 2));
  CHECK(epoch_day(2027, 11, 7) == nth_sunday(2027, 11, 1));
  CHECK(epoch_day(2028, 3, 12) == nth_sunday(2028, 3, 2));
  CHECK(epoch_day(2028, 11, 5) == nth_sunday(2028, 11, 1));
  CHECK(dst_start_wall(2026) == wall(2026, 3, 8, 2, 0));
  CHECK(dst_end_wall(2026) == wall(2026, 11, 1, 2, 0));
}

// The minute before and after each change, std to displayed and typed to std.
static void check_dst_year(uint32_t y, uint32_t mar, uint32_t nov) {
  // Spring forward: 01:59 standard is followed by 03:00 daylight.
  uint32_t s = wall(y, 3, mar, 1, 59);
  CHECK(reads_as(s, y, 3, mar, 1, 59));
  CHECK(reads_as(s + 60u, y, 3, mar, 3, 0));
  CHECK(std_from_local(y, 3, mar, 1, 59) == s);
  CHECK(std_from_local(y, 3, mar, 3, 0) == s + 60u);
  CHECK(std_from_local(y, 3, mar, 2, 0) == wall(y, 3, mar, 1, 0));    // skipped hour: daylight
  CHECK(std_from_local(y, 3, mar, 2, 30) == wall(y, 3, mar, 1, 30));
  // Fall back: 01:59 daylight is followed by 01:00 standard.
  uint32_t e = wall(y, 11, nov, 0, 59);  // std 00:59 = 01:59 daylight
  CHECK(reads_as(e, y, 11, nov, 1, 59));
  CHECK(reads_as(e + 60u, y, 11, nov, 1, 0));
  CHECK(std_from_local(y, 11, nov, 0, 59) == wall(y, 11, nov, 0, 59) - 3600u);
  CHECK(std_from_local(y, 11, nov, 1, 0) == wall(y, 11, nov, 0, 0));    // ambiguous: daylight
  CHECK(std_from_local(y, 11, nov, 1, 59) == e);
  CHECK(std_from_local(y, 11, nov, 2, 0) == wall(y, 11, nov, 2, 0));    // standard again
  // Summer reads an hour ahead, winter does not.
  CHECK(reads_as(wall(y, 7, 1, 12, 0), y, 7, 1, 13, 0));
  CHECK(reads_as(wall(y, 1, 15, 12, 0), y, 1, 15, 12, 0));
  CHECK(std_from_local(y, 7, 1, 13, 0) == wall(y, 7, 1, 12, 0));
}

static void test_dst_boundaries() {
  check_dst_year(2026, 8, 1);
  check_dst_year(2027, 14, 7);
  check_dst_year(2028, 12, 5);
  // Year ends: New Year's Eve stays standard.
  CHECK(reads_as(wall(2026, 12, 31, 23, 59), 2026, 12, 31, 23, 59));
  CHECK(reads_as(wall(2027, 1, 1, 0, 0), 2027, 1, 1, 0, 0));
}

// The bridge's acknowledgement carries the wall clock to the second (lfl_lora.h).
static void check_seconds_year(uint32_t y, uint32_t mar, uint32_t nov) {
  CHECK(std_from_local_s(y, 7, 1, 13, 0, 0) == std_from_local(y, 7, 1, 13, 0));
  CHECK(std_from_local_s(y, 7, 1, 13, 0, 59) == std_from_local(y, 7, 1, 13, 0) + 59u);
  // Spring forward: 01:59:59 standard, then 03:00:00 daylight one second later.
  CHECK(std_from_local_s(y, 3, mar, 1, 59, 59) + 1u == std_from_local_s(y, 3, mar, 3, 0, 0));
  // Fall back: 00:59:59, then the repeated hour read as daylight time, then standard again.
  CHECK(std_from_local_s(y, 11, nov, 0, 59, 59) + 1u == std_from_local_s(y, 11, nov, 1, 0, 0));
  CHECK(std_from_local_s(y, 11, nov, 1, 59, 59) + 1u + 3600u ==
        std_from_local_s(y, 11, nov, 2, 0, 0));
  // Only that repeated hour (01:00-01:59 on the first Sunday of November) is ambiguous.
  CHECK(local_repeated_hour(y, 11, nov, 1));
  CHECK(!local_repeated_hour(y, 11, nov, 0) && !local_repeated_hour(y, 11, nov, 2));
  CHECK(!local_repeated_hour(y, 11, nov + 7u, 1) && !local_repeated_hour(y, 11, nov - 1u, 1));
  CHECK(!local_repeated_hour(y, 3, mar, 1) && !local_repeated_hour(y, 10, nov, 1));
}

static void test_std_from_local_seconds() {
  check_seconds_year(2026, 8, 1);
  check_seconds_year(2027, 14, 7);
  check_seconds_year(2028, 12, 5);
  CHECK(std_from_local_s(2026, 10, 24, 19, 42, 30) == 57177750u);
  CHECK(std_from_local_s(2025, 1, 1, 0, 0, 0) == 0u);
  CHECK(local_valid_s(2026, 10, 24, 19, 42, 59) && local_valid_s(2025, 1, 1, 0, 0, 0));
  CHECK(!local_valid_s(2026, 10, 24, 19, 42, 60));
  CHECK(!local_valid_s(2026, 10, 24, 24, 0, 0) && !local_valid_s(2024, 12, 31, 23, 59, 59));
  CHECK(!local_valid_s(2026, 2, 29, 12, 0, 0) && !local_valid_s(2026, 0, 1, 0, 0, 0));
}

static void test_local_std_round_trip_2026() {
  bool ok = true;
  int checked = 0;
  for (uint32_t m = 1; m <= 12; ++m) {
    for (uint32_t d = 1; d <= days_in_month(2026, m); ++d) {
      for (uint32_t h = 0; h < 24; ++h) {
        if (m == 3 && d == 8 && h == 2) continue;  // 02:00-03:00 does not exist that night
        for (uint32_t mi = 0; mi < 60; mi += 29) {
          uint32_t s = std_from_local(2026, m, d, h, mi);
          LocalTime t = local_from_std(s);
          if (t.year != 2026 || t.month != m || t.day != d || t.hour != h || t.minute != mi) ok = false;
          if (t.weekday != weekday_of(epoch_day(2026, m, d))) ok = false;
          ++checked;
        }
      }
    }
  }
  CHECK(ok);
  CHECK(checked == (365 * 24 - 1) * 3);
  // The known example: Sat 2026-10-24 19:42 daylight time.
  CHECK(std_from_local(2026, 10, 24, 19, 42) == 57177720u);
  LocalTime t = local_from_std(57177720u);
  CHECK(t.year == 2026 && t.month == 10 && t.day == 24 && t.hour == 19 && t.minute == 42);
  CHECK(t.weekday == 5);
}

static void test_visit_codes() {
  CHECK(duration_code(0) == 0);
  CHECK(duration_code(4999) == 0);
  CHECK(duration_code(5000) == 1);
  CHECK(duration_code(130000) == 26);     // 2m10s
  CHECK(duration_code(634999) == 126);
  CHECK(duration_code(635000) == 126);    // clamped
  CHECK(duration_code(0xFFFFFFFFFFull) == 126);
  uint32_t std_s = 57177720u;
  uint32_t c = visit_code(std_s, 26, true);
  CHECK(c == (952962u | (26u << 24) | 0x80000000u));
  CHECK(visit_code_valid(c));
  CHECK(visit_minute(c) == 952962u);
  CHECK(visit_std_s(c) == std_s);
  CHECK(visit_duration(c) == 26);
  CHECK(visit_dark(c));
  uint32_t stuck = visit_code(std_s + 59u, kVisitStuck, false);  // seconds are dropped
  CHECK(visit_minute(stuck) == 952962u);
  CHECK(visit_duration(stuck) == 127 && !visit_dark(stuck));
  CHECK(visit_duration(visit_code(std_s, 200, false)) == 126);
  CHECK(visit_duration(visit_code(std_s, 0, true)) == 0);
  // Minute 0 and minutes past 24 bits cannot be stored.
  CHECK(visit_code(59, 3, true) == 0);
  CHECK(visit_code(60, 3, true) != 0 && visit_minute(visit_code(60, 3, true)) == 1);
  CHECK(visit_code(0xFFFFFFu * 60u, 3, false) != 0);
  CHECK(visit_code(0x1000000u * 60u, 3, false) == 0);
  CHECK(!visit_code_valid(0));
  CHECK(!visit_code_valid(0xFF000000u));  // duration and dark set, minute 0
  CHECK(visit_code_valid(1));
  // The last valid year still fits the minute field.
  CHECK(std_from_local(2055, 12, 31, 23, 59) / 60u <= 0xFFFFFFu);
}

static void test_visit_file_header() {
  VisitFileHeader h = visit_file_header();
  CHECK(sizeof(h) == 8);
  CHECK(h.magic == 0x4C464C56u && h.version == 1 && h.record_size == 4);
  CHECK(visit_header_valid(h));
  VisitFileHeader bad = h;
  bad.magic ^= 1;
  CHECK(!visit_header_valid(bad));
  bad = h;
  bad.version = 2;
  CHECK(!visit_header_valid(bad));
  bad = h;
  bad.record_size = 8;
  CHECK(!visit_header_valid(bad));
  CHECK(visit_file_records(8) == 0);
  CHECK(visit_file_records(12) == 1);
  CHECK(visit_file_records(8 + 4 * 100 + 3) == 100);  // a partial tail is ignored
  CHECK(visit_file_records(5) == 0);
}

static void test_visit_save_plan() {
  const uint32_t H = kVisitHeaderBytes;
  CHECK(H == 8);
  VisitSavePlan p = plan_visit_save(false, 0, 0, 10);  // no file yet
  CHECK(p.fresh && !p.compact && p.keep == 0);
  p = plan_visit_save(false, 500, 9000, 10);           // a bad header: its records are not trusted
  CHECK(p.fresh && !p.compact && p.keep == 0);
  p = plan_visit_save(true, 0, H, 10);                 // a bare header after a clear
  CHECK(!p.fresh && !p.compact && p.keep == 0);
  p = plan_visit_save(true, 700, H + 700 * 4 + 3, 300);  // a partial tail is written over: grows
  CHECK(!p.fresh && !p.compact && p.keep == 700);
  p = plan_visit_save(true, kVisitFileMax - 10, H + (kVisitFileMax - 10) * 4, 10);  // exactly full
  CHECK(!p.fresh && !p.compact && p.keep == kVisitFileMax - 10);
  p = plan_visit_save(true, kVisitFileMax - 9, H + (kVisitFileMax - 9) * 4, 10);   // one past
  CHECK(!p.fresh && p.compact && p.keep == kVisitFileKeep);
  p = plan_visit_save(true, kVisitFileMax, H + kVisitFileMax * 4, kUnsavedMax);
  CHECK(p.compact && p.keep + kUnsavedMax <= kVisitFileMax);
  // An append that would end before the file does (possible only after a failed save) compacts
  // instead, keeping the records known good: an append never shrinks the file.
  p = plan_visit_save(true, 700, H + 1000 * 4 + 1, 300);
  CHECK(!p.fresh && p.compact && p.keep == 700);
  p = plan_visit_save(true, 1500, H + 1600 * 4, 50);
  CHECK(p.compact && p.keep == kVisitFileKeep);
  p = plan_visit_save(true, 700, H + 1000 * 4, 300);  // ends exactly where the file does
  CHECK(!p.compact && p.keep == 700);
  // After a failure, an append (or fresh write) that landed in part is written over...
  p = plan_visit_save(true, 700, H + 700 * 4, 300);
  CHECK(visit_records_after_failure(p, 300, true, 1000) == 700);
  CHECK(visit_records_after_failure(p, 300, true, 850) == 700);
  CHECK(visit_records_after_failure(p, 300, true, 700) == 700);
  CHECK(visit_records_after_failure(p, 300, true, 650) == 650);  // fewer than known: the file
  CHECK(visit_records_after_failure(p, 300, false, 1000) == 0);
  p = plan_visit_save(false, 0, 0, 5);
  CHECK(visit_records_after_failure(p, 5, true, 3) == 0);
  CHECK(visit_records_after_failure(p, 5, false, 0) == 0);
  // ...and a compaction was either renamed in (exactly keep + n records) or not (the old file).
  p = plan_visit_save(true, 2000, H + 2000 * 4, 100);
  CHECK(visit_records_after_failure(p, 100, true, kVisitFileKeep + 100) == kVisitFileKeep);
  CHECK(visit_records_after_failure(p, 100, true, 2000) == 2000);
}

static const uint32_t kS = 57177720u;  // Sat 2026-10-24 19:42 local, a whole minute

static void test_book_untimed_until_clock() {
  VisitBook b;
  CHECK(!b.clock_set());
  uint32_t s = 0;
  CHECK(!b.std_at(100, &s));
  CHECK(b.add(100, 6, true) == 0);    // no clock: waits
  CHECK(b.add(400, 127, false) == 0);
  CHECK(b.untimed_count() == 2 && b.unsaved_count() == 0);
  CHECK(b.set_clock(kS, 1000) == 2);  // now = kS at mono 1000 s
  CHECK(b.clock_set());
  CHECK(b.untimed_count() == 0 && b.unsaved_count() == 2);
  CHECK(b.unsaved_oldest(0) == visit_code(kS - 900u, 6, true));
  CHECK(b.unsaved_oldest(1) == visit_code(kS - 600u, 127, false));
  CHECK(b.unsaved_newest(0) == b.unsaved_oldest(1));
  CHECK(b.unsaved_newest(1) == b.unsaved_oldest(0));
  CHECK(b.unsaved_newest(2) == 0 && b.unsaved_oldest(2) == 0);
  // With the clock set, a visit is dated at once.
  uint32_t c = b.add(1060, 9, false);
  CHECK(c == visit_code(kS + 60u, 9, false));
  CHECK(b.unsaved_count() == 3 && b.unsaved_newest(0) == c);
  CHECK(b.std_at(1000, &s) && s == kS);
  CHECK(b.std_at(0, &s) && s == kS - 1000u);
  // Setting it again re-bases only what comes next; dated codes keep their times.
  CHECK(b.set_clock(kS + 3600u, 1100) == 0);
  CHECK(b.unsaved_newest(0) == c);
  CHECK(b.add(1100, 1, false) == visit_code(kS + 3600u, 1, false));
  b.mark_saved(2);
  CHECK(b.unsaved_count() == 2 && b.unsaved_oldest(0) == c);
  b.mark_saved(10);
  CHECK(b.unsaved_count() == 0);
}

static void test_book_capacity() {
  VisitBook b;
  for (uint32_t i = 0; i < kUntimedMax + 3; ++i) b.add(i * 10u, (uint8_t)(i % 100), false);
  CHECK(b.untimed_count() == kUntimedMax);
  CHECK(b.untimed_dropped() == 3);
  CHECK(b.set_clock(kS, 100000) == kUntimedMax);
  CHECK(b.unsaved_count() == kUntimedMax);
  // The oldest three were dropped: the first dated is visit 3.
  CHECK(b.unsaved_oldest(0) == visit_code(kS - 100000u + 30u, 3, false));
  CHECK(b.unsaved_newest(0) == visit_code(kS - 100000u + (kUntimedMax + 2) * 10u,
                                          (uint8_t)((kUntimedMax + 2) % 100), false));
  for (uint32_t i = 0; i < 5; ++i) b.add(100000u + i * 60u, 1, true);
  CHECK(b.unsaved_count() == kUnsavedMax);
  CHECK(b.unsaved_dropped() == 5);
  CHECK(b.unsaved_newest(0) == visit_code(kS + 240u, 1, true));
  CHECK(b.unsaved_oldest(0) == visit_code(kS - 100000u + 80u, 8, false));
  b.mark_saved(kUnsavedMax - 1);
  CHECK(b.unsaved_count() == 1 && b.unsaved_oldest(0) == visit_code(kS + 240u, 1, true));
  b.add(100000u + 300u, 2, true);  // the ring wraps cleanly after a save
  CHECK(b.unsaved_count() == 2 && b.unsaved_newest(0) == visit_code(kS + 300u, 2, true));
}

static void test_book_out_of_range_and_clear() {
  VisitBook b;
  b.add(10, 1, false);       // std -890 s: before 2025, dropped
  b.add(950, 2, false);      // std 50 s: minute 0 cannot be stored, dropped
  b.add(999, 3, false);      // std 99 s: minute 1
  CHECK(b.set_clock(100, 1000) == 1);
  CHECK(b.untimed_dropped() == 2);
  CHECK(b.unsaved_count() == 1 && b.unsaved_oldest(0) == visit_code(99, 3, false));
  CHECK(visit_minute(b.unsaved_oldest(0)) == 1);
  CHECK(b.add(500, 1, false) == 0);  // before 2025 with the clock set: dropped too
  CHECK(b.untimed_dropped() == 3);
  b.clear();
  CHECK(b.unsaved_count() == 0 && b.untimed_count() == 0);
  CHECK(b.untimed_dropped() == 0 && b.unsaved_dropped() == 0);
  CHECK(b.clock_set());  // the clock is not history
  VisitBook u;
  u.add(5, 1, false);
  u.clear();
  CHECK(u.untimed_count() == 0 && u.set_clock(kS, 10) == 0);
}

// The door opens at t and shuts open_ms later; both edges are accepted 60 ms after they happen,
// so the visit lasts exactly open_ms.
static void visit(Controller& c, uint32_t t, uint32_t open_ms) {
  c.on_door(true, t);
  c.on_door(true, t + 60u);
  c.on_door(false, t + open_ms);
  c.on_door(false, t + open_ms + 60u);
}

static uint32_t newest(const Controller& c, uint32_t i = 0) {
  return c.visit_book().unsaved_newest(i);
}

static void test_controller_visit_on_close() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.on_door(true, 10000);
  c.on_door(true, 10060);  // counted: the visit starts at 10.06 s
  c.on_door(true, 100000);
  CHECK(c.visits().today == 1 && c.untimed() == 0);  // still open: not finalized
  c.on_door(false, 140000);
  c.on_door(false, 140060);  // shut: open 130 s = 2m10s
  CHECK(c.untimed() == 1);
  CHECK(!c.clock_set() && c.clock_std_s() == 0);
  CHECK(c.mono_ms() == 140060u);
  CHECK(c.set_clock(kS) == 1);  // now (140.06 s) is kS
  CHECK(c.clock_set() && c.untimed() == 0);
  CHECK(newest(c) == visit_code(kS - 130u, 26, false));
  // A re-open within 3 s is not counted and adds nothing.
  visit(c, 141000, 5000);
  CHECK(c.visits().today == 1 && c.visit_book().unsaved_count() == 1);
  // The next counted one is dated at once.
  visit(c, 160000, 45000);
  CHECK(c.visit_book().unsaved_count() == 2);
  CHECK(newest(c) == visit_code(kS + 20u, 9, false));
  CHECK(c.clock_std_s() == kS + 65u);  // the close at 205.06 s
  c.on_door(false, 206060u);
  CHECK(c.clock_std_s() == kS + 66u);
}

static void test_controller_stuck_and_dark() {
  Settings s;
  Controller c(s);
  c.on_panel(0.5f, 0);  // dark
  c.on_door(false, 0);
  c.set_clock(kS);
  c.on_door(true, 10000);
  c.on_door(true, 10060);
  c.on_door(true, 10060 + kStuckOpenMs - 1u);
  CHECK(c.visit_book().unsaved_count() == 0);
  c.on_door(true, 10060 + kStuckOpenMs);  // left open: finalized now, not at the close
  CHECK(c.door_stuck());
  CHECK(c.visit_book().unsaved_count() == 1);
  CHECK(newest(c) == visit_code(kS + 10u, kVisitStuck, true));
  CHECK(visit_dark(newest(c)));
  c.on_door(false, 2u * kStuckOpenMs);
  c.on_door(false, 2u * kStuckOpenMs + 60u);
  CHECK(c.visit_book().unsaved_count() == 1);  // the close adds nothing
  Controller d(s);
  d.on_panel(9.0f, 0);  // daylight
  d.on_door(false, 0);
  d.set_clock(kS);
  visit(d, 5000, 7000);
  CHECK(newest(d) == visit_code(kS + 5u, 1, false));
  CHECK(!visit_dark(newest(d)));
}

static void test_controller_dates_earlier_visits() {
  Settings s;
  Controller c(s);
  c.on_panel(0.5f, 0);
  c.on_door(false, 0);
  visit(c, 60000, 30000);       // 1 min in, dark
  visit(c, 3600000, 10000);     // 1 h in
  CHECK(c.untimed() == 2);
  c.on_door(false, 7200000);    // 2 h in
  uint32_t now = std_from_local(2026, 10, 24, 19, 42);
  CHECK(c.set_clock(now) == 2);
  CHECK(newest(c, 1) == visit_code(now - 7200u + 60u, 6, true));  // 17:43
  CHECK(newest(c, 0) == visit_code(now - 3600u, 2, true));        // 18:42
  const HistoryLog& log = c.history().log();
  CHECK(log.by_hour[5][17] == 1 && log.by_hour[5][18] == 1);      // Saturday
  visit(c, 7200000 + 60000, 5000);
  CHECK(newest(c) == visit_code(now + 60u, 1, true));
  CHECK(log.by_hour[5][19] == 1);
  CHECK(c.untimed() == 0);
}

static void test_controller_times_across_wrap() {
  Settings s;
  Controller c(s);
  uint32_t t0 = 0xFFFFFFFFu - 5000u;
  c.on_door(false, t0);
  c.set_clock(kS);
  visit(c, t0 + 2u * kMinute, 45000);  // starts after the wrap
  CHECK(newest(c) == visit_code(kS + 120u, 9, false));
  // 50 days of hourly calls: now_ms wraps twice more.
  uint32_t t = t0;
  for (uint32_t i = 1; i <= 1200; ++i) {
    t = t0 + i * kHour;
    c.on_door(false, t);
  }
  CHECK(c.mono_ms() == 1200ull * kHour);
  visit(c, t + 2u * kMinute, 5000);
  CHECK(newest(c) == visit_code(kS + 1200u * 3600u + 120u, 1, false));
  CHECK(c.clock_std_s() == kS + 1200u * 3600u + 125u);
}

static void test_controller_backwards_adds_nothing() {
  Settings s;
  Controller c(s);
  c.on_door(false, 100000);  // the first call only records now
  CHECK(c.mono_ms() == 0);
  c.on_door(false, 200000);
  CHECK(c.mono_ms() == 100000u);
  c.on_door(false, 150000);  // backwards: adds 0
  CHECK(c.mono_ms() == 100000u);
  c.on_door(false, 260000);  // counted from the newest time seen, 200000
  CHECK(c.mono_ms() == 160000u);
  // Every method that takes now_ms advances the clock.
  c.tick(270000);
  CHECK(c.mono_ms() == 170000u);
  c.on_panel(9.0f, 280000);
  CHECK(c.mono_ms() == 180000u);
  c.on_battery(4.0f, 290000);
  CHECK(c.mono_ms() == 190000u);
  c.start_preview(300000);
  CHECK(c.mono_ms() == 200000u);
  c.clear_history(310000);
  CHECK(c.mono_ms() == 210000u);
  HistoryLog log;
  c.restore_history(log, 320000);
  CHECK(c.mono_ms() == 220000u);
  // A visit after a backwards step is timed from the monotonic clock.
  c.set_clock(kS);
  c.on_door(false, 319000);  // backwards again
  visit(c, 330000, 5000);
  CHECK(newest(c) == visit_code(kS + 10u, 1, false));
}

static void test_histogram_across_dst() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.set_clock(std_from_local(2026, 11, 1, 0, 30));  // Sunday, daylight time
  visit(c, 10u * kMinute, 5000);    // 00:40 daylight
  visit(c, 40u * kMinute, 5000);    // 01:10 daylight
  visit(c, 100u * kMinute, 5000);   // 01:10 standard (the hour repeats)
  visit(c, 160u * kMinute, 5000);   // 02:10 standard
  const HistoryLog& log = c.history().log();
  CHECK(log.by_hour[6][0] == 1);
  CHECK(log.by_hour[6][1] == 2);
  CHECK(log.by_hour[6][2] == 1);
  CHECK(log.by_hour[6][3] == 0);
  Controller d(s);
  d.on_door(false, 0);
  d.set_clock(std_from_local(2027, 3, 14, 1, 30));  // Sunday, standard time
  visit(d, 10u * kMinute, 5000);    // 01:40 standard
  visit(d, 40u * kMinute, 5000);    // 03:10 daylight (02:xx is skipped)
  const HistoryLog& dl = d.history().log();
  CHECK(dl.by_hour[6][1] == 1 && dl.by_hour[6][2] == 0 && dl.by_hour[6][3] == 1);
  uint32_t sum = 0;
  for (int w = 0; w < 7; ++w)
    for (int h = 0; h < 24; ++h) sum += dl.by_hour[w][h];
  CHECK(sum == 2);
}

// Dark for 5 minutes, then light until the dawn edge.
static void night_then_dawn(Controller& c, uint32_t* t) {
  for (uint32_t end = *t + 5u * kMinute; *t <= end; *t += 5000u) c.on_panel(0.3f, *t);
  for (uint32_t end = *t + 6u * kMinute; *t <= end; *t += 5000u) c.on_panel(9.0f, *t);
}

static void test_times_save_flag() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  uint32_t t = 10000;
  visit(c, t, 5000);  // untimed: nothing to save
  t += 10000;
  night_then_dawn(c, &t);
  CHECK(c.take_history_save());
  CHECK(!c.take_times_save());
  c.set_clock(kS);
  CHECK(c.visit_book().unsaved_count() == 1);
  CHECK(!c.take_times_save());  // waits for the dawn
  visit(c, t, 5000);
  CHECK(!c.take_times_save());
  t += 13u * kHour;
  night_then_dawn(c, &t);
  CHECK(c.take_history_save());
  CHECK(c.take_times_save());   // rollover with unsaved codes
  CHECK(!c.take_times_save());  // once
  c.mark_times_saved(c.visit_book().unsaved_count());
  t += 13u * kHour;
  night_then_dawn(c, &t);
  CHECK(c.take_history_save());
  CHECK(!c.take_times_save());  // rollover with nothing unsaved
  // The 30 h fallback is a rollover too.
  visit(c, t, 5000);
  for (uint32_t end = t + kMaxDayMs; t <= end; t += 60000u) c.on_panel(9.0f, t);
  CHECK(c.take_history_save());
  CHECK(c.take_times_save());
  c.mark_times_saved(c.visit_book().unsaved_count());
  // Three quarters full saves without waiting for the dawn.
  for (uint32_t i = 1; i < kUnsavedSaveAt; ++i) {
    visit(c, t, 1000);
    t += 5000u;
  }
  CHECK(c.visit_book().unsaved_count() == kUnsavedSaveAt - 1);
  CHECK(!c.take_times_save());
  visit(c, t, 1000);
  t += 5000u;
  CHECK(c.visit_book().unsaved_count() == kUnsavedSaveAt);
  CHECK(c.take_times_save());
  CHECK(!c.take_times_save());
  visit(c, t, 1000);
  t += 5000u;
  CHECK(!c.take_times_save());  // already due: raised once
  c.mark_times_saved(kUnsavedSaveAt);
  CHECK(c.visit_book().unsaved_count() == 1);
  for (uint32_t i = 1; i < kUnsavedSaveAt; ++i) {
    visit(c, t, 1000);
    t += 5000u;
  }
  CHECK(c.take_times_save());   // due again after the save
  CHECK(!c.take_history_save());
}

static void test_set_clock_can_make_save_due() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  uint32_t t = 10000;
  for (uint32_t i = 0; i < kUnsavedSaveAt; ++i) {
    visit(c, t, 1000);
    t += 5000u;
  }
  CHECK(c.untimed() == kUnsavedSaveAt);
  CHECK(!c.take_times_save());
  CHECK(c.set_clock(kS + 3600u * 24u) == kUnsavedSaveAt);
  CHECK(c.take_times_save());
}

static void test_clear_history_clears_times() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  visit(c, 10000, 5000);
  c.set_clock(kS);
  visit(c, 20000, 5000);
  visit(c, 30000, 5000);
  CHECK(c.visit_book().unsaved_count() == 3);
  c.on_door(true, 40000);
  c.on_door(true, 40060);  // open when the history is cleared
  CHECK(!c.take_times_clear());
  c.clear_history(41000);
  CHECK(c.take_history_save());
  CHECK(c.take_times_clear());
  CHECK(!c.take_times_clear());  // once
  CHECK(!c.take_times_save());
  CHECK(c.visit_book().unsaved_count() == 0 && c.untimed() == 0);
  uint32_t sum = 0;
  for (int w = 0; w < 7; ++w)
    for (int h = 0; h < 24; ++h) sum += c.history().log().by_hour[w][h];
  CHECK(sum == 0);
  CHECK(c.clock_set());
  c.on_door(false, 50000);
  c.on_door(false, 50060);  // the open visit was counted before the clear: dropped with it
  CHECK(c.visit_book().unsaved_count() == 0);
  visit(c, 60000, 5000);
  CHECK(c.visit_book().unsaved_count() == 1);
  CHECK(c.visits().total == 1);
  // A clear with no clock empties the untimed buffer too.
  Controller u(s);
  u.on_door(false, 0);
  visit(u, 10000, 5000);
  u.clear_history(20000);
  CHECK(u.untimed() == 0 && u.take_times_clear());
}

int main() {
  test_controller_visit_on_close();
  test_controller_stuck_and_dark();
  test_controller_dates_earlier_visits();
  test_controller_times_across_wrap();
  test_controller_backwards_adds_nothing();
  test_histogram_across_dst();
  test_times_save_flag();
  test_set_clock_can_make_save_due();
  test_clear_history_clears_times();
  test_civil_dates();
  test_dst_dates();
  test_dst_boundaries();
  test_local_std_round_trip_2026();
  test_std_from_local_seconds();
  test_visit_codes();
  test_visit_file_header();
  test_visit_save_plan();
  test_book_untimed_until_clock();
  test_book_capacity();
  test_book_out_of_range_and_clear();
  return check_report();
}
