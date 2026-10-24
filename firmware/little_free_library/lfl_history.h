// Daily visit history for the Little Free Library light: one record per dawn-to-dawn day,
// newest first, plus totals since the last clear. Pure and header-only (no Arduino includes)
// so it is unit-tested on the host. C++11, float only, uint32_t ms timers compared by unsigned
// subtraction (correct across the millis() wrap).
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace lfl {

enum class Tier : uint8_t;  // defined in lfl_battery.h; only its uint8_t code is stored here

const uint16_t kHistoryDays = 364;         // 52 weeks
const uint32_t kMaxDayMs = 108000000u;     // 30 h with no dawn (panel covered): close the day anyway
const uint32_t kMinDayMs = 43200000u;      // a "dawn" under 12 h into a full day is midday shade
const uint8_t kDayPartial = 0x01;          // began at a restart or a `history clear`
const uint8_t kDayNoDawn = 0x02;           // closed by kMaxDayMs, not by a dawn

// Battery volts in one byte: 2.51-5.05 V in 10 mV steps. 0 means no reading that day.
inline uint8_t battery_code(float vbat) {
  if (!(vbat > 2.505f)) return 1;
  if (vbat >= 5.05f) return 255;
  return (uint8_t)lroundf((vbat - 2.5f) * 100.0f);
}
inline float battery_from_code(uint8_t code) { return 2.5f + (float)code / 100.0f; }

struct DayRecord {
  uint16_t visits = 0;
  uint16_t dark_visits = 0;  // of those, while the sky was dark
  uint8_t vmin = 0;          // battery_code, 0 = no reading
  uint8_t vmax = 0;
  uint8_t worst_tier = 0;    // highest Tier the battery reached
  uint8_t flags = 0;         // kDayPartial | kDayNoDawn
};
static_assert(sizeof(DayRecord) == 8, "DayRecord is stored in flash as 8 bytes");

// Everything that survives a restart. Stored as-is in /lfl.log (see HistoryStored).
struct HistoryLog {
  uint32_t total_visits = 0;       // since the last clear, including days dropped from rec
  uint32_t total_dark_visits = 0;
  uint32_t days = 0;               // days completed since the last clear
  uint16_t restart_days = 0;       // days that began with a restart (several in one day count once)
  uint16_t count = 0;              // records in rec, rec[0] = yesterday
  DayRecord rec[kHistoryDays];
  // Lifetime timed visits by local weekday (Mon = 0 ... Sun = 6) and local hour, saturating.
  uint16_t by_hour[7][24] = {};
};

// Several days added up (a week).
struct Summary {
  uint32_t visits = 0;
  uint32_t dark_visits = 0;
  uint8_t vmin = 0, vmax = 0, worst_tier = 0, flags = 0;
  uint16_t days = 0;  // days actually logged in the range
};

class History {
 public:
  History() { cur_.flags = kDayPartial; }

  void on_visit(bool dark) {
    if (cur_.visits < 0xFFFFu) ++cur_.visits;
    if (dark && cur_.dark_visits < 0xFFFFu) ++cur_.dark_visits;
    if (log_.total_visits < 0xFFFFFFFFu) ++log_.total_visits;
    if (dark && log_.total_dark_visits < 0xFFFFFFFFu) ++log_.total_dark_visits;
  }
  // A visit that got its local time (when the clock dated it): counts toward `when all`.
  void on_timed_visit(uint8_t weekday, uint8_t hour) {
    if (weekday >= 7 || hour >= 24) return;
    if (log_.by_hour[weekday][hour] < 0xFFFFu) ++log_.by_hour[weekday][hour];
  }
  // A battery reading the controller accepted, and the tier it left the battery in.
  void on_battery(float vbat, Tier tier) {
    if (!(vbat == vbat)) return;
    uint8_t code = battery_code(vbat);
    if (cur_.vmin == 0 || code < cur_.vmin) cur_.vmin = code;
    if (code > cur_.vmax) cur_.vmax = code;
    if ((uint8_t)tier > cur_.worst_tier) cur_.worst_tier = (uint8_t)tier;
  }
  // True when the dawn closed the day. A full day under kMinDayMs old ignores it (a cloud or a
  // shadow at noon); a partial day takes any dawn, so a 3 am restart still rolls at sunrise.
  bool on_dawn(uint32_t now_ms) {
    if (!(cur_.flags & kDayPartial) && now_ms - day_start_ms_ < kMinDayMs) {
      saw_dawn_ = true;
      return false;
    }
    close_day(0, now_ms);
    return true;
  }
  // True when the day has run kMaxDayMs without an accepted dawn and was closed here instead.
  // It is "no dawn" only if it saw no dawn edge at all: one it ignored as too early still counts
  // as a day the panel saw the sun.
  bool check_day_length(uint32_t now_ms) {
    if (now_ms - day_start_ms_ < kMaxDayMs) return false;
    close_day(saw_dawn_ ? 0 : kDayNoDawn, now_ms);
    return true;
  }
  void clear(uint32_t now_ms) {
    memset(static_cast<void*>(&log_), 0, sizeof(log_));  // in place: no 3.3 KB temporary
    start_day(kDayPartial, now_ms);
  }
  // At boot with a saved log: the day in progress before the restart is gone. The count is saved
  // only with the next rollover, so restarts before that reload the same file and count once.
  void restore(const HistoryLog& log, uint32_t now_ms) {
    log_ = log;
    if (log_.restart_days < 0xFFFFu) ++log_.restart_days;
    start_day(kDayPartial, now_ms);
  }

  const HistoryLog& log() const { return log_; }
  const DayRecord& today() const { return cur_; }
  uint16_t count() const { return log_.count; }
  // 1 = yesterday. Out of range reads as an empty day.
  const DayRecord& day(uint32_t days_ago) const {
    static const DayRecord kNone;
    if (days_ago < 1 || days_ago > log_.count) return kNone;
    return log_.rec[days_ago - 1];
  }
  Summary summarize(uint32_t first_day_ago, uint32_t n) const {
    Summary sum;
    for (uint32_t d = first_day_ago; d < first_day_ago + n && d <= log_.count; ++d) {
      if (d == 0) continue;
      const DayRecord& r = log_.rec[d - 1];
      sum.visits += r.visits;
      sum.dark_visits += r.dark_visits;
      if (r.vmin != 0 && (sum.vmin == 0 || r.vmin < sum.vmin)) sum.vmin = r.vmin;
      if (r.vmax > sum.vmax) sum.vmax = r.vmax;
      if (r.worst_tier > sum.worst_tier) sum.worst_tier = r.worst_tier;
      sum.flags |= r.flags;
      ++sum.days;
    }
    return sum;
  }

 private:
  void close_day(uint8_t flag, uint32_t now_ms) {
    cur_.flags |= flag;
    uint16_t keep = log_.count < kHistoryDays ? log_.count : (uint16_t)(kHistoryDays - 1);
    memmove(&log_.rec[1], &log_.rec[0], keep * sizeof(DayRecord));
    log_.rec[0] = cur_;
    if (log_.count < kHistoryDays) ++log_.count;
    if (log_.days < 0xFFFFFFFFu) ++log_.days;
    start_day(0, now_ms);
  }
  void start_day(uint8_t flags, uint32_t now_ms) {
    cur_ = DayRecord();
    cur_.flags = flags;
    day_start_ms_ = now_ms;
    saw_dawn_ = false;
  }

  HistoryLog log_;
  DayRecord cur_;
  uint32_t day_start_ms_ = 0;
  bool saw_dawn_ = false;  // this day ignored a dawn edge (too soon after it began)
};

}  // namespace lfl
