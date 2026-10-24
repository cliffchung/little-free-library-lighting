#include "check.h"
#include <string.h>
#include "lfl_logic.h"

using namespace lfl;

static const uint32_t kWrapBase = 0xFFFFFFFFu - 30000u;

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

static void test_dawn_needs_five_minutes() {
  DarkDetector d;
  d.update(0.0f, 0, 1.2f, 3.0f);
  CHECK(d.dark());
  uint32_t dawn_at = 0;
  for (uint32_t t = 5000; t <= 600000; t += 5000) {
    if (d.update(9.0f, t, 1.2f, 3.0f) == Edge::Dawn && dawn_at == 0) dawn_at = t;
  }
  // smoothed passes 3.0 V at the 2nd sample (10 s); dawn five minutes after.
  CHECK(dawn_at == 10000u + kLightDwellMs);
  CHECK(!d.dark());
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

static void test_timers_survive_millis_wrap() {
  test_dark_needs_unbroken_dwell_at(kWrapBase);
  test_door_hold_then_release_at(kWrapBase);
  test_controller_preview_at(kWrapBase);
  // Stuck-open latch across the wrap.
  DoorTracker d;
  d.update(false, kWrapBase, 20000);
  d.update(true, kWrapBase + 100, 20000);
  d.update(true, kWrapBase + 160, 20000);
  d.update(true, kWrapBase + 160 + kStuckOpenMs, 20000);
  CHECK(d.stuck());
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
  bad = st; bad.version = 2;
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
}

static void test_valid_ranges() {
  Settings s;
  s.open_pct = 0;  CHECK(!valid(s)); s = Settings();
  s.glow_hours = 16; CHECK(!valid(s)); s.glow_hours = 15; CHECK(valid(s)); s.glow_hours = 24; CHECK(valid(s)); s = Settings();
  s.hold_s = 4; CHECK(!valid(s)); s.hold_s = 121; CHECK(!valid(s)); s = Settings();
  s.dark_v = 0.05f; CHECK(!valid(s)); s = Settings();
  s.light_v = 9.5f; CHECK(!valid(s)); s = Settings();
  s.dark_v = 2.0f; s.light_v = 2.2f; CHECK(!valid(s));
  s.light_v = 2.3f; CHECK(valid(s));
}

static void test_crc32_known_vector() {
  CHECK(crc32("123456789", 9) == 0xCBF43926u);
}

int main() {
  test_duty_curve();
  test_battery_percent();
  test_fader_linear_and_retarget();
  test_dark_first_sample_decides();
  test_dark_needs_unbroken_dwell();
  test_dawn_needs_five_minutes();
  test_door_debounce_and_visit();
  test_door_hold_then_release();
  test_door_stuck_latch();
  test_tiers_hysteresis();
  test_target_level_table();
  test_controller_evening();
  test_controller_preview();
  test_battery_ignored_while_door_bright();
  test_timers_survive_millis_wrap();
  test_decode_rejects_corruption();
  test_valid_ranges();
  test_crc32_known_vector();
  return check_report();
}
