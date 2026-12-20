// Bluetooth text-command handling for the Little Free Library light. Pure and header-only
// (no Arduino includes, no dynamic memory) so it is unit-tested on the host. One line in,
// settings possibly changed, one reply written. C++11, float only.
#pragma once
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lfl_energy.h"
#include "lfl_link.h"
#include "lfl_logic.h"

namespace lfl {

struct StatusView {
  bool dark_known;
  bool dark;
  float panel_v;
  float battery_v;
  Tier tier;
  float level;
  bool door_open;
  bool door_stuck;
  bool door_pin_high;      // the door pin's level right now, for `door shut`
  Visits visits;
  float temp_c;
  uint32_t uptime_s;
  uint32_t reset_reason;   // NRF_POWER->RESETREAS as it was at boot
  bool settings_unsaved;   // changed since the last good save
  bool history_unsaved;
  bool save_failed;        // the last flash save attempt failed
  const History* history;  // NULL: the history commands reply "no history"
  const VisitSource* visits_src;  // NULL: the visit-time commands reply "no visit times"
  bool clock_set;
  uint32_t clock_std_s;    // now, when the clock is set
  uint32_t untimed;        // visits waiting for the clock
  bool times_unsaved;      // a visit-times save or clear is pending
  LoraView lora;
  const EnergyMeter* energy;  // NULL: `power` and `energy` reply "no power data"
};

// NRF_POWER->RESETREAS bits (the sketch static_asserts them against the nRF headers).
const uint32_t kResetPinReset = 1u << 0;
const uint32_t kResetDog = 1u << 1;
const uint32_t kResetSoftware = 1u << 2;

inline const char* reset_reason_name(uint32_t resetreas) {
  if (resetreas == 0) return "power-on";  // no bit set: power-on or brown-out
  if (resetreas & kResetDog) return "watchdog";
  if (resetreas & kResetSoftware) return "software";
  if (resetreas & kResetPinReset) return "reset pin";
  return "other";
}

struct Session {
  bool unlocked = false;
  uint8_t wrong_pins = 0;  // wrong `pin` attempts this connection; at kMaxWrongPins we stop checking
};

const uint8_t kMaxWrongPins = 3;
const uint8_t kPinFreeTries = 3;           // wrong tries allowed before the cooldown applies
const uint32_t kPinCooldownMs = 60000u;    // then one try per minute
const float kMaxDuskLightV = 4.0f;  // the charger holds the panel near ~4.3 V while charging
const uint32_t kIdleNotifyMs = 30000u;   // disconnect if notifications are never enabled
const uint32_t kIdleRxMs = 180000u;      // disconnect after this long with no received data
const char kTooManyTries[] = "too many tries - reconnect later";
const size_t kReplyMax = 800;           // reply buffer the sketch passes; the longest page fits
const uint16_t kHistoryPageDays = 7;
const uint16_t kWeeksPerPage = 8;
const uint32_t kVisitsPerPage = 20;
const uint32_t kVisitPagesMax = 9999;
const uint32_t kWhenDays = 30;       // `when` with no argument
const uint32_t kWhenDaysMax = 365;
const uint32_t kWhenChunk = 64;      // codes `when` reads from the VisitSource at a time
const unsigned kWhenBar = 12;        // `#` in the busiest hour's bar (the %-12s below)
const char kClockNotSet[] = "clock not set - send: time YYYY-MM-DD HH:MM";

// Remembers wrong PINs across connections, so reconnecting does not reset the lockout.
class PinGuard {
 public:
  bool allow(uint32_t now_ms) const {
    return wrong_ < kPinFreeTries || (now_ms - last_wrong_ms_) >= kPinCooldownMs;
  }
  void record(bool correct, uint32_t now_ms) {
    if (correct) {
      wrong_ = 0;
    } else {
      if (wrong_ < 255) ++wrong_;
      last_wrong_ms_ = now_ms;
    }
  }
  uint8_t wrong() const { return wrong_; }

 private:
  uint8_t wrong_ = 0;
  uint32_t last_wrong_ms_ = 0;
};

const uint32_t kSaveRetryMs = 600000u;       // first retry after a failed flash save: 10 min
const uint32_t kSaveRetryMaxMs = 86400000u;  // doubling each time, up to once a day
const uint32_t kSaveWaitMaxMs = 600000u;     // a save held up this long by a connection ends it

// Wait before the next try after `failures` failed saves in a row: 10, 20, 40 min ... 24 h.
inline uint32_t save_retry_ms(uint8_t failures) {
  if (failures == 0) return 0;
  uint32_t ms = kSaveRetryMs;
  for (uint8_t i = 1; i < failures && ms < kSaveRetryMaxMs; ++i) ms *= 2u;
  return ms > kSaveRetryMaxMs ? kSaveRetryMaxMs : ms;
}

// Flash writes wait for a moment with no connection (see the sketch's service_flash), and back
// off after failures so a broken flash is not erased every few minutes.
inline bool flash_save_due(bool dirty, bool connected, uint8_t failures, uint32_t now_ms,
                           uint32_t failed_ms) {
  if (!dirty || connected) return false;
  return failures == 0 || (now_ms - failed_ms) >= save_retry_ms(failures);
}

// True when a save that only the connection is holding up (`held`) has waited kSaveWaitMaxMs:
// drop the connection once no reply is being sent, so a phone that never goes idle cannot keep
// settings or history unsaved. `held_since` follows now while nothing is held up.
inline bool save_wait_disconnect(bool held, uint32_t now_ms, uint32_t held_since_ms,
                                 bool reply_in_flight) {
  return held && !reply_in_flight && (now_ms - held_since_ms) >= kSaveWaitMaxMs;
}

// True when a connection should be dropped for being idle. last_rx starts at connected_at.
inline bool idle_disconnect(uint32_t now_ms, uint32_t connected_at, uint32_t last_rx,
                            bool notify_enabled) {
  if (!notify_enabled) return (now_ms - connected_at) >= kIdleNotifyMs;
  return (now_ms - last_rx) >= kIdleRxMs;
}

// Compile-time PIN sanity check (C++11 constexpr): 4-20 printable characters, no whitespace.
constexpr size_t pin_len(const char* s, size_t i = 0) {
  return s[i] == '\0' ? i : pin_len(s, i + 1);
}
constexpr bool pin_chars_ok(const char* s, size_t i = 0) {
  return s[i] == '\0' ? true : ((s[i] > ' ' && s[i] < 127) ? pin_chars_ok(s, i + 1) : false);
}
constexpr bool pin_is_valid(const char* s) {
  return pin_len(s) >= 4 && pin_len(s) <= 20 && pin_chars_ok(s);
}

inline bool should_disconnect(const Session& sess) { return sess.wrong_pins >= kMaxWrongPins; }

enum class Effect : uint8_t {
  None, SettingsChanged, Preview, ClearHistory, SetClock, LoraSend,
  EnterUpdate,  // `update now`: save, disconnect, and restart into the bootloader's Bluetooth DFU
};

namespace detail {

// Appends printf-style text at out[*pos], never writing past out_n (NUL always kept).
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
inline void append(char* out, size_t out_n, size_t* pos, const char* fmt, ...) {
  if (out_n == 0 || *pos >= out_n - 1) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(out + *pos, out_n - *pos, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  size_t room = out_n - 1 - *pos;
  *pos += ((size_t)n > room) ? room : (size_t)n;
}

inline int pct(float level) { return (int)lroundf(level * 100.0f); }

inline void set_reply(char* out, size_t out_n, const char* text) {
  if (out_n == 0) return;
  size_t pos = 0;
  out[0] = '\0';
  append(out, out_n, &pos, "%s", text);
}

// Whole token is digits only (and short enough not to overflow). Returns false otherwise.
inline bool parse_uint(const char* t, uint32_t* v) {
  if (t == NULL || *t == '\0' || strlen(t) > 9) return false;
  uint32_t r = 0;
  for (const char* p = t; *p; ++p) {
    if (!isdigit((unsigned char)*p)) return false;
    r = r * 10u + (uint32_t)(*p - '0');
  }
  *v = r;
  return true;
}

// Whole token must be consumed by strtof, and the value finite.
inline bool parse_volts(const char* t, float* v) {
  if (t == NULL || *t == '\0') return false;
  char* end = NULL;
  float f = strtof(t, &end);
  if (end == t || *end != '\0' || !(f == f) || isinf(f)) return false;
  *v = f;
  return true;
}

inline const char* plural(unsigned long n) { return n == 1 ? "" : "s"; }

// "<label>: 14 visits, 3 after dark, 3.71-4.12V saver partial" (no newline).
inline void append_day(char* out, size_t out_n, size_t* pos, const char* label, uint32_t visits,
                       uint32_t dark_visits, uint8_t vmin, uint8_t vmax, uint8_t worst_tier) {
  append(out, out_n, pos, "%s: %lu visit%s, %lu after dark", label, (unsigned long)visits,
         plural(visits), (unsigned long)dark_visits);
  if (vmin != 0 && vmax != 0) {
    append(out, out_n, pos, ", %.2f-%.2fV", (double)battery_from_code(vmin),
           (double)battery_from_code(vmax));
  }
  if (worst_tier != (uint8_t)Tier::Normal) {
    append(out, out_n, pos, " %s", tier_name((Tier)worst_tier));
  }
}

inline void append_day_record(char* out, size_t out_n, size_t* pos, const char* label,
                              const DayRecord& d) {
  append_day(out, out_n, pos, label, d.visits, d.dark_visits, d.vmin, d.vmax, d.worst_tier);
  if (d.flags & kDayPartial) append(out, out_n, pos, " partial");
  if (d.flags & kDayNoDawn) append(out, out_n, pos, " no dawn");
  append(out, out_n, pos, "\n");
}

inline void append_totals(char* out, size_t out_n, size_t* pos, const History& h) {
  const HistoryLog& log = h.log();
  append(out, out_n, pos, "total: %lu visit%s (%lu after dark), %lu day%s, %u day%s with a restart",
         (unsigned long)log.total_visits, plural(log.total_visits),
         (unsigned long)log.total_dark_visits, (unsigned long)log.days, plural(log.days),
         (unsigned)log.restart_days, plural(log.restart_days));
}

inline bool ci_equal(const char* a, const char* b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

inline const char* weekday_name(uint8_t weekday) {
  static const char* const kNames[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
  return weekday < 7 ? kNames[weekday] : "?";
}

// Local time at std_s: "Sat 2026-10-24 19:42" with the year, "Sat 10-24 19:42" without.
inline void append_clock(char* out, size_t out_n, size_t* pos, uint32_t std_s, bool year) {
  LocalTime t = local_from_std(std_s);
  append(out, out_n, pos, "%s ", weekday_name(t.weekday));
  if (year) append(out, out_n, pos, "%u-", (unsigned)t.year);
  append(out, out_n, pos, "%02u-%02u %02u:%02u", (unsigned)t.month, (unsigned)t.day,
         (unsigned)t.hour, (unsigned)t.minute);
}

// A duration code as "45s" or "2m10s", or "10m+" for a door left open.
inline void append_duration(char* out, size_t out_n, size_t* pos, uint8_t code) {
  if (code >= kVisitStuck) {
    append(out, out_n, pos, "10m+");
    return;
  }
  unsigned sec = (unsigned)code * (unsigned)(kDurationStepMs / 1000u);
  if (sec < 60u) append(out, out_n, pos, "%us", sec);
  else append(out, out_n, pos, "%um%02us", sec / 60u, sec % 60u);
}

// min_n to max_n digits at *p (no more), moving *p past them.
inline bool take_digits(const char** p, unsigned min_n, unsigned max_n, uint32_t* v) {
  uint32_t r = 0;
  unsigned n = 0;
  for (; isdigit((unsigned char)**p); ++*p) {
    if (++n > max_n) return false;
    r = r * 10u + (uint32_t)(**p - '0');
  }
  if (n < min_n) return false;
  *v = r;
  return true;
}

// The two `time` tokens, "YYYY-MM-DD" and "HH:MM" (a 4-digit year; 1-2 digit month, day and
// hour; a 2-digit minute), to std_s. False for any other shape or a date local_valid rejects.
inline bool parse_clock(const char* date, const char* hm, uint32_t* std_s) {
  uint32_t y = 0, mo = 0, d = 0, h = 0, mi = 0;
  const char* p = date;
  if (!take_digits(&p, 4, 4, &y) || *p++ != '-') return false;
  if (!take_digits(&p, 1, 2, &mo) || *p++ != '-') return false;
  if (!take_digits(&p, 1, 2, &d) || *p != '\0') return false;
  p = hm;
  if (!take_digits(&p, 1, 2, &h) || *p++ != ':') return false;
  if (!take_digits(&p, 2, 2, &mi) || *p != '\0') return false;
  if (!local_valid(y, mo, d, h, mi)) return false;
  *std_s = std_from_local(y, mo, d, h, mi);
  return true;
}

// The 24 hour lines, the weekday line and the busiest line of `when`, each after a newline.
// Ties go to the earliest hour and weekday.
inline void append_when_table(char* out, size_t out_n, size_t* pos, const uint32_t hours[24],
                              const uint32_t days[7]) {
  static const char* const kDays2[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
  uint8_t top_hour = 0, top_day = 0;
  for (uint8_t h = 1; h < 24; ++h) {
    if (hours[h] > hours[top_hour]) top_hour = h;
  }
  for (uint8_t d = 1; d < 7; ++d) {
    if (days[d] > days[top_day]) top_day = d;
  }
  uint64_t most = hours[top_hour];
  char bar[kWhenBar + 1];
  for (unsigned h = 0; h < 24; ++h) {
    unsigned len = 0;
    if (hours[h] > 0 && most > 0) {
      len = (unsigned)((2u * kWhenBar * (uint64_t)hours[h] + most) / (2u * most));  // rounded
      if (len < 1) len = 1;
    }
    memset(bar, '#', len);
    bar[len] = '\0';
    append(out, out_n, pos, "\n%2u %-12s %lu", h, bar, (unsigned long)hours[h]);
  }
  append(out, out_n, pos, "\n");
  for (unsigned d = 0; d < 7; ++d) {
    append(out, out_n, pos, "%s%s %lu", d == 0 ? "" : " ", kDays2[d], (unsigned long)days[d]);
  }
  append(out, out_n, pos, "\nbusiest: %u-%uh, %s", (unsigned)top_hour, (unsigned)top_hour + 1u,
         weekday_name(top_day));
}

// An age as "45s", "3m", "5h" (under two days) or "12d".
inline void append_age(char* out, size_t out_n, size_t* pos, uint32_t age_s) {
  if (age_s < 60u) append(out, out_n, pos, "%lus", (unsigned long)age_s);
  else if (age_s < 3600u) append(out, out_n, pos, "%lum", (unsigned long)(age_s / 60u));
  else if (age_s < 48u * 3600u) append(out, out_n, pos, "%luh", (unsigned long)(age_s / 3600u));
  else append(out, out_n, pos, "%lud", (unsigned long)(age_s / 86400u));
}

// The battery tier in capitals, for `status` (history lines and the bridge keep tier_name's).
inline const char* tier_caps(Tier t) {
  switch (t) {
    case Tier::Normal: return "NORMAL";
    case Tier::Saver: return "SAVER";
    case Tier::DoorOnly: return "DOOR-ONLY";
    default: return "OFF";
  }
}

// "lora: OK, ack 3m ago -71dBm", "lora: NO REPLY YET", "lora: OFF (no radio, err -2)" or
// "lora: OFF (radio hung)". The state is in capitals so it stands out on a phone.
inline void append_lora(char* out, size_t out_n, size_t* pos, const LoraView& v) {
  if (!v.on && v.err == kLoraHung) {
    append(out, out_n, pos, "lora: OFF (radio hung)");
  } else if (!v.on) {
    append(out, out_n, pos, "lora: OFF (%s, err %d)",
           v.err == kLoraNoChip ? "no radio" : "radio failed", (int)v.err);
  } else if (!v.acked) {
    append(out, out_n, pos, "lora: NO REPLY YET");
  } else {
    append(out, out_n, pos, "lora: OK, ack ");
    append_age(out, out_n, pos, v.ack_age_s);
    append(out, out_n, pos, " ago %ddBm", (int)v.rssi_dbm);
  }
}

}  // namespace detail

inline void format_status(const StatusView& st, const Settings& s, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  append(out, out_n, &pos, "Little Free Pokemon Center\n");
  if (!st.dark_known) {
    append(out, out_n, &pos, "sky: ?  panel %.2fV (dark<%.2f light>%.2f)\n", (double)st.panel_v,
           (double)s.dark_v, (double)s.light_v);
  } else {
    append(out, out_n, &pos, "sky: %s  panel %.2fV (dark<%.2f light>%.2f)\n",
           st.dark ? "DARK" : "LIGHT", (double)st.panel_v, (double)s.dark_v, (double)s.light_v);
  }
  append(out, out_n, &pos, "battery: %.2fV %u%% %s\n", (double)st.battery_v,
         (unsigned)battery_percent(st.battery_v), detail::tier_caps(st.tier));
  append(out, out_n, &pos, "lights: %d%% door %s%s\n", detail::pct(st.level),
         st.door_open ? (st.door_stuck ? "OPEN (stuck)" : "OPEN") : "CLOSED",
         s.door_reversed ? " (reversed contact)" : "");
  if (s.glow_hours == kAllNight) {
    append(out, out_n, &pos, "set: glow %u%% open %u%% hours all-night hold %us\n",
           (unsigned)s.glow_pct, (unsigned)s.open_pct, (unsigned)s.hold_s);
  } else if (s.glow_hours == 0) {
    append(out, out_n, &pos, "set: glow %u%% open %u%% hours door-only hold %us\n",
           (unsigned)s.glow_pct, (unsigned)s.open_pct, (unsigned)s.hold_s);
  } else {
    append(out, out_n, &pos, "set: glow %u%% open %u%% hours %u hold %us\n", (unsigned)s.glow_pct,
           (unsigned)s.open_pct, (unsigned)s.glow_hours, (unsigned)s.hold_s);
  }
  append(out, out_n, &pos, "visits: today %lu, yesterday %lu, total %lu\n",
         (unsigned long)st.visits.today, (unsigned long)st.visits.yesterday,
         (unsigned long)st.visits.total);
  if (st.settings_unsaved || st.history_unsaved || st.times_unsaved) {
    const char* sep = " ";
    append(out, out_n, &pos, "unsaved:");
    if (st.settings_unsaved) {
      append(out, out_n, &pos, "%ssettings", sep);
      sep = ", ";
    }
    if (st.history_unsaved) {
      append(out, out_n, &pos, "%shistory", sep);
      sep = ", ";
    }
    if (st.times_unsaved) append(out, out_n, &pos, "%svisit times", sep);
    append(out, out_n, &pos, "\n");
  }
  if (st.save_failed) append(out, out_n, &pos, "LAST SAVE FAILED\n");
  if (st.clock_set) {
    append(out, out_n, &pos, "clock: ");
    detail::append_clock(out, out_n, &pos, st.clock_std_s, false);
    append(out, out_n, &pos, "\n");
  } else {
    append(out, out_n, &pos, "clock: NOT SET\n");
  }
  detail::append_lora(out, out_n, &pos, st.lora);
  append(out, out_n, &pos, "\n");
  append(out, out_n, &pos, "temp %ldC, up %lud%02luh%02lum, last reset: %s\n", lroundf(st.temp_c),
         (unsigned long)(st.uptime_s / 86400u), (unsigned long)((st.uptime_s % 86400u) / 3600u),
         (unsigned long)((st.uptime_s % 3600u) / 60u), reset_reason_name(st.reset_reason));
}

// `lora`: the status line, then the counters, the last ack and the last clock sync.
inline void format_lora(const LoraView& v, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  detail::append_lora(out, out_n, &pos, v);
  append(out, out_n, &pos, "\nsends %lu, acks %lu, failures %lu", (unsigned long)v.sends,
         (unsigned long)v.acks, (unsigned long)v.failures);
  if (v.radio_errors > 0) {
    append(out, out_n, &pos, ", radio errors %lu", (unsigned long)v.radio_errors);
  }
  if (v.acked) {
    append(out, out_n, &pos, "\nlast ack ");
    detail::append_age(out, out_n, &pos, v.ack_age_s);
    append(out, out_n, &pos, " ago: %ddBm, SNR %.1fdB", (int)v.rssi_dbm, (double)v.snr_db);
  }
  if (!v.on) return;
  if (v.synced) {
    append(out, out_n, &pos, "\nclock sync ");
    detail::append_age(out, out_n, &pos, v.sync_age_s);
    append(out, out_n, &pos, " ago");
  } else {
    append(out, out_n, &pos, "\nclock sync: none yet");
  }
}

// Seven days starting `first` days ago (1 = yesterday), today first when asked, then totals.
inline void format_history(const History& h, uint32_t first, bool with_today, char* out,
                           size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  if (with_today) detail::append_day_record(out, out_n, &pos, "today", h.today());
  if (h.count() == 0) {
    append(out, out_n, &pos, "no full days yet\n");
  } else if (first > h.count()) {
    append(out, out_n, &pos, "only %u day%s logged so far\n", (unsigned)h.count(),
           detail::plural(h.count()));
  } else {
    char label[8];
    for (uint32_t d = first; d < first + kHistoryPageDays && d <= h.count(); ++d) {
      snprintf(label, sizeof(label), "-%lu", (unsigned long)d);
      detail::append_day_record(out, out_n, &pos, label, h.day(d));
    }
  }
  detail::append_totals(out, out_n, &pos, h);
}

// Up to eight 7-day weeks starting `first_week` weeks ago (week 1 = the last 7 full days).
inline void format_weeks(const History& h, uint32_t first_week, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  uint32_t first_day = (first_week - 1u) * kHistoryPageDays + 1u;
  if (h.count() == 0) {
    append(out, out_n, &pos, "no full days yet\n");
  } else if (first_day > h.count()) {
    append(out, out_n, &pos, "only %u day%s logged so far\n", (unsigned)h.count(),
           detail::plural(h.count()));
  } else {
    char label[10];
    for (uint32_t w = first_week; w < first_week + kWeeksPerPage; ++w) {
      Summary sum = h.summarize((w - 1u) * kHistoryPageDays + 1u, kHistoryPageDays);
      if (sum.days == 0) break;
      snprintf(label, sizeof(label), "wk -%lu", (unsigned long)w);
      detail::append_day(out, out_n, &pos, label, sum.visits, sum.dark_visits, sum.vmin, sum.vmax,
                         sum.worst_tier);
      if (sum.days < kHistoryPageDays) {
        append(out, out_n, &pos, " (%u day%s)", (unsigned)sum.days, detail::plural(sum.days));
      }
      append(out, out_n, &pos, "\n");
    }
  }
  detail::append_totals(out, out_n, &pos, h);
}

// Page `page` (1 = newest) of 20 timed visits, newest first, then how many wait for the clock.
inline void format_visits(const VisitSource& src, uint32_t page, bool clock_set, uint32_t untimed,
                          char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  uint32_t total = src.count();
  if (total == 0) {
    append(out, out_n, &pos, "no timed visits yet");
    if (!clock_set) append(out, out_n, &pos, " - set the clock: time YYYY-MM-DD HH:MM");
    return;
  }
  uint32_t pages = (total - 1u) / kVisitsPerPage + 1u;
  if (page > pages) {
    append(out, out_n, &pos, "only %lu page%s", (unsigned long)pages, detail::plural(pages));
    return;
  }
  uint32_t first = (page - 1u) * kVisitsPerPage;
  uint32_t n = total - first < kVisitsPerPage ? total - first : kVisitsPerPage;
  append(out, out_n, &pos, "visits %lu-%lu of %lu, newest first:", (unsigned long)(first + 1u),
         (unsigned long)(first + n), (unsigned long)total);
  uint32_t codes[kVisitsPerPage];
  uint32_t got = src.read(first, codes, n);
  for (uint32_t i = 0; i < got && i < n; ++i) {
    if (!visit_code_valid(codes[i])) continue;  // a damaged record
    append(out, out_n, &pos, "\n");
    detail::append_clock(out, out_n, &pos, visit_std_s(codes[i]), false);
    append(out, out_n, &pos, " ");
    detail::append_duration(out, out_n, &pos, visit_duration(codes[i]));
    if (visit_dark(codes[i])) append(out, out_n, &pos, " dark");
  }
  if (untimed > 0) {
    append(out, out_n, &pos, "\n%lu visit%s wait%s for the clock - send time",
           (unsigned long)untimed, detail::plural(untimed), untimed == 1 ? "s" : "");
  }
}

// Popular hours and weekdays among the timed visits of the last `days` days, by local time,
// with the median stay (the lower middle; doors left open are left out). Reads all of src in
// chunks: up to all of /lfl.vis plus the RAM buffer.
inline void format_when(const VisitSource& src, uint32_t days, uint32_t now_std_s, char* out,
                        size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  uint32_t now_min = now_std_s / 60u;
  uint32_t span = days * 1440u;
  uint32_t from = now_min > span ? now_min - span : 0u;  // the window's first minute
  uint32_t hours[24] = {0}, wdays[7] = {0};
  uint16_t stays[kVisitStuck] = {0};  // visits per duration code 0-126
  uint32_t visits = 0, with_stay = 0, oldest = 0xFFFFFFFFu;
  uint32_t chunk[kWhenChunk];
  uint32_t total = src.count();
  for (uint32_t i = 0; i < total;) {
    uint32_t want = total - i < kWhenChunk ? total - i : kWhenChunk;
    uint32_t got = src.read(i, chunk, want);
    if (got == 0) break;
    if (got > want) got = want;
    for (uint32_t k = 0; k < got; ++k) {
      uint32_t code = chunk[k];
      if (!visit_code_valid(code)) continue;
      uint32_t minute = visit_minute(code);
      if (minute < oldest) oldest = minute;
      if (minute < from) continue;
      LocalTime t = local_from_std(visit_std_s(code));
      ++hours[t.hour];
      ++wdays[t.weekday];
      ++visits;
      uint8_t stay = visit_duration(code);
      if (stay != kVisitStuck && stays[stay] < 0xFFFFu) {
        ++stays[stay];
        ++with_stay;
      }
    }
    i += got;
  }
  if (visits == 0) {
    append(out, out_n, &pos, "no timed visits in the last %lu day%s", (unsigned long)days,
           detail::plural(days));
    return;
  }
  append(out, out_n, &pos, "when, last %lu day%s: %lu visit%s", (unsigned long)days,
         detail::plural(days), (unsigned long)visits, detail::plural(visits));
  if (oldest > from) {  // the records do not reach back to the window's start
    uint32_t ago = oldest < now_min ? (now_min - oldest + 1439u) / 1440u : 0u;
    append(out, out_n, &pos, " (timed visits start %lu day%s ago)", (unsigned long)ago,
           detail::plural(ago));
  }
  detail::append_when_table(out, out_n, &pos, hours, wdays);
  if (with_stay > 0) {
    uint32_t middle = (with_stay - 1u) / 2u, seen = 0;
    uint8_t code = 0;
    for (; code < kVisitStuck - 1u; ++code) {
      seen += stays[code];
      if (seen > middle) break;
    }
    append(out, out_n, &pos, "\ntypical stay ");
    detail::append_duration(out, out_n, &pos, code);
  }
}

// `when all`: the same table from the lifetime weekday-by-hour counts in the history file.
inline void format_when_all(const History& h, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  uint32_t hours[24] = {0}, wdays[7] = {0}, visits = 0;
  for (unsigned d = 0; d < 7; ++d) {
    for (unsigned hr = 0; hr < 24; ++hr) {
      uint32_t v = h.log().by_hour[d][hr];
      hours[hr] += v;
      wdays[d] += v;
      visits += v;
    }
  }
  if (visits == 0) {
    append(out, out_n, &pos, "no timed visits yet");
    return;
  }
  append(out, out_n, &pos, "when, all time: %lu visit%s", (unsigned long)visits,
         detail::plural(visits));
  detail::append_when_table(out, out_n, &pos, hours, wdays);
}

// clock_std_s receives the parsed time when the reply is Effect::SetClock.
// `power`: the charge state and the energy estimates, from an EnergyMeter. Estimates: see
// lfl_energy.h.
inline void format_power(const StatusView& st, const Settings& s, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  if (st.energy == NULL) {
    detail::set_reply(out, out_n, "no power data");
    return;
  }
  const EnergyMeter& e = *st.energy;
  EnergyDay t = e.today();
  size_t pos = 0;
  using detail::append;
  append(out, out_n, &pos, "power (estimated: no current sensor)\n");
  append(out, out_n, &pos, "charge: %s\n", charge_name(e.charge()));
  float avg = EnergyMeter::avg_ma(t);
  if (avg < 0.0f) {
    append(out, out_n, &pos, "draw: %.1f mA now, avg ?\n", (double)e.draw_ma());
  } else {
    append(out, out_n, &pos, "draw: %.1f mA now, avg %.1f mA today\n", (double)e.draw_ma(),
           (double)avg);
  }
  append(out, out_n, &pos, "today: %.2f Wh, %.0f mAh, lit %.1f h\n", (double)t.wh, (double)t.mah,
         (double)((float)t.lit_ms / 3.6e6f));
  float rate = e.wh_per_day();
  float days = e.runway_days(st.battery_v);
  if (rate < 0.0f) {
    append(out, out_n, &pos, "rate: ? Wh/day, runway ?\n");
  } else {
    append(out, out_n, &pos, "rate: %.2f Wh/day, runway %.1f d with no sun\n", (double)rate,
           (double)days);
  }
  if (s.strip_ma == 0) {
    append(out, out_n, &pos, "strip: %u mA at full (default, send strip <mA>)", (unsigned)e.strip_ma());
  } else {
    append(out, out_n, &pos, "strip: %u mA at full", (unsigned)e.strip_ma());
  }
}

// `energy [N]`: today and the last N complete days (dawn to dawn, kept in RAM only).
inline void format_energy(const StatusView& st, uint32_t n, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  if (st.energy == NULL) {
    detail::set_reply(out, out_n, "no power data");
    return;
  }
  const EnergyMeter& e = *st.energy;
  size_t pos = 0;
  using detail::append;
  for (uint32_t i = 0; i <= n; ++i) {
    EnergyDay d = i == 0 ? e.today() : e.day((uint8_t)i);
    if (i > e.count() && i > 0) break;
    float avg = EnergyMeter::avg_ma(d);
    if (i == 0) append(out, out_n, &pos, "today: ");
    else append(out, out_n, &pos, "-%ud: ", (unsigned)i);
    if (avg < 0.0f) append(out, out_n, &pos, "%.2f Wh, avg ?, lit %.1f h\n", (double)d.wh, (double)((float)d.lit_ms / 3.6e6f));
    else append(out, out_n, &pos, "%.2f Wh, avg %.1f mA, lit %.1f h\n", (double)d.wh, (double)avg, (double)((float)d.lit_ms / 3.6e6f));
  }
  if (e.count() == 0) append(out, out_n, &pos, "(no complete day yet; a restart clears these)");
}

inline Effect handle_command(const char* line, const char* pin, Settings& s, Session& sess,
                             const StatusView& st, char* out, size_t out_n,
                             uint32_t* clock_std_s = NULL) {
  using detail::set_reply;
  if (out_n == 0) return Effect::None;
  out[0] = '\0';

  // Copy, trim, and collapse whitespace runs into single spaces.
  char buf[128];
  size_t n = 0;
  bool too_long = false;
  bool pending_space = false;
  for (const char* p = line ? line : ""; *p; ++p) {
    if (isspace((unsigned char)*p)) {
      pending_space = (n > 0);
      continue;
    }
    if (pending_space) {
      if (n + 1 >= sizeof(buf)) { too_long = true; break; }
      buf[n++] = ' ';
      pending_space = false;
    }
    if (n + 1 >= sizeof(buf)) { too_long = true; break; }
    buf[n++] = *p;
  }
  buf[n] = '\0';
  if (too_long) {
    set_reply(out, out_n, "? unknown command - send help");
    return Effect::None;
  }

  char* verb = buf;
  char* arg = NULL;
  char* rest = NULL;  // every token after the verb: only `time` takes two
  char* sp = strchr(buf, ' ');
  if (sp) {
    *sp = '\0';
    arg = rest = sp + 1;
    if (strchr(arg, ' ')) arg = NULL;  // more than one argument: treat as bad argument below
    if (arg == NULL) arg = const_cast<char*>("\x01");
  }
  // arg == NULL: no argument. arg == "\x01": malformed (extra tokens); fails every parse.

  if (detail::ci_equal(verb, "help")) {
    set_reply(out, out_n,
              "cmds: status, history [N|clear], weeks [N], visits [N], when [days|all], "
              "time [YYYY-MM-DD HH:MM], lora [send], power, energy [N], pin <code>, glow <0-100>, open <1-100>, "
              "hours <0-15/24>, hold <5-120>, timeout <1-60>, strip <mA>, dusk, dark <V>, light <V>, preview, "
              "door shut, "
              "defaults, update now");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "status") || detail::ci_equal(verb, "s")) {
    format_status(st, s, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "history") || detail::ci_equal(verb, "h")) {
    if (arg != NULL && detail::ci_equal(arg, "clear")) {
      if (!sess.unlocked) {
        set_reply(out, out_n, "locked - send: pin <code>");
        return Effect::None;
      }
      set_reply(out, out_n, "history cleared");
      return Effect::ClearHistory;
    }
    if (st.history == NULL) {
      set_reply(out, out_n, "no history");
      return Effect::None;
    }
    uint32_t first = 1;
    if (arg != NULL && (!detail::parse_uint(arg, &first) || first < 1 || first > kHistoryDays)) {
      set_reply(out, out_n, "history <1-364> or history clear");
      return Effect::None;
    }
    format_history(*st.history, first, arg == NULL, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "power") || detail::ci_equal(verb, "p")) {
    format_power(st, s, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "energy")) {
    uint32_t n = 3;
    if (arg != NULL && (!detail::parse_uint(arg, &n) || n < 1 || n > kEnergyDays)) {
      set_reply(out, out_n, "energy <1-7>");
      return Effect::None;
    }
    format_energy(st, n, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "weeks")) {
    if (st.history == NULL) {
      set_reply(out, out_n, "no history");
      return Effect::None;
    }
    uint32_t first = 1;
    if (arg != NULL &&
        (!detail::parse_uint(arg, &first) || first < 1 || first > kHistoryDays / kHistoryPageDays)) {
      set_reply(out, out_n, "weeks <1-52>");
      return Effect::None;
    }
    format_weeks(*st.history, first, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "visits")) {
    if (st.visits_src == NULL) {
      set_reply(out, out_n, "no visit times");
      return Effect::None;
    }
    uint32_t page = 1;
    if (arg != NULL && (!detail::parse_uint(arg, &page) || page < 1 || page > kVisitPagesMax)) {
      set_reply(out, out_n, "visits <1-9999>");
      return Effect::None;
    }
    format_visits(*st.visits_src, page, st.clock_set, st.untimed, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "when")) {
    if (st.visits_src == NULL) {
      set_reply(out, out_n, "no visit times");
      return Effect::None;
    }
    if (arg != NULL && detail::ci_equal(arg, "all")) {  // the lifetime counts: no clock needed
      if (st.history == NULL) {
        set_reply(out, out_n, "no history");
        return Effect::None;
      }
      format_when_all(*st.history, out, out_n);
      return Effect::None;
    }
    uint32_t days = kWhenDays;
    if (arg != NULL && (!detail::parse_uint(arg, &days) || days < 1 || days > kWhenDaysMax)) {
      set_reply(out, out_n, "when <1-365> or when all");
      return Effect::None;
    }
    if (!st.clock_set) {
      set_reply(out, out_n, kClockNotSet);
      return Effect::None;
    }
    format_when(*st.visits_src, days, st.clock_std_s, out, out_n);
    return Effect::None;
  }
  if (detail::ci_equal(verb, "time")) {
    size_t pos = 0;
    if (rest == NULL) {  // reading the clock needs no PIN
      if (!st.clock_set) {
        set_reply(out, out_n, kClockNotSet);
      } else {
        detail::append(out, out_n, &pos, "clock: ");
        detail::append_clock(out, out_n, &pos, st.clock_std_s, true);
      }
      return Effect::None;
    }
    if (!sess.unlocked) {
      set_reply(out, out_n, "locked - send: pin <code>");
      return Effect::None;
    }
    // The only command with two arguments: the date, then the time.
    char* hm = strchr(rest, ' ');
    uint32_t std_s = 0;
    if (hm != NULL) *hm++ = '\0';
    if (hm == NULL || strchr(hm, ' ') != NULL || !detail::parse_clock(rest, hm, &std_s)) {
      set_reply(out, out_n, "time YYYY-MM-DD HH:MM (24-hour)");
      return Effect::None;
    }
    // The sketch dates every waiting visit when it applies this (Controller::set_clock).
    detail::append(out, out_n, &pos, "clock set: ");
    detail::append_clock(out, out_n, &pos, std_s, true);
    if (st.untimed > 0) {
      detail::append(out, out_n, &pos, ", dated %lu earlier visit%s", (unsigned long)st.untimed,
                     detail::plural(st.untimed));
    }
    if (clock_std_s != NULL) *clock_std_s = std_s;
    return Effect::SetClock;
  }
  if (detail::ci_equal(verb, "lora")) {
    if (arg == NULL) {  // reading the counters needs no PIN
      format_lora(st.lora, out, out_n);
      return Effect::None;
    }
    if (!detail::ci_equal(arg, "send")) {
      set_reply(out, out_n, "lora or lora send");
      return Effect::None;
    }
    if (!sess.unlocked) {
      set_reply(out, out_n, "locked - send: pin <code>");
      return Effect::None;
    }
    if (!st.lora.on) {
      size_t pos = 0;
      detail::append_lora(out, out_n, &pos, st.lora);
      return Effect::None;
    }
    set_reply(out, out_n, "lora: report queued");
    return Effect::LoraSend;
  }
  if (detail::ci_equal(verb, "pin")) {
    if (sess.wrong_pins >= kMaxWrongPins) {
      set_reply(out, out_n, kTooManyTries);
      return Effect::None;
    }
    if (arg != NULL && pin != NULL && strcmp(arg, pin) == 0) {
      sess.unlocked = true;
      set_reply(out, out_n, "unlocked");
    } else {
      if (sess.wrong_pins < 255) ++sess.wrong_pins;
      set_reply(out, out_n, "wrong pin");
    }
    return Effect::None;
  }
  if (!sess.unlocked) {
    // Every command except help/status/history/weeks/visits/when/time/lora/pin replies locked,
    // real verb or not.
    set_reply(out, out_n, "locked - send: pin <code>");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "update")) {
    if (arg == NULL || !detail::ci_equal(arg, "now")) {
      set_reply(out, out_n,
                "update now - restarts into Bluetooth update mode: the light is off until the "
                "update ends or the board is restarted");
      return Effect::None;
    }
    set_reply(out, out_n,
              "update mode: saving, then restarting. Connect to AdaDFU (nRF Connect) and send "
              "the .zip");
    return Effect::EnterUpdate;
  }

  Settings t = s;
  uint32_t v = 0;
  char reply[96];
  bool ok_int = detail::parse_uint(arg, &v);

  if (detail::ci_equal(verb, "glow")) {
    if (ok_int && v <= 100) {
      t.glow_pct = (uint8_t)v;
      if (valid(t)) {
        s = t;
        snprintf(reply, sizeof(reply), "glow %u%%", (unsigned)v);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "glow must be 0-100");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "open")) {
    if (ok_int && v >= 1 && v <= 100) {
      t.open_pct = (uint8_t)v;
      if (valid(t)) {
        s = t;
        snprintf(reply, sizeof(reply), "open %u%%", (unsigned)v);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "open must be 1-100");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "hours")) {
    if (ok_int && (v <= 15 || v == kAllNight)) {
      t.glow_hours = (uint8_t)v;
      if (valid(t)) {
        s = t;
        if (v == kAllNight) set_reply(out, out_n, "hours all-night");
        else if (v == 0) set_reply(out, out_n, "hours door-only");
        else {
          snprintf(reply, sizeof(reply), "hours %u", (unsigned)v);
          set_reply(out, out_n, reply);
        }
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "hours must be 0-15 or 24");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "hold")) {
    if (ok_int && v >= 5 && v <= 120) {
      t.hold_s = (uint8_t)v;
      if (valid(t)) {
        s = t;
        snprintf(reply, sizeof(reply), "hold %us", (unsigned)v);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "hold must be 5-120");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "timeout")) {
    if (ok_int && v <= 60) {
      t.stuck_min = (uint8_t)v;
      if (valid(t)) {
        s = t;
        if (v == 0) snprintf(reply, sizeof(reply), "timeout default (%u min)", (unsigned)(kStuckOpenMs / kMinute));
        else snprintf(reply, sizeof(reply), "timeout %u min", (unsigned)v);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "timeout must be 1-60 min (0 = default)");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "strip")) {
    if (ok_int && v <= kMaxStripMa) {
      t.strip_ma = (uint16_t)v;
      if (valid(t)) {
        s = t;
        if (v == 0) snprintf(reply, sizeof(reply), "strip default (%u mA)", (unsigned)kDefaultStripMa);
        else snprintf(reply, sizeof(reply), "strip %u mA", (unsigned)v);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "strip must be 0-1500 mA (0 = default)");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "dusk")) {
    if (!st.dark_known) {
      set_reply(out, out_n, "no panel reading yet");
      return Effect::None;
    }
    float dark = st.panel_v;
    if (!(dark >= 0.10f)) dark = 0.10f;
    if (dark + 0.3f > kMaxDuskLightV) {
      set_reply(out, out_n, "too light to calibrate - try later");
      return Effect::None;
    }
    float light = dark + 1.5f;
    if (light > kMaxDuskLightV) light = kMaxDuskLightV;
    t.dark_v = dark;
    t.light_v = light;
    if (!valid(t)) {
      set_reply(out, out_n, "light must be at least 0.3V above dark");
      return Effect::None;
    }
    s = t;
    snprintf(reply, sizeof(reply), "dusk set: dark<%.2fV light>%.2fV", (double)dark, (double)light);
    set_reply(out, out_n, reply);
    return Effect::SettingsChanged;
  }
  if (detail::ci_equal(verb, "dark") || detail::ci_equal(verb, "light")) {
    bool is_dark = detail::ci_equal(verb, "dark");
    float f = 0.0f;
    if (!is_dark && detail::parse_volts(arg, &f) && f > kMaxDuskLightV) {
      set_reply(out, out_n, "light must be 4.00V or less");
      return Effect::None;
    }
    if (detail::parse_volts(arg, &f)) {
      if (is_dark) t.dark_v = f;
      else t.light_v = f;
      if (valid(t)) {
        s = t;
        snprintf(reply, sizeof(reply), is_dark ? "dark<%.2fV" : "light>%.2fV", (double)f);
        set_reply(out, out_n, reply);
        return Effect::SettingsChanged;
      }
    }
    set_reply(out, out_n, "light must be at least 0.3V above dark");
    return Effect::None;
  }
  if (detail::ci_equal(verb, "preview")) {
    set_reply(out, out_n, "preview: 10s glow, 5s open");
    return Effect::Preview;
  }
  if (detail::ci_equal(verb, "door")) {
    if (arg == NULL || !detail::ci_equal(arg, "shut")) {
      set_reply(out, out_n, "door shut - send it while the door is shut");
      return Effect::None;
    }
    // A shut door holds the magnet on the contact. Pin HIGH then means the contact is open.
    t.door_reversed = st.door_pin_high ? 1 : 0;
    s = t;
    set_reply(out, out_n, t.door_reversed ? "door learned: contact open while shut (reversed)"
                                          : "door learned: contact closed while shut");
    return Effect::SettingsChanged;
  }
  if (detail::ci_equal(verb, "defaults")) {
    s = Settings();
    s.door_reversed = t.door_reversed;  // it describes the wiring, not a preference
    s.strip_ma = t.strip_ma;            // and so does the strip's current
    set_reply(out, out_n, "defaults restored");
    return Effect::SettingsChanged;
  }
  set_reply(out, out_n, "? unknown command - send help");
  return Effect::None;
}

// How many bytes of a reply to put in the next notification: at most `room`, and never past
// the end of a line, so each line starts a new packet (the phone app shows a row per packet).
inline size_t reply_chunk_len(const char* p, size_t n, size_t room) {
  if (n > room) n = room;
  for (size_t i = 0; i < n; ++i) {
    if (p[i] == '\n') return i + 1;
  }
  return n;
}

// True when the line's first token is "pin" (case-insensitive).
inline bool is_pin_line(const char* line) {
  while (*line && isspace((unsigned char)*line)) ++line;
  const char* word = "pin";
  for (; *word; ++word, ++line) {
    if (tolower((unsigned char)*line) != *word) return false;
  }
  return *line == '\0' || isspace((unsigned char)*line);
}

// handle_command plus the cross-connection PIN guard. This is what the sketch calls.
inline Effect handle_line(const char* line, const char* pin, Settings& s, Session& sess,
                          PinGuard& guard, uint32_t now_ms, const StatusView& st, char* out,
                          size_t out_n, uint32_t* clock_std_s = NULL) {
  bool is_pin = is_pin_line(line ? line : "");
  if (is_pin && !guard.allow(now_ms)) {
    if (out_n > 0) detail::set_reply(out, out_n, kTooManyTries);
    return Effect::None;
  }
  uint8_t wrong_before = sess.wrong_pins;
  bool was_unlocked = sess.unlocked;
  Effect fx = handle_command(line, pin, s, sess, st, out, out_n, clock_std_s);
  if (is_pin) {
    // Only a real wrong code counts against the guard, and only a locked -> unlocked change
    // clears it (an over-long or ignored pin line does neither).
    if (sess.wrong_pins > wrong_before) guard.record(false, now_ms);
    else if (!was_unlocked && sess.unlocked) guard.record(true, now_ms);
  }
  return fx;
}

}  // namespace lfl
