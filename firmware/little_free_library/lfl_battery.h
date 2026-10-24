// The battery tiers and the charge curve of the Little Free Library light, on their own so the
// ESPHome bridge (esphome/library-bridge.yaml) names the tier and turns the reported millivolts
// into a percentage exactly as the light's `status` does. Pure and header-only (no Arduino
// includes). C++11, float only.
#pragma once
#include <stdint.h>

namespace lfl {

enum class Tier : uint8_t { Normal, Saver, DoorOnly, Off };

inline const char* tier_name(Tier t) {
  switch (t) {
    case Tier::Normal: return "normal";
    case Tier::Saver: return "saver";
    case Tier::DoorOnly: return "door-only";
    default: return "off";
  }
}

inline uint8_t battery_percent(float vbat) {
  static const float kV[12] = {3.30f, 3.40f, 3.50f, 3.60f, 3.65f, 3.70f,
                               3.75f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f};
  static const float kP[12] = {0.0f, 3.0f, 6.0f, 12.0f, 20.0f, 30.0f,
                               40.0f, 50.0f, 65.0f, 80.0f, 90.0f, 100.0f};
  if (!(vbat > kV[0])) return 0;
  if (vbat >= kV[11]) return 100;
  for (int i = 1; i < 12; ++i) {
    if (vbat <= kV[i]) {
      float p = kP[i - 1] + (kP[i] - kP[i - 1]) * (vbat - kV[i - 1]) / (kV[i] - kV[i - 1]);
      return (uint8_t)(p + 0.5f);
    }
  }
  return 100;
}

}  // namespace lfl
