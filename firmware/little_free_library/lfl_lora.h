// The LoRa link between the Little Free Library light and its ESPHome bridge at the house
// (esphome/library-bridge.yaml): the packet formats, SipHash-2-4 tags, and the bridge's replay
// rules. The light and the bridge both compile this header (the bridge through
// `esphome: includes:`, together with lfl_battery.h and lfl_visits.h), so it is pure and
// header-only: C++11, no Arduino, no STL, plain arrays plus a length. Fields are little-endian
// and written byte by byte, never through a struct cast.
//
// Radio settings, the same at both ends: 903.9 MHz, LoRa, explicit header, CRC on, 125 kHz,
// SF9, CR 4/5, 8 preamble symbols, private sync word (RadioLib 0x12 = ESPHome [0x14, 0x24]).
//
// Uplink, light to house, 40 bytes: 32 bytes of fields, then the tag (version 2).
//   0 magic 0x4C ('L')   1 version 2   2 reason (kReason*)   3 flags (kUp*, and the charge state
//   in bits 5-6)
//   4-5 seq (+1 for every transmission, retries included)   6-9 boot id (random at boot)
//   10 battery tier (0-3)   11 light level %   12-13 battery mV   14-15 panel mV
//   16-17 visits today   18-21 visits total
//   22-23 clock minutes mod 65536 (std_s / 60, see lfl_visits.h; 0 when the clock is not set)
//   24-25 estimated draw, 0.1 mA   26-27 estimated energy used today, 0.01 Wh
//   28-29 estimated days of runway with no sun, 0.1 d (0xFFFF = unknown)
//   30-31 minutes lit today
//   32-39 SipHash-2-4 of bytes 0-31
// Version 1 (32 bytes: fields 0-23, tag 24-31) is still decoded, without the energy fields, so a
// bridge updated first keeps hearing a light that has not been. A version 2 uplink is not
// understood by a version 1 bridge: flash the bridge first.
// Acknowledgement, house to light, 24 bytes: 16 bytes of fields, then the tag.
//   0 magic 0x48 ('H')   1 version 1   2 type 0x81   3 flags (kAckTimeValid)
//   4-5 the uplink's seq   6-9 its boot id
//   10-15 the local wall clock: year - 2000, month, day, hour, minute, second
//   16-23 SipHash-2-4 of bytes 0-15
//
// What the tags and the replay rules protect, and what they do not: nobody without the key
// can make a packet either end accepts, or change one. The light takes an ack only for the
// uplink it is waiting on (its seq and boot id). The bridge drops an uplink whose seq is not
// newer than the last one from the same boot id, and, when both clocks are known, one whose
// clock is more than 15 minutes off its own. A recorded packet from an earlier boot whose clock
// was not set yet can still be replayed to the bridge, and will show as current until the light
// next reports. The data is one-way and low-stakes (a door, some counts); nothing the house
// sends changes a setting.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "lfl_battery.h"
#include "lfl_visits.h"

namespace lfl {

const size_t kLoraKeyLen = 16;
const size_t kLoraTagLen = 8;
const size_t kUplinkLen = 40;    // what the light sends (version 2)
const size_t kUplinkLenV1 = 32;  // what an older light sends
const size_t kAckLen = 24;
const uint8_t kUplinkMagic = 0x4C;  // 'L'
const uint8_t kAckMagic = 0x48;     // 'H'
const uint8_t kLoraVersion = 1;    // the acknowledgement's version, and the old uplink's
const uint8_t kUplinkVersion = 2;
const uint16_t kRunwayUnknown = 0xFFFFu;
const uint8_t kAckType = 0x81;

// Why an uplink went out (byte 2).
const uint8_t kReasonBoot = 1;
const uint8_t kReasonHeartbeat = 2;
const uint8_t kReasonDoor = 3;      // a debounced door change
const uint8_t kReasonLeftOpen = 4;  // the door was found left open (kStuckOpenMs)
const uint8_t kReasonManual = 5;    // `lora send` from the phone

// Uplink flags (byte 3).
const uint8_t kUpDoorOpen = 0x01;
const uint8_t kUpDoorStuck = 0x02;   // left open
const uint8_t kUpClockSet = 0x04;
const uint8_t kUpDark = 0x08;        // the sky reads dark
const uint8_t kUpSavePending = 0x10;  // settings, history or visit times wait for a flash save
const uint8_t kUpChargeShift = 5;     // bits 5-6: the Charge state (lfl_energy.h)
const uint8_t kUpChargeMask = 0x60;

// Ack flags (byte 3).
const uint8_t kAckTimeValid = 0x01;

// The light reports at least this often; the bridge shows it offline after two missed reports
// and 10 minutes more (40 min, or 130 min while the battery is in the Off tier).
const uint32_t kHeartbeatMs = 900000u;       // 15 min
const uint32_t kHeartbeatOffMs = 3600000u;   // 60 min while the battery tier is Off
const uint32_t kOnlineSlackMs = 600000u;
const uint16_t kReplayClockMin = 15;         // the bridge drops an uplink clock further off

inline uint32_t heartbeat_ms(uint8_t tier) {
  return tier == (uint8_t)Tier::Off ? kHeartbeatOffMs : kHeartbeatMs;
}
inline uint32_t online_window_ms(uint8_t tier) { return 2u * heartbeat_ms(tier) + kOnlineSlackMs; }

struct UplinkFields {
  uint8_t reason = 0;
  uint8_t flags = 0;
  uint16_t seq = 0;
  uint32_t boot_id = 0;
  uint8_t tier = 0;
  uint8_t light_pct = 0;
  uint16_t battery_mv = 0;
  uint16_t panel_mv = 0;
  uint16_t visits_today = 0;
  uint32_t visits_total = 0;
  uint16_t clock_min = 0;
  // Version 2: estimates (lfl_energy.h). A decoded version 1 uplink leaves has_energy false.
  bool has_energy = false;
  uint8_t charge = 0;                 // a Charge, carried in the flags' bits 5-6
  uint16_t draw_dma = 0;              // 0.1 mA
  uint16_t wh_cwh = 0;                // 0.01 Wh used today
  uint16_t runway_dd = kRunwayUnknown;  // 0.1 days
  uint16_t lit_min = 0;               // minutes lit today
};

struct AckFields {
  uint8_t flags = 0;
  uint16_t seq = 0;
  uint32_t boot_id = 0;
  uint8_t year = 0;  // year - 2000
  uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

namespace detail {

inline uint64_t rotl64(uint64_t x, unsigned b) { return (x << b) | (x >> (64u - b)); }

inline uint64_t get64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}
inline uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
inline uint32_t get32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void put16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
inline void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

inline void sip_round(uint64_t* v) {
  v[0] += v[1];
  v[1] = rotl64(v[1], 13);
  v[1] ^= v[0];
  v[0] = rotl64(v[0], 32);
  v[2] += v[3];
  v[3] = rotl64(v[3], 16);
  v[3] ^= v[2];
  v[0] += v[3];
  v[3] = rotl64(v[3], 21);
  v[3] ^= v[0];
  v[2] += v[1];
  v[1] = rotl64(v[1], 17);
  v[1] ^= v[2];
  v[2] = rotl64(v[2], 32);
}

// Compares the whole tag whatever the first difference, so the time taken tells nothing.
inline bool same_tag(const uint8_t* a, const uint8_t* b) {
  uint8_t diff = 0;
  for (size_t i = 0; i < kLoraTagLen; ++i) diff |= (uint8_t)(a[i] ^ b[i]);
  return diff == 0;
}

inline int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace detail

// SipHash-2-4 (Aumasson and Bernstein): a 64-bit keyed hash, used here as an 8-byte tag.
inline uint64_t siphash24(const uint8_t key[16], const uint8_t* data, size_t len) {
  const uint64_t k0 = detail::get64(key), k1 = detail::get64(key + 8);
  uint64_t v[4] = {k0 ^ 0x736f6d6570736575ull, k1 ^ 0x646f72616e646f6dull,
                   k0 ^ 0x6c7967656e657261ull, k1 ^ 0x7465646279746573ull};
  size_t whole = len - len % 8u;
  for (size_t i = 0; i < whole; i += 8) {
    uint64_t m = detail::get64(data + i);
    v[3] ^= m;
    detail::sip_round(v);
    detail::sip_round(v);
    v[0] ^= m;
  }
  uint64_t last = (uint64_t)(len & 0xFFu) << 56;
  for (size_t i = whole; i < len; ++i) last |= (uint64_t)data[i] << (8u * (i - whole));
  v[3] ^= last;
  detail::sip_round(v);
  detail::sip_round(v);
  v[0] ^= last;
  v[2] ^= 0xFFu;
  for (int r = 0; r < 4; ++r) detail::sip_round(v);
  return v[0] ^ v[1] ^ v[2] ^ v[3];
}

// The tag of data[0..len) into out[0..8), least significant byte first.
inline void put_tag(const uint8_t key[16], const uint8_t* data, size_t len, uint8_t* out) {
  uint64_t h = siphash24(key, data, len);
  for (size_t i = 0; i < kLoraTagLen; ++i) out[i] = (uint8_t)(h >> (8u * i));
}

inline bool tag_ok(const uint8_t key[16], const uint8_t* buf, size_t body) {
  uint8_t want[kLoraTagLen];
  put_tag(key, buf, body, want);
  return detail::same_tag(want, buf + body);
}

inline void encode_uplink(const UplinkFields& f, const uint8_t key[16], uint8_t out[kUplinkLen]) {
  out[0] = kUplinkMagic;
  out[1] = kUplinkVersion;
  out[2] = f.reason;
  out[3] = (uint8_t)((f.flags & ~kUpChargeMask) | (((uint8_t)(f.charge & 3u) << kUpChargeShift) & kUpChargeMask));
  detail::put16(out + 4, f.seq);
  detail::put32(out + 6, f.boot_id);
  out[10] = f.tier;
  out[11] = f.light_pct;
  detail::put16(out + 12, f.battery_mv);
  detail::put16(out + 14, f.panel_mv);
  detail::put16(out + 16, f.visits_today);
  detail::put32(out + 18, f.visits_total);
  detail::put16(out + 22, f.clock_min);
  detail::put16(out + 24, f.draw_dma);
  detail::put16(out + 26, f.wh_cwh);
  detail::put16(out + 28, f.runway_dd);
  detail::put16(out + 30, f.lit_min);
  put_tag(key, out, kUplinkLen - kLoraTagLen, out + kUplinkLen - kLoraTagLen);
}

// False, leaving *out alone, for a wrong length, magic or version, or a tag that does not match.
inline bool decode_uplink(const uint8_t* buf, size_t len, const uint8_t key[16],
                          UplinkFields* out) {
  if (buf == NULL) return false;
  bool v2 = len == kUplinkLen && buf[1] == kUplinkVersion;
  bool v1 = len == kUplinkLenV1 && buf[1] == kLoraVersion;
  if (buf[0] != kUplinkMagic || !(v1 || v2)) return false;
  if (!tag_ok(key, buf, len - kLoraTagLen)) return false;
  out->reason = buf[2];
  out->flags = v2 ? (uint8_t)(buf[3] & ~kUpChargeMask) : buf[3];
  out->has_energy = v2;
  out->charge = v2 ? (uint8_t)((buf[3] & kUpChargeMask) >> kUpChargeShift) : 0;
  out->draw_dma = v2 ? detail::get16(buf + 24) : 0;
  out->wh_cwh = v2 ? detail::get16(buf + 26) : 0;
  out->runway_dd = v2 ? detail::get16(buf + 28) : kRunwayUnknown;
  out->lit_min = v2 ? detail::get16(buf + 30) : 0;
  out->seq = detail::get16(buf + 4);
  out->boot_id = detail::get32(buf + 6);
  out->tier = buf[10];
  out->light_pct = buf[11];
  out->battery_mv = detail::get16(buf + 12);
  out->panel_mv = detail::get16(buf + 14);
  out->visits_today = detail::get16(buf + 16);
  out->visits_total = detail::get32(buf + 18);
  out->clock_min = detail::get16(buf + 22);
  return true;
}

inline void encode_ack(const AckFields& a, const uint8_t key[16], uint8_t out[kAckLen]) {
  out[0] = kAckMagic;
  out[1] = kLoraVersion;
  out[2] = kAckType;
  out[3] = a.flags;
  detail::put16(out + 4, a.seq);
  detail::put32(out + 6, a.boot_id);
  out[10] = a.year;
  out[11] = a.month;
  out[12] = a.day;
  out[13] = a.hour;
  out[14] = a.minute;
  out[15] = a.second;
  put_tag(key, out, kAckLen - kLoraTagLen, out + kAckLen - kLoraTagLen);
}

// False, leaving *out alone, for a wrong length, magic, version or type, or a bad tag.
inline bool decode_ack(const uint8_t* buf, size_t len, const uint8_t key[16], AckFields* out) {
  if (buf == NULL || len != kAckLen) return false;
  if (buf[0] != kAckMagic || buf[1] != kLoraVersion || buf[2] != kAckType) return false;
  if (!tag_ok(key, buf, kAckLen - kLoraTagLen)) return false;
  out->flags = buf[3];
  out->seq = detail::get16(buf + 4);
  out->boot_id = detail::get32(buf + 6);
  out->year = buf[10];
  out->month = buf[11];
  out->day = buf[12];
  out->hour = buf[13];
  out->minute = buf[14];
  out->second = buf[15];
  return true;
}

// The key as the bridge's lfl_lora_key secret holds it: exactly 32 hex digits, the 16 bytes in
// order (kLoraKey in the sketch). False, leaving key alone, for anything else.
inline bool parse_lora_key(const char* hex, uint8_t key[16]) {
  if (hex == NULL) return false;
  uint8_t k[kLoraKeyLen];
  for (size_t i = 0; i < kLoraKeyLen; ++i) {
    int hi = detail::hex_digit(hex[2 * i]);
    if (hi < 0) return false;
    int lo = detail::hex_digit(hex[2 * i + 1]);
    if (lo < 0) return false;
    k[i] = (uint8_t)(hi * 16 + lo);
  }
  if (hex[2 * kLoraKeyLen] != '\0') return false;
  for (size_t i = 0; i < kLoraKeyLen; ++i) key[i] = k[i];
  return true;
}

// The uplink's clock field: std minutes mod 65536, 0 when the clock is not set.
inline uint16_t uplink_clock_min(bool clock_set, uint32_t std_s) {
  return clock_set ? (uint16_t)(std_s / 60u) : (uint16_t)0;
}

// A local wall clock to the second, as the bridge reads it from Home Assistant.
struct WallClock {
  bool valid = false;
  uint16_t year = 0;
  uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

// From any time type with is_valid() and the field names of ESPHome's ESPTime.
template <class T>
WallClock wall_clock_of(const T& t) {
  WallClock w;
  w.valid = t.is_valid();
  if (!w.valid) return w;
  w.year = (uint16_t)t.year;
  w.month = (uint8_t)t.month;
  w.day = (uint8_t)t.day_of_month;
  w.hour = (uint8_t)t.hour;
  w.minute = (uint8_t)t.minute;
  w.second = (uint8_t)t.second;
  return w;
}

inline bool wall_valid(const WallClock& w) {
  return w.valid && local_valid_s(w.year, w.month, w.day, w.hour, w.minute, w.second);
}

// The bridge's own clock in the uplink's units, for the replay check. False with no clock, and
// in the repeated hour at the end of daylight time, when the reading may be an hour off.
inline bool wall_clock_min(const WallClock& w, uint16_t* min) {
  if (!wall_valid(w) || local_repeated_hour(w.year, w.month, w.day, w.hour)) return false;
  *min = uplink_clock_min(true, std_from_local_s(w.year, w.month, w.day, w.hour, w.minute,
                                                 w.second));
  return true;
}

// The bridge's answer to the uplink (seq, boot_id), with its wall clock when it has one the
// light can store (2025-2055).
inline AckFields ack_for(uint16_t seq, uint32_t boot_id, const WallClock& w) {
  AckFields a;
  a.seq = seq;
  a.boot_id = boot_id;
  if (wall_valid(w)) {
    a.flags = kAckTimeValid;
    a.year = (uint8_t)(w.year - 2000u);
    a.month = w.month;
    a.day = w.day;
    a.hour = w.hour;
    a.minute = w.minute;
    a.second = w.second;
  }
  return a;
}

// The light's side: the ack's wall clock as std_s. False when it carries no time, a time that
// is not real, or one in the repeated hour (it may be an hour off; the next ack will do).
inline bool ack_std_s(const AckFields& a, uint32_t* std_s) {
  if (!(a.flags & kAckTimeValid)) return false;
  uint32_t y = 2000u + a.year;
  if (!local_valid_s(y, a.month, a.day, a.hour, a.minute, a.second)) return false;
  if (local_repeated_hour(y, a.month, a.day, a.hour)) return false;
  *std_s = std_from_local_s(y, a.month, a.day, a.hour, a.minute, a.second);
  return true;
}

// a is newer than b in 16-bit wraparound order (exactly half way round is not newer).
inline bool seq_newer(uint16_t a, uint16_t b) { return (int16_t)(uint16_t)(a - b) > 0; }

enum class UplinkCheck : uint8_t {
  Fresh,      // publish it and ack it
  Duplicate,  // seen already (seq not newer, same boot): ack it again, do not publish it
  Stale,      // its clock is too far from the bridge's: do not publish it
};

// The bridge's memory of the light: the boot id and seq of the newest uplink it took.
class ReplayGuard {
 public:
  // bridge_clock_ok and bridge_min come from wall_clock_min.
  UplinkCheck check(const UplinkFields& f, bool bridge_clock_ok, uint16_t bridge_min) {
    if (bridge_clock_ok && (f.flags & kUpClockSet)) {
      int16_t off = (int16_t)(uint16_t)(f.clock_min - bridge_min);
      if (off > (int16_t)kReplayClockMin || off < -(int16_t)kReplayClockMin) {
        return UplinkCheck::Stale;
      }
    }
    if (known_ && f.boot_id == boot_id_ && !seq_newer(f.seq, seq_)) return UplinkCheck::Duplicate;
    known_ = true;  // a new boot id starts over
    boot_id_ = f.boot_id;
    seq_ = f.seq;
    return UplinkCheck::Fresh;
  }
  bool known() const { return known_; }
  uint32_t boot_id() const { return boot_id_; }
  uint16_t seq() const { return seq_; }

 private:
  bool known_ = false;
  uint32_t boot_id_ = 0;
  uint16_t seq_ = 0;
};

}  // namespace lfl
