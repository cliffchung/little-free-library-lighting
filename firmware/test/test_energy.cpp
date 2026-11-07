#include "check.h"
#include <string.h>
#include "lfl_energy.h"

using namespace lfl;

static const uint32_t kMin = 60u * 1000u;
static const uint32_t kHour = 60u * kMin;

// Runs the meter for `ms` in `step` ms steps at a fixed duty, battery and panel voltage.
static uint32_t run(EnergyMeter& m, uint32_t t, uint32_t ms, float duty, float vbat, float panel,
                    uint32_t step = 50) {
  for (uint32_t done = 0; done < ms; done += step) {
    t += step;
    m.update(t, duty, vbat, panel);
  }
  return t;
}

static void test_draw_model() {
  EnergyMeter m;
  m.update(0, 0.0f, 3.8f, 0.2f);
  CHECK_NEAR(m.draw_ma(), kBaselineMa, 1e-4f);
  m.update(50, 0.5f, 3.8f, 0.2f);
  CHECK_NEAR(m.draw_ma(), kBaselineMa + 0.5f * (float)kDefaultStripMa, 1e-3f);
  m.set_strip_ma(200);
  m.update(100, 1.0f, 3.8f, 0.2f);
  CHECK_NEAR(m.draw_ma(), kBaselineMa + 200.0f, 1e-3f);
  m.set_strip_ma(0);  // 0 means the default
  CHECK(m.strip_ma() == kDefaultStripMa);
  m.update(150, 7.0f, 3.8f, 0.2f);  // a duty above 1 counts as 1
  CHECK_NEAR(m.draw_ma(), kBaselineMa + (float)kDefaultStripMa, 1e-3f);
  m.update(200, -1.0f, 3.8f, 0.2f);
  CHECK_NEAR(m.draw_ma(), kBaselineMa, 1e-4f);
}

static void test_energy_integrates_exactly() {
  EnergyMeter m;
  m.set_strip_ma(300);
  uint32_t t = 0;
  m.update(t, 0.5f, 3.7f, 0.2f);
  // One hour at duty 0.5 = 151 mA: 151 mAh, 151 mA x 3.7 V = 0.5587 Wh. 20 ms steps would
  // vanish into a float total this large; the integer accumulators keep them.
  t = run(m, t, kHour, 0.5f, 3.7f, 0.2f, 20);
  EnergyDay d = m.today();
  CHECK_NEAR(d.mah, 151.0f, 0.05f);
  CHECK_NEAR(d.wh, 0.5587f, 0.0005f);
  CHECK(d.lit_ms == kHour);
  CHECK(d.span_ms == kHour);
  CHECK_NEAR(EnergyMeter::avg_ma(d), 151.0f, 0.05f);
  // An hour dark adds only the baseline.
  t = run(m, t, kHour, 0.0f, 3.7f, 0.2f, 1000);
  d = m.today();
  CHECK_NEAR(d.mah, 152.0f, 0.05f);
  CHECK(d.lit_ms == kHour && d.span_ms == 2 * kHour);
}

static void test_long_gap_is_capped() {
  EnergyMeter m;
  m.update(1000, 0.0f, 3.7f, 0.2f);
  m.update(1000 + 5 * kHour, 0.0f, 3.7f, 0.2f);  // the loop stalled
  CHECK(m.today().span_ms == kEnergyMaxStepMs);
}

static void test_survives_the_clock_wrap() {
  EnergyMeter m;
  uint32_t t = 0xFFFFFF00u;
  m.update(t, 1.0f, 3.7f, 0.2f);
  t = run(m, t, 10 * kMin, 1.0f, 3.7f, 0.2f, 100);  // crosses 2^32
  CHECK(m.today().span_ms == 10 * kMin);
  CHECK_NEAR(m.today().mah, (kBaselineMa + (float)kDefaultStripMa) / 6.0f, 0.05f);
}

static void test_bad_battery_reading_adds_no_energy() {
  EnergyMeter m;
  m.update(0, 1.0f, 3.7f, 0.2f);
  m.update(50, 1.0f, NAN, 0.2f);
  m.update(100, 1.0f, 0.0f, 0.2f);
  CHECK(m.today().mah == 0.0f);
  CHECK(m.today().span_ms == 100);  // time still passes
}

static void test_rollover_ring_and_rate() {
  EnergyMeter m;
  m.set_strip_ma(300);
  uint32_t t = 0;
  m.update(t, 0.0f, 3.7f, 0.2f);
  CHECK(m.wh_per_day() < 0.0f && m.runway_days(3.9f) < 0.0f);  // nothing to go on yet
  // Today's pace counts once it has run 6 h: 6 h at 1 mA = 0.0222 Wh -> 0.0888 Wh per day.
  t = run(m, t, 6 * kHour, 0.0f, 3.7f, 0.2f, 10 * 1000);
  CHECK_NEAR(m.wh_per_day(), 0.0888f, 0.001f);
  // Finish a 24 h day lit 4 h at duty 0.2 (61 mA): 4 h x 61 + 20 h x 1 = 264 mAh.
  t = run(m, t, 4 * kHour, 0.2f, 3.7f, 0.2f, 10 * 1000);
  t = run(m, t, 14 * kHour, 0.0f, 3.7f, 0.2f, 10 * 1000);
  m.on_rollover();
  CHECK(m.count() == 1);
  EnergyDay y = m.day(1);
  CHECK_NEAR(y.mah, 264.0f, 0.5f);
  CHECK_NEAR(y.wh, 264.0f * 3.7f / 1000.0f, 0.005f);
  CHECK(y.lit_ms == 4 * kHour && y.span_ms == 24 * kHour);
  CHECK(m.today().span_ms == 0 && m.today().mah == 0.0f);
  CHECK(m.day(0).span_ms == 0 && m.day(2).span_ms == 0);  // out of range reads empty
  CHECK_NEAR(m.wh_per_day(), 0.9768f, 0.005f);
  // Runway: 3.90 V is 65%, less 3% unusable = 62% of 37.2 Wh = 23.06 Wh -> 23.6 days.
  CHECK_NEAR(m.runway_days(3.9f), 23.06f / 0.9768f, 0.3f);
  CHECK_NEAR(m.runway_days(3.35f), 0.0f, 1e-6f);  // under the Off tier: nothing usable
  // The ring keeps seven days.
  for (int i = 0; i < 10; ++i) {
    t = run(m, t, 24 * kHour, 0.0f, 3.7f, 0.2f, 60 * 1000);
    m.on_rollover();
  }
  CHECK(m.count() == kEnergyDays);
  CHECK_NEAR(m.wh_per_day(), 24.0f * kBaselineMa * 3.7f / 1000.0f, 0.005f);
}

static void test_runway_is_capped_and_a_short_day_is_ignored() {
  EnergyMeter m;
  m.update(0, 0.0f, 4.1f, 0.2f);
  run(m, 0, 3 * kHour, 0.0f, 4.1f, 0.2f, 10 * 1000);
  m.on_rollover();  // a 3 h partial day: too short to give a rate
  CHECK(m.wh_per_day() < 0.0f);
  uint32_t t = run(m, 3 * kHour, 24 * kHour, 0.0f, 4.1f, 0.2f, 60 * 1000);
  m.on_rollover();
  CHECK_NEAR(m.runway_days(4.1f), 99.0f, 1e-6f);  // 33 Wh at 0.09 Wh/day: far past the cap
  (void)t;
}

static void test_charge_state() {
  EnergyMeter m;
  uint32_t t = 0;
  m.update(t, 0.0f, 3.7f, 0.1f);
  CHECK(m.charge() == Charge::Discharging);  // the first reading decides at once
  // Sun comes up: the charger holds the panel near 4.3 V. A change must hold two minutes.
  t = run(m, t, 90 * 1000, 0.0f, 3.9f, 4.3f);
  CHECK(m.charge() == Charge::Discharging);
  t = run(m, t, 60 * 1000, 0.0f, 3.9f, 4.3f);
  CHECK(m.charge() == Charge::Charging);
  // A cloud shorter than two minutes does not flip it.
  t = run(m, t, 60 * 1000, 0.0f, 3.95f, 1.0f);
  t = run(m, t, 60 * 1000, 0.0f, 3.95f, 4.3f);
  CHECK(m.charge() == Charge::Charging);
  // The top of the battery: full at 4.18 V or more.
  t = run(m, t, 3 * kMin, 0.0f, 4.19f, 4.3f);
  CHECK(m.charge() == Charge::Full);
  // Evening: the panel falls away.
  t = run(m, t, 3 * kMin, 0.0f, 4.15f, 0.2f);
  CHECK(m.charge() == Charge::Discharging);
  CHECK(strcmp(charge_name(Charge::Full), "full") == 0);
  CHECK(strcmp(charge_name(Charge::Unknown), "unknown") == 0);
}

static void test_full_by_flat_trend() {
  // At 4.16 V it is full only once the battery stopped rising over ten minutes.
  EnergyMeter m;
  uint32_t t = 0;
  m.update(t, 0.0f, 4.0f, 4.3f);
  float v = 4.0f;
  for (int i = 0; i < 12; ++i) {  // twelve minutes of climbing 0.015 V a minute
    v += 0.015f;
    t = run(m, t, kMin, 0.0f, v > 4.16f ? 4.16f : v, 4.3f, 1000);
  }
  CHECK(m.charge() != Charge::Full);
  t = run(m, t, 12 * kMin, 0.0f, 4.16f, 4.3f, 1000);  // then it sits flat
  CHECK(m.charge() == Charge::Full);
}

static void test_charge_ignores_bad_readings() {
  EnergyMeter m;
  m.update(0, 0.0f, NAN, 4.3f);
  CHECK(m.charge() == Charge::Unknown);
  m.update(50, 0.0f, 3.9f, NAN);
  CHECK(m.charge() == Charge::Unknown);
}

int main() {
  test_draw_model();
  test_energy_integrates_exactly();
  test_long_gap_is_capped();
  test_survives_the_clock_wrap();
  test_bad_battery_reading_adds_no_energy();
  test_rollover_ring_and_rate();
  test_runway_is_capped_and_a_short_day_is_ignored();
  test_charge_state();
  test_full_by_flat_trend();
  test_charge_ignores_bad_readings();
  return check_report();
}
