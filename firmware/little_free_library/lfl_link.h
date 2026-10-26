// The light's side of the LoRa link (lfl_lora.h): when to report, the receive window for the
// ack, retries, and the clock the ack carries. A pure state machine, unit-tested on the host:
// the sketch feeds it the light's state and the radio's interrupts and does what it asks
// (transmit, receive, sleep). No Arduino includes. C++11, float only. It takes the same
// wrapping uint32_t now_ms as the Controller and, like it, keeps its own 64-bit monotonic
// clock, so nothing here cares about the wrap.
//
// The radio sleeps except for a send (about 0.25 s at SF9) and the ack window after it
// (kAckWindowMs, ended as soon as the ack arrives). Reports go out kLoraBootSendMs after boot,
// on every debounced door change, when the door is found left open, on every battery tier change
// (as a heartbeat), every kHeartbeatMs (an hour once the last report sent said the Off tier: the
// bridge sizes its online window from that report), and on `lora send`. Each transmission is
// built fresh from the state passed to poll(), with a new seq; transmissions start at least
// kLoraGapMs apart, and news inside the gap goes out when the gap ends, with the newest state.
// With no ack the report is tried again up to kLoraRetries times, 3, 9 and 27 s (plus up to 1 s
// of jitter) after each window closes; newer news (a door change, left open, a tier change,
// `lora send`) replaces those retries.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "lfl_energy.h"
#include "lfl_lora.h"

namespace lfl {

const uint32_t kLoraBootSendMs = 10000u;
const uint32_t kLoraGapMs = 2000u;           // between the starts of two transmissions
const uint32_t kAckWindowMs = 1500u;         // the receive window, from TX done
const uint32_t kTxTimeoutMs = 2000u;         // no TX done by then: the radio is stuck
const uint32_t kRxGuardMs = 500u;            // the window ended this long ago and no interrupt
const uint32_t kRxMinMs = 50u;               // less of the window left than this: it is over
const uint8_t kLoraRetries = 3;
const uint32_t kRetryJitterMs = 1000u;
const uint32_t kClockSyncEveryMs = 3600000u;  // the clock is set from an ack at most this often
const uint32_t kClockSyncMinDiffS = 2;        // and only when it is off by this much
const uint8_t kRadioErrorsMax = 8;            // failed radio calls in a row: LoRa off this boot
// RadioLib's status codes that the link itself reports (the sketch static_asserts them).
const int16_t kLoraNoChip = -2;     // RADIOLIB_ERR_CHIP_NOT_FOUND
const int16_t kLoraTxTimeout = -5;  // RADIOLIB_ERR_TX_TIMEOUT: no TX done interrupt
const int16_t kLoraRxTimeout = -6;  // RADIOLIB_ERR_RX_TIMEOUT: no interrupt to end the window
// Not a RadioLib code: the watchdog reset the board during a radio call, so LoRa stays off.
const int16_t kLoraHung = 1;

// The wait before retry 1, 2 or 3, without the jitter.
inline uint32_t retry_delay_ms(uint8_t retry) {
  uint32_t ms = 3000u;
  for (uint8_t i = 1; i < retry; ++i) ms *= 3u;
  return ms;
}

inline uint16_t clamp16(uint32_t v) { return v > 0xFFFFu ? (uint16_t)0xFFFFu : (uint16_t)v; }
inline uint16_t millivolts(float v) {
  if (!(v > 0.0f)) return 0;  // NaN too
  if (v >= 65.535f) return 0xFFFFu;
  return (uint16_t)lroundf(v * 1000.0f);
}
inline uint8_t level_percent(float level) {
  if (!(level > 0.0f)) return 0;
  if (level >= 1.0f) return 100;
  return (uint8_t)lroundf(level * 100.0f);
}

// What an uplink reports, read fresh by the sketch for every poll.
struct LightState {
  bool door_open = false;
  bool door_stuck = false;   // left open
  bool dark = false;
  bool save_pending = false;
  bool clock_set = false;
  uint32_t clock_std_s = 0;  // now, when the clock is set
  uint8_t tier = 0;          // Tier
  uint8_t light_pct = 0;
  uint16_t battery_mv = 0;
  uint16_t panel_mv = 0;
  uint16_t visits_today = 0;
  uint32_t visits_total = 0;
  uint8_t charge = 0;  // Charge
  uint16_t draw_dma = 0;
  uint16_t wh_cwh = 0;
  uint16_t runway_dd = kRunwayUnknown;
  uint16_t lit_min = 0;
};

// The energy estimates in the units the uplink carries.
inline void fill_energy(LightState* st, const EnergyMeter& e, float vbat) {
  EnergyDay d = e.today();
  float days = e.runway_days(vbat);
  st->charge = (uint8_t)e.charge();
  st->draw_dma = clamp16((uint32_t)lroundf(e.draw_ma() * 10.0f));
  st->wh_cwh = clamp16((uint32_t)lroundf(d.wh * 100.0f));
  st->runway_dd = days < 0.0f ? kRunwayUnknown : clamp16((uint32_t)lroundf(days * 10.0f));
  st->lit_min = clamp16(d.lit_ms / 60000u);
}

// For `status` and `lora`. Ages are as of the last call that passed now_ms.
struct LoraView {
  bool on;                // the radio started and has not given up
  int16_t err;            // RadioLib's code when it did not start, or why it gave up
  uint32_t sends;         // transmissions, retries included
  uint32_t acks;
  uint32_t failures;      // reports still unanswered after every retry
  uint32_t radio_errors;  // radio calls that failed, or interrupts that never came
  bool acked;             // an ack arrived since boot
  uint32_t ack_age_s;
  int16_t rssi_dbm;       // of the last ack
  float snr_db;
  bool synced;            // the clock was set from an ack since boot
  uint32_t sync_age_s;
};

enum class RadioCmd : uint8_t {
  None,
  Transmit,  // send packet() (kUplinkLen bytes), then report on_tx_done
  Receive,   // listen for receive_ms(), then report on_packet or on_rx_end
  Sleep,     // the exchange is over: radio to sleep
  Shutdown,  // the link gave up (now off): make sure the radio sleeps, then leave it alone
};

class LoraLink {
 public:
  // Once, at boot. With radio_ok false (err: RadioLib's code from begin()) the link stays off
  // and never asks for anything. key: the 16-byte kLoraKey, which must outlive the link.
  void start(bool radio_ok, int16_t err, uint32_t boot_id, const uint8_t* key, uint32_t now_ms) {
    advance(now_ms);
    on_ = radio_ok;
    err_ = err;
    boot_id_ = boot_id;
    key_ = key;
    rng_ = boot_id != 0 ? boot_id : 0x2545F491u;
    start_ms_ = mono_ms_;
    last_report_ms_ = mono_ms_;
    boot_pending_ = true;
    phase_ = Phase::Idle;
  }
  bool on() const { return on_; }

  // Every loop: notices door changes, gives up on an interrupt that never came, and starts a
  // transmission when one is due.
  RadioCmd poll(const LightState& st, uint32_t now_ms) {
    advance(now_ms);
    if (!on_) return RadioCmd::None;
    watch_state(st);
    if (phase_ == Phase::Tx && mono_ms_ - phase_ms_ >= kTxTimeoutMs) {
      return radio_failed(kLoraTxTimeout);
    }
    if (phase_ == Phase::Rx && mono_ms_ - phase_ms_ >= (uint64_t)kAckWindowMs + kRxGuardMs) {
      return radio_failed(kLoraRxTimeout);
    }
    if (phase_ != Phase::Idle || (sent_any_ && mono_ms_ - last_tx_ms_ < kLoraGapMs)) {
      return RadioCmd::None;
    }
    if (door_pending_) {
      door_pending_ = false;
      return report(kReasonDoor, st);
    }
    if (stuck_pending_) {
      stuck_pending_ = false;
      return report(kReasonLeftOpen, st);
    }
    if (manual_pending_) {
      manual_pending_ = false;
      return report(kReasonManual, st);
    }
    if (tier_pending_) {
      tier_pending_ = false;
      return report(kReasonHeartbeat, st);
    }
    if (retry_pending_ && mono_ms_ >= retry_at_ms_) {
      retry_pending_ = false;
      ++attempt_;
      return transmit(st);
    }
    if (retry_pending_) return RadioCmd::None;
    if (boot_pending_) {
      if (mono_ms_ - start_ms_ < kLoraBootSendMs) return RadioCmd::None;
      boot_pending_ = false;
      return report(kReasonBoot, st);
    }
    if (mono_ms_ - last_report_ms_ >= heartbeat_ms(sent_tier_)) {
      return report(kReasonHeartbeat, st);
    }
    return RadioCmd::None;
  }

  // `lora send`: a report as soon as the gap allows.
  void request_send(uint32_t now_ms) {
    advance(now_ms);
    if (!on_) return;
    manual_pending_ = true;
  }

  RadioCmd on_tx_done(uint32_t now_ms) {
    advance(now_ms);
    if (phase_ != Phase::Tx) return RadioCmd::None;
    errors_in_row_ = 0;
    phase_ = Phase::Rx;
    phase_ms_ = mono_ms_;
    receive_ms_ = kAckWindowMs;
    return RadioCmd::Receive;
  }

  // A packet arrived in the window. Only the ack for the uplink in flight ends it.
  RadioCmd on_packet(const uint8_t* buf, size_t len, float rssi, float snr, const LightState& st,
                     uint32_t now_ms) {
    advance(now_ms);
    if (phase_ != Phase::Rx) return RadioCmd::None;
    AckFields a;
    if (!decode_ack(buf, len, key_, &a) || a.seq != wait_seq_ || a.boot_id != boot_id_) {
      return listen_on();
    }
    phase_ = Phase::Idle;
    retry_pending_ = false;
    count_up(&acks_);
    acked_ = true;
    ack_ms_ = mono_ms_;
    rssi_ = (int16_t)lroundf(rssi);
    snr_ = snr;
    take_time(a, st);
    return RadioCmd::Sleep;
  }

  // The receive ended without a packet: its timeout, or a CRC or header error.
  RadioCmd on_rx_end(uint32_t now_ms) {
    advance(now_ms);
    if (phase_ != Phase::Rx) return RadioCmd::None;
    return listen_on();
  }

  // A radio call failed (RadioLib's code). The exchange in flight, if any, has failed. Sleep
  // normally; Shutdown when this was one error too many.
  RadioCmd on_radio_error(int16_t code, uint32_t now_ms) {
    advance(now_ms);
    if (!on_) return RadioCmd::None;
    return radio_failed(code);
  }

  bool transmitting() const { return phase_ == Phase::Tx; }
  bool receiving() const { return phase_ == Phase::Rx; }
  bool busy() const { return phase_ == Phase::Tx || phase_ == Phase::Rx; }
  const uint8_t* packet() const { return tx_; }
  uint32_t receive_ms() const { return receive_ms_; }

  // True once after an ack set the clock: the sketch passes *std_s to Controller::set_clock.
  bool take_clock(uint32_t* std_s) {
    if (!clock_due_) return false;
    clock_due_ = false;
    *std_s = clock_std_s_;
    return true;
  }
  // The phone set the clock: the next ack may correct it at once, inside the hour or not.
  void clock_set_by_phone() { sync_capped_ = false; }

  LoraView view() const {
    LoraView v;
    v.on = on_;
    v.err = err_;
    v.sends = sends_;
    v.acks = acks_;
    v.failures = failures_;
    v.radio_errors = radio_errors_;
    v.acked = acked_;
    v.ack_age_s = acked_ ? age_s(ack_ms_) : 0u;
    v.rssi_dbm = rssi_;
    v.snr_db = snr_;
    v.synced = synced_;
    v.sync_age_s = synced_ ? age_s(sync_ms_) : 0u;
    return v;
  }

 private:
  enum class Phase : uint8_t { Idle, Tx, Rx };

  // As in Controller::advance: a step of 2^31 ms or more is time going backwards.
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
  uint32_t age_s(uint64_t since_ms) const {
    uint64_t s = (mono_ms_ - since_ms) / 1000u;
    return s > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)s;
  }
  static void count_up(uint32_t* n) {
    if (*n < 0xFFFFFFFFu) ++*n;
  }
  uint32_t random32() {  // xorshift32, seeded from the boot id
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
  }
  uint32_t jitter_ms() { return random32() % (kRetryJitterMs + 1u); }

  // The first look only records the door and the tier: the boot report carries them.
  void watch_state(const LightState& st) {
    if (state_known_) {
      if (st.door_open != door_open_) door_pending_ = true;
      if (st.door_stuck && !door_stuck_) stuck_pending_ = true;
      if (st.tier != tier_) tier_pending_ = true;
    }
    state_known_ = true;
    door_open_ = st.door_open;
    door_stuck_ = st.door_stuck;
    tier_ = st.tier;
  }

  // A new report replaces the retries of the last one (poll sends news before retries).
  RadioCmd report(uint8_t reason, const LightState& st) {
    retry_pending_ = false;
    reason_ = reason;
    attempt_ = 0;
    last_report_ms_ = mono_ms_;
    return transmit(st);
  }

  RadioCmd transmit(const LightState& st) {
    // Past 65,536 transmissions the seq comes round again: a new boot id with it, so no ack
    // recorded earlier in this boot matches a (boot id, seq) still to come.
    if (seq_ == 0 && sent_any_) {
      uint32_t old = boot_id_;
      do boot_id_ = random32(); while (boot_id_ == old);
    }
    UplinkFields f;
    f.reason = reason_;
    f.flags = (uint8_t)((st.door_open ? kUpDoorOpen : 0) | (st.door_stuck ? kUpDoorStuck : 0) |
                        (st.clock_set ? kUpClockSet : 0) | (st.dark ? kUpDark : 0) |
                        (st.save_pending ? kUpSavePending : 0));
    f.seq = wait_seq_ = seq_++;
    f.boot_id = boot_id_;
    f.tier = st.tier;
    f.light_pct = st.light_pct;
    f.battery_mv = st.battery_mv;
    f.panel_mv = st.panel_mv;
    f.visits_today = st.visits_today;
    f.visits_total = st.visits_total;
    f.clock_min = uplink_clock_min(st.clock_set, st.clock_std_s);
    f.has_energy = true;
    f.charge = st.charge;
    f.draw_dma = st.draw_dma;
    f.wh_cwh = st.wh_cwh;
    f.runway_dd = st.runway_dd;
    f.lit_min = st.lit_min;
    sent_tier_ = st.tier;
    encode_uplink(f, key_, tx_);
    phase_ = Phase::Tx;
    phase_ms_ = mono_ms_;
    last_tx_ms_ = mono_ms_;
    sent_any_ = true;
    count_up(&sends_);
    return RadioCmd::Transmit;
  }

  // Not the ack: listen again for what is left of the window, if that is worth it.
  RadioCmd listen_on() {
    uint64_t used = mono_ms_ - phase_ms_;
    if (used + kRxMinMs <= kAckWindowMs) {
      receive_ms_ = (uint32_t)(kAckWindowMs - used);
      return RadioCmd::Receive;
    }
    attempt_failed();
    return RadioCmd::Sleep;
  }

  // No ack. After the last retry that is a failure; before it, a retry is scheduled (and
  // dropped again if newer news goes out first).
  void attempt_failed() {
    phase_ = Phase::Idle;
    retry_pending_ = false;
    if (attempt_ >= kLoraRetries) {
      count_up(&failures_);
    } else {
      retry_pending_ = true;
      retry_at_ms_ = mono_ms_ + retry_delay_ms((uint8_t)(attempt_ + 1u)) + jitter_ms();
    }
  }

  RadioCmd radio_failed(int16_t code) {
    count_up(&radio_errors_);
    if (busy()) attempt_failed();
    if (++errors_in_row_ < kRadioErrorsMax) return RadioCmd::Sleep;
    on_ = false;  // a radio that fails this often is broken: put it to sleep, then leave it
    err_ = code;
    phase_ = Phase::Idle;
    retry_pending_ = false;
    return RadioCmd::Shutdown;
  }

  // The clock from an ack: when not set, else when off by kClockSyncMinDiffS or more and the
  // last sync is an hour old.
  void take_time(const AckFields& a, const LightState& st) {
    uint32_t std_s = 0;
    if (!ack_std_s(a, &std_s)) return;
    if (st.clock_set) {
      if (sync_capped_ && mono_ms_ - sync_ms_ < kClockSyncEveryMs) return;
      int64_t off = (int64_t)std_s - (int64_t)st.clock_std_s;
      if (off < (int64_t)kClockSyncMinDiffS && off > -(int64_t)kClockSyncMinDiffS) return;
    }
    clock_due_ = true;
    clock_std_s_ = std_s;
    synced_ = sync_capped_ = true;
    sync_ms_ = mono_ms_;
  }

  bool on_ = false;
  int16_t err_ = 0;
  uint32_t boot_id_ = 0;
  const uint8_t* key_ = NULL;
  Phase phase_ = Phase::Idle;
  uint64_t phase_ms_ = 0;      // when the transmission or the window began
  uint32_t receive_ms_ = 0;
  uint8_t tx_[kUplinkLen] = {};
  uint16_t seq_ = 0, wait_seq_ = 0;
  uint8_t reason_ = 0, attempt_ = 0;  // of the report in flight; attempt 0 is the first send
  bool boot_pending_ = false, door_pending_ = false, stuck_pending_ = false;
  bool manual_pending_ = false, tier_pending_ = false, retry_pending_ = false;
  uint64_t retry_at_ms_ = 0;
  uint64_t start_ms_ = 0, last_report_ms_ = 0, last_tx_ms_ = 0;
  bool sent_any_ = false;
  bool state_known_ = false, door_open_ = false, door_stuck_ = false;
  uint8_t tier_ = 0;       // as last seen
  uint8_t sent_tier_ = 0;  // in the last transmission: sets the heartbeat
  uint32_t rng_ = 1;
  uint8_t errors_in_row_ = 0;
  uint32_t sends_ = 0, acks_ = 0, failures_ = 0, radio_errors_ = 0;
  bool acked_ = false;
  uint64_t ack_ms_ = 0;
  int16_t rssi_ = 0;
  float snr_ = 0.0f;
  bool clock_due_ = false, synced_ = false, sync_capped_ = false;
  uint32_t clock_std_s_ = 0;
  uint64_t sync_ms_ = 0;
  bool mono_started_ = false;
  uint32_t last_now_ms_ = 0;
  uint64_t mono_ms_ = 0;
};

}  // namespace lfl
