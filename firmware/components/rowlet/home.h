#pragma once
// What is on in the room right now, since when, from which source, and how sure Rowlet is.
// Plain C++ with no ESP headers so it can be tested standalone.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace rowlet {

enum class Sure : uint8_t { UNKNOWN = 0, NOT_SURE = 1, PROBABLY = 2, SURE = 3 };
enum class Source : uint8_t { NONE = 0, OWN_IR, OWN_IR_BEEP, REMOTE_IR, MAC_BT, AC_BEEP_UNKNOWN, SOUND_ROOM, PERSON, SAVED };

inline const char *sure_name(Sure s) {
  switch (s) {
    case Sure::SURE: return "sure";
    case Sure::PROBABLY: return "probably";
    case Sure::NOT_SURE: return "not sure";
    default: return "unknown";
  }
}

inline const char *source_name(Source s) {
  switch (s) {
    case Source::OWN_IR: return "rowlet ir";
    case Source::OWN_IR_BEEP: return "rowlet ir + beep";
    case Source::REMOTE_IR: return "remote";
    case Source::MAC_BT: return "mac bluetooth";
    case Source::AC_BEEP_UNKNOWN: return "ac beep, no ir seen";
    case Source::SOUND_ROOM: return "room sound";
    case Source::PERSON: return "you said so";
    case Source::SAVED: return "before restart";
    default: return "none";
  }
}

struct HomeDevice {
  std::string name;
  bool on = false;
  bool toggle = false;        // true: power button only toggles (boAt soundbar)
  uint32_t since = 0;         // epoch seconds when `on` began (0: unknown)
  uint32_t updated_at = 0;    // epoch seconds of last observation
  Source source = Source::NONE;
  Sure sure = Sure::UNKNOWN;
  // AC details (kept in sync with LgAc)
  int temp = 24;
  uint8_t mode = 0, fan = 5;
  uint32_t last_seen_cmd_s = 0;
};

/// Learns how AC ON and OFF sound from the steady background noise (`whistle_.noise`),
/// keeping one small sample every 5 minutes for 24 hours (never audio).
/// Placed in PSRAM on ESP32 (~6.9 kB).
struct SoundLearner {
  static constexpr int BANDS = 16;
  static constexpr int MAX_SAMPLES = 288;      // 24 hours / 5 min
  static constexpr uint8_t F_SURE = 1, F_AC_ON = 2, F_FAN = 4;

  struct Sample {
    uint32_t at = 0;
    int8_t db[BANDS] = {};
    uint8_t flags = 0;
  };

  Sample samples[MAX_SAMPLES];
  int head = 0, count = 0;
  int last_on_n = 0, last_off_n = 0;
  float last_sep = 0;
  bool last_can_tell = false;

  /// Condense 255 FFT noise bins (31.25 Hz steps) into 16 bands covering ~62 Hz to ~8 kHz.
  template<typename FN>
  static void make_bands(FN &&noise_db, int8_t out[BANDS]) {
    static constexpr int EDGES[BANDS + 1] = {2, 3, 4, 6, 8, 11, 15, 20, 27, 36, 48, 64, 86, 114, 152, 200, 255};
    for (int b = 0; b < BANDS; b++) {
      float sum = 0; int n = 0;
      for (int k = EDGES[b]; k < EDGES[b + 1]; k++) { sum += noise_db(k); n++; }
      const float avg = n ? sum / n : -120.0f;
      out[b] = (int8_t) std::max(-120, std::min(0, (int) lroundf(avg)));
    }
  }

  void add(uint32_t now_s, const int8_t db[BANDS], bool ac_sure, bool ac_on, bool fan_noisy) {
    Sample &s = samples[head];
    s.at = now_s;
    memcpy(s.db, db, BANDS);
    s.flags = (ac_sure ? F_SURE : 0) | (ac_on ? F_AC_ON : 0) | (fan_noisy ? F_FAN : 0);
    head = (head + 1) % MAX_SAMPLES;
    if (count < MAX_SAMPLES) count++;
  }

  /// Predicts whether AC is on from room noise ONLY when enough SURE samples exist
  /// in the same fan regime and ON/OFF are clearly separable.
  bool predict(const int8_t db[BANDS], bool fan_noisy, bool &pred_on, float &confidence) {
    pred_on = false; confidence = 0; last_can_tell = false; last_sep = 0; last_on_n = last_off_n = 0;
    float sum1[BANDS] = {}, sq1[BANDS] = {}, sum0[BANDS] = {}, sq0[BANDS] = {};
    int n1 = 0, n0 = 0;
    for (int i = 0; i < count; i++) {
      const Sample &s = samples[i];
      if (!(s.flags & F_SURE)) continue;
      if (((s.flags & F_FAN) != 0) != fan_noisy) continue;   // compare apples to apples: fan-on vs fan-on
      const bool on = (s.flags & F_AC_ON) != 0;
      if (on) { n1++; for (int b = 0; b < BANDS; b++) { const float v = s.db[b]; sum1[b] += v; sq1[b] += v * v; } }
      else    { n0++; for (int b = 0; b < BANDS; b++) { const float v = s.db[b]; sum0[b] += v; sq0[b] += v * v; } }
    }
    last_on_n = n1; last_off_n = n0;
    if (n1 < 6 || n0 < 6) return false;

    float sep_sum = 0, sep_max = 0, d_on = 0, d_off = 0, w_sum = 0;
    for (int b = 0; b < BANDS; b++) {
      const float m1 = sum1[b] / n1, m0 = sum0[b] / n0;
      const float v1 = std::max(0.5f, sq1[b] / n1 - m1 * m1);
      const float v0 = std::max(0.5f, sq0[b] / n0 - m0 * m0);
      const float sep = (m1 - m0) * (m1 - m0) / (v1 + v0 + 1.5f);
      sep_sum += sep;
      if (sep > sep_max) sep_max = sep;
      if (sep > 0.5f) {
        const float w = sep;
        const float e1 = (db[b] - m1) * (db[b] - m1) / (v1 + 1.0f);
        const float e0 = (db[b] - m0) * (db[b] - m0) / (v0 + 1.0f);
        d_on += w * e1;
        d_off += w * e0;
        w_sum += w;
      }
    }
    last_sep = sep_sum / BANDS;
    // Fan louder than AC flattens separation; refuse honestly if separation is weak.
    if (sep_max < 2.5f || last_sep < 0.8f || w_sum < 1.0f) return false;
    last_can_tell = true;

    const float n_on = d_on / w_sum, n_off = d_off / w_sum;
    const float best = std::min(n_on, n_off);
    const float margin = fabsf(n_off - n_on);
    if (best > 6.0f || margin < 0.6f) return false;
    pred_on = n_on < n_off;
    confidence = std::min(1.0f, margin / (n_on + n_off + 1.0f));
    return confidence >= 0.25f;
  }

  /// Short honest note for /state or logs.
  std::string status(bool fan_noisy) const {
    if (last_on_n < 6 || last_off_n < 6) return "learning";
    if (!last_can_tell) return fan_noisy ? "masked by fan" : "not separable yet";
    return "usable";
  }
};

class Home {
 public:
  std::vector<HomeDevice> devices;

  Home() {
    ensure_("AC", false);
    ensure_("THEATRE", true);
  }

  HomeDevice *find(const std::string &name) {
    const std::string k = upper_(name);
    for (auto &d : devices) if (d.name == k) return &d;
    return nullptr;
  }
  const HomeDevice *find(const std::string &name) const {
    const std::string k = upper_(name);
    for (auto &d : devices) if (d.name == k) return &d;
    return nullptr;
  }
  HomeDevice &device(const std::string &name) { return ensure_(upper_(name), upper_(name) == "THEATRE"); }

  /// Core state transition. Keeps `since` if `on` did not change and was already known.
  /// Returns true if `on` or `sure` changed.
  bool set_state(const std::string &name, bool on, uint32_t now_s, Source src, Sure sure) {
    HomeDevice &d = device(name);
    const bool changed = (d.sure == Sure::UNKNOWN) || (d.on != on) || (d.sure != sure);
    if (d.sure == Sure::UNKNOWN || d.on != on) d.since = now_s;
    d.on = on;
    d.source = src;
    d.sure = sure;
    d.updated_at = now_s;
    return changed;
  }

  /// 1. Rowlet sent an AC command (absolute state, never toggle).
  void own_ac_ir(bool on, int temp, uint8_t mode, uint8_t fan, bool beeped, bool usually_beeps, uint32_t now_s) {
    HomeDevice &d = device("AC");
    const Sure s = beeped ? Sure::SURE : (usually_beeps ? Sure::NOT_SURE : Sure::PROBABLY);
    const Source src = beeped ? Source::OWN_IR_BEEP : Source::OWN_IR;
    set_state("AC", on, now_s, src, s);
    if (on) { d.temp = temp; d.mode = mode; d.fan = fan; }
    d.last_seen_cmd_s = now_s;
  }

  /// Check before pressing a toggle power button (like boAt soundbar).
  /// Returns true ONLY when we are confident (PROBABLY/SURE) that pressing toggle reaches `want_on`.
  /// If already in `want_on` with PROBABLY/SURE, sets `already = true` and returns false.
  /// If UNKNOWN or NOT_SURE, sets `already = false` and returns false: NEVER toggle blindly!
  bool can_toggle(const std::string &name, bool want_on, bool &already) const {
    already = false;
    const HomeDevice *d = find(name);
    if (!d || d->sure <= Sure::NOT_SURE) return false;
    if (d->on == want_on) { already = true; return false; }
    return true;
  }

  /// Record Rowlet's own press of a toggle power button.
  void own_toggle_sent(const std::string &name, bool want_on, uint32_t now_s) {
    HomeDevice &d = device(name);
    if (d.sure >= Sure::PROBABLY) {
      set_state(name, want_on, now_s, Source::OWN_IR, Sure::PROBABLY);
    } else {
      // We should not reach here via guarded paths; if forced externally, stay NOT_SURE.
      d.source = Source::OWN_IR;
      d.sure = Sure::NOT_SURE;
      d.updated_at = now_s;
    }
  }

  /// Record Rowlet's own press of a discrete on/off button (non-toggle).
  void own_discrete_sent(const std::string &name, bool on, uint32_t now_s) {
    set_state(name, on, now_s, Source::OWN_IR, Sure::PROBABLY);
  }

  /// 2. Infrared eye saw his remote control.
  void remote_ac_ir(bool on, int temp, uint8_t mode, uint8_t fan, uint32_t now_s) {
    HomeDevice &d = device("AC");
    set_state("AC", on, now_s, Source::REMOTE_IR, Sure::SURE);
    d.temp = temp; d.mode = mode; d.fan = fan;
    d.last_seen_cmd_s = now_s;
  }

  void remote_toggle(const std::string &name, uint32_t now_s) {
    HomeDevice &d = device(name);
    if (d.sure >= Sure::PROBABLY) {
      set_state(name, !d.on, now_s, Source::REMOTE_IR, Sure::PROBABLY);
    } else {
      d.source = Source::REMOTE_IR;
      d.sure = Sure::NOT_SURE;
      d.updated_at = now_s;
    }
  }

  void remote_discrete(const std::string &name, bool on, uint32_t now_s) {
    set_state(name, on, now_s, Source::REMOTE_IR, Sure::SURE);
  }

  /// 3. The Mac Bluetooth state for the soundbar.
  void mac_bt_connected(uint32_t now_s) {
    set_state("THEATRE", true, now_s, Source::MAC_BT, Sure::SURE);
  }
  void mac_bt_lost(uint32_t now_s) {
    set_state("THEATRE", false, now_s, Source::MAC_BT, Sure::PROBABLY);
  }

  /// 4. The AC beeped, but Rowlet saw no IR and sent nothing.
  void ac_unknown_beep(uint32_t now_s) {
    HomeDevice &d = device("AC");
    d.source = Source::AC_BEEP_UNKNOWN;
    d.sure = Sure::NOT_SURE;
    d.updated_at = now_s;
  }

  /// 5. Room steady noise: records a sample and ONLY turns NOT_SURE into PROBABLY.
  bool apply_room_sound(SoundLearner &learner, const int8_t bands[SoundLearner::BANDS],
                        bool fan_noisy, uint32_t now_s, bool record) {
    HomeDevice &ac = device("AC");
    if (record) learner.add(now_s, bands, ac.sure == Sure::SURE, ac.on, fan_noisy);
    if (ac.sure != Sure::NOT_SURE) return false;
    bool pred_on = false; float conf = 0;
    if (!learner.predict(bands, fan_noisy, pred_on, conf)) return false;
    if (ac.on != pred_on) ac.since = now_s;
    ac.on = pred_on;
    ac.source = Source::SOUND_ROOM;
    ac.sure = Sure::PROBABLY;
    ac.updated_at = now_s;
    return true;
  }

  /// 6. The person explicitly stated the state: believed at once.
  void person_says(const std::string &name, bool on, uint32_t now_s) {
    set_state(name, on, now_s, Source::PERSON, Sure::SURE);
  }

  /// Short human description for RIGHT NOW.
  std::string describe(const std::string &name, uint32_t now_s) const {
    const HomeDevice *d = find(name);
    if (!d || d->sure == Sure::UNKNOWN) return "not known if it is on";
    std::string s;
    if (d->sure == Sure::SURE) s = d->on ? "on" : "off";
    else if (d->sure == Sure::PROBABLY) s = d->on ? "probably on" : "probably off";
    else s = std::string("not sure if it is on (last thought ") + (d->on ? "on" : "off") + ")";
    if (d->name == "AC" && d->on && d->sure >= Sure::PROBABLY) s += ", " + std::to_string(d->temp) + " degrees";
    if (d->since && now_s >= d->since) {
      const uint32_t mins = (now_s - d->since) / 60;
      if (mins < 60) s += " for " + std::to_string(mins) + " min";
      else s += " for " + std::to_string(mins / 60) + " h " + std::to_string(mins % 60) + " min";
    }
    if (d->source != Source::NONE) s += std::string(" (") + sure_name(d->sure) + ", " + source_name(d->source) + ")";
    return s;
  }

  /// Persist compact state across restarts.
  std::string pack() const {
    std::string o;
    for (const auto &d : devices) {
      if (d.sure == Sure::UNKNOWN) continue;
      // After a restart we downgrade SURE to PROBABLY only if unknown? No: keep SAVED note.
      o += d.name + "\t" + (d.on ? "1" : "0") + "\t" + (d.toggle ? "1" : "0") + "\t" +
           std::to_string(d.since) + "\t" + std::to_string((int) d.source) + "\t" +
           std::to_string((int) d.sure) + "\t" + std::to_string(d.temp) + "\t" +
           std::to_string(d.mode) + "\t" + std::to_string(d.fan) + "\n";
    }
    return o;
  }

  void unpack(const std::string &s) {
    for (size_t i = 0; i < s.size();) {
      size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
      std::string p[9]; int k = 0;
      for (size_t j = i; j < e; j++) {
        if (s[j] == '\t') { if (++k >= 9) break; } else p[k] += s[j];
      }
      i = e + 1;
      if (k == 8 && !p[0].empty()) {
        HomeDevice &d = ensure_(p[0], p[2] == "1");
        d.on = p[1] == "1";
        d.since = (uint32_t) strtoul(p[3].c_str(), nullptr, 10);
        d.source = (Source) std::min(8, std::max(0, atoi(p[4].c_str())));
        const Sure saved_sure = (Sure) std::min(3, std::max(0, atoi(p[5].c_str())));
        // A power cut can happen while somebody used a remote, so cap saved certainty at PROBABLY.
        d.sure = saved_sure == Sure::SURE ? Sure::PROBABLY : saved_sure;
        d.temp = std::max(16, std::min(30, atoi(p[6].c_str())));
        d.mode = (uint8_t) std::min(4, std::max(0, atoi(p[7].c_str())));
        d.fan = (uint8_t) std::min(15, std::max(0, atoi(p[8].c_str())));
      }
    }
  }

 private:
  static std::string upper_(std::string s) {
    for (auto &c : s) c = (char) toupper((unsigned char) c);
    return s;
  }
  HomeDevice &ensure_(const std::string &name, bool toggle) {
    for (auto &d : devices) if (d.name == name) return d;
    HomeDevice d; d.name = name; d.toggle = toggle;
    devices.push_back(std::move(d));
    return devices.back();
  }
};

}  // namespace rowlet
