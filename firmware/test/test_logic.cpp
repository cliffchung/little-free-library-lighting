#include "check.h"
#include <string.h>
#include "lfl_logic.h"

using namespace lfl;


static void test_duty_curve() {
  CHECK(perceived_to_duty(0.0f, 3.5f) == 0.0f);
  CHECK_NEAR(perceived_to_duty(1.0f, 3.5f), 1.0f, 1e-6f);
  CHECK_NEAR(perceived_to_duty(0.2f, 3.5f), 0.0290f, 0.0005f);
  CHECK_NEAR(perceived_to_duty(0.2f, 4.1f), 0.0166f, 0.0005f);
  CHECK_NEAR(perceived_to_duty(1.0f, 4.2f), 0.5333f, 0.001f);
  CHECK(perceived_to_duty(1.0f, 3.3f) == 1.0f);
  CHECK(perceived_to_duty(1.5f, 3.5f) == 1.0f);
  CHECK(perceived_to_duty(-1.0f, 3.5f) == 0.0f);
}

static void test_battery_percent() {
  CHECK(battery_percent(4.25f) == 100);
  CHECK(battery_percent(4.20f) == 100);
  CHECK(battery_percent(3.80f) == 50);
  CHECK(battery_percent(3.725f) == 35);
  CHECK(battery_percent(3.30f) == 0);
  CHECK(battery_percent(3.0f) == 0);
}

static void test_fader_linear_and_retarget() {
  Fader f;
  f.set_target(1.0f, 1000, 0);
  CHECK(f.fading());
  CHECK_NEAR(f.update(500), 0.5f, 1e-4f);
  CHECK_NEAR(f.update(1000), 1.0f, 1e-6f);
  CHECK(!f.fading());
  f.set_target(0.0f, 1000, 1000);
  f.set_target(1.0f, 1000, 1250);
  CHECK_NEAR(f.update(1250), 0.75f, 1e-4f);
  CHECK_NEAR(f.update(1750), 0.875f, 1e-4f);
  f.set_target(0.3f, 0, 2000);
  CHECK_NEAR(f.update(2000), 0.3f, 1e-6f);
  CHECK(!f.fading());
}

static void test_dark_first_sample_decides() {
  DarkDetector a;
  CHECK(!a.known());
  CHECK(a.update(0.5f, 0, 1.2f, 3.0f) == Edge::Dusk);
  CHECK(a.known() && a.dark());
  DarkDetector b;
  CHECK(b.update(5.0f, 0, 1.2f, 3.0f) == Edge::None);
  CHECK(b.known() && !b.dark());
}

// Dusk edge timing, relative to start time t0.
static void test_dark_needs_unbroken_dwell_at(uint32_t t0) {
  DarkDetector d;
  d.update(5.0f, t0, 1.2f, 3.0f);
  uint32_t dusk_at = 0;
  for (uint32_t t = 5000; t <= 400000; t += 5000) {
    if (d.update(0.0f, t0 + t, 1.2f, 3.0f) == Edge::Dusk && dusk_at == 0) dusk_at = t;
  }
  // Smoothed drops below 1.2 V after 7 samples (35 s); dusk exactly 3 min later.
  CHECK(dusk_at == 35000u + kDarkDwellMs);

  // One bright sample mid-dwell restarts the wait.
  DarkDetector e;
  e.update(5.0f, t0, 1.2f, 3.0f);
  bool early = false, late = false;
  for (uint32_t t = 5000; t <= 400000; t += 5000) {
    float v = (t == 120000u) ? 9.0f : 0.0f;
    Edge ed = e.update(v, t0 + t, 1.2f, 3.0f);
    if (ed == Edge::Dusk) {
      if (t <= 35000u + kDarkDwellMs) early = true; else late = true;
    }
  }
  CHECK(!early);
  CHECK(late);
}
static void test_dark_needs_unbroken_dwell() { test_dark_needs_unbroken_dwell_at(0); }

static void test_dawn_needs_five_minutes_at(uint32_t t0) {
  DarkDetector d;
  d.update(0.0f, t0, 1.2f, 3.0f);
  CHECK(d.dark());
  uint32_t dawn_at = 0;
  for (uint32_t t = 5000; t <= 600000; t += 5000) {
    if (d.update(9.0f, t0 + t, 1.2f, 3.0f) == Edge::Dawn && dawn_at == 0) dawn_at = t;
  }
  // smoothed passes 3.0 V at the 2nd sample (10 s); dawn five minutes after.
  CHECK(dawn_at == 10000u + kLightDwellMs);
  CHECK(!d.dark());
}
static void test_dawn_needs_five_minutes() { test_dawn_needs_five_minutes_at(0); }

// Review focus: readings flickering around dark_v must never produce dusk.
static void test_dark_flicker_never_dusk() {
  DarkDetector d;
  d.update(2.5f, 0, 1.2f, 3.0f);  // light
  CHECK(!d.dark());
  bool below = false, above = false, dusk = false;
  uint32_t t = 0;
  for (int i = 0; i < 120; ++i) {  // 10 minutes
    t += 5000;
    if (d.update((i % 2 == 0) ? 0.0f : 2.4f, t, 1.2f, 3.0f) == Edge::Dusk) dusk = true;
    if (i >= 20) {
      if (d.smoothed() < 1.2f) below = true;
      if (d.smoothed() > 1.2f) above = true;
    }
  }
  CHECK(below && above);  // the EMA really did cross back and forth
  CHECK(!dusk);
  // An unbroken run below does produce dusk.
  for (int i = 0; i < 60 && !dusk; ++i) {
    t += 5000;
    if (d.update(0.0f, t, 1.2f, 3.0f) == Edge::Dusk) dusk = true;
  }
  CHECK(dusk && d.dark());
}

static void test_door_debounce_and_visit() {
  DoorTracker d;
  CHECK(!d.update(false, 0, 20000));
  CHECK(!d.update(false, 5000, 20000));
  CHECK(!d.update(true, 6000, 20000));   // open begins
  CHECK(!d.update(false, 6040, 20000));  // back after 40 ms: ignored
  CHECK(!d.open());
  CHECK(!d.update(true, 7000, 20000));
  CHECK(!d.open());
  CHECK(d.update(true, 7060, 20000));    // held 60 ms: accepted, visit
  CHECK(d.open() && d.wants_bright());
  CHECK(!d.update(true, 7100, 20000));   // once only
  CHECK(!d.update(false, 8000, 20000));
  CHECK(!d.update(false, 8060, 20000));  // close accepted at 8060
  CHECK(!d.open());
  CHECK(!d.update(true, 9000, 20000));
  CHECK(!d.update(true, 9060, 20000));   // reopened ~1 s after close: no visit
  CHECK(d.open());
  // Boot state counts as closed since the first call, but a boot-open is no visit.
  DoorTracker b;
  CHECK(!b.update(true, 0, 20000));
  CHECK(b.open() && b.wants_bright());
}

static void test_door_hold_then_release_at(uint32_t t0) {
  DoorTracker d;
  d.update(false, t0, 20000);
  d.update(true, t0 + 5000, 20000);
  d.update(true, t0 + 5060, 20000);
  d.update(false, t0 + 6000, 20000);
  d.update(false, t0 + 6060, 20000);  // accepted close at t = t0 + 6060
  uint32_t t = t0 + 6060;
  d.update(false, t + 1000, 20000);
  CHECK(d.wants_bright());
  d.update(false, t + 20000, 20000);
  CHECK(d.wants_bright());
  d.update(false, t + 20001, 20000);
  CHECK(!d.wants_bright());
}
static void test_door_hold_then_release() { test_door_hold_then_release_at(0); }

static void test_door_stuck_latch() {
  DoorTracker d;
  d.update(false, 0, 20000);
  d.update(true, 1000, 20000);
  d.update(true, 1060, 20000);
  CHECK(d.open() && d.wants_bright() && !d.stuck());
  d.update(true, 1060 + kStuckOpenMs - 1, 20000);
  CHECK(!d.stuck() && d.wants_bright());
  d.update(true, 1060 + kStuckOpenMs, 20000);
  CHECK(d.stuck() && !d.wants_bright());
  uint32_t t = 1060 + kStuckOpenMs + 5000;
  d.update(false, t, 20000);
  d.update(false, t + 60, 20000);
  CHECK(!d.stuck() && !d.open() && d.wants_bright());
}

static void test_tiers_hysteresis() {
  BatteryTiers b;
  CHECK(!b.known());
  CHECK(b.update(3.65f) == Tier::Normal);
  CHECK(b.known());
  CHECK(b.update(3.59f) == Tier::Saver);
  CHECK(b.update(3.62f) == Tier::Saver);
  CHECK(b.update(3.69f) == Tier::Normal);
  CHECK(b.update(3.45f) == Tier::DoorOnly);
  CHECK(b.update(3.39f) == Tier::Off);
  CHECK(b.update(3.56f) == Tier::DoorOnly);
  CHECK(b.tier() == Tier::DoorOnly);
  CHECK(b.update(4.0f) == Tier::Normal);
  BatteryTiers f;
  CHECK(f.update(3.45f) == Tier::DoorOnly);  // first call places directly
  CHECK(tier_name(Tier::Normal)[0] == 'n');
  CHECK(strcmp(tier_name(Tier::Saver), "saver") == 0);
  CHECK(strcmp(tier_name(Tier::DoorOnly), "door-only") == 0);
  CHECK(strcmp(tier_name(Tier::Off), "off") == 0);
}

static void test_target_level_table() {
  Settings s;  // glow 20, open 70, all night
  const uint32_t H = kHour;
  CHECK(target_level(s, true, 0, false, Tier::Off) == 0.0f);
  CHECK(target_level(s, true, 0, true, Tier::Off) == 0.0f);
  CHECK(target_level(s, false, 0, false, Tier::Normal) == 0.0f);
  CHECK(target_level(s, false, 0, true, Tier::Normal) == 0.0f);
  CHECK_NEAR(target_level(s, true, 0, true, Tier::Normal), 0.7f, 1e-6f);
  CHECK_NEAR(target_level(s, true, 0, true, Tier::DoorOnly), 0.7f, 1e-6f);
  CHECK_NEAR(target_level(s, true, 0, true, Tier::Saver), 0.7f, 1e-6f);
  CHECK(target_level(s, true, 0, false, Tier::DoorOnly) == 0.0f);
  CHECK_NEAR(target_level(s, true, 100 * H, false, Tier::Normal), 0.2f, 1e-6f);
  Settings z = s; z.glow_hours = 0;
  CHECK(target_level(z, true, 0, false, Tier::Normal) == 0.0f);
  CHECK_NEAR(target_level(z, true, 0, true, Tier::Normal), 0.7f, 1e-6f);
  Settings h = s; h.glow_hours = 5;
  CHECK_NEAR(target_level(h, true, 5 * H - 1, false, Tier::Normal), 0.2f, 1e-6f);
  CHECK(target_level(h, true, 5 * H, false, Tier::Normal) == 0.0f);
  CHECK_NEAR(target_level(h, true, 2 * H, false, Tier::Saver), 0.2f, 1e-6f);
  CHECK(target_level(h, true, 3 * H, false, Tier::Saver) == 0.0f);
  CHECK_NEAR(target_level(s, true, 2 * H, false, Tier::Saver), 0.2f, 1e-6f);
  CHECK(target_level(s, true, 3 * H, false, Tier::Saver) == 0.0f);
  Settings two = s; two.glow_hours = 2;
  CHECK(target_level(two, true, 2 * H + 30 * kMinute, false, Tier::Saver) == 0.0f);
  CHECK_NEAR(target_level(two, true, 2 * H - 1, false, Tier::Saver), 0.2f, 1e-6f);
}

static void test_controller_evening() {
  Settings s;
  Controller c(s);
  c.on_battery(4.0f, 0);
  c.on_door(false, 0);
  c.on_panel(0.5f, 0);
  CHECK(c.dark_known() && c.dark());
  CHECK(c.tick(0) == 0.0f);
  CHECK(c.fading());
  CHECK_NEAR(c.tick(30000), 0.1f, 1e-3f);   // 60 s fade to 0.2
  CHECK_NEAR(c.tick(60000), 0.2f, 1e-5f);
  CHECK(!c.fading());
  // Door opens: 0.4 s to 0.7.
  c.on_door(true, 100000);
  c.on_door(true, 100060);
  CHECK(c.door_open());
  c.tick(100060);
  CHECK_NEAR(c.tick(100260), 0.45f, 0.01f);
  CHECK_NEAR(c.tick(100460), 0.7f, 1e-4f);
  CHECK(c.visits().today == 1 && c.visits().total == 1);
  // Close, hold 20 s, then 3 s back to glow.
  c.on_door(false, 110000);
  c.on_door(false, 110060);
  CHECK_NEAR(c.tick(130060), 0.7f, 1e-4f);   // still held
  c.tick(130061);                             // hold over: target glow, 3 s fade
  CHECK_NEAR(c.tick(131561), 0.45f, 0.01f);
  CHECK_NEAR(c.tick(133061), 0.2f, 1e-4f);
  // Daytime visit still counts.
  // Dawn rolls today into yesterday.
  for (uint32_t t = 140000; t <= 140000 + 20 * kMinute; t += 5000) c.on_panel(9.0f, t);
  CHECK(!c.dark());
  CHECK(c.visits().yesterday == 1 && c.visits().today == 0 && c.visits().total == 1);
  c.tick(140000 + 20 * kMinute);
  CHECK_NEAR(c.tick(140000 + 20 * kMinute + 61000), 0.0f, 1e-5f);
  c.on_door(true, 150000000u);
  c.on_door(true, 150000060u);
  CHECK(c.visits().today == 1 && c.visits().total == 2);
}

// The time a door may stay open is a setting: 0 = the 5 minute default.
static void test_stuck_timeout_setting() {
  CHECK(kStuckOpenMs == 5u * kMinute);
  Settings s;
  CHECK(stuck_open_ms(s) == 5u * kMinute);
  s.stuck_min = 2;
  CHECK(stuck_open_ms(s) == 2u * kMinute);
  s.stuck_min = 61;
  CHECK(!valid(s));
  s.stuck_min = 60;
  CHECK(valid(s) && stuck_open_ms(s) == 60u * kMinute);
  // The tracker itself, with a 2 minute limit.
  DoorTracker d;
  d.update(false, 1000, 20000, 2u * kMinute);
  d.update(true, 5000, 20000, 2u * kMinute);
  d.update(true, 5060, 20000, 2u * kMinute);
  CHECK(d.open() && !d.stuck());
  d.update(true, 5060 + 2u * kMinute - 1, 20000, 2u * kMinute);
  CHECK(!d.stuck() && d.wants_bright());
  d.update(true, 5060 + 2u * kMinute, 20000, 2u * kMinute);
  CHECK(d.stuck() && !d.wants_bright());
  // Through the controller, at night: bright while open, back to the glow after the limit.
  Settings cs;
  cs.stuck_min = 2;
  Controller c(cs);
  c.on_battery(4.0f, 0);
  c.on_door(false, 0);
  c.on_panel(0.5f, 0);
  uint32_t t = 0;
  for (; t <= 5u * kMinute; t += 1000) c.tick(t);  // dark, and the glow has faded in
  c.on_door(true, t);
  c.on_door(true, t + 100);
  uint32_t open_at = t + 100;
  for (t = open_at; t <= open_at + 60u * 1000u; t += 1000) c.tick(t);
  CHECK(c.door_open() && !c.door_stuck());
  CHECK_NEAR(c.level(), 0.7f, 1e-3f);  // open and bright
  for (; t <= open_at + 2u * kMinute + 5000u; t += 1000) c.tick(t);
  CHECK(c.door_open() && c.door_stuck());
  for (uint32_t u = t; u <= t + 5000u; u += 500) c.tick(u);
  CHECK_NEAR(c.level(), 0.2f, 1e-3f);  // back to the glow
}

// A reversed contact is open while the door is shut, so the pin reads HIGH when shut.
static void test_controller_reversed_door() {
  Settings s;
  s.door_reversed = 1;
  Controller c(s);
  c.on_door(true, 0);
  CHECK(!c.door_open() && c.door_pin_high());
  c.on_door(false, 5000);
  c.on_door(false, 5060);
  CHECK(c.door_open() && !c.door_pin_high());
  CHECK(c.visits().total == 1);
  c.on_door(true, 6000);
  c.on_door(true, 6060);
  CHECK(!c.door_open());
  // Learning it later: a shut door that read open now reads shut, and that is no visit.
  Settings n;
  Controller d(n);
  d.on_door(true, 0);
  CHECK(d.door_open() && d.door_pin_high());
  d.set_settings(s);
  d.tick(10);
  d.tick(70);
  CHECK(!d.door_open());
  CHECK(d.visits().total == 0);
}

// The controller feeds the energy meter from what it actually outputs, and a dawn rolls the day.
static void test_controller_feeds_energy() {
  Settings s;
  s.strip_ma = 200;
  Controller c(s);
  CHECK(c.energy().strip_ma() == 200);
  c.on_battery(3.9f, 0);
  c.on_door(false, 0);
  c.on_panel(0.5f, 0);  // dark
  uint32_t t = 0;
  for (; t <= 2 * 3600u * 1000u; t += 1000) c.tick(t);  // two hours: glow reached 0.2 after 60 s
  EnergyDay d = c.energy().today();
  CHECK(d.span_ms >= 2 * 3600u * 1000u - 1000u);
  CHECK(d.lit_ms > 7000u * 1000u);  // lit from the first fade step
  // Glow 20% perceived at 3.9 V is a duty of about 2%: 4 mA of strip plus the 1 mA baseline.
  CHECK_NEAR(EnergyMeter::avg_ma(d), 5.0f, 1.0f);
  c.set_settings(Settings());
  CHECK(c.energy().strip_ma() == kDefaultStripMa);
  // Dawn closes the day: today moves into the ring.
  for (uint32_t u = t; u <= t + 20 * kMinute; u += 5000) c.on_panel(9.0f, u);
  CHECK(!c.dark());
  CHECK(c.energy().count() == 1);
  CHECK(c.energy().day(1).span_ms > 0);
}

static void test_controller_preview_at(uint32_t t0) {
  Settings s;
  Controller c(s);
  c.on_battery(4.0f, t0);
  c.on_panel(5.0f, t0);  // daylight
  CHECK(c.tick(t0) == 0.0f);
  c.start_preview(t0 + 1000);
  c.tick(t0 + 1000);
  CHECK_NEAR(c.tick(t0 + 1400), 0.2f, 1e-4f);    // glow step, 0.4 s fade
  CHECK_NEAR(c.tick(t0 + 10999), 0.2f, 1e-4f);
  c.tick(t0 + 11000);                            // open step starts
  CHECK_NEAR(c.tick(t0 + 11400), 0.7f, 1e-4f);
  CHECK_NEAR(c.tick(t0 + 15999), 0.7f, 1e-4f);
  c.tick(t0 + 16000);                            // preview over, back to 0 over 60 s
  CHECK_NEAR(c.tick(t0 + 16000 + 60000), 0.0f, 1e-5f);
  CHECK(!c.fading());
}
static void test_controller_preview() { test_controller_preview_at(0); }

static void test_battery_ignored_while_door_bright() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.on_battery(3.70f, 0);
  CHECK(c.tier() == Tier::Normal);
  c.on_door(true, 1000);
  c.on_door(true, 1060);
  c.on_battery(3.30f, 2000);
  CHECK(c.tier() == Tier::Normal);
  c.on_door(false, 3000);
  c.on_door(false, 3060);
  c.on_battery(3.30f, 10000);             // inside the hold
  CHECK(c.tier() == Tier::Normal);
  c.on_battery(3.30f, 3060 + 20001);      // hold over
  CHECK(c.tier() == Tier::Off);
}

static const uint32_t kWrap = 0xFFFFFFFFu;

static void test_timers_survive_millis_wrap() {
  // Dwell timers: the deadline lands after the wrap.
  test_dark_needs_unbroken_dwell_at(kWrap - 100000u);
  test_dawn_needs_five_minutes_at(kWrap - 100000u);
  // Preview straddles the wrap (starts 3 s before it).
  test_controller_preview_at(kWrap - 4000u);
  // Hold: close accepted at wrap-10 s, 20 s hold spans the wrap.
  test_door_hold_then_release_at(kWrap - 16060u);
  // 3 s visit gap: the door closes (accepted) 1.5 s before the wrap and the reopen decision
  // lands after it. Two sequences differ by 1 ms around the 3000 ms threshold.
  for (int late = 0; late < 2; ++late) {
    DoorTracker d;
    const uint32_t close_at = kWrap - 1500u;
    d.update(false, close_at - 10000u, 20000);
    d.update(true, close_at - 5000u, 20000);
    d.update(true, close_at - 4940u, 20000);    // opened (visit)
    d.update(false, close_at - 60u, 20000);
    d.update(false, close_at, 20000);           // close accepted at kWrap-1500
    CHECK(!d.open());
    uint32_t reopen = close_at + 2999u + (uint32_t)late;  // accepted after the wrap
    CHECK(reopen < close_at);                              // i.e. the wrap was crossed
    d.update(true, reopen - 60u, 20000);
    bool visit = d.update(true, reopen, 20000);
    CHECK(d.open());
    CHECK(visit == (late == 1));
  }
  // 60 ms debounce: the raw change starts before the wrap, the decision is made after it.
  {
    DoorTracker d;
    d.update(false, kWrap - 5000u, 20000);
    const uint32_t start = kWrap - 30u;
    d.update(true, start, 20000);                 // pending begins before the wrap
    d.update(true, start + 59u, 20000);           // 59 ms, past the wrap: not yet
    CHECK(start + 59u < start);
    CHECK(!d.open());
    CHECK(d.update(true, start + 60u, 20000));    // 60 ms: accepted, visit
    CHECK(d.open());
    // A short blip that starts before the wrap and ends after it is ignored.
    DoorTracker e;
    e.update(false, kWrap - 5000u, 20000);
    e.update(true, start, 20000);
    e.update(false, start + 40u, 20000);
    e.update(false, start + 200u, 20000);
    CHECK(!e.open());
  }
  // Stuck-open across the wrap.
  {
    DoorTracker d;
    d.update(false, kWrap - 100000u, 20000);
    d.update(true, kWrap - 90000u, 20000);
    d.update(true, kWrap - 89940u, 20000);
    d.update(true, kWrap - 89940u + kStuckOpenMs, 20000);
    CHECK(d.stuck());
  }
  // Glow hours: 1 h of glow, dusk 30 min before the wrap.
  {
    Settings s; s.glow_hours = 1;
    Controller c(s);
    uint32_t dusk = kWrap - 30u * kMinute;
    c.on_battery(4.0f, dusk);
    c.on_door(false, dusk);
    c.on_panel(0.5f, dusk);
    c.tick(dusk);
    CHECK_NEAR(c.tick(dusk + 2u * kMinute), 0.2f, 1e-4f);
    CHECK_NEAR(c.tick(dusk + 59u * kMinute), 0.2f, 1e-4f);   // after the wrap, still glowing
    c.tick(dusk + 60u * kMinute);                              // expiry: fade out starts
    CHECK(c.fading());
    CHECK_NEAR(c.tick(dusk + 62u * kMinute), 0.0f, 1e-5f);
  }
}

static void test_hold_does_not_revive_after_wrap() {
  DoorTracker d;
  d.update(false, 0, 20000);
  d.update(true, 1000, 20000);
  d.update(true, 1060, 20000);
  d.update(false, 2000, 20000);
  d.update(false, 2060, 20000);  // closed at 2060
  // Closed for over 49.7 days, one update per minute, wrap included.
  uint32_t t = 2060;
  bool revived = false;
  for (uint32_t i = 0; i < 72000u; ++i) {  // 50 days
    t += kMinute;
    d.update(false, t, 20000);
    if (d.wants_bright()) revived = true;  // every step is >= 1 min after the close
  }
  CHECK(!revived);
  CHECK(!d.wants_bright());
}

static void test_decode_rejects_corruption() {
  Settings def;
  Stored st = encode(def);
  Settings out;
  out.glow_pct = 55;
  CHECK(decode(st, &out));
  CHECK(out.glow_pct == 20 && out.open_pct == 70);

  Settings sentinel; sentinel.glow_pct = 55;
  Stored bad = st; bad.magic ^= 1;
  out = sentinel; CHECK(!decode(bad, &out) && out.glow_pct == 55);
  bad = st; bad.version = (uint16_t)(kStoredVersion + 1);
  out = sentinel; CHECK(!decode(bad, &out) && out.glow_pct == 55);
  bad = st; bad.size = 3;
  out = sentinel; CHECK(!decode(bad, &out) && out.glow_pct == 55);
  bad = st; bad.s.hold_s ^= 1;
  out = sentinel; CHECK(!decode(bad, &out) && out.glow_pct == 55);
  Settings invalid = def; invalid.glow_pct = 101;
  bad = encode(invalid);  // checksum is correct, value is not
  out = sentinel; CHECK(!decode(bad, &out) && out.glow_pct == 55);
  CHECK(!valid(invalid));
  CHECK(valid(def));
  Settings rev = def; rev.door_reversed = 1;
  out = sentinel; CHECK(decode(encode(rev), &out) && out.door_reversed == 1);
}

static void test_valid_ranges() {
  Settings s;
  s.open_pct = 0;  CHECK(!valid(s)); s = Settings();
  s.glow_hours = 16; CHECK(!valid(s)); s.glow_hours = 15; CHECK(valid(s)); s.glow_hours = 24; CHECK(valid(s)); s = Settings();
  s.hold_s = 4; CHECK(!valid(s)); s.hold_s = 121; CHECK(!valid(s)); s = Settings();
  CHECK(s.door_reversed == 0);
  s.door_reversed = 1; CHECK(valid(s)); s.door_reversed = 2; CHECK(!valid(s)); s = Settings();
  s.dark_v = 0.05f; CHECK(!valid(s)); s = Settings();
  s.light_v = 9.5f; CHECK(!valid(s)); s = Settings();
  s.dark_v = 2.0f; s.light_v = 2.2f; CHECK(!valid(s));
  s.light_v = 2.3f; CHECK(valid(s));
}

static void test_crc32_known_vector() {
  CHECK(crc32("123456789", 9) == 0xCBF43926u);
}

static void test_tick_clock() {
  TickClock c;
  CHECK(c.extend(100u) == 100u);
  CHECK(c.extend(0xFFFFFFF0u) == 0xFFFFFFF0u);
  CHECK(c.extend(0x10u) == 0x100000010ull);   // raw ticks wrapped once
  CHECK(c.extend(0x20u) == 0x100000020ull);
  CHECK(ms_from_ticks(1024u) == 1000u);
  CHECK(uptime_s_from_ticks(1024ull * 90000ull) == 90000u);
  // Continuous across the raw 32-bit tick wrap (millis() itself would jump ~28 h here).
  TickClock d;
  uint32_t before = ms_from_ticks(d.extend(0xFFFFFFFFu));
  uint32_t after = ms_from_ticks(d.extend(1023u));   // 1024 ticks later = 1000 ms
  CHECK(after - before >= 999u && after - before <= 1001u);
  CHECK(before == 4194303999u);
  // Continuous across the ms wrap at 2^32 ms too.
  uint64_t t = (uint64_t)4294967296ull * 1024ull / 1000ull;  // ~2^32 ms in ticks
  uint32_t m0 = ms_from_ticks(t - 512u), m1 = ms_from_ticks(t + 512u);
  CHECK(m1 - m0 >= 999u && m1 - m0 <= 1001u);
}

static void test_fader_does_not_refade_after_wrap() {
  Fader f;
  f.set_target(1.0f, 1000, 0);
  CHECK_NEAR(f.update(2000), 1.0f, 1e-6f);   // fade done and latched
  // 2^32 ms later the unsigned elapsed time is small again; the level must stay put.
  CHECK_NEAR(f.update(500), 1.0f, 1e-6f);
  CHECK(!f.fading());
}

static void test_daylight_and_off_tier_keep_door_dark() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.on_battery(4.0f, 0);
  c.on_panel(9.0f, 0);  // daylight
  CHECK(c.dark_known() && !c.dark());
  c.on_door(true, 1000);
  c.on_door(true, 1060);
  CHECK(c.door_open());
  CHECK(c.tick(1060) == 0.0f);
  CHECK(c.tick(2000) == 0.0f && !c.fading());
  Controller o(s);
  o.on_door(false, 0);
  o.on_battery(3.30f, 0);  // Off tier
  o.on_panel(0.5f, 0);     // dark
  CHECK(o.tier() == Tier::Off && o.dark());
  o.on_door(true, 1000);
  o.on_door(true, 1060);
  CHECK(o.door_open());
  CHECK(o.tick(1060) == 0.0f);
  CHECK(o.tick(2000) == 0.0f && !o.fading());
}

static void test_battery_ignored_during_preview() {
  Settings s;
  Controller c(s);
  c.on_door(false, 0);
  c.on_battery(4.0f, 0);
  c.on_panel(0.5f, 0);
  c.start_preview(1000);
  c.tick(1000);
  c.on_battery(3.30f, 2000);  // load sag while previewing: ignored
  CHECK(c.tier() == Tier::Normal);
  CHECK_NEAR(c.battery_v(), 4.0f, 1e-6f);
  c.tick(1000 + kPreviewGlowMs + kPreviewOpenMs + 1);  // preview over
  c.on_battery(3.30f, 20000);
  CHECK(c.tier() == Tier::Off);
}

int main() {
  test_fader_does_not_refade_after_wrap();
  test_daylight_and_off_tier_keep_door_dark();
  test_battery_ignored_during_preview();
  test_tick_clock();
  test_duty_curve();
  test_battery_percent();
  test_fader_linear_and_retarget();
  test_dark_first_sample_decides();
  test_dark_needs_unbroken_dwell();
  test_dawn_needs_five_minutes();
  test_dark_flicker_never_dusk();
  test_door_debounce_and_visit();
  test_door_hold_then_release();
  test_door_stuck_latch();
  test_tiers_hysteresis();
  test_target_level_table();
  test_controller_evening();
  test_controller_feeds_energy();
  test_controller_preview();
  test_controller_reversed_door();
  test_stuck_timeout_setting();
  test_battery_ignored_while_door_bright();
  test_timers_survive_millis_wrap();
  test_hold_does_not_revive_after_wrap();
  test_decode_rejects_corruption();
  test_valid_ranges();
  test_crc32_known_vector();
  return check_report();
}
