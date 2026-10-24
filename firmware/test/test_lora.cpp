#include "check.h"
#include <string.h>
#include "lfl_lora.h"

using namespace lfl;

static const uint8_t kRefKey[16] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f};

// SipHash-2-4 with the reference key 00..0f over the messages 00, 00 01, ... (lengths 0-63),
// as 8 bytes, least significant first: the vectors.h of the reference implementation
// (github.com/veorq/SipHash), regenerated with OpenSSL's SIPHASH. Vector 15 is the paper's
// Appendix A example, 0xa129ca6149be45e5.
static const uint8_t kSipVectors[64][8] = {
    {0x31, 0x0e, 0x0e, 0xdd, 0x47, 0xdb, 0x6f, 0x72},  // 0
    {0xfd, 0x67, 0xdc, 0x93, 0xc5, 0x39, 0xf8, 0x74},  // 1
    {0x5a, 0x4f, 0xa9, 0xd9, 0x09, 0x80, 0x6c, 0x0d},  // 2
    {0x2d, 0x7e, 0xfb, 0xd7, 0x96, 0x66, 0x67, 0x85},  // 3
    {0xb7, 0x87, 0x71, 0x27, 0xe0, 0x94, 0x27, 0xcf},  // 4
    {0x8d, 0xa6, 0x99, 0xcd, 0x64, 0x55, 0x76, 0x18},  // 5
    {0xce, 0xe3, 0xfe, 0x58, 0x6e, 0x46, 0xc9, 0xcb},  // 6
    {0x37, 0xd1, 0x01, 0x8b, 0xf5, 0x00, 0x02, 0xab},  // 7
    {0x62, 0x24, 0x93, 0x9a, 0x79, 0xf5, 0xf5, 0x93},  // 8
    {0xb0, 0xe4, 0xa9, 0x0b, 0xdf, 0x82, 0x00, 0x9e},  // 9
    {0xf3, 0xb9, 0xdd, 0x94, 0xc5, 0xbb, 0x5d, 0x7a},  // 10
    {0xa7, 0xad, 0x6b, 0x22, 0x46, 0x2f, 0xb3, 0xf4},  // 11
    {0xfb, 0xe5, 0x0e, 0x86, 0xbc, 0x8f, 0x1e, 0x75},  // 12
    {0x90, 0x3d, 0x84, 0xc0, 0x27, 0x56, 0xea, 0x14},  // 13
    {0xee, 0xf2, 0x7a, 0x8e, 0x90, 0xca, 0x23, 0xf7},  // 14
    {0xe5, 0x45, 0xbe, 0x49, 0x61, 0xca, 0x29, 0xa1},  // 15
    {0xdb, 0x9b, 0xc2, 0x57, 0x7f, 0xcc, 0x2a, 0x3f},  // 16
    {0x94, 0x47, 0xbe, 0x2c, 0xf5, 0xe9, 0x9a, 0x69},  // 17
    {0x9c, 0xd3, 0x8d, 0x96, 0xf0, 0xb3, 0xc1, 0x4b},  // 18
    {0xbd, 0x61, 0x79, 0xa7, 0x1d, 0xc9, 0x6d, 0xbb},  // 19
    {0x98, 0xee, 0xa2, 0x1a, 0xf2, 0x5c, 0xd6, 0xbe},  // 20
    {0xc7, 0x67, 0x3b, 0x2e, 0xb0, 0xcb, 0xf2, 0xd0},  // 21
    {0x88, 0x3e, 0xa3, 0xe3, 0x95, 0x67, 0x53, 0x93},  // 22
    {0xc8, 0xce, 0x5c, 0xcd, 0x8c, 0x03, 0x0c, 0xa8},  // 23
    {0x94, 0xaf, 0x49, 0xf6, 0xc6, 0x50, 0xad, 0xb8},  // 24
    {0xea, 0xb8, 0x85, 0x8a, 0xde, 0x92, 0xe1, 0xbc},  // 25
    {0xf3, 0x15, 0xbb, 0x5b, 0xb8, 0x35, 0xd8, 0x17},  // 26
    {0xad, 0xcf, 0x6b, 0x07, 0x63, 0x61, 0x2e, 0x2f},  // 27
    {0xa5, 0xc9, 0x1d, 0xa7, 0xac, 0xaa, 0x4d, 0xde},  // 28
    {0x71, 0x65, 0x95, 0x87, 0x66, 0x50, 0xa2, 0xa6},  // 29
    {0x28, 0xef, 0x49, 0x5c, 0x53, 0xa3, 0x87, 0xad},  // 30
    {0x42, 0xc3, 0x41, 0xd8, 0xfa, 0x92, 0xd8, 0x32},  // 31
    {0xce, 0x7c, 0xf2, 0x72, 0x2f, 0x51, 0x27, 0x71},  // 32
    {0xe3, 0x78, 0x59, 0xf9, 0x46, 0x23, 0xf3, 0xa7},  // 33
    {0x38, 0x12, 0x05, 0xbb, 0x1a, 0xb0, 0xe0, 0x12},  // 34
    {0xae, 0x97, 0xa1, 0x0f, 0xd4, 0x34, 0xe0, 0x15},  // 35
    {0xb4, 0xa3, 0x15, 0x08, 0xbe, 0xff, 0x4d, 0x31},  // 36
    {0x81, 0x39, 0x62, 0x29, 0xf0, 0x90, 0x79, 0x02},  // 37
    {0x4d, 0x0c, 0xf4, 0x9e, 0xe5, 0xd4, 0xdc, 0xca},  // 38
    {0x5c, 0x73, 0x33, 0x6a, 0x76, 0xd8, 0xbf, 0x9a},  // 39
    {0xd0, 0xa7, 0x04, 0x53, 0x6b, 0xa9, 0x3e, 0x0e},  // 40
    {0x92, 0x59, 0x58, 0xfc, 0xd6, 0x42, 0x0c, 0xad},  // 41
    {0xa9, 0x15, 0xc2, 0x9b, 0xc8, 0x06, 0x73, 0x18},  // 42
    {0x95, 0x2b, 0x79, 0xf3, 0xbc, 0x0a, 0xa6, 0xd4},  // 43
    {0xf2, 0x1d, 0xf2, 0xe4, 0x1d, 0x45, 0x35, 0xf9},  // 44
    {0x87, 0x57, 0x75, 0x19, 0x04, 0x8f, 0x53, 0xa9},  // 45
    {0x10, 0xa5, 0x6c, 0xf5, 0xdf, 0xcd, 0x9a, 0xdb},  // 46
    {0xeb, 0x75, 0x09, 0x5c, 0xcd, 0x98, 0x6c, 0xd0},  // 47
    {0x51, 0xa9, 0xcb, 0x9e, 0xcb, 0xa3, 0x12, 0xe6},  // 48
    {0x96, 0xaf, 0xad, 0xfc, 0x2c, 0xe6, 0x66, 0xc7},  // 49
    {0x72, 0xfe, 0x52, 0x97, 0x5a, 0x43, 0x64, 0xee},  // 50
    {0x5a, 0x16, 0x45, 0xb2, 0x76, 0xd5, 0x92, 0xa1},  // 51
    {0xb2, 0x74, 0xcb, 0x8e, 0xbf, 0x87, 0x87, 0x0a},  // 52
    {0x6f, 0x9b, 0xb4, 0x20, 0x3d, 0xe7, 0xb3, 0x81},  // 53
    {0xea, 0xec, 0xb2, 0xa3, 0x0b, 0x22, 0xa8, 0x7f},  // 54
    {0x99, 0x24, 0xa4, 0x3c, 0xc1, 0x31, 0x57, 0x24},  // 55
    {0xbd, 0x83, 0x8d, 0x3a, 0xaf, 0xbf, 0x8d, 0xb7},  // 56
    {0x0b, 0x1a, 0x2a, 0x32, 0x65, 0xd5, 0x1a, 0xea},  // 57
    {0x13, 0x50, 0x79, 0xa3, 0x23, 0x1c, 0xe6, 0x60},  // 58
    {0x93, 0x2b, 0x28, 0x46, 0xe4, 0xd7, 0x06, 0x66},  // 59
    {0xe1, 0x91, 0x5f, 0x5c, 0xb1, 0xec, 0xa4, 0x6c},  // 60
    {0xf3, 0x25, 0x96, 0x5c, 0xa1, 0x6d, 0x62, 0x9f},  // 61
    {0x57, 0x5f, 0xf2, 0x8e, 0x60, 0x38, 0x1b, 0xe5},  // 62
    {0x72, 0x45, 0x06, 0xeb, 0x4c, 0x32, 0x8a, 0x95},  // 63
};

static void test_siphash_reference_vectors() {
  uint8_t msg[64];
  for (int i = 0; i < 64; ++i) msg[i] = (uint8_t)i;
  int bad = 0;
  for (size_t n = 0; n < 64; ++n) {
    uint64_t h = siphash24(kRefKey, msg, n);
    uint64_t want = 0;
    for (int b = 7; b >= 0; --b) want = (want << 8) | kSipVectors[n][b];
    if (h != want) {
      ++bad;
      printf("siphash24 length %u wrong\n", (unsigned)n);
    }
  }
  CHECK(bad == 0);
  CHECK(siphash24(kRefKey, msg, 15) == 0xa129ca6149be45e5ull);
  // NULL with length 0 is the empty message.
  CHECK(siphash24(kRefKey, NULL, 0) == 0x726fdb47dd0e0e31ull);
}

static UplinkFields sample_uplink() {
  UplinkFields f;
  f.reason = kReasonDoor;
  f.flags = kUpDoorOpen | kUpClockSet | kUpDark;
  f.seq = 0x1234;
  f.boot_id = 0xA1B2C3D4u;
  f.tier = 1;
  f.light_pct = 70;
  f.battery_mv = 3912;
  f.panel_mv = 845;
  f.visits_today = 7;
  f.visits_total = 1234;
  f.clock_min = 0xBEEF;
  return f;
}

static bool same_uplink(const UplinkFields& a, const UplinkFields& b) {
  return a.reason == b.reason && a.flags == b.flags && a.seq == b.seq && a.boot_id == b.boot_id &&
         a.tier == b.tier && a.light_pct == b.light_pct && a.battery_mv == b.battery_mv &&
         a.panel_mv == b.panel_mv && a.visits_today == b.visits_today &&
         a.visits_total == b.visits_total && a.clock_min == b.clock_min;
}

// Field by field and byte by byte, tag computed with OpenSSL's SIPHASH (key 00..0f).
static void test_uplink_golden_bytes() {
  static const uint8_t kWant[32] = {
      0x4C, 0x01, 0x03, 0x0D, 0x34, 0x12, 0xD4, 0xC3, 0xB2, 0xA1, 0x01, 0x46, 0x48, 0x0F, 0x4D, 0x03,
      0x07, 0x00, 0xD2, 0x04, 0x00, 0x00, 0xEF, 0xBE, 0xFA, 0x8A, 0xE4, 0x46, 0x1E, 0x06, 0x2E, 0x70};
  uint8_t out[kUplinkLen];
  memset(out, 0xEE, sizeof(out));
  encode_uplink(sample_uplink(), kRefKey, out);
  CHECK(memcmp(out, kWant, sizeof(kWant)) == 0);
  UplinkFields back;
  CHECK(decode_uplink(kWant, sizeof(kWant), kRefKey, &back));
  CHECK(same_uplink(back, sample_uplink()));
  CHECK(kUplinkLen == 32 && kAckLen == 24 && kLoraTagLen == 8);
}

static void test_ack_golden_bytes() {
  static const uint8_t kWant[24] = {0x48, 0x01, 0x81, 0x01, 0x34, 0x12, 0xD4, 0xC3,
                                    0xB2, 0xA1, 0x1A, 0x0A, 0x18, 0x13, 0x2A, 0x1E,
                                    0x70, 0x3A, 0xF0, 0xB8, 0x97, 0xF6, 0x20, 0x3D};
  AckFields a;
  a.flags = kAckTimeValid;
  a.seq = 0x1234;
  a.boot_id = 0xA1B2C3D4u;
  a.year = 26;
  a.month = 10;
  a.day = 24;
  a.hour = 19;
  a.minute = 42;
  a.second = 30;
  uint8_t out[kAckLen];
  encode_ack(a, kRefKey, out);
  CHECK(memcmp(out, kWant, sizeof(kWant)) == 0);
  AckFields back;
  CHECK(decode_ack(kWant, sizeof(kWant), kRefKey, &back));
  CHECK(back.flags == kAckTimeValid && back.seq == 0x1234 && back.boot_id == 0xA1B2C3D4u);
  CHECK(back.year == 26 && back.month == 10 && back.day == 24);
  CHECK(back.hour == 19 && back.minute == 42 && back.second == 30);
}

static void test_uplink_round_trip_extremes() {
  UplinkFields f;
  f.reason = kReasonManual;
  f.flags = 0x1F;
  f.seq = 0xFFFF;
  f.boot_id = 0xFFFFFFFFu;
  f.tier = 3;
  f.light_pct = 100;
  f.battery_mv = 0xFFFF;
  f.panel_mv = 0xFFFF;
  f.visits_today = 0xFFFF;
  f.visits_total = 0xFFFFFFFFu;
  f.clock_min = 0xFFFF;
  uint8_t out[kUplinkLen];
  encode_uplink(f, kRefKey, out);
  UplinkFields back;
  CHECK(decode_uplink(out, sizeof(out), kRefKey, &back));
  CHECK(same_uplink(back, f));
  UplinkFields zero;
  encode_uplink(zero, kRefKey, out);
  CHECK(out[0] == kUplinkMagic && out[1] == kLoraVersion);
  CHECK(decode_uplink(out, sizeof(out), kRefKey, &back));
  CHECK(same_uplink(back, zero));
}

static void test_uplink_rejections() {
  uint8_t good[kUplinkLen];
  encode_uplink(sample_uplink(), kRefKey, good);
  UplinkFields back = sample_uplink();
  back.seq = 7;
  uint8_t buf[kUplinkLen + 1];
  // Every single flipped bit, the tag's included.
  int accepted = 0;
  for (size_t i = 0; i < kUplinkLen; ++i) {
    for (int b = 0; b < 8; ++b) {
      memcpy(buf, good, kUplinkLen);
      buf[i] ^= (uint8_t)(1u << b);
      if (decode_uplink(buf, kUplinkLen, kRefKey, &back)) ++accepted;
    }
  }
  CHECK(accepted == 0);
  CHECK(back.seq == 7);  // untouched on a rejection
  // Bad magic or version, even with a tag that matches them.
  memcpy(buf, good, kUplinkLen);
  buf[0] = kAckMagic;
  put_tag(kRefKey, buf, kUplinkLen - kLoraTagLen, buf + kUplinkLen - kLoraTagLen);
  CHECK(!decode_uplink(buf, kUplinkLen, kRefKey, &back));
  memcpy(buf, good, kUplinkLen);
  buf[1] = 2;
  put_tag(kRefKey, buf, kUplinkLen - kLoraTagLen, buf + kUplinkLen - kLoraTagLen);
  CHECK(!decode_uplink(buf, kUplinkLen, kRefKey, &back));
  // Bad length: one short, one long, empty, an ack's length.
  memcpy(buf, good, kUplinkLen);
  buf[kUplinkLen] = 0;
  CHECK(!decode_uplink(buf, kUplinkLen - 1, kRefKey, &back));
  CHECK(!decode_uplink(buf, kUplinkLen + 1, kRefKey, &back));
  CHECK(!decode_uplink(buf, kAckLen, kRefKey, &back));
  CHECK(!decode_uplink(NULL, 0, kRefKey, &back));
  // Wrong key, one bit off.
  uint8_t other[16];
  memcpy(other, kRefKey, sizeof(other));
  other[15] ^= 0x80;
  CHECK(!decode_uplink(good, kUplinkLen, other, &back));
  CHECK(decode_uplink(good, kUplinkLen, kRefKey, &back));
}

static AckFields sample_ack() {
  AckFields a;
  a.flags = kAckTimeValid;
  a.seq = 41;
  a.boot_id = 0x0BADF00Du;
  a.year = 26;
  a.month = 11;
  a.day = 1;
  a.hour = 0;
  a.minute = 59;
  a.second = 59;
  return a;
}

static void test_ack_rejections() {
  uint8_t good[kAckLen];
  encode_ack(sample_ack(), kRefKey, good);
  AckFields back;
  CHECK(decode_ack(good, kAckLen, kRefKey, &back));
  CHECK(back.seq == 41 && back.boot_id == 0x0BADF00Du && back.minute == 59);
  uint8_t buf[kUplinkLen];
  int accepted = 0;
  for (size_t i = 0; i < kAckLen; ++i) {
    for (int b = 0; b < 8; ++b) {
      memcpy(buf, good, kAckLen);
      buf[i] ^= (uint8_t)(1u << b);
      if (decode_ack(buf, kAckLen, kRefKey, &back)) ++accepted;
    }
  }
  CHECK(accepted == 0);
  // Bad magic, version or type, re-tagged so only that field is wrong.
  const size_t body = kAckLen - kLoraTagLen;
  for (int field = 0; field < 3; ++field) {
    memcpy(buf, good, kAckLen);
    buf[field] = field == 0 ? kUplinkMagic : (field == 1 ? 0 : 0x01);
    put_tag(kRefKey, buf, body, buf + body);
    CHECK(!decode_ack(buf, kAckLen, kRefKey, &back));
  }
  memcpy(buf, good, kAckLen);
  CHECK(!decode_ack(buf, kAckLen - 1, kRefKey, &back));
  CHECK(!decode_ack(buf, kAckLen + 1, kRefKey, &back));
  CHECK(!decode_ack(buf, kUplinkLen, kRefKey, &back));
  CHECK(!decode_ack(NULL, 0, kRefKey, &back));
  uint8_t other[16];
  memset(other, 0, sizeof(other));
  CHECK(!decode_ack(good, kAckLen, other, &back));
  // An uplink is never an ack and an ack never an uplink, even under the same key.
  uint8_t up[kUplinkLen];
  encode_uplink(sample_uplink(), kRefKey, up);
  CHECK(!decode_ack(up, kAckLen, kRefKey, &back));
  UplinkFields uf;
  CHECK(!decode_uplink(good, kAckLen, kRefKey, &uf));
}

static void test_parse_key() {
  uint8_t key[16];
  memset(key, 0xEE, sizeof(key));
  CHECK(parse_lora_key("000102030405060708090a0b0c0d0e0f", key));
  CHECK(memcmp(key, kRefKey, 16) == 0);
  CHECK(parse_lora_key("2CB29E09E3B18A9159B069215E423662", key));
  CHECK(key[0] == 0x2C && key[1] == 0xB2 && key[15] == 0x62);
  uint8_t keep[16];
  memcpy(keep, key, sizeof(keep));
  CHECK(!parse_lora_key("2cb29e09e3b18a9159b069215e42366", key));    // 31 digits
  CHECK(!parse_lora_key("2cb29e09e3b18a9159b069215e4236621", key));  // 33
  CHECK(!parse_lora_key("2cb29e09e3b18a9159b069215e42366g", key));
  CHECK(!parse_lora_key("2cb29e09 e3b18a9159b069215e423662", key));
  CHECK(!parse_lora_key("0x2cb29e09e3b18a9159b069215e4236", key));
  CHECK(!parse_lora_key("", key));
  CHECK(!parse_lora_key(NULL, key));
  CHECK(memcmp(key, keep, sizeof(keep)) == 0);  // untouched on a failure
}

static UplinkFields up_at(uint32_t boot, uint16_t seq) {
  UplinkFields f;
  f.boot_id = boot;
  f.seq = seq;
  return f;
}

static void test_replay_seq_rules() {
  ReplayGuard g;
  CHECK(!g.known());
  CHECK(g.check(up_at(7, 100), false, 0) == UplinkCheck::Fresh);
  CHECK(g.known() && g.boot_id() == 7 && g.seq() == 100);
  CHECK(g.check(up_at(7, 100), false, 0) == UplinkCheck::Duplicate);  // the same packet again
  CHECK(g.check(up_at(7, 99), false, 0) == UplinkCheck::Duplicate);   // older
  CHECK(g.check(up_at(7, 101), false, 0) == UplinkCheck::Fresh);
  CHECK(g.check(up_at(7, 105), false, 0) == UplinkCheck::Fresh);      // a gap is fine
  CHECK(g.seq() == 105);
  // 16-bit wraparound.
  ReplayGuard w;
  CHECK(w.check(up_at(1, 0xFFFE), false, 0) == UplinkCheck::Fresh);
  CHECK(w.check(up_at(1, 0xFFFF), false, 0) == UplinkCheck::Fresh);
  CHECK(w.check(up_at(1, 0x0000), false, 0) == UplinkCheck::Fresh);
  CHECK(w.check(up_at(1, 0x0003), false, 0) == UplinkCheck::Fresh);
  CHECK(w.check(up_at(1, 0xFFFF), false, 0) == UplinkCheck::Duplicate);  // older, across the wrap
  CHECK(w.check(up_at(1, 0x8002), false, 0) == UplinkCheck::Fresh);      // 0x7FFF ahead: newer
  CHECK(w.check(up_at(1, 0x0002), false, 0) == UplinkCheck::Duplicate);  // 0x8000 away: not newer
  CHECK(seq_newer(1, 0) && seq_newer(0, 0xFFFF) && !seq_newer(0, 0) && !seq_newer(0xFFFF, 0));
  CHECK(seq_newer(0x7FFF, 0) && !seq_newer(0x8000, 0));
  // A new boot id resets the tracking, whatever its seq.
  CHECK(g.check(up_at(8, 0), false, 0) == UplinkCheck::Fresh);
  CHECK(g.boot_id() == 8 && g.seq() == 0);
  CHECK(g.check(up_at(8, 0), false, 0) == UplinkCheck::Duplicate);
  // The limit: with no clock, a replay of the old boot is a "new" boot id again.
  CHECK(g.check(up_at(7, 50), false, 0) == UplinkCheck::Fresh);
  CHECK(g.check(up_at(8, 1), false, 0) == UplinkCheck::Fresh);
}

static UplinkFields clocked(uint32_t boot, uint16_t seq, uint16_t min) {
  UplinkFields f = up_at(boot, seq);
  f.flags = kUpClockSet;
  f.clock_min = min;
  return f;
}

static void test_replay_clock_window() {
  ReplayGuard g;
  // Within 15 minutes of the bridge's clock either way, across the 16-bit wrap too.
  CHECK(g.check(clocked(1, 1, 1000), true, 1015) == UplinkCheck::Fresh);
  CHECK(g.check(clocked(1, 2, 1015), true, 1000) == UplinkCheck::Fresh);
  CHECK(g.check(clocked(1, 3, 1000), true, 1016) == UplinkCheck::Stale);
  CHECK(g.check(clocked(1, 4, 1016), true, 1000) == UplinkCheck::Stale);
  CHECK(g.seq() == 2);  // a stale packet changes nothing
  CHECK(g.check(clocked(1, 5, 0xFFF8), true, 0x0005) == UplinkCheck::Fresh);
  CHECK(g.check(clocked(1, 6, 0x0005), true, 0xFFF8) == UplinkCheck::Fresh);
  CHECK(g.check(clocked(1, 7, 0x8000), true, 0x0000) == UplinkCheck::Stale);
  // An old boot's packet with its clock set is stale, and does not reset the tracking.
  CHECK(g.check(clocked(9, 900, 61000), true, 1100) == UplinkCheck::Stale);
  CHECK(g.boot_id() == 1 && g.seq() == 6);
  // The clock is checked before the seq: an old seq from a far-off clock is stale.
  CHECK(g.check(clocked(1, 3, 2000), true, 1000) == UplinkCheck::Stale);
  CHECK(g.check(clocked(1, 3, 1000), true, 1000) == UplinkCheck::Duplicate);
  // No check when either clock is unknown.
  CHECK(g.check(clocked(1, 8, 9999), false, 0) == UplinkCheck::Fresh);
  UplinkFields unset = clocked(1, 9, 9999);
  unset.flags = 0;
  CHECK(g.check(unset, true, 0) == UplinkCheck::Fresh);
}

static void test_online_window() {
  CHECK(heartbeat_ms((uint8_t)Tier::Normal) == 900000u);
  CHECK(heartbeat_ms((uint8_t)Tier::Saver) == 900000u);
  CHECK(heartbeat_ms((uint8_t)Tier::DoorOnly) == 900000u);
  CHECK(heartbeat_ms((uint8_t)Tier::Off) == 3600000u);
  CHECK(online_window_ms((uint8_t)Tier::Normal) == 40u * 60000u);
  CHECK(online_window_ms((uint8_t)Tier::DoorOnly) == 40u * 60000u);
  CHECK(online_window_ms((uint8_t)Tier::Off) == 130u * 60000u);
  CHECK(online_window_ms(200) == 40u * 60000u);  // a bad tier byte is not Off
}

static WallClock wall(uint16_t y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
  WallClock w;
  w.valid = true;
  w.year = y;
  w.month = mo;
  w.day = d;
  w.hour = h;
  w.minute = mi;
  w.second = s;
  return w;
}

static void test_ack_time() {
  AckFields a = ack_for(41, 0x0BADF00Du, wall(2026, 10, 24, 19, 42, 30));
  CHECK(a.flags == kAckTimeValid && a.seq == 41 && a.boot_id == 0x0BADF00Du);
  CHECK(a.year == 26 && a.month == 10 && a.day == 24 && a.hour == 19 && a.minute == 42 &&
        a.second == 30);
  uint32_t s = 0;
  CHECK(ack_std_s(a, &s) && s == std_from_local_s(2026, 10, 24, 19, 42, 30));
  // No time: the flag is clear and the fields are zero.
  WallClock none;
  AckFields b = ack_for(5, 6, none);
  CHECK(b.flags == 0 && b.seq == 5 && b.boot_id == 6 && b.year == 0 && b.month == 0);
  s = 123;
  CHECK(!ack_std_s(b, &s) && s == 123);
  // A clock the light cannot use: out of range, not a real time, or the repeated hour.
  CHECK(ack_for(1, 1, wall(2024, 12, 31, 23, 59, 59)).flags == 0);
  CHECK(ack_for(1, 1, wall(2056, 1, 1, 0, 0, 0)).flags == 0);
  AckFields c = a;
  c.second = 60;
  CHECK(!ack_std_s(c, &s));
  c = a;
  c.month = 13;
  CHECK(!ack_std_s(c, &s));
  c = ack_for(1, 1, wall(2026, 11, 1, 1, 30, 0));
  CHECK(c.flags == kAckTimeValid);  // sent as it is; the light decides
  CHECK(!ack_std_s(c, &s));
  CHECK(ack_std_s(ack_for(1, 1, wall(2026, 11, 1, 2, 0, 0)), &s));
  CHECK(s == std_from_local_s(2026, 11, 1, 2, 0, 0));
}

static void test_wall_clock_minutes() {
  uint16_t m = 1;
  CHECK(wall_clock_min(wall(2026, 10, 24, 19, 42, 30), &m));
  CHECK(m == (uint16_t)(std_from_local(2026, 10, 24, 19, 42) / 60u));
  CHECK(uplink_clock_min(true, std_from_local_s(2026, 10, 24, 19, 42, 59)) == m);
  CHECK(uplink_clock_min(false, 123456u) == 0);
  WallClock none;
  m = 9;
  CHECK(!wall_clock_min(none, &m) && m == 9);
  CHECK(!wall_clock_min(wall(2026, 11, 1, 1, 15, 0), &m));  // repeated hour: no check
  CHECK(!wall_clock_min(wall(2026, 2, 30, 12, 0, 0), &m));
  CHECK(wall_clock_min(wall(2026, 11, 1, 0, 59, 0), &m));
}

// ESPHome's ESPTime, as far as wall_clock_of reads it.
struct FakeEspTime {
  bool ok;
  uint16_t year;
  uint8_t month, day_of_month, hour, minute, second;
  bool is_valid() const { return ok; }
};

static void test_wall_clock_of() {
  FakeEspTime t;
  t.ok = true;
  t.year = 2026;
  t.month = 10;
  t.day_of_month = 24;
  t.hour = 19;
  t.minute = 42;
  t.second = 30;
  WallClock w = wall_clock_of(t);
  CHECK(w.valid && w.year == 2026 && w.month == 10 && w.day == 24);
  CHECK(w.hour == 19 && w.minute == 42 && w.second == 30);
  t.ok = false;
  CHECK(!wall_clock_of(t).valid);
}

int main() {
  test_siphash_reference_vectors();
  test_uplink_golden_bytes();
  test_ack_golden_bytes();
  test_uplink_round_trip_extremes();
  test_uplink_rejections();
  test_ack_rejections();
  test_parse_key();
  test_replay_seq_rules();
  test_replay_clock_window();
  test_online_window();
  test_ack_time();
  test_wall_clock_minutes();
  test_wall_clock_of();
  return check_report();
}
