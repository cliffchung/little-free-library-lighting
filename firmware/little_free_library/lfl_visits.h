// Visit times for the Little Free Library light: a local clock set once from the phone, the
// 32-bit code each visit is stored as, and the RAM buffers that hold visits until they are
// dated and saved. Pure and header-only (no Arduino includes) so it is unit-tested on the host.
// C++11, integers only, no <time.h>.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace lfl {

// US daylight saving (rules since 2007): from the second Sunday of March 02:00 to the first
// Sunday of November 02:00, local. false keeps standard time all year.
const bool kUsDst = true;

// Times are std_s: seconds since 2025-01-01 00:00 local *standard* time. Daylight saving is
// applied only when converting to or from what a person reads or types.
const uint32_t kClockMinYear = 2025;
const uint32_t kClockMaxYear = 2055;      // the 24-bit minute field lasts until late 2056
const uint32_t kDayS = 86400u;
const int32_t kEpochCivilDays = 20089;    // 1970-01-01 to 2025-01-01, which was a Wednesday

// Howard Hinnant's days_from_civil: days since 1970-01-01 in the proleptic Gregorian calendar.
inline int32_t days_from_civil(int32_t y, uint32_t m, uint32_t d) {
  y -= m <= 2 ? 1 : 0;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const uint32_t yoe = (uint32_t)(y - era * 400);                     // 0-399
  const uint32_t doy = (153u * (m > 2 ? m - 3u : m + 9u) + 2u) / 5u + d - 1u;  // 0-365
  const uint32_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;     // 0-146096
  return era * 146097 + (int32_t)doe - 719468;
}

// And its inverse, civil_from_days.
inline void civil_from_days(int32_t z, int32_t* y, uint32_t* m, uint32_t* d) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const uint32_t doe = (uint32_t)(z - era * 146097);
  const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  const uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  const uint32_t mp = (5u * doy + 2u) / 153u;
  *d = doy - (153u * mp + 2u) / 5u + 1u;
  *m = mp < 10u ? mp + 3u : mp - 9u;
  *y = (int32_t)yoe + era * 400 + (*m <= 2u ? 1 : 0);
}

inline bool is_leap(int32_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

// 0 for a month outside 1-12.
inline uint32_t days_in_month(int32_t y, uint32_t m) {
  static const uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12) return 0;
  return (m == 2 && is_leap(y)) ? 29u : kDays[m - 1];
}

// Days since 2025-01-01.
inline int32_t epoch_day(int32_t y, uint32_t m, uint32_t d) {
  return days_from_civil(y, m, d) - kEpochCivilDays;
}

// Mon = 0 ... Sun = 6.
inline uint8_t weekday_of(int32_t day) {
  int32_t w = (day + 2) % 7;
  return (uint8_t)(w < 0 ? w + 7 : w);
}

struct LocalTime {
  uint16_t year;
  uint8_t month, day;     // 1-12, 1-31
  uint8_t hour, minute;   // 0-23, 0-59
  uint8_t weekday;        // Mon = 0 ... Sun = 6
};

// The day (since 2025-01-01) of the n-th Sunday of a month.
inline int32_t nth_sunday(int32_t y, uint32_t m, uint32_t n) {
  int32_t first = epoch_day(y, m, 1);
  return first + (6 - (int32_t)weekday_of(first)) + 7 * ((int32_t)n - 1);
}

// When daylight time starts and ends in year y, as wall-clock seconds since 2025-01-01 (both
// changes happen at 02:00 on the wall clock). In std_s the start is the same and the end is an
// hour earlier: 02:00 daylight is 01:00 standard.
inline uint32_t dst_start_wall(int32_t y) { return (uint32_t)nth_sunday(y, 3, 2) * kDayS + 7200u; }
inline uint32_t dst_end_wall(int32_t y) { return (uint32_t)nth_sunday(y, 11, 1) * kDayS + 7200u; }

// What a person reads at std_s: an hour later while daylight time is on.
inline LocalTime local_from_std(uint32_t std_s) {
  int32_t y;
  uint32_t m, d;
  uint32_t s = std_s;
  if (kUsDst) {
    civil_from_days((int32_t)(std_s / kDayS) + kEpochCivilDays, &y, &m, &d);
    if (std_s >= dst_start_wall(y) && std_s < dst_end_wall(y) - 3600u) s += 3600u;
  }
  int32_t day = (int32_t)(s / kDayS);
  civil_from_days(day + kEpochCivilDays, &y, &m, &d);
  uint32_t sec = s % kDayS;
  LocalTime t;
  t.year = (uint16_t)y;
  t.month = (uint8_t)m;
  t.day = (uint8_t)d;
  t.hour = (uint8_t)(sec / 3600u);
  t.minute = (uint8_t)((sec % 3600u) / 60u);
  t.weekday = weekday_of(day);
  return t;
}

// A date and time the owner may type: 2025-2055, a real day of that month, 00:00-23:59.
inline bool local_valid(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi) {
  if (y < kClockMinYear || y > kClockMaxYear) return false;
  if (d < 1 || d > days_in_month((int32_t)y, m)) return false;  // also rejects month 0 and 13+
  return h <= 23 && mi <= 59;
}

// A typed local time (local_valid) to std_s. The repeated 01:00-02:00 hour in November reads as
// daylight time, and so does the skipped 02:00-03:00 hour in March.
inline uint32_t std_from_local(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi) {
  uint32_t s = (uint32_t)epoch_day((int32_t)y, m, d) * kDayS + h * 3600u + mi * 60u;
  if (kUsDst && s >= dst_start_wall((int32_t)y) && s < dst_end_wall((int32_t)y)) s -= 3600u;
  return s;
}

// The same to the second, for the wall clock the LoRa bridge sends (lfl_lora.h). The changes fall
// on whole minutes, so the seconds just add on.
inline bool local_valid_s(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi,
                          uint32_t s) {
  return local_valid(y, m, d, h, mi) && s <= 59;
}
inline uint32_t std_from_local_s(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi,
                                 uint32_t s) {
  return std_from_local(y, m, d, h, mi) + s;
}

// True from 01:00 to 01:59 on the night daylight time ends: that hour happens twice, and
// std_from_local reads it as daylight time, an hour off the second time round. A clock taken
// from a wall clock then (the bridge's) is not to be trusted.
inline bool local_repeated_hour(uint32_t y, uint32_t m, uint32_t d, uint32_t h) {
  return kUsDst && m == 11 && h == 1 &&
         epoch_day((int32_t)y, m, d) == nth_sunday((int32_t)y, 11, 1);
}

// A visit as one uint32_t "code":
//   bits 0-23   minutes since 2025-01-01 00:00 standard time (std_s / 60); 0 is never valid
//   bits 24-30  how long the door stayed open, in 5 s units rounded down, at most 126;
//               127 = left open (it reached kStuckOpenMs)
//   bit 31      the sky read dark when the visit was counted
const uint32_t kVisitMinuteMask = 0x00FFFFFFu;
const uint32_t kVisitDarkBit = 0x80000000u;
const uint32_t kDurationStepMs = 5000u;
const uint8_t kVisitMaxDuration = 126;
const uint8_t kVisitStuck = 127;

inline uint8_t duration_code(uint64_t open_ms) {
  uint64_t c = open_ms / kDurationStepMs;
  return c > kVisitMaxDuration ? kVisitMaxDuration : (uint8_t)c;
}

// 0 when std_s cannot be stored (minute 0, or past the 24-bit field).
inline uint32_t visit_code(uint32_t std_s, uint8_t duration, bool dark) {
  uint32_t minute = std_s / 60u;
  if (minute == 0 || minute > kVisitMinuteMask) return 0;
  if (duration > kVisitStuck) duration = kVisitMaxDuration;
  return minute | ((uint32_t)duration << 24) | (dark ? kVisitDarkBit : 0u);
}
inline bool visit_code_valid(uint32_t code) { return (code & kVisitMinuteMask) != 0; }
inline uint32_t visit_minute(uint32_t code) { return code & kVisitMinuteMask; }
inline uint32_t visit_std_s(uint32_t code) { return visit_minute(code) * 60u; }
inline uint8_t visit_duration(uint32_t code) { return (uint8_t)((code >> 24) & 0x7Fu); }
inline bool visit_dark(uint32_t code) { return (code & kVisitDarkBit) != 0; }

// /lfl.vis: this header, then codes oldest first. Appended to; past kVisitFileMax records it is
// rewritten with the newest kVisitFileKeep plus the new ones (see plan_visit_save).
struct VisitFileHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t record_size;
};
static_assert(sizeof(VisitFileHeader) == 8, "the /lfl.vis header is 8 bytes");
const uint32_t kVisitMagic = 0x4C464C56u;  // "LFLV"
const uint16_t kVisitVersion = 1;
const uint32_t kVisitFileMax = 2048;
const uint32_t kVisitFileKeep = 1024;
const uint32_t kVisitHeaderBytes = sizeof(VisitFileHeader);

inline VisitFileHeader visit_file_header() {
  VisitFileHeader h;
  h.magic = kVisitMagic;
  h.version = kVisitVersion;
  h.record_size = (uint16_t)sizeof(uint32_t);
  return h;
}
inline bool visit_header_valid(const VisitFileHeader& h) {
  return h.magic == kVisitMagic && h.version == kVisitVersion && h.record_size == sizeof(uint32_t);
}
// Whole records in a file of this size; a partial record at the end (a cut-off write) is ignored.
inline uint32_t visit_file_records(uint32_t file_size) {
  if (file_size < sizeof(VisitFileHeader)) return 0;
  return (file_size - (uint32_t)sizeof(VisitFileHeader)) / (uint32_t)sizeof(uint32_t);
}

// How the next /lfl.vis save of n new codes is written (lfl_visfile.h does it). The core's
// LittleFS corrupts a file shrunk in place, so no plan ever shrinks one:
// - a plain append writes after the records known good and only grows the file;
// - past kVisitFileMax, or if an append would end before the file does (only after a failed
//   save), the newest records known good (up to kVisitFileKeep) and the new codes go to a temp
//   file that is renamed over the old one;
// - a file with no good header is removed and written anew with only the new codes.
struct VisitSavePlan {
  bool fresh;     // no good header: remove the file, write the header and the new codes
  bool compact;   // rewrite through the temp file, keeping the newest `keep`
  uint32_t keep;  // records ahead of the new codes once saved
};
// records: what the file is known to hold; file_size: its actual size in bytes.
inline VisitSavePlan plan_visit_save(bool header_ok, uint32_t records, uint32_t file_size,
                                     uint32_t n) {
  VisitSavePlan p;
  uint32_t end = kVisitHeaderBytes + (records + n) * (uint32_t)sizeof(uint32_t);
  p.fresh = !header_ok;
  p.compact = header_ok && (records + n > kVisitFileMax || file_size > end);
  if (!header_ok) p.keep = 0;
  else if (!p.compact) p.keep = records;
  else p.keep = records < kVisitFileKeep ? records : kVisitFileKeep;
  return p;
}
// After a failed save, the records to go on with, from what the file holds now (its header and
// whole records). An append or fresh write that landed in part is written over by the retry
// (never appended twice); a compaction was either renamed in, exactly keep + n records, or not.
inline uint32_t visit_records_after_failure(const VisitSavePlan& p, uint32_t n, bool header_ok,
                                            uint32_t records) {
  if (!header_ok) return 0;
  if (p.compact) return records == p.keep + n ? p.keep : records;
  return records < p.keep ? records : p.keep;
}

// Timed visits, newest first: index 0 is the newest. Implemented by the sketch (RAM unsaved
// codes newest-first, then /lfl.vis newest-first, read in chunks) and by an array in the tests.
class VisitSource {
 public:
  virtual ~VisitSource() {}
  virtual uint32_t count() const = 0;
  // Copies up to n codes starting at index first into out; returns how many.
  virtual uint32_t read(uint32_t first, uint32_t* out, uint32_t n) const = 0;
};

const uint32_t kUntimedMax = 512;     // visits waiting for the clock
const uint32_t kUnsavedMax = 512;     // dated codes not yet written to flash
const uint32_t kUnsavedSaveAt = 384;  // three quarters full: save without waiting for the dawn
// So a compaction always has kVisitFileKeep records to keep and room for every unsaved code.
static_assert(kVisitFileKeep + kUnsavedMax <= kVisitFileMax, "compaction leaves room to append");

struct UntimedVisit {
  uint32_t mono_s;    // start, in the controller's monotonic seconds
  uint8_t duration;   // duration code
  bool dark;
};

// The clock, plus visits that wait for it (untimed) or for a flash save (unsaved). Both
// buffers are rings that drop their oldest entry when full.
class VisitBook {
 public:
  bool clock_set() const { return clock_set_; }
  // std_s at a monotonic second. False with no clock, or when the time would fall before 2025
  // or past what a uint32_t holds.
  bool std_at(uint32_t mono_s, uint32_t* std_s) const {
    if (!clock_set_) return false;
    int64_t t = (int64_t)std_at_set_ + ((int64_t)mono_s - (int64_t)mono_s_at_set_);
    if (t < 0 || t > (int64_t)0xFFFFFFFFu) return false;
    *std_s = (uint32_t)t;
    return true;
  }
  // A finished visit. With the clock set it is dated at once and its code returned. Without it
  // the visit waits for the clock and 0 is returned; 0 too when its time cannot be stored and it
  // was dropped (counted in untimed_dropped).
  uint32_t add(uint32_t start_mono_s, uint8_t duration, bool dark) {
    if (clock_set_) return date(start_mono_s, duration, dark);
    if (untimed_n_ == kUntimedMax) {
      untimed_head_ = (untimed_head_ + 1u) % kUntimedMax;
      --untimed_n_;
      count_up(&untimed_dropped_);
    }
    UntimedVisit& u = untimed_[(untimed_head_ + untimed_n_) % kUntimedMax];
    u.mono_s = start_mono_s;
    u.duration = duration;
    u.dark = dark;
    ++untimed_n_;
    return 0;
  }
  // The clock reads std_s at monotonic second mono_s. Dates every waiting visit, oldest first,
  // into the unsaved buffer and returns how many it dated: they are the newest that many unsaved
  // codes. A later set re-bases only what is not dated yet.
  uint32_t set_clock(uint32_t std_s, uint32_t mono_s) {
    clock_set_ = true;
    std_at_set_ = std_s;
    mono_s_at_set_ = mono_s;
    uint32_t dated = 0;
    for (uint32_t i = 0; i < untimed_n_; ++i) {
      const UntimedVisit& u = untimed_[(untimed_head_ + i) % kUntimedMax];
      if (date(u.mono_s, u.duration, u.dark) != 0) ++dated;
    }
    untimed_head_ = 0;
    untimed_n_ = 0;
    return dated;
  }
  // `history clear`: both buffers and their drop counts. The clock stays set.
  void clear() {
    untimed_head_ = untimed_n_ = 0;
    unsaved_head_ = unsaved_n_ = 0;
    untimed_dropped_ = unsaved_dropped_ = 0;
  }

  uint32_t untimed_count() const { return untimed_n_; }
  uint32_t untimed_dropped() const { return untimed_dropped_; }
  uint32_t unsaved_count() const { return unsaved_n_; }
  uint32_t unsaved_dropped() const { return unsaved_dropped_; }
  // 0 is the oldest unsaved code. Out of range reads as 0 (never a valid code).
  uint32_t unsaved_oldest(uint32_t i) const {
    return i < unsaved_n_ ? unsaved_[(unsaved_head_ + i) % kUnsavedMax] : 0u;
  }
  // 0 is the newest.
  uint32_t unsaved_newest(uint32_t i) const {
    return i < unsaved_n_ ? unsaved_oldest(unsaved_n_ - 1u - i) : 0u;
  }
  // The n oldest unsaved codes were written to flash and read back.
  void mark_saved(uint32_t n) {
    if (n > unsaved_n_) n = unsaved_n_;
    unsaved_head_ = (unsaved_head_ + n) % kUnsavedMax;
    unsaved_n_ -= n;
  }

 private:
  static void count_up(uint32_t* n) {
    if (*n < 0xFFFFFFFFu) ++*n;
  }
  uint32_t date(uint32_t start_mono_s, uint8_t duration, bool dark) {
    uint32_t std_s = 0;
    uint32_t code = std_at(start_mono_s, &std_s) ? visit_code(std_s, duration, dark) : 0u;
    if (code == 0) {
      count_up(&untimed_dropped_);
      return 0;
    }
    if (unsaved_n_ == kUnsavedMax) {
      unsaved_head_ = (unsaved_head_ + 1u) % kUnsavedMax;
      --unsaved_n_;
      count_up(&unsaved_dropped_);
    }
    unsaved_[(unsaved_head_ + unsaved_n_) % kUnsavedMax] = code;
    ++unsaved_n_;
    return code;
  }

  UntimedVisit untimed_[kUntimedMax];
  uint32_t unsaved_[kUnsavedMax];
  uint32_t untimed_head_ = 0, untimed_n_ = 0;
  uint32_t unsaved_head_ = 0, unsaved_n_ = 0;
  uint32_t untimed_dropped_ = 0, unsaved_dropped_ = 0;
  bool clock_set_ = false;
  uint32_t std_at_set_ = 0, mono_s_at_set_ = 0;
};
// set_clock's "the newest N unsaved codes" holds only if every untimed visit fits there.
static_assert(kUntimedMax <= kUnsavedMax, "set_clock dates at most kUnsavedMax visits");

}  // namespace lfl
