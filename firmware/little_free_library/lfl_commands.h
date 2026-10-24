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
  Visits visits;
  float temp_c;
  uint32_t uptime_s;
  uint32_t reset_reason;   // NRF_POWER->RESETREAS as it was at boot
  bool settings_unsaved;   // changed since the last good save
  bool history_unsaved;
  bool save_failed;        // the last flash save attempt failed
  const History* history;  // NULL: the history commands reply "no history"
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

enum class Effect : uint8_t { None, SettingsChanged, Preview, ClearHistory };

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

}  // namespace detail

inline void format_status(const StatusView& st, const Settings& s, char* out, size_t out_n) {
  if (out_n == 0) return;
  out[0] = '\0';
  size_t pos = 0;
  using detail::append;
  append(out, out_n, &pos, "Little Library\n");
  if (!st.dark_known) {
    append(out, out_n, &pos, "sky: ?  panel %.2fV (dark<%.2f light>%.2f)\n", (double)st.panel_v,
           (double)s.dark_v, (double)s.light_v);
  } else {
    append(out, out_n, &pos, "sky: %s  panel %.2fV (dark<%.2f light>%.2f)\n",
           st.dark ? "DARK" : "LIGHT", (double)st.panel_v, (double)s.dark_v, (double)s.light_v);
  }
  append(out, out_n, &pos, "battery: %.2fV %u%% %s\n", (double)st.battery_v,
         (unsigned)battery_percent(st.battery_v), tier_name(st.tier));
  append(out, out_n, &pos, "lights: %d%% door %s\n", detail::pct(st.level),
         st.door_open ? (st.door_stuck ? "OPEN (stuck)" : "OPEN") : "closed");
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
  if (st.settings_unsaved || st.history_unsaved) {
    append(out, out_n, &pos, "unsaved: %s%s%s\n", st.settings_unsaved ? "settings" : "",
           st.settings_unsaved && st.history_unsaved ? ", " : "",
           st.history_unsaved ? "history" : "");
  }
  if (st.save_failed) append(out, out_n, &pos, "last save failed\n");
  append(out, out_n, &pos, "temp %ldC, up %lud%02luh%02lum, last reset: %s\n", lroundf(st.temp_c),
         (unsigned long)(st.uptime_s / 86400u), (unsigned long)((st.uptime_s % 86400u) / 3600u),
         (unsigned long)((st.uptime_s % 3600u) / 60u), reset_reason_name(st.reset_reason));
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

inline Effect handle_command(const char* line, const char* pin, Settings& s, Session& sess,
                             const StatusView& st, char* out, size_t out_n) {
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
  char* sp = strchr(buf, ' ');
  if (sp) {
    *sp = '\0';
    arg = sp + 1;
    if (strchr(arg, ' ')) arg = NULL;  // more than one argument: treat as bad argument below
    if (arg == NULL) arg = const_cast<char*>("\x01");
  }
  // arg == NULL: no argument. arg == "\x01": malformed (extra tokens); fails every parse.

  if (detail::ci_equal(verb, "help")) {
    set_reply(out, out_n,
              "cmds: status, history [N|clear], weeks [N], pin <code>, glow <0-100>, "
              "open <1-100>, hours <0-15/24>, "
              "hold <5-120>, dusk, dark <V>, light <V>, preview, defaults");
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
    // Every command except help/status/history/weeks/pin replies locked, real verb or not.
    set_reply(out, out_n, "locked - send: pin <code>");
    return Effect::None;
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
  if (detail::ci_equal(verb, "defaults")) {
    s = Settings();
    set_reply(out, out_n, "defaults restored");
    return Effect::SettingsChanged;
  }
  set_reply(out, out_n, "? unknown command - send help");
  return Effect::None;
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
                          size_t out_n) {
  bool is_pin = is_pin_line(line ? line : "");
  if (is_pin && !guard.allow(now_ms)) {
    if (out_n > 0) detail::set_reply(out, out_n, kTooManyTries);
    return Effect::None;
  }
  uint8_t wrong_before = sess.wrong_pins;
  bool was_unlocked = sess.unlocked;
  Effect fx = handle_command(line, pin, s, sess, st, out, out_n);
  if (is_pin) {
    // Only a real wrong code counts against the guard, and only a locked -> unlocked change
    // clears it (an over-long or ignored pin line does neither).
    if (sess.wrong_pins > wrong_before) guard.record(false, now_ms);
    else if (!was_unlocked && sess.unlocked) guard.record(true, now_ms);
  }
  return fx;
}

}  // namespace lfl
