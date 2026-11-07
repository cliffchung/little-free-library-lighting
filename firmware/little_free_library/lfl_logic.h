// Pure behavior logic for the Little Free Library light. No Arduino includes, so it is
// unit-tested on the host. C++11, float only, all timers are uint32_t milliseconds compared
// by unsigned subtraction (correct across the millis() wrap); visit times use the controller's
// own 64-bit monotonic clock instead.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "lfl_battery.h"
#include "lfl_energy.h"
#include "lfl_history.h"
#include "lfl_visits.h"

namespace lfl {

const uint32_t kSecond = 1000u;
const uint32_t kMinute = 60u * kSecond;
const uint32_t kHour = 60u * kMinute;

const uint32_t kDarkDwellMs = 3u * kMinute;    // smoothed panel below dark_v this long -> dusk
const uint32_t kLightDwellMs = 5u * kMinute;   // smoothed panel above light_v this long -> dawn
const float kPanelSmoothing = 0.2f;
const uint32_t kDebounceMs = 60u;
const uint32_t kStuckOpenMs = 5u * kMinute;   // the default: open this long counts as left open (`timeout`)
const uint32_t kVisitClosedMs = 3u * kSecond;
const uint32_t kFadeDuskMs = 60u * kSecond;    // dusk, dawn, glow-hours end, tier change
const uint32_t kFadeOpenMs = 400u;
const uint32_t kFadeCloseMs = 3u * kSecond;
const uint32_t kSaverGlowMs = 3u * kHour;
const uint32_t kPreviewGlowMs = 10u * kSecond;
const uint32_t kPreviewOpenMs = 5u * kSecond;
const float kGamma = 2.2f;
const float kDesignV = 3.5f;  // battery voltage at which duty = linear level
const float kKneeV = 2.7f;    // strip stops conducting here
const uint8_t kAllNight = 24;

// The core's millis() wraps at 4,194,304,000 ms (ticks*1000/1024 on a 32-bit 1024 Hz tick), not
// 2^32, so every elapsed-time subtraction across that wrap is ~28 h too big. Build "now" from
// the raw tick count instead: extend to 64 bits, convert, and let the uint32_t cast wrap cleanly.
const uint32_t kTickHz = 1024;

class TickClock {
 public:
  uint64_t extend(uint32_t raw_ticks) {
    if (raw_ticks < prev_) ++wraps_;
    prev_ = raw_ticks;
    return ((uint64_t)wraps_ << 32) | raw_ticks;
  }

 private:
  uint32_t prev_ = 0;
  uint32_t wraps_ = 0;
};

inline uint32_t ms_from_ticks(uint64_t ticks64) {
  return (uint32_t)(ticks64 * 1000u / kTickHz);
}
inline uint32_t uptime_s_from_ticks(uint64_t ticks64) { return (uint32_t)(ticks64 / kTickHz); }

struct Settings {
  uint8_t glow_pct = 20;
  uint8_t open_pct = 70;
  uint8_t glow_hours = kAllNight;
  uint8_t hold_s = 20;
  uint8_t door_reversed = 0;  // 1: the contact is open while the door is shut (`door shut`)
  // Minutes the door may stay open before it counts as left open and the strip returns to the glow
  // (`timeout`); 0 = the default, 5. Like strip_ma it sits in what was padding (zero in every older
  // saved file), so the stored format keeps its version.
  uint8_t stuck_min = 0;
  // The strip's mA at full duty, for the energy estimates (`strip`); 0 = kDefaultStripMa. It sits
  // in what was padding, zeroed in every saved file, so older files read as 0 and the stored
  // format keeps its version.
  uint16_t strip_ma = 0;
  float dark_v = 1.2f;
  float light_v = 3.0f;
};

inline bool valid(const Settings& s) {
  if (s.glow_pct > 100) return false;
  if (s.open_pct < 1 || s.open_pct > 100) return false;
  if (!(s.glow_hours <= 15 || s.glow_hours == kAllNight)) return false;
  if (s.hold_s < 5 || s.hold_s > 120) return false;
  if (s.door_reversed > 1) return false;
  if (s.strip_ma > kMaxStripMa) return false;
  if (s.stuck_min > 60) return false;
  if (!(s.dark_v >= 0.1f)) return false;
  if (!(s.light_v <= 9.0f)) return false;
  // Small tolerance so dark_v + 0.3f computed in float does not reject an exact 0.3 V gap.
  if (!(s.light_v >= s.dark_v + 0.3f - 0.0001f)) return false;
  return true;
}

static_assert(offsetof(Settings, stuck_min) == 5 && offsetof(Settings, strip_ma) == 6 && sizeof(Settings) == 16,
              "stuck_min and strip_ma must stay in the padding: Settings is stored in flash as 16 bytes");

// How long the door may stay open before it counts as left open.
inline uint32_t stuck_open_ms(const Settings& s) { return s.stuck_min == 0 ? kStuckOpenMs : (uint32_t)s.stuck_min * kMinute; }

inline float perceived_to_duty(float level, float vbat) {
  if (!(level > 0.0f)) return 0.0f;
  if (level > 1.0f) level = 1.0f;
  float lin = powf(level, kGamma);
  float span = vbat - kKneeV;
  if (span < 0.05f) span = 0.05f;
  float duty = lin * ((kDesignV - kKneeV) / span);
  return duty > 1.0f ? 1.0f : duty;
}

enum class Edge : uint8_t { None, Dusk, Dawn };

// Linear fade in perceived-level space.
class Fader {
 public:
  void set_target(float level, uint32_t fade_ms, uint32_t now_ms) {
    update(now_ms);
    start_ = level_;
    target_ = level;
    start_ms_ = now_ms;
    dur_ms_ = fade_ms;
    if (fade_ms == 0) level_ = level;
  }
  float update(uint32_t now_ms) {
    uint32_t elapsed = now_ms - start_ms_;
    if (dur_ms_ == 0 || elapsed >= dur_ms_) {
      level_ = target_;
      dur_ms_ = 0;  // latch: after 2^32 ms the elapsed time must not look "in progress" again
    } else {
      level_ = start_ + (target_ - start_) * ((float)elapsed / (float)dur_ms_);
    }
    return level_;
  }
  float level() const { return level_; }
  float target() const { return target_; }
  bool fading() const { return level_ != target_; }

 private:
  float level_ = 0.0f, target_ = 0.0f, start_ = 0.0f;
  uint32_t start_ms_ = 0, dur_ms_ = 0;
};

// Dark/light from the smoothed panel voltage, with two thresholds and dwell times.
class DarkDetector {
 public:
  Edge update(float panel_v, uint32_t now_ms, float dark_v, float light_v) {
    if (!known_) {
      known_ = true;
      smoothed_ = panel_v;
      dark_ = smoothed_ < (dark_v + light_v) * 0.5f;
      timing_ = false;
      return dark_ ? Edge::Dusk : Edge::None;
    }
    smoothed_ += kPanelSmoothing * (panel_v - smoothed_);
    bool condition = dark_ ? (smoothed_ > light_v) : (smoothed_ < dark_v);
    if (!condition) {
      timing_ = false;
      return Edge::None;
    }
    if (!timing_) {
      timing_ = true;
      since_ms_ = now_ms;
    }
    uint32_t dwell = dark_ ? kLightDwellMs : kDarkDwellMs;
    if (now_ms - since_ms_ >= dwell) {
      dark_ = !dark_;
      timing_ = false;
      return dark_ ? Edge::Dusk : Edge::Dawn;
    }
    return Edge::None;
  }
  bool known() const { return known_; }
  bool dark() const { return dark_; }
  float smoothed() const { return smoothed_; }

 private:
  bool known_ = false, dark_ = false, timing_ = false;
  float smoothed_ = 0.0f;
  uint32_t since_ms_ = 0;
};

class DoorTracker {
 public:
  // Returns true once per counted visit.
  bool update(bool raw_open, uint32_t now_ms, uint32_t hold_ms, uint32_t stuck_ms = kStuckOpenMs) {
    now_ms_ = now_ms;
    hold_ms_ = hold_ms;
    if (!init_) {
      init_ = true;
      open_ = raw_open;
      since_ms_ = now_ms;
      return false;
    }
    bool visit = false;
    if (raw_open == open_) {
      pending_ = false;
    } else {
      if (!pending_) {
        pending_ = true;
        pending_ms_ = now_ms;
      }
      if (now_ms - pending_ms_ >= kDebounceMs) {
        pending_ = false;
        open_ = raw_open;
        if (open_) {
          visit = (now_ms - since_ms_ >= kVisitClosedMs);
          hold_active_ = false;
        } else {
          stuck_ = false;
          hold_active_ = true;
        }
        since_ms_ = now_ms;  // when the door last changed state
      }
    }
    if (open_ && !stuck_ && now_ms - since_ms_ >= stuck_ms) stuck_ = true;
    // Clear the hold once over, so a 49.7-day wrap of the elapsed time can't revive it.
    if (!open_ && hold_active_ && now_ms - since_ms_ > hold_ms_) hold_active_ = false;
    return visit;
  }
  bool open() const { return open_; }
  bool stuck() const { return stuck_; }
  bool wants_bright() const {
    if (!init_) return false;
    if (open_) return !stuck_;
    return hold_active_ && (now_ms_ - since_ms_ <= hold_ms_);
  }

 private:
  bool init_ = false, open_ = false, pending_ = false, stuck_ = false, hold_active_ = false;
  uint32_t now_ms_ = 0, hold_ms_ = 0, since_ms_ = 0, pending_ms_ = 0;
};

class BatteryTiers {
 public:
  Tier update(float v) {
    Tier worst = Tier::Normal;
    if (v < 3.40f) worst = Tier::Off;
    else if (v < 3.50f) worst = Tier::DoorOnly;
    else if (v < 3.60f) worst = Tier::Saver;
    if (!known_) {
      known_ = true;
      tier_ = worst;
      return tier_;
    }
    if (worst > tier_) {
      tier_ = worst;
    } else {
      while (tier_ != Tier::Normal && v > leave_v(tier_)) {
        tier_ = (Tier)((uint8_t)tier_ - 1);
      }
    }
    return tier_;
  }
  Tier tier() const { return tier_; }
  bool known() const { return known_; }

 private:
  static float leave_v(Tier t) {
    return t == Tier::Saver ? 3.68f : (t == Tier::DoorOnly ? 3.58f : 3.55f);
  }
  Tier tier_ = Tier::Normal;
  bool known_ = false;
};

inline float target_level(const Settings& s, bool dark, uint32_t ms_since_dusk,
                          bool door_bright, Tier tier) {
  if (tier == Tier::Off || !dark) return 0.0f;
  if (door_bright) return (float)s.open_pct / 100.0f;
  bool glow = false;
  if (tier != Tier::DoorOnly && s.glow_hours != 0) {
    uint32_t limit = 0;
    bool unlimited = (s.glow_hours == kAllNight);
    if (!unlimited) limit = (uint32_t)s.glow_hours * kHour;
    if (tier == Tier::Saver && (unlimited || limit > kSaverGlowMs)) {
      unlimited = false;
      limit = kSaverGlowMs;
    }
    glow = unlimited || ms_since_dusk < limit;
  }
  return glow ? (float)s.glow_pct / 100.0f : 0.0f;
}

struct Visits {
  uint32_t today = 0;
  uint32_t yesterday = 0;
  uint32_t total = 0;
};

class Controller {
 public:
  explicit Controller(const Settings& s) : s_(s) { energy_.set_strip_ma(s.strip_ma); }
  void set_settings(const Settings& s) {
    s_ = s;
    energy_.set_strip_ma(s.strip_ma);
  }
  const Settings& settings() const { return s_; }

  void on_panel(float panel_v, uint32_t now_ms) {
    advance(now_ms);
    Edge e = dark_.update(panel_v, now_ms, s_.dark_v, s_.light_v);
    if (e == Edge::Dusk) {
      dusk_ms_ = now_ms;
    } else if (e == Edge::Dawn) {
      if (history_.on_dawn(now_ms)) rolled_over();
    }
    if (history_.check_day_length(now_ms)) rolled_over();
  }
  // Ignored while the door light is wanted or a preview runs (load sag), except the first sample.
  void on_battery(float vbat, uint32_t now_ms) {
    advance(now_ms);
    poll_door(now_ms);
    if (!tiers_.known() || (!door_.wants_bright() && !preview_)) {
      tiers_.update(vbat);
      vbat_ = vbat;
      history_.on_battery(vbat, tiers_.tier());
    }
  }
  // pin_high: the door pin reads HIGH, so the contact is open (the pull-up wins).
  void on_door(bool pin_high, uint32_t now_ms) {
    advance(now_ms);
    pin_high_ = pin_high;
    door_seen_ = true;
    poll_door(now_ms);
  }
  void start_preview(uint32_t now_ms) {
    advance(now_ms);
    preview_ = true;
    preview_ms_ = now_ms;
  }

  float tick(uint32_t now_ms) {
    advance(now_ms);
    poll_door(now_ms);
    int step = 0;  // 0 none, 1 glow, 2 open
    if (preview_) {
      uint32_t elapsed = now_ms - preview_ms_;
      if (elapsed < kPreviewGlowMs) step = 1;
      else if (elapsed < kPreviewGlowMs + kPreviewOpenMs) step = 2;
      else preview_ = false;
    }
    bool door_light = door_.wants_bright() && tiers_.tier() != Tier::Off && dark_.dark();
    float target;
    if (step == 1) target = (float)s_.glow_pct / 100.0f;
    else if (step == 2) target = (float)s_.open_pct / 100.0f;
    else target = target_level(s_, dark_.dark(), now_ms - dusk_ms_, door_light, tiers_.tier());

    if (target != fader_.target()) {
      uint32_t fade = kFadeDuskMs;
      if ((door_light && !prev_door_light_) || (step != 0 && step != prev_step_)) fade = kFadeOpenMs;
      else if (!door_light && prev_door_light_) fade = kFadeCloseMs;
      fader_.set_target(target, fade, now_ms);
    }
    prev_door_light_ = door_light;
    prev_step_ = step;
    float level = fader_.update(now_ms);
    energy_.update(now_ms, perceived_to_duty(level, vbat_), vbat_, dark_.smoothed());
    return level;
  }

  bool dark_known() const { return dark_.known(); }
  bool dark() const { return dark_.dark(); }
  float panel_v() const { return dark_.smoothed(); }
  float battery_v() const { return vbat_; }
  Tier tier() const { return tiers_.tier(); }
  bool door_open() const { return door_.open(); }
  bool door_stuck() const { return door_.stuck(); }
  bool door_pin_high() const { return pin_high_; }
  const EnergyMeter& energy() const { return energy_; }
  bool fading() const { return fader_.fading(); }
  float level() const { return fader_.level(); }
  Visits visits() const {
    Visits v;
    v.today = history_.today().visits;
    v.yesterday = history_.day(1).visits;
    v.total = history_.log().total_visits;
    return v;
  }
  const History& history() const { return history_; }
  // Also drops the visit times (RAM and, through take_times_clear, /lfl.vis) and a visit still
  // open, which was counted before the clear. The clock stays set.
  void clear_history(uint32_t now_ms) {
    advance(now_ms);
    history_.clear(now_ms);
    history_save_ = true;
    visits_.clear();
    visit_open_ = false;
    times_save_ = false;
    times_clear_ = true;
  }
  // At boot, from /lfl.log. Not marked for saving: the restart count goes out with the next
  // rollover, so a reboot loop cannot wear the flash.
  void restore_history(const HistoryLog& log, uint32_t now_ms) {
    advance(now_ms);
    history_.restore(log, now_ms);
  }
  // True once after each rollover or clear: the sketch then writes /lfl.log.
  bool take_history_save() {
    bool due = history_save_;
    history_save_ = false;
    return due;
  }

  // The clock, from the phone: std_s is the local standard time now (as of the last call that
  // passed now_ms; the sketch makes one every loop). Dates the visits that waited for it and
  // returns how many.
  uint32_t set_clock(uint32_t std_s) {
    uint32_t before = visits_.unsaved_count();
    uint32_t dated = visits_.set_clock(std_s, mono_s());
    for (uint32_t i = 0; i < dated; ++i) count_timed(visits_.unsaved_newest(i));
    check_times_full(before);
    return dated;
  }
  bool clock_set() const { return visits_.clock_set(); }
  // std_s now, as of the last call that passed now_ms; 0 when the clock is not set.
  uint32_t clock_std_s() const {
    uint32_t std_s = 0;
    return visits_.std_at(mono_s(), &std_s) ? std_s : 0u;
  }
  uint32_t untimed() const { return visits_.untimed_count(); }
  const VisitBook& visit_book() const { return visits_; }
  // Milliseconds since the first call that passed now_ms; never wraps.
  uint64_t mono_ms() const { return mono_ms_; }
  // The sketch wrote the n oldest unsaved visit times to /lfl.vis and read them back.
  void mark_times_saved(uint32_t n) { visits_.mark_saved(n); }
  // True once when the unsaved visit times should be written: at a rollover that has some, or
  // when the buffer reaches kUnsavedSaveAt.
  bool take_times_save() {
    bool due = times_save_;
    times_save_ = false;
    return due;
  }
  // True once after `history clear`: the sketch then empties /lfl.vis.
  bool take_times_clear() {
    bool due = times_clear_;
    times_clear_ = false;
    return due;
  }

 private:
  // Adds the time since the last call to mono_ms_. now_ms wraps; a step of 2^31 ms or more is
  // time going backwards, which adds nothing (the newest now_ms stays the reference).
  void advance(uint32_t now_ms) {
    if (!mono_started_) {
      mono_started_ = true;
      last_now_ms_ = now_ms;
      return;
    }
    uint32_t delta = now_ms - last_now_ms_;
    if (delta >= 0x80000000u) return;
    mono_ms_ += delta;
    last_now_ms_ = now_ms;
  }
  uint32_t mono_s() const { return (uint32_t)(mono_ms_ / 1000u); }

  // A visit opens when the tracker counts it and is finalized at the first close after that,
  // or when the door is found left open (duration code kVisitStuck), whichever comes first.
  void poll_door(uint32_t now_ms) {
    if (!door_seen_) return;
    bool open = pin_high_ != (s_.door_reversed != 0);
    if (door_.update(open, now_ms, (uint32_t)s_.hold_s * kSecond, stuck_open_ms(s_))) {
      history_.on_visit(dark_.dark());
      visit_open_ = true;
      visit_start_ms_ = mono_ms_;
      visit_dark_ = dark_.dark();
    }
    if (!visit_open_) return;
    if (door_.stuck()) finish_visit(kVisitStuck);
    else if (!door_.open()) finish_visit(duration_code(mono_ms_ - visit_start_ms_));
  }
  void finish_visit(uint8_t duration) {
    visit_open_ = false;
    uint32_t before = visits_.unsaved_count();
    uint32_t code = visits_.add((uint32_t)(visit_start_ms_ / 1000u), duration, visit_dark_);
    if (code == 0) return;  // waiting for the clock, or out of range
    count_timed(code);
    check_times_full(before);
  }
  // Every newly dated visit feeds the lifetime weekday-by-hour counts.
  void count_timed(uint32_t code) {
    LocalTime t = local_from_std(visit_std_s(code));
    history_.on_timed_visit(t.weekday, t.hour);
  }
  void check_times_full(uint32_t before) {
    if (before < kUnsavedSaveAt && visits_.unsaved_count() >= kUnsavedSaveAt) times_save_ = true;
  }
  void rolled_over() {
    energy_.on_rollover();
    history_save_ = true;
    if (visits_.unsaved_count() > 0) times_save_ = true;
  }

  Settings s_;
  Fader fader_;
  EnergyMeter energy_;
  DarkDetector dark_;
  DoorTracker door_;
  BatteryTiers tiers_;
  History history_;
  bool history_save_ = false;
  VisitBook visits_;
  bool times_save_ = false, times_clear_ = false;
  bool visit_open_ = false, visit_dark_ = false;
  uint64_t visit_start_ms_ = 0;
  bool mono_started_ = false;
  uint32_t last_now_ms_ = 0;
  uint64_t mono_ms_ = 0;
  float vbat_ = 0.0f;
  bool pin_high_ = false, door_seen_ = false;
  uint32_t dusk_ms_ = 0;
  bool preview_ = false;
  uint32_t preview_ms_ = 0;
  bool prev_door_light_ = false;
  int prev_step_ = 0;
};

struct Stored {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  Settings s;
  uint32_t crc;
};
const uint32_t kStoredMagic = 0x4C464C31u;  // "LFL1"
const uint16_t kStoredVersion = 2;  // 2 added door_reversed

inline uint32_t crc32(const void* data, size_t n) {
  const uint8_t* p = (const uint8_t*)data;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    crc ^= p[i];
    for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

inline uint32_t stored_crc(const Stored& st) {
  return crc32(&st, sizeof(Stored) - sizeof(uint32_t));
}

inline Stored encode(const Settings& s) {
  Stored st;
  memset(static_cast<void*>(&st), 0, sizeof(st));  // zero padding too: it is CRC-covered
  st.magic = kStoredMagic;
  st.version = kStoredVersion;
  st.size = (uint16_t)sizeof(Stored);
  st.s = s;
  st.crc = stored_crc(st);
  return st;
}

inline bool decode(const Stored& st, Settings* out) {
  if (st.magic != kStoredMagic || st.version != kStoredVersion) return false;
  if (st.size != sizeof(Stored)) return false;
  if (st.crc != stored_crc(st)) return false;
  if (!valid(st.s)) return false;
  *out = st.s;
  return true;
}

// /lfl.log: the whole HistoryLog, written once a day at rollover (and after `history clear`).
struct HistoryStored {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  HistoryLog log;
  uint32_t crc;
};
const uint32_t kHistoryMagic = 0x4C464C48u;  // "LFLH"
const uint16_t kHistoryVersion = 2;  // 2 added by_hour; older files fail history_valid

inline uint32_t history_crc(const HistoryStored& st) {
  return crc32(&st, sizeof(HistoryStored) - sizeof(uint32_t));
}

// Fills *out in place: HistoryStored is ~3.3 KB, too big for the loop task's stack.
inline void encode_history(const HistoryLog& log, HistoryStored* out) {
  memset(static_cast<void*>(out), 0, sizeof(*out));
  out->magic = kHistoryMagic;
  out->version = kHistoryVersion;
  out->size = (uint16_t)sizeof(HistoryStored);
  out->log = log;
  out->crc = history_crc(*out);
}

inline bool history_valid(const HistoryStored& st) {
  if (st.magic != kHistoryMagic || st.version != kHistoryVersion) return false;
  if (st.size != sizeof(HistoryStored)) return false;
  if (st.crc != history_crc(st)) return false;
  if (st.log.count > kHistoryDays) return false;
  for (uint16_t i = 0; i < st.log.count; ++i) {
    const DayRecord& r = st.log.rec[i];
    if (r.worst_tier > (uint8_t)Tier::Off) return false;
    if ((r.flags & ~(kDayPartial | kDayNoDawn)) != 0) return false;
    if (r.dark_visits > r.visits) return false;
  }
  return true;
}

}  // namespace lfl
