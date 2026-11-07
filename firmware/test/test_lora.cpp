#include "check.h"
#include <string.h>
#include "lfl_link.h"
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
  f.charge = 2;
  f.draw_dma = 612;
  f.wh_cwh = 158;
  f.runway_dd = 236;
  f.lit_min = 427;
  return f;
}

static bool same_uplink(const UplinkFields& a, const UplinkFields& b) {
  return a.reason == b.reason && a.flags == b.flags && a.seq == b.seq && a.boot_id == b.boot_id &&
         a.tier == b.tier && a.light_pct == b.light_pct && a.battery_mv == b.battery_mv &&
         a.panel_mv == b.panel_mv && a.visits_today == b.visits_today &&
         a.visits_total == b.visits_total && a.clock_min == b.clock_min && a.charge == b.charge &&
         a.draw_dma == b.draw_dma && a.wh_cwh == b.wh_cwh && a.runway_dd == b.runway_dd &&
         a.lit_min == b.lit_min;
}

// Field by field and byte by byte, tag computed with OpenSSL's SIPHASH (key 00..0f).
static void test_uplink_golden_bytes() {
  // Version 2. The tag was computed by an independent SipHash-2-4 (which first reproduced the
  // version 1 tag below, itself made with OpenSSL), key 00..0f.
  static const uint8_t kWant[40] = {
      0x4C, 0x02, 0x03, 0x4D, 0x34, 0x12, 0xD4, 0xC3, 0xB2, 0xA1, 0x01, 0x46, 0x48, 0x0F, 0x4D, 0x03,
      0x07, 0x00, 0xD2, 0x04, 0x00, 0x00, 0xEF, 0xBE, 0x64, 0x02, 0x9E, 0x00, 0xEC, 0x00, 0xAB, 0x01,
      0x01, 0x71, 0x39, 0x6A, 0xA3, 0x79, 0x98, 0x9C};
  uint8_t out[kUplinkLen];
  memset(out, 0xEE, sizeof(out));
  encode_uplink(sample_uplink(), kRefKey, out);
  CHECK(memcmp(out, kWant, sizeof(kWant)) == 0);
  UplinkFields back;
  CHECK(decode_uplink(kWant, sizeof(kWant), kRefKey, &back));
  CHECK(same_uplink(back, sample_uplink()));
  CHECK(back.has_energy && back.flags == 0x0D);  // the charge bits are not left in the flags
  CHECK(kUplinkLen == 40 && kUplinkLenV1 == 32 && kAckLen == 24 && kLoraTagLen == 8);
}

// A version 1 uplink (what a light not yet updated sends) still decodes, with no energy fields.
static void test_uplink_v1_still_decodes() {
  static const uint8_t kV1[32] = {
      0x4C, 0x01, 0x03, 0x0D, 0x34, 0x12, 0xD4, 0xC3, 0xB2, 0xA1, 0x01, 0x46, 0x48, 0x0F, 0x4D, 0x03,
      0x07, 0x00, 0xD2, 0x04, 0x00, 0x00, 0xEF, 0xBE, 0xFA, 0x8A, 0xE4, 0x46, 0x1E, 0x06, 0x2E, 0x70};
  UplinkFields back;
  CHECK(decode_uplink(kV1, sizeof(kV1), kRefKey, &back));
  CHECK(back.reason == kReasonDoor && back.flags == 0x0D && back.seq == 0x1234);
  CHECK(back.battery_mv == 3912 && back.visits_total == 1234 && back.clock_min == 0xBEEF);
  CHECK(!back.has_energy && back.charge == 0 && back.runway_dd == kRunwayUnknown);
  // The version byte and the length must agree: a v1 length claiming v2, and the reverse.
  uint8_t buf[40];
  memcpy(buf, kV1, sizeof(kV1));
  buf[1] = 2;
  put_tag(kRefKey, buf, 24, buf + 24);
  CHECK(!decode_uplink(buf, 32, kRefKey, &back));
  UplinkFields f = sample_uplink();
  encode_uplink(f, kRefKey, buf);
  buf[1] = 1;
  put_tag(kRefKey, buf, 32, buf + 32);
  CHECK(!decode_uplink(buf, 40, kRefKey, &back));
}

// The charge state rides in the flags' bits 5-6 and never disturbs the others.
static void test_uplink_charge_bits() {
  uint8_t buf[kUplinkLen];
  UplinkFields f = sample_uplink();
  for (uint8_t c = 0; c < 4; ++c) {
    f.charge = c;
    f.flags = kUpDoorOpen | kUpDoorStuck | kUpClockSet | kUpDark | kUpSavePending;
    encode_uplink(f, kRefKey, buf);
    UplinkFields back;
    CHECK(decode_uplink(buf, sizeof(buf), kRefKey, &back));
    CHECK(back.charge == c && back.flags == f.flags);
  }
  f.charge = 7;  // anything past two bits is cut, not spilled into the flags
  f.flags = 0;
  encode_uplink(f, kRefKey, buf);
  CHECK(buf[3] == (3u << kUpChargeShift));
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
  f.charge = 3;
  f.draw_dma = 0xFFFF;
  f.wh_cwh = 0xFFFF;
  f.runway_dd = 0xFFFE;
  f.lit_min = 0xFFFF;
  uint8_t out[kUplinkLen];
  encode_uplink(f, kRefKey, out);
  UplinkFields back;
  CHECK(decode_uplink(out, sizeof(out), kRefKey, &back));
  CHECK(same_uplink(back, f));
  UplinkFields zero;
  encode_uplink(zero, kRefKey, out);
  CHECK(out[0] == kUplinkMagic && out[1] == kUplinkVersion);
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
  buf[1] = 3;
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

// ---- The light's side: lfl_link.h ----

const uint32_t kNever = 0xFFFFFFFFu;

// Drives a LoraLink the way the sketch does, with time in its hands.
struct LinkRig {
  LoraLink link;
  LightState st;
  uint32_t now;
  LinkRig(uint32_t t0 = 5000, uint32_t boot = 0xC0FFEE01u) : now(t0) {
    st.battery_mv = 3912;
    st.panel_mv = 845;
    st.tier = (uint8_t)Tier::Normal;
    st.light_pct = 20;
    st.visits_today = 3;
    st.visits_total = 41;
    link.start(true, 0, boot, kRefKey, now);
  }
  // Polls every millisecond until the link asks to transmit: how long that took, or kNever.
  uint32_t until_tx(uint32_t limit) {
    for (uint32_t waited = 0;; ++waited) {
      if (link.poll(st, now) == RadioCmd::Transmit) return waited;
      if (waited == limit) return kNever;
      ++now;
    }
  }
  // Polls for `ms` and counts the transmissions it asked for (none expected while busy).
  int polls(uint32_t ms) {
    int tx = 0;
    for (uint32_t i = 0; i < ms; ++i) {
      ++now;
      if (link.poll(st, now) == RadioCmd::Transmit) ++tx;
    }
    return tx;
  }
  // Lets `ms` pass, answering every report at once with an ack that carries no time.
  int run(uint32_t ms) {
    int reports = 0;
    uint32_t end = now + ms;
    while ((int32_t)(end - now) > 0) {
      ++now;
      if (link.poll(st, now) == RadioCmd::Transmit) {
        ++reports;
        acked_exchange();
      }
    }
    return reports;
  }
  UplinkFields sent() const {
    UplinkFields f;
    CHECK(decode_uplink(link.packet(), kUplinkLen, kRefKey, &f));
    return f;
  }
  RadioCmd tx_done(uint32_t air = 250) {
    now += air;
    return link.on_tx_done(now);
  }
  RadioCmd reply(const AckFields& a, uint32_t after = 300) {
    uint8_t buf[kAckLen];
    encode_ack(a, kRefKey, buf);
    now += after;
    return link.on_packet(buf, kAckLen, -71.6f, 9.25f, st, now);
  }
  RadioCmd ack(const WallClock& w = WallClock(), uint32_t after = 300) {
    UplinkFields f = sent();
    return reply(ack_for(f.seq, f.boot_id, w), after);
  }
  // No reply: the rest of the window passes and the radio says it timed out.
  RadioCmd timeout() {
    now += kAckWindowMs;
    return link.on_rx_end(now);
  }
  void acked_exchange() {
    CHECK(tx_done() == RadioCmd::Receive);
    CHECK(ack() == RadioCmd::Sleep);
  }
};

// The energy estimates: quantized into LightState, and carried by the next uplink.
static void test_uplink_carries_energy() {
  EnergyMeter m;
  m.set_strip_ma(300);
  uint32_t t = 0;
  m.update(t, 0.2f, 3.9f, 0.1f);
  for (uint32_t done = 0; done < 7u * 3600u * 1000u; done += 1000) {
    t += 1000;
    m.update(t, 0.2f, 3.9f, 0.1f);
  }
  LinkRig r;
  CHECK(r.st.runway_dd == kRunwayUnknown && r.st.charge == 0);  // before the meter is read
  fill_energy(&r.st, m, 3.9f);
  CHECK(r.st.charge == (uint8_t)Charge::Discharging);
  CHECK(r.st.draw_dma == 610);   // 61.0 mA
  CHECK(r.st.wh_cwh == 167);     // 1.665 Wh
  CHECK(r.st.runway_dd == 40);   // 4.0 days
  CHECK(r.st.lit_min == 420);    // 7 h
  CHECK(r.until_tx(20000) != kNever);
  UplinkFields f;
  CHECK(decode_uplink(r.link.packet(), kUplinkLen, kRefKey, &f));
  CHECK(f.has_energy && f.charge == 1 && f.draw_dma == 610 && f.wh_cwh == 167);
  CHECK(f.runway_dd == 40 && f.lit_min == 420);
  // A meter with nothing to go on yet reports the runway as unknown.
  EnergyMeter fresh;
  fill_energy(&r.st, fresh, 3.9f);
  CHECK(r.st.runway_dd == kRunwayUnknown && r.st.lit_min == 0);
  // Out of range values clamp instead of wrapping.
  EnergyMeter big;
  big.set_strip_ma(1500);
  big.update(0, 1.0f, 4.0f, 0.1f);
  fill_energy(&r.st, big, 4.0f);
  CHECK(r.st.draw_dma == 15010);
}


static WallClock at_s(uint32_t std_s) {
  LocalTime t = local_from_std(std_s);
  return wall(t.year, t.month, t.day, t.hour, t.minute, (uint8_t)(std_s % 60u));
}

static void test_link_boot_report() {
  LinkRig r;
  CHECK(r.link.on());
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  UplinkFields f = r.sent();
  CHECK(f.reason == kReasonBoot && f.seq == 0 && f.boot_id == 0xC0FFEE01u);
  CHECK(f.flags == 0 && f.tier == 0 && f.light_pct == 20 && f.battery_mv == 3912);
  CHECK(f.panel_mv == 845 && f.visits_today == 3 && f.visits_total == 41 && f.clock_min == 0);
  CHECK(r.link.transmitting() && r.link.busy() && !r.link.receiving());
  CHECK(r.link.view().sends == 1);
  CHECK(r.tx_done() == RadioCmd::Receive);
  CHECK(r.link.receiving() && r.link.receive_ms() == kAckWindowMs);
  CHECK(r.ack() == RadioCmd::Sleep);
  CHECK(!r.link.busy());
  LoraView v = r.link.view();
  CHECK(v.on && v.sends == 1 && v.acks == 1 && v.failures == 0 && v.acked);
  CHECK(v.rssi_dbm == -72 && v.snr_db > 9.2f && v.snr_db < 9.3f && v.ack_age_s == 0);
  // Every flag and the clock come from the state at the time of sending.
  LinkRig s;
  s.st.door_open = s.st.door_stuck = s.st.dark = s.st.save_pending = s.st.clock_set = true;
  s.st.clock_std_s = 57177750u;
  s.st.tier = (uint8_t)Tier::DoorOnly;
  CHECK(s.until_tx(20000) == kLoraBootSendMs);
  f = s.sent();
  CHECK(f.flags == (kUpDoorOpen | kUpDoorStuck | kUpDark | kUpSavePending | kUpClockSet));
  CHECK(f.tier == 2 && f.clock_min == (uint16_t)(57177750u / 60u));
}

static void test_link_off_without_radio() {
  LoraLink link;
  link.start(false, kLoraNoChip, 1, kRefKey, 0);
  LightState st;
  CHECK(!link.on());
  int asked = 0;
  for (uint32_t t = 0; t < 100000; t += 10) {
    if (t == 50000) st.door_open = true;
    if (link.poll(st, t) != RadioCmd::None) ++asked;
  }
  link.request_send(100000);
  if (link.poll(st, 100010) != RadioCmd::None) ++asked;
  CHECK(asked == 0 && !link.busy());
  LoraView v = link.view();
  CHECK(!v.on && v.err == kLoraNoChip && v.sends == 0);
}

static void test_link_heartbeats() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  uint32_t boot_at = r.now;
  r.acked_exchange();
  CHECK(r.until_tx(2000000) == kHeartbeatMs - 550u);  // 15 min after the boot report began
  CHECK(r.now - boot_at == kHeartbeatMs);
  CHECK(r.sent().reason == kReasonHeartbeat && r.sent().seq == 1);
  r.acked_exchange();
  // A tier change is reported at once (as a heartbeat), once the gap allows.
  r.st.tier = (uint8_t)Tier::Off;
  CHECK(r.until_tx(5000) == kLoraGapMs - 550u);
  CHECK(r.sent().reason == kReasonHeartbeat && r.sent().tier == (uint8_t)Tier::Off);
  uint32_t hb_at = r.now;
  r.acked_exchange();
  // Then an hour apart, since the last report sent said Off.
  CHECK(r.until_tx(4000000) != kNever);
  CHECK(r.now - hb_at == kHeartbeatOffMs && r.sent().reason == kReasonHeartbeat);
  r.acked_exchange();
  r.st.tier = (uint8_t)Tier::Saver;  // reported at once, then 15 minutes again
  CHECK(r.until_tx(5000) == kLoraGapMs - 550u);
  CHECK(r.sent().tier == (uint8_t)Tier::Saver);
  hb_at = r.now;
  r.acked_exchange();
  CHECK(r.until_tx(2000000) != kNever);
  CHECK(r.now - hb_at == kHeartbeatMs);
  // Any report restarts the wait: a door change 5 minutes in pushes the heartbeat back.
  r.acked_exchange();
  r.polls(5u * 60000u);
  r.st.door_open = true;
  CHECK(r.until_tx(0) == 0 && r.sent().reason == kReasonDoor);
  uint32_t door_at = r.now;
  r.acked_exchange();
  CHECK(r.until_tx(2000000) != kNever);
  CHECK(r.now - door_at == kHeartbeatMs && r.sent().reason == kReasonHeartbeat);
}

static void test_link_rate_limit_sends_newest() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  uint32_t tx_at = r.now;
  r.acked_exchange();  // done 550 ms after the boot report started
  CHECK(r.polls(50) == 0);
  r.st.door_open = true;  // 600 ms after the last transmission: held for the gap
  CHECK(r.polls(400) == 0);
  r.st.door_open = false;  // closed again inside the gap
  r.st.visits_today = 4;
  CHECK(r.until_tx(5000) != kNever);
  CHECK(r.now - tx_at == kLoraGapMs);
  UplinkFields f = r.sent();
  CHECK(f.reason == kReasonDoor && !(f.flags & kUpDoorOpen) && f.visits_today == 4 && f.seq == 1);
  r.acked_exchange();
  CHECK(r.polls(60000) == 0);  // one packet for both changes, nothing queued behind it
  // A door change while the radio is busy goes out once the exchange ends and the gap allows.
  r.st.door_open = true;
  CHECK(r.until_tx(0) == 0);
  tx_at = r.now;
  r.st.door_open = false;
  CHECK(r.polls(100) == 0);
  CHECK(r.tx_done() == RadioCmd::Receive);
  CHECK(r.ack() == RadioCmd::Sleep);
  CHECK(r.until_tx(5000) != kNever && r.now - tx_at == kLoraGapMs);
  CHECK(r.sent().reason == kReasonDoor && !(r.sent().flags & kUpDoorOpen));
}

// Each retry waits 3, 9, then 27 s from the end of the window it follows, plus 0-1 s.
static void test_link_retries_and_jitter() {
  uint32_t lo[3] = {kNever, kNever, kNever}, hi[3] = {0, 0, 0};
  bool ok = true;
  for (uint32_t seed = 1; seed <= 40; ++seed) {
    LinkRig r(5000, seed * 0x9E3779B9u);
    if (r.until_tx(20000) != kLoraBootSendMs) ok = false;
    uint16_t seq = r.sent().seq;
    for (int retry = 0; retry < 3; ++retry) {
      if (r.tx_done() != RadioCmd::Receive || r.timeout() != RadioCmd::Sleep) ok = false;
      uint32_t wait = r.until_tx(40000);
      uint32_t base = retry == 0 ? 3000u : (retry == 1 ? 9000u : 27000u);
      if (wait < base || wait > base + kRetryJitterMs) ok = false;
      if (wait - base < lo[retry]) lo[retry] = wait - base;
      if (wait - base > hi[retry]) hi[retry] = wait - base;
      UplinkFields f = r.sent();
      if (f.reason != kReasonBoot || f.seq != (uint16_t)(seq + retry + 1)) ok = false;
    }
    if (r.link.view().failures != 0) ok = false;
    if (r.tx_done() != RadioCmd::Receive || r.timeout() != RadioCmd::Sleep) ok = false;
    LoraView v = r.link.view();
    if (v.failures != 1 || v.sends != 4 || v.acks != 0 || v.acked) ok = false;
    // Then nothing until the next heartbeat, 15 min after the report began.
    if (r.polls(60000) != 0) ok = false;
  }
  CHECK(ok);
  for (int i = 0; i < 3; ++i) CHECK(lo[i] < hi[i] && hi[i] <= kRetryJitterMs);  // it varies
  CHECK(retry_delay_ms(1) == 3000u && retry_delay_ms(2) == 9000u && retry_delay_ms(3) == 27000u);
}

static void test_link_newer_event_cancels_retries() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  CHECK(r.tx_done() == RadioCmd::Receive && r.timeout() == RadioCmd::Sleep);  // retry due in 3-4 s
  CHECK(r.polls(1000) == 0);
  r.st.door_open = true;  // 2.75 s after the last transmission: no gap to wait for
  CHECK(r.until_tx(0) == 0);
  UplinkFields f = r.sent();
  CHECK(f.reason == kReasonDoor && f.seq == 1 && (f.flags & kUpDoorOpen));
  r.acked_exchange();
  CHECK(r.polls(120000) == 0);  // the boot report's retries are gone
  LoraView v = r.link.view();
  CHECK(v.failures == 0 && v.acks == 1 && v.sends == 2);
  // The door report gets its own three retries.
  r.st.door_open = false;
  CHECK(r.until_tx(0) == 0);
  int sent = 1;
  for (int i = 0; i < 6; ++i) {
    CHECK(r.tx_done() == RadioCmd::Receive && r.timeout() == RadioCmd::Sleep);
    if (r.until_tx(40000) == kNever) break;
    ++sent;
    CHECK(r.sent().reason == kReasonDoor);
  }
  CHECK(sent == 4 && r.link.view().failures == 1);
  // A door change during the last retry's window still counts that report as failed.
  LinkRig q;
  CHECK(q.until_tx(20000) == kLoraBootSendMs);
  for (int i = 0; i < 3; ++i) {
    CHECK(q.tx_done() == RadioCmd::Receive && q.timeout() == RadioCmd::Sleep);
    CHECK(q.until_tx(40000) != kNever);
  }
  CHECK(q.tx_done() == RadioCmd::Receive);
  q.st.door_open = true;
  CHECK(q.polls(10) == 0);
  CHECK(q.timeout() == RadioCmd::Sleep);
  CHECK(q.link.view().failures == 1);
  CHECK(q.until_tx(5000) != kNever && q.sent().reason == kReasonDoor);
}

static void test_link_left_open_and_manual() {
  LinkRig r;
  r.st.door_open = true;  // open at boot: no door event, the boot report says so
  CHECK(r.until_tx(20000) == kLoraBootSendMs && (r.sent().flags & kUpDoorOpen));
  r.acked_exchange();
  CHECK(r.polls(10000) == 0);
  r.st.door_stuck = true;
  CHECK(r.until_tx(0) == 0);
  CHECK(r.sent().reason == kReasonLeftOpen && (r.sent().flags & kUpDoorStuck));
  r.acked_exchange();
  CHECK(r.polls(10000) == 0);  // once, not while it stays stuck
  r.st.door_open = r.st.door_stuck = false;
  CHECK(r.until_tx(0) == 0 && r.sent().reason == kReasonDoor);
  r.acked_exchange();
  r.polls(5000);
  r.link.request_send(r.now);
  CHECK(r.until_tx(0) == 0 && r.sent().reason == kReasonManual);
  r.acked_exchange();
  CHECK(r.polls(10000) == 0);
  // A manual request inside the gap waits for it.
  r.link.request_send(r.now);
  CHECK(r.until_tx(0) == 0);
  r.acked_exchange();
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) == kLoraGapMs - 550u);
}

static void test_link_ack_matching() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  UplinkFields f = r.sent();
  CHECK(r.tx_done() == RadioCmd::Receive);
  // Not our ack: keep listening for the rest of the window.
  CHECK(r.reply(ack_for((uint16_t)(f.seq + 1), f.boot_id, WallClock()), 200) == RadioCmd::Receive);
  CHECK(r.link.receive_ms() == kAckWindowMs - 200u);
  CHECK(r.reply(ack_for(f.seq, f.boot_id ^ 1u, WallClock()), 300) == RadioCmd::Receive);
  CHECK(r.link.receive_ms() == kAckWindowMs - 500u);
  uint8_t junk[kAckLen];
  encode_ack(ack_for(f.seq, f.boot_id, WallClock()), kRefKey, junk);
  junk[20] ^= 1;  // bad tag
  r.now += 100;
  CHECK(r.link.on_packet(junk, kAckLen, -80.0f, 1.0f, r.st, r.now) == RadioCmd::Receive);
  uint8_t up[kUplinkLen];  // another light's uplink, or our own echo
  encode_uplink(f, kRefKey, up);
  r.now += 100;
  CHECK(r.link.on_packet(up, kUplinkLen, -80.0f, 1.0f, r.st, r.now) == RadioCmd::Receive);
  // A CRC or header error ends that receive early: listen again for what is left.
  r.now += 100;
  CHECK(r.link.on_rx_end(r.now) == RadioCmd::Receive);
  CHECK(r.link.receive_ms() == kAckWindowMs - 800u);
  CHECK(r.link.view().acks == 0);
  CHECK(r.ack(WallClock(), 100) == RadioCmd::Sleep);
  CHECK(r.link.view().acks == 1 && r.link.view().rssi_dbm == -72);
  // Late or stray packets with nothing in flight are ignored.
  CHECK(r.ack() == RadioCmd::None);
  CHECK(r.link.on_rx_end(r.now) == RadioCmd::None && r.link.on_tx_done(r.now) == RadioCmd::None);
  CHECK(r.link.view().acks == 1);
  // Under kRxMinMs of the window left: it is over.
  LinkRig q;
  CHECK(q.until_tx(20000) == kLoraBootSendMs);
  f = q.sent();
  CHECK(q.tx_done() == RadioCmd::Receive);
  CHECK(q.reply(ack_for(f.seq, 0, WallClock()), kAckWindowMs - kRxMinMs) == RadioCmd::Receive);
  CHECK(q.link.receive_ms() == kRxMinMs);
  CHECK(q.reply(ack_for(f.seq, 0, WallClock()), 1) == RadioCmd::Sleep);
  CHECK(!q.link.busy() && q.link.view().acks == 0);
  CHECK(q.until_tx(5000) != kNever && q.sent().seq == f.seq + 1);  // and it retries
}

static void test_link_clock_sync() {
  const uint32_t t0 = std_from_local_s(2026, 10, 24, 19, 42, 30);
  LinkRig r;
  uint32_t s = 0;
  CHECK(!r.link.take_clock(&s));
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  CHECK(r.tx_done() == RadioCmd::Receive);
  CHECK(r.ack(at_s(t0)) == RadioCmd::Sleep);
  CHECK(r.link.take_clock(&s) && s == t0);  // first set: the clock was not set
  CHECK(!r.link.take_clock(&s));
  LoraView v = r.link.view();
  CHECK(v.synced && v.sync_age_s == 0);
  r.st.clock_set = true;
  r.st.clock_std_s = t0 + 1u;
  // Within the hour nothing changes, even 5 s off.
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  r.tx_done();
  r.ack(at_s(t0 + 6u));
  CHECK(!r.link.take_clock(&s));
  // After an hour: 1 s off is left alone, 2 s off is corrected.
  CHECK(r.run(3600000u) == 4);  // the heartbeats, acked with no time
  r.st.clock_std_s = t0 + 3650u;
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  r.tx_done();
  r.ack(at_s(t0 + 3651u));
  CHECK(!r.link.take_clock(&s));
  r.polls(3000);
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  r.tx_done();
  r.ack(at_s(t0 + 3648u));
  CHECK(r.link.take_clock(&s) && s == t0 + 3648u);
  CHECK(r.link.view().sync_age_s == 0);
  // Inside the hour again, but the clock was lost (not set): set at once.
  r.polls(3000);
  r.st.clock_set = false;
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  r.tx_done();
  r.ack(at_s(t0 + 3700u));
  CHECK(r.link.take_clock(&s) && s == t0 + 3700u);
  // The phone set it: the next ack may correct it straight away.
  r.st.clock_set = true;
  r.st.clock_std_s = t0 + 3760u;
  r.link.clock_set_by_phone();
  r.polls(3000);
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  r.tx_done();
  r.ack(at_s(t0 + 3705u));
  CHECK(r.link.take_clock(&s) && s == t0 + 3705u);
}

static void test_link_clock_sync_refusals() {
  const uint32_t t0 = std_from_local_s(2026, 10, 24, 19, 42, 30);
  uint32_t s = 0;
  // No time in the ack: still an ack, no clock.
  LinkRig a;
  CHECK(a.until_tx(20000) == kLoraBootSendMs);
  a.tx_done();
  CHECK(a.ack(WallClock()) == RadioCmd::Sleep);
  CHECK(!a.link.take_clock(&s) && a.link.view().acks == 1 && !a.link.view().synced);
  // An ack for the wrong seq or boot carries no clock either.
  LinkRig b;
  CHECK(b.until_tx(20000) == kLoraBootSendMs);
  UplinkFields f = b.sent();
  b.tx_done();
  CHECK(b.reply(ack_for((uint16_t)(f.seq + 1), f.boot_id, at_s(t0))) == RadioCmd::Receive);
  CHECK(b.reply(ack_for(f.seq, f.boot_id + 1u, at_s(t0)), 10) == RadioCmd::Receive);
  CHECK(!b.link.take_clock(&s));
  // The repeated hour at the end of daylight time is not trusted, even with no clock.
  LinkRig c;
  CHECK(c.until_tx(20000) == kLoraBootSendMs);
  c.tx_done();
  CHECK(c.ack(wall(2026, 11, 1, 1, 30, 0)) == RadioCmd::Sleep);
  CHECK(!c.link.take_clock(&s) && c.link.view().acks == 1);
  // Out of the range the clock can hold.
  AckFields bad = ack_for(0, 0, WallClock());
  bad.flags = kAckTimeValid;
  bad.year = 99;
  bad.month = 1;
  bad.day = 1;
  LinkRig d;
  CHECK(d.until_tx(20000) == kLoraBootSendMs);
  d.tx_done();
  bad.seq = d.sent().seq;
  bad.boot_id = d.sent().boot_id;
  CHECK(d.reply(bad) == RadioCmd::Sleep);
  CHECK(!d.link.take_clock(&s));
}

static void test_link_radio_trouble() {
  // No TX done within kTxTimeoutMs: the radio is put to sleep and the attempt counts as failed.
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  r.now += kTxTimeoutMs - 1u;
  CHECK(r.link.poll(r.st, r.now) == RadioCmd::None);
  ++r.now;
  CHECK(r.link.poll(r.st, r.now) == RadioCmd::Sleep);
  CHECK(!r.link.busy() && r.link.view().radio_errors == 1);
  CHECK(r.until_tx(40000) != kNever);  // its retry
  // The receive window with no interrupt at all: given up kRxGuardMs after it should have ended.
  CHECK(r.tx_done() == RadioCmd::Receive);
  r.now += kAckWindowMs + kRxGuardMs - 1u;
  CHECK(r.link.poll(r.st, r.now) == RadioCmd::None);
  ++r.now;
  CHECK(r.link.poll(r.st, r.now) == RadioCmd::Sleep);
  CHECK(!r.link.busy() && r.link.view().radio_errors == 2);
  // Eight of either in a row turn LoRa off with that code, and the last command is a Shutdown:
  // the sketch then makes sure the radio is asleep before it stops touching it.
  LinkRig q;
  for (int i = 0; i < 8; ++i) {
    if (i > 0) q.link.request_send(q.now);
    CHECK(q.until_tx(40000) != kNever);
    q.now += kTxTimeoutMs;
    CHECK(q.link.poll(q.st, q.now) == (i < 7 ? RadioCmd::Sleep : RadioCmd::Shutdown));
  }
  CHECK(!q.link.on() && q.link.view().err == kLoraTxTimeout && q.link.view().radio_errors == 8);
  CHECK(q.link.poll(q.st, q.now + 1u) == RadioCmd::None);
  // A failed RadioLib call: same as a failed attempt.
  CHECK(r.until_tx(40000) != kNever);
  CHECK(r.link.on_radio_error(-705, r.now) == RadioCmd::Sleep);
  CHECK(r.link.view().radio_errors == 3 && r.link.on());
  // A good exchange clears the run of errors; eight in a row turn LoRa off for this boot.
  CHECK(r.until_tx(40000) != kNever);
  r.acked_exchange();
  for (int i = 0; i < 7; ++i) {
    r.link.request_send(r.now);
    CHECK(r.until_tx(5000) != kNever);
    CHECK(r.link.on_radio_error(-705, r.now) == RadioCmd::Sleep);
  }
  CHECK(r.link.on());
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  CHECK(r.link.on_radio_error(-707, r.now) == RadioCmd::Shutdown);
  CHECK(!r.link.on() && r.link.view().err == -707 && !r.link.busy());
  CHECK(r.until_tx(4000000) == kNever);
  CHECK(r.link.on_radio_error(-707, r.now) == RadioCmd::None);  // off: nothing more
  // The eighth error can be the sleep() that ended an exchange, with nothing in flight: that too
  // gives up with a Shutdown, so the sketch tries to put the radio to sleep once more.
  LinkRig z;
  CHECK(z.until_tx(20000) == kLoraBootSendMs);
  for (int i = 0; i < 6; ++i) {
    CHECK(z.link.on_radio_error(-705, z.now) == RadioCmd::Sleep);  // startTransmit failed
    z.link.request_send(z.now);
    CHECK(z.until_tx(5000) != kNever);
  }
  CHECK(z.link.on_radio_error(-705, z.now) == RadioCmd::Sleep);  // the 7th ends the exchange
  CHECK(!z.link.busy() && z.link.on());
  CHECK(z.link.on_radio_error(-708, z.now) == RadioCmd::Shutdown);  // its sleep() failed
  CHECK(!z.link.on() && z.link.view().err == -708);
}

static void test_link_tier_changes() {
  LinkRig r;
  r.st.tier = (uint8_t)Tier::Saver;  // the first look only records the tier
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  CHECK(r.sent().reason == kReasonBoot && r.sent().tier == (uint8_t)Tier::Saver);
  r.acked_exchange();
  CHECK(r.polls(60000) == 0);
  // Every change goes out, after the gap, with the newest tier.
  r.st.tier = (uint8_t)Tier::DoorOnly;
  CHECK(r.until_tx(0) == 0 && r.sent().tier == (uint8_t)Tier::DoorOnly);
  r.acked_exchange();
  r.st.tier = (uint8_t)Tier::Off;
  r.polls(100);
  r.st.tier = (uint8_t)Tier::DoorOnly;  // back inside the gap: still one report, the newest
  CHECK(r.until_tx(5000) != kNever && r.sent().tier == (uint8_t)Tier::DoorOnly);
  r.acked_exchange();
  CHECK(r.polls(60000) == 0);
  // The heartbeat follows the tier of the last report sent, not the tier now: Off goes out
  // first, and only then does the hour apply.
  r.st.tier = (uint8_t)Tier::Off;
  CHECK(r.until_tx(0) == 0 && r.sent().tier == (uint8_t)Tier::Off);
  uint32_t off_at = r.now;
  // That report goes unanswered: still the hour, from the report's first send.
  for (int i = 0; i < 4; ++i) {
    CHECK(r.tx_done() == RadioCmd::Receive && r.timeout() == RadioCmd::Sleep);
    if (i < 3) CHECK(r.until_tx(40000) != kNever && r.sent().tier == (uint8_t)Tier::Off);
  }
  CHECK(r.until_tx(4000000) != kNever);
  CHECK(r.now - off_at == kHeartbeatOffMs);
  // A tier change replaces pending retries, like a door change.
  CHECK(r.tx_done() == RadioCmd::Receive && r.timeout() == RadioCmd::Sleep);
  r.polls(1000);
  r.st.tier = (uint8_t)Tier::DoorOnly;
  CHECK(r.until_tx(5000) != kNever && r.sent().tier == (uint8_t)Tier::DoorOnly);
  r.acked_exchange();
  CHECK(r.polls(120000) == 0);
}

// After 65,536 transmissions in one boot the seq repeats: a new boot id goes with it, so no
// recorded ack for an earlier (boot id, seq) can be taken.
static void test_link_new_boot_id_at_seq_wrap() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  UplinkFields first = r.sent();
  CHECK(first.seq == 0);
  uint8_t old_ack[kAckLen];
  encode_ack(ack_for(first.seq, first.boot_id, WallClock()), kRefKey, old_ack);
  r.acked_exchange();
  bool ok = true;
  for (uint32_t n = 1; n < 0x10000u; ++n) {  // without CHECK in the loop, to keep the count sane
    r.link.request_send(r.now);
    r.now += kLoraGapMs;
    UplinkFields f;
    if (r.link.poll(r.st, r.now) != RadioCmd::Transmit ||
        !decode_uplink(r.link.packet(), kUplinkLen, kRefKey, &f)) {
      ok = false;
      break;
    }
    if (f.seq != (uint16_t)n || f.boot_id != first.boot_id) ok = false;
    if (r.tx_done() != RadioCmd::Receive ||
        r.reply(ack_for(f.seq, f.boot_id, WallClock())) != RadioCmd::Sleep) {
      ok = false;
    }
  }
  CHECK(ok);
  r.link.request_send(r.now);
  CHECK(r.until_tx(5000) != kNever);
  UplinkFields wrapped = r.sent();
  CHECK(wrapped.seq == 0 && wrapped.boot_id != first.boot_id);
  CHECK(r.tx_done() == RadioCmd::Receive);
  r.now += 100;
  CHECK(r.link.on_packet(old_ack, kAckLen, -70.0f, 9.0f, r.st, r.now) == RadioCmd::Receive);
  CHECK(r.ack() == RadioCmd::Sleep);  // the ack for the new pair
  CHECK(r.link.view().acks == 0x10001u);
  // And the bridge treats the new boot id as a new boot.
  ReplayGuard g;
  CHECK(g.check(first, false, 0) == UplinkCheck::Fresh);
  CHECK(g.check(wrapped, false, 0) == UplinkCheck::Fresh);
}

static void test_link_across_the_wrap() {
  LinkRig r(0xFFFFF000u);  // 4.1 s before now_ms wraps
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  uint32_t boot_at = r.now;
  CHECK(boot_at < 0x10000u);
  r.acked_exchange();
  CHECK(r.until_tx(2000000) != kNever);
  CHECK(r.now - boot_at == kHeartbeatMs);
  // Retries across it too.
  LinkRig q(0xFFFFFFFFu - kLoraBootSendMs - 2000u);
  CHECK(q.until_tx(20000) == kLoraBootSendMs);
  CHECK(q.tx_done() == RadioCmd::Receive && q.timeout() == RadioCmd::Sleep);
  uint32_t w = q.until_tx(40000);
  CHECK(w >= 3000u && w <= 4000u);
  // Ages keep counting past 49.7 days.
  LinkRig a;
  CHECK(a.until_tx(20000) == kLoraBootSendMs);
  a.acked_exchange();
  for (int i = 0; i < 60; ++i) {  // 60 steps of 1 day, polled each step
    a.now += 86400000u;
    a.st.tier = (uint8_t)Tier::Off;
    a.link.poll(a.st, a.now);
    if (a.link.busy()) {
      a.tx_done();
      a.timeout();
    }
  }
  CHECK(a.link.view().ack_age_s >= 60u * 86400u);
}

// now_ms going backwards adds nothing: the newest now_ms stays the reference.
static void test_link_time_backwards() {
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  r.acked_exchange();
  uint32_t t = r.now;
  CHECK(r.link.poll(r.st, t - 100000u) == RadioCmd::None);
  CHECK(r.link.poll(r.st, t - 1u) == RadioCmd::None);
  r.now = t;
  CHECK(r.until_tx(2000000) == kHeartbeatMs - 550u);  // as if the steps back never happened
}

// The light's link and the bridge's half (what library-bridge.yaml does) talking to each other.
static void test_light_and_bridge_end_to_end() {
  ReplayGuard bridge;
  WallClock w = wall(2026, 10, 24, 19, 42, 30);
  uint16_t own_min = 0;
  CHECK(wall_clock_min(w, &own_min));
  LinkRig r;
  CHECK(r.until_tx(20000) == kLoraBootSendMs);
  uint8_t heard[kUplinkLen];
  memcpy(heard, r.link.packet(), kUplinkLen);
  UplinkFields up;
  CHECK(decode_uplink(heard, kUplinkLen, kRefKey, &up));
  CHECK(bridge.check(up, true, own_min) == UplinkCheck::Fresh);  // no clock yet: no clock check
  CHECK(r.tx_done() == RadioCmd::Receive);
  CHECK(r.reply(ack_for(up.seq, up.boot_id, w), 300) == RadioCmd::Sleep);
  uint32_t s = 0;
  CHECK(r.link.take_clock(&s) && s == std_from_local_s(2026, 10, 24, 19, 42, 30));
  // The light now reports with its clock, which the bridge finds in step with its own.
  r.st.clock_set = true;
  r.st.clock_std_s = s + 900u;
  r.st.door_open = true;
  CHECK(r.until_tx(5000) != kNever);
  CHECK(decode_uplink(r.link.packet(), kUplinkLen, kRefKey, &up));
  CHECK(up.reason == kReasonDoor && (up.flags & kUpClockSet));
  CHECK(wall_clock_min(wall(2026, 10, 24, 19, 57, 31), &own_min));
  CHECK(bridge.check(up, true, own_min) == UplinkCheck::Fresh);
  // A replay of the first report is a duplicate; it is acked, and the light ignores that ack.
  CHECK(decode_uplink(heard, kUplinkLen, kRefKey, &up));
  CHECK(bridge.check(up, true, own_min) == UplinkCheck::Duplicate);
  CHECK(r.tx_done() == RadioCmd::Receive);
  CHECK(r.reply(ack_for(up.seq, up.boot_id, w), 100) == RadioCmd::Receive);
  CHECK(r.link.view().acks == 1);
}

// What library-bridge.yaml does with each packet it hears, and its 1-minute online check.
struct BridgeSim {
  ReplayGuard guard;
  bool have = false;
  uint32_t report_ms = 0;
  uint8_t tier = 0;
  // Hears the light's packet at now_ms and returns the ack it sends (no time).
  AckFields hear(const uint8_t* pkt, uint32_t now_ms) {
    UplinkFields up;
    CHECK(decode_uplink(pkt, kUplinkLen, kRefKey, &up));
    if (guard.check(up, false, 0) == UplinkCheck::Fresh) {
      have = true;
      report_ms = now_ms;
      tier = up.tier;
    }
    return ack_for(up.seq, up.boot_id, WallClock());
  }
  // The interval lambda: false once the window has run out, and then it forgets the report.
  bool online(uint32_t now_ms) {
    if (have && now_ms - report_ms >= online_window_ms(tier)) have = false;
    return have;
  }
};

static void test_off_tier_stays_online_end_to_end() {
  LinkRig r;
  BridgeSim bridge;
  r.st.tier = (uint8_t)Tier::DoorOnly;
  bool always_online = true;
  int reports = 0;
  uint32_t end = r.now + 4u * 3600000u;
  bool started = false;
  while ((int32_t)(end - r.now) > 0) {
    ++r.now;
    if (r.now - 5000u == 30u * 60000u) r.st.tier = (uint8_t)Tier::Off;  // 30 min in
    if (r.link.poll(r.st, r.now) == RadioCmd::Transmit) {
      ++reports;
      AckFields a = bridge.hear(r.link.packet(), r.now);
      started = true;
      CHECK(r.tx_done() == RadioCmd::Receive);
      CHECK(r.reply(a) == RadioCmd::Sleep);
    }
    if (started && (r.now - 5000u) % 60000u == 0 && !bridge.online(r.now)) always_online = false;
  }
  CHECK(always_online);
  CHECK(bridge.tier == (uint8_t)Tier::Off);
  // Boot, one heartbeat at 15 min, the tier change at 30 min, then one an hour: 30 + 90 + 150 + 210.
  CHECK(reports == 6);
  // Without the tier report the bridge would still size its window for door-only (40 min).
  CHECK(online_window_ms((uint8_t)Tier::DoorOnly) < kHeartbeatOffMs);
}

static void test_light_state_helpers() {
  CHECK(millivolts(3.912f) == 3912 && millivolts(0.0f) == 0 && millivolts(-1.0f) == 0);
  CHECK(millivolts(70.0f) == 65535 && millivolts(9.383f) == 9383);
  float nan = 0.0f / 0.0f;
  CHECK(millivolts(nan) == 0);
  CHECK(level_percent(0.2f) == 20 && level_percent(0.0f) == 0 && level_percent(1.0f) == 100);
  CHECK(level_percent(1.5f) == 100 && level_percent(-0.5f) == 0 && level_percent(nan) == 0);
  CHECK(clamp16(70000u) == 65535 && clamp16(12u) == 12);
}

int main() {
  test_siphash_reference_vectors();
  test_uplink_golden_bytes();
  test_uplink_v1_still_decodes();
  test_uplink_charge_bits();
  test_uplink_carries_energy();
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
  test_link_boot_report();
  test_link_off_without_radio();
  test_link_heartbeats();
  test_link_rate_limit_sends_newest();
  test_link_retries_and_jitter();
  test_link_newer_event_cancels_retries();
  test_link_left_open_and_manual();
  test_link_ack_matching();
  test_link_clock_sync();
  test_link_clock_sync_refusals();
  test_link_radio_trouble();
  test_link_tier_changes();
  test_link_new_boot_id_at_seq_wrap();
  test_link_across_the_wrap();
  test_link_time_backwards();
  test_light_state_helpers();
  test_light_and_bridge_end_to_end();
  test_off_tier_stays_online_end_to_end();
  return check_report();
}
