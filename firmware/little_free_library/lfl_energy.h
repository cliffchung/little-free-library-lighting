// Power and energy estimates for the Little Free Library light: the charge state, the draw, the
// energy used per day and how long the battery would last with no sun. Pure and header-only (no
// Arduino includes), C++11, host-tested.
//
// Nothing here is measured as a current: the board has no shunt and no free pin for the charger's
// CHG and PGOOD lines. The draw is MODELLED as kBaselineMa plus the output's PWM duty times the
// strip's full-duty current (`strip <mA>`, calibrated once against the battery), and the charge
// state is INFERRED from the panel and battery voltages. Treat every number as an estimate.
#pragma once
#include <math.h>
#include <stdint.h>
#include "lfl_battery.h"

namespace lfl {

const uint16_t kDefaultStripMa = 300;  // the strip's current at full duty, until `strip` sets it
const uint16_t kMaxStripMa = 1500;     // the MOSFET driver's rating
const float kBaselineMa = 1.0f;        // the MCU, the sleeping radio, the charger's quiescent
const float kPackWh = 37.2f;           // 3 x 18650 in parallel, 10,050 mAh at 3.7 V
const uint8_t kOffTierPercent = 3;     // battery_percent at the Off tier's 3.40 V: not usable
const uint8_t kEnergyDays = 7;         // complete days kept (RAM only: a restart clears them)

const uint32_t kEnergyMaxStepMs = 60u * 1000u;     // a longer gap between updates counts as this
const uint32_t kChargeSampleMs = 60u * 1000u;      // the battery trend uses one sample a minute
const uint8_t kChargeSamples = 10;                 // so ten minutes of it
const uint32_t kChargeDebounceMs = 120u * 1000u;   // a new state must hold this long
const uint32_t kMinRateSpanMs = 6u * 3600u * 1000u;  // a day shorter than this gives no daily rate

enum class Charge : uint8_t { Unknown = 0, Discharging = 1, Charging = 2, Full = 3 };

inline const char* charge_name(Charge c) {
  switch (c) {
    case Charge::Discharging: return "discharging";
    case Charge::Charging: return "charging";
    case Charge::Full: return "full";
    default: return "unknown";
  }
}

// The energy of one dawn-to-dawn day (or the part of it since the meter started).
struct EnergyDay {
  float wh = 0.0f;
  float mah = 0.0f;
  uint32_t lit_ms = 0;   // the output was on
  uint32_t span_ms = 0;  // how long the meter watched
};

class EnergyMeter {
 public:
  void set_strip_ma(uint16_t ma) { strip_ma_ = ma == 0 ? kDefaultStripMa : ma; }
  uint16_t strip_ma() const { return strip_ma_; }

  // duty: the PWM duty now (0-1). panel_v: the smoothed panel voltage.
  void update(uint32_t now_ms, float duty, float vbat, float panel_v) {
    if (!started_) {
      started_ = true;
      last_ms_ = now_ms;
      sample_ms_ = now_ms;
    }
    uint32_t dt = now_ms - last_ms_;
    last_ms_ = now_ms;
    if (dt > kEnergyMaxStepMs) dt = kEnergyMaxStepMs;
    if (!(duty > 0.0f)) duty = 0.0f;
    if (duty > 1.0f) duty = 1.0f;
    float ma = kBaselineMa + duty * (float)strip_ma_;
    draw_ma_ = ma;
    if (vbat == vbat && vbat > 2.0f && vbat < 5.0f) {
      // Integers, because a float day total would swallow a 20 ms step once it passed ~100 mAh.
      uint32_t ua = (uint32_t)(ma * 1000.0f + 0.5f);
      uint32_t mv = (uint32_t)(vbat * 1000.0f + 0.5f);
      mah_uams_ += (uint64_t)ua * dt;
      wh_nwms_ += (uint64_t)ua * mv * dt;
    }
    span_ms_ += dt;
    if (duty > 0.0f) lit_ms_ += dt;
    track_charge(now_ms, vbat, panel_v);
  }

  // The day ended: today goes into the ring and a new one starts.
  void on_rollover() {
    EnergyDay d = today();
    for (int i = kEnergyDays - 1; i > 0; --i) days_[i] = days_[i - 1];
    days_[0] = d;
    if (count_ < kEnergyDays) ++count_;
    mah_uams_ = 0;
    wh_nwms_ = 0;
    lit_ms_ = 0;
    span_ms_ = 0;
  }

  EnergyDay today() const {
    EnergyDay d;
    d.mah = (float)((double)mah_uams_ / 3.6e9);   // uA x ms -> mAh
    d.wh = (float)((double)wh_nwms_ / 3.6e15);    // nW x ms -> Wh
    d.lit_ms = lit_ms_;
    d.span_ms = span_ms_;
    return d;
  }
  uint8_t count() const { return count_; }
  // 1 = the day before today. Out of range reads as an empty day.
  EnergyDay day(uint8_t days_ago) const {
    if (days_ago < 1 || days_ago > count_) return EnergyDay();
    return days_[days_ago - 1];
  }

  float draw_ma() const { return draw_ma_; }
  Charge charge() const { return charge_; }

  // Average current over a day's watched time, mA; negative when it was watched under a minute.
  static float avg_ma(const EnergyDay& d) {
    if (d.span_ms < 60000u) return -1.0f;
    return d.mah / ((float)d.span_ms / 3.6e6f);
  }

  // Wh per 24 h: the mean of the kept days that were watched long enough, else today's pace once
  // it has run long enough; negative when there is no basis yet.
  float wh_per_day() const {
    float sum = 0.0f;
    int n = 0;
    for (uint8_t i = 0; i < count_; ++i) {
      if (days_[i].span_ms >= kMinRateSpanMs) {
        sum += days_[i].wh * 86400000.0f / (float)days_[i].span_ms;
        ++n;
      }
    }
    if (n > 0) return sum / (float)n;
    EnergyDay t = today();
    if (t.span_ms >= kMinRateSpanMs) return t.wh * 86400000.0f / (float)t.span_ms;
    return -1.0f;
  }

  // Days the usable charge (down to the Off tier) would last with no sun at the average pace;
  // negative when unknown, capped at 99.
  float runway_days(float vbat) const {
    float rate = wh_per_day();
    if (!(rate > 0.0f)) return -1.0f;
    int pct = (int)battery_percent(vbat) - (int)kOffTierPercent;
    if (pct < 0) pct = 0;
    float days = kPackWh * (float)pct / 100.0f / rate;
    return days > 99.0f ? 99.0f : days;
  }

 private:
  // Charging when the charger holds the panel up (it parks it near 4.3 V while it draws current,
  // so the panel sits above the battery), full when the battery is at the top and no longer
  // rising, otherwise discharging. A change must hold kChargeDebounceMs so a cloud does not flap it.
  void track_charge(uint32_t now_ms, float vbat, float panel_v) {
    if (!(vbat == vbat) || !(panel_v == panel_v)) return;
    if (samples_ == 0 || now_ms - sample_ms_ >= kChargeSampleMs) {
      sample_ms_ = now_ms;
      ring_[head_] = vbat;
      head_ = (uint8_t)((head_ + 1) % kChargeSamples);
      if (samples_ < kChargeSamples) ++samples_;
    }
    bool trend = samples_ >= kChargeSamples;
    float oldest = ring_[head_];  // head_ is the next slot to overwrite: the oldest sample
    float rise = trend ? vbat - oldest : 0.0f;
    bool input = panel_v > 3.6f && panel_v > vbat + 0.08f;
    Charge want = Charge::Discharging;
    if (input) {
      bool top = vbat >= 4.18f || (vbat >= 4.15f && trend && rise < 0.01f);
      want = top ? Charge::Full : Charge::Charging;
    }
    if (charge_ == Charge::Unknown) {
      charge_ = want;
      pending_ = want;
      pending_ms_ = now_ms;
    } else if (want == charge_) {
      pending_ = want;
    } else if (want != pending_) {
      pending_ = want;
      pending_ms_ = now_ms;
    } else if (now_ms - pending_ms_ >= kChargeDebounceMs) {
      charge_ = want;
    }
  }

  uint16_t strip_ma_ = kDefaultStripMa;
  bool started_ = false;
  uint32_t last_ms_ = 0, sample_ms_ = 0, pending_ms_ = 0;
  uint64_t mah_uams_ = 0;  // uA x ms
  uint64_t wh_nwms_ = 0;   // nW x ms
  uint32_t lit_ms_ = 0, span_ms_ = 0;
  float draw_ma_ = kBaselineMa;
  EnergyDay days_[kEnergyDays];
  uint8_t count_ = 0;
  float ring_[kChargeSamples] = {};
  uint8_t head_ = 0, samples_ = 0;
  Charge charge_ = Charge::Unknown, pending_ = Charge::Unknown;
};

}  // namespace lfl
