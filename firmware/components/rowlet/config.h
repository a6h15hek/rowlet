#pragma once
// Part 1 of docs/15-updates.md: settings from the cloud (config), with strict ranges, HMAC verification,
// PSRAM storage for rules text, and crash / 3-failed-talks rollback.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "json.h"
#include "memory.h"
#include "mind.h"
#include "sign.h"

namespace rowlet {

static constexpr size_t CONFIG_MAX_RULES = 16384;
static constexpr uint32_t CONFIG_TRIAL_MS = 600000;   // 10 minutes without crash to confirm
static constexpr uint32_t CONFIG_TRIAL_S = 600;

/// Plain snapshot of every numeric setting. All normal values match the built-in program defaults.
struct ConfigValues {
  // Ears & weak hits (from job "name" / "name-2")
  int ear1_limit_x100 = 75;     // 0.30 .. 0.98 (normal 0.75)
  int ear2_limit_x100 = 93;     // 0.30 .. 0.99 (normal 0.93)
  int weak_limit_x100 = 50;     // 0.15 .. 0.95 (normal 0.50)
  int weak_gap_s = 8;           // 2 .. 60
  int weak_per_hour = 20;       // 0 .. 60
  int weak_drop_db = 12;        // 4 .. 30
  int weak_last_low_ms = 450;   // 150 .. 1000
  int weak_end_ms = 600;        // 250 .. 1500
  // Waiting times
  int name_long_ms = 620;       // 250 .. 1500
  int join_ms = 1400;           // 400 .. 4000
  int split_ms = 900;           // 300 .. 3000
  int most_ms = 10500;          // 3000 .. 20000
  int song_ms = 3200;           // 1000 .. 8000
  int last_quiet_ms = 520;      // 200 .. 1500
  int patience_ms = 1600;       // 800 .. 6000
  int patience_began_ms = 3200; // 1200 .. 8000
  int patience_max_ms = 6000;   // 3000 .. 15000
  int music_listen_ms = 2600;   // 1000 .. 6000
};

struct ConfigSpec {
  const char *key;
  bool is_float;      // stored as x100 integer; canonicalized with 2 decimals
  int min_v, def_v, max_v;
  int ConfigValues::*field;
};

static const ConfigSpec CONFIG_TABLE[] = {
    {"ear1_limit",        true,   30,    75,    98, &ConfigValues::ear1_limit_x100},
    {"ear2_limit",        true,   30,    93,    99, &ConfigValues::ear2_limit_x100},
    {"weak_limit",        true,   15,    50,    95, &ConfigValues::weak_limit_x100},
    {"weak_gap_s",        false,   2,     8,    60, &ConfigValues::weak_gap_s},
    {"weak_per_hour",     false,   0,    20,    60, &ConfigValues::weak_per_hour},
    {"weak_drop_db",      false,   4,    12,    30, &ConfigValues::weak_drop_db},
    {"weak_last_low_ms",  false, 150,   450,  1000, &ConfigValues::weak_last_low_ms},
    {"weak_end_ms",       false, 250,   600,  1500, &ConfigValues::weak_end_ms},
    {"name_long_ms",      false, 250,   620,  1500, &ConfigValues::name_long_ms},
    {"join_ms",           false, 400,  1400,  4000, &ConfigValues::join_ms},
    {"split_ms",          false, 300,   900,  3000, &ConfigValues::split_ms},
    {"most_ms",           false,3000, 10500, 20000, &ConfigValues::most_ms},
    {"song_ms",           false,1000,  3200,  8000, &ConfigValues::song_ms},
    {"last_quiet_ms",     false, 200,   520,  1500, &ConfigValues::last_quiet_ms},
    {"patience_ms",       false, 800,  1600,  6000, &ConfigValues::patience_ms},
    {"patience_began_ms", false,1200,  3200,  8000, &ConfigValues::patience_began_ms},
    {"patience_max_ms",   false,3000,  6000, 15000, &ConfigValues::patience_max_ms},
    {"music_listen_ms",   false,1000,  2600,  6000, &ConfigValues::music_listen_ms},
};

inline const ConfigSpec *find_config_spec(const std::string &key) {
  for (const auto &s : CONFIG_TABLE) if (key == s.key) return &s;
  return nullptr;
}

inline std::string cfg_low(std::string s) { for (auto &c : s) c = tolower((unsigned char) c); return s; }

inline bool cfg_is_hex64(const std::string &s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!isxdigit((unsigned char) c)) return false;
  return true;
}

inline bool cfg_parse_int_strict(const Json &v, int64_t &out) {
  if (!v || v.is_text() || v.is_object() || v.is_list()) return false;
  std::string raw = v.raw();
  if (raw.empty()) return false;
  char *end = nullptr;
  const long long val = strtoll(raw.c_str(), &end, 10);
  if (end != raw.c_str() + raw.size()) return false;
  out = (int64_t) val;
  return true;
}

inline bool cfg_parse_double_strict(const Json &v, double &out) {
  if (!v || v.is_text() || v.is_object() || v.is_list()) return false;
  std::string raw = v.raw();
  if (raw.empty()) return false;
  char *end = nullptr;
  const double val = strtod(raw.c_str(), &end);
  if (end != raw.c_str() + raw.size() || !std::isfinite(val)) return false;
  out = val;
  return true;
}

/// Iterates every top-level key/value pair inside a JSON object. Returns false on syntax error.
template<typename F> inline bool json_each_kv(const Json &obj, F &&cb) {
  if (!obj.is_object()) return false;
  const char *q = obj.p + 1, *e = obj.e;
  auto sp = [&] { while (q < e && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) q++; };
  auto str_end = [&](const char *s) -> const char * {
    for (s++; s < e;) {
      const char *z = (const char *) memchr(s, '"', e - s);
      if (!z) return nullptr;
      int bs = 0; for (const char *k = z - 1; k >= s && *k == '\\'; k--) bs++;
      s = z + 1;
      if (!(bs & 1)) return s;
    }
    return nullptr;
  };
  auto val_end = [&](const char *s) -> const char * {
    if (s >= e) return nullptr;
    if (*s == '"') return str_end(s);
    if (*s == '{' || *s == '[') {
      int d = 0;
      while (s < e) {
        if (*s == '"') { s = str_end(s); if (!s) return nullptr; continue; }
        if (*s == '{' || *s == '[') d++;
        else if (*s == '}' || *s == ']') { if (--d == 0) return s + 1; }
        s++;
      }
      return nullptr;
    }
    while (s < e && *s != ',' && *s != '}' && *s != ']' && *s != ' ' && *s != '\n' && *s != '\r' && *s != '\t') s++;
    return s;
  };
  sp();
  if (q < e && *q == '}') return true;
  for (;;) {
    sp();
    if (q >= e || *q != '"') return false;
    const char *ks = q, *ke = str_end(q);
    if (!ke) return false;
    const std::string key = Json(ks, ke).text();
    q = ke; sp();
    if (q >= e || *q != ':') return false;
    q++; sp();
    const char *vs = q, *ve = val_end(q);
    if (!ve || ve == vs) return false;
    if (!cb(key, Json(vs, ve))) return false;
    q = ve; sp();
    if (q >= e) return false;
    if (*q == '}') return true;
    if (*q != ',') return false;
    q++;
  }
}

struct ParsedConfig {
  uint32_t version = 0;
  uint32_t at = 0;
  BigText note;
  ConfigValues vals;
  bool has_rules = false;
  BigText rules;
  BigText raw_json;   // compact canonical JSON saved in flash
};

/// Canonical HMAC string:
///   "config|" + version + "\n"
///   for each key sorted ASCII:
///     if "rules": "rules:" + byte_len + "=" + raw_utf8_rules + "\n"
///     else if float: key + "=%.2f\n"
///     else: key + "=%d\n"
inline bool parse_and_check_config(const char *json_p, const char *json_e, const std::string &hmac_key,
                                   uint32_t current_version, bool require_higher_ver,
                                   bool verify_sig, ParsedConfig &out, std::string &why) {
  out = ParsedConfig{};
  why.clear();
  if (!json_p || json_p >= json_e) { why = "empty config"; return false; }
  const Json j(json_p, json_e);
  if (!j.is_object()) { why = "config is not an object"; return false; }

  int64_t ver64 = 0;
  if (!cfg_parse_int_strict(j["version"], ver64) || ver64 < 1 || ver64 > 1000000000LL) {
    why = "invalid version"; return false;
  }
  const uint32_t ver = (uint32_t) ver64;
  if (require_higher_ver && ver <= current_version) {
    why = "version " + std::to_string(ver) + " is not newer than " + std::to_string(current_version);
    return false;
  }

  const Json values = j["values"];
  if (!values.is_object()) { why = "missing values object"; return false; }

  std::string sig;
  if (verify_sig) {
    const Json sj = j["sig"];
    if (!sj.is_text()) { why = "missing signature"; return false; }
    sig = cfg_low(sj.text());
    if (!cfg_is_hex64(sig)) { why = "malformed signature"; return false; }
    if (hmac_key.size() != 64) { why = "no link key"; return false; }
  }

  ConfigValues vals;
  bool has_rules = false;
  BigText rules;
  struct Entry { std::string key; std::string canon; std::string json_val; };
  std::vector<Entry> entries;
  bool bad = false;
  std::string err;

  const bool ok_iter = json_each_kv(values, [&](const std::string &k, const Json &v) -> bool {
    for (const auto &e : entries) if (e.key == k) { err = "duplicate key: " + k; bad = true; return false; }
    if (k == "rules") {
      if (!v.is_text()) { err = "rules must be text"; bad = true; return false; }
      const std::string r = v.text();
      if (r.size() > CONFIG_MAX_RULES) { err = "rules too large (>16384 bytes)"; bad = true; return false; }
      has_rules = true;
      rules.assign(r.data(), r.size());
      entries.push_back({k, "rules:" + std::to_string(r.size()) + "=" + r, Json::quote(r)});
      return true;
    }
    const ConfigSpec *sp = find_config_spec(k);
    if (!sp) { err = "unknown setting: " + k; bad = true; return false; }
    if (sp->is_float) {
      double d = 0;
      if (!cfg_parse_double_strict(v, d)) { err = k + " must be a number"; bad = true; return false; }
      const int x100 = (int) lround(d * 100.0);
      if (x100 < sp->min_v || x100 > sp->max_v) {
        char b[96]; snprintf(b, sizeof(b), "%s %.2f outside %.2f..%.2f", k.c_str(), d, sp->min_v / 100.0, sp->max_v / 100.0);
        err = b; bad = true; return false;
      }
      vals.*(sp->field) = x100;
      char fbuf[24]; snprintf(fbuf, sizeof(fbuf), "%.2f", x100 / 100.0);
      entries.push_back({k, k + "=" + fbuf, fbuf});
    } else {
      int64_t iv = 0;
      if (!cfg_parse_int_strict(v, iv)) { err = k + " must be an integer"; bad = true; return false; }
      if (iv < sp->min_v || iv > sp->max_v) {
        char b[96]; snprintf(b, sizeof(b), "%s %lld outside %d..%d", k.c_str(), (long long) iv, sp->min_v, sp->max_v);
        err = b; bad = true; return false;
      }
      vals.*(sp->field) = (int) iv;
      const std::string ibuf = std::to_string((int) iv);
      entries.push_back({k, k + "=" + ibuf, ibuf});
    }
    return true;
  });

  if (!ok_iter || bad) { why = bad ? err : "bad values json"; return false; }
  if (vals.patience_max_ms < vals.patience_ms || vals.patience_max_ms < vals.patience_began_ms) {
    why = "patience_max_ms must be >= patience_ms and patience_began_ms";
    return false;
  }

  std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.key < b.key; });

  if (verify_sig) {
    BigText canon;
    const std::string head = "config|" + std::to_string(ver) + "\n";
    canon.append(head.data(), head.size());
    for (const auto &e : entries) { canon.append(e.canon.data(), e.canon.size()); canon.push_back('\n'); }
    // Compute HMAC directly via Sha256 without copying into fast RAM
    uint8_t kpad[64] = {}, ipad[64], opad[64], digest[32];
    memcpy(kpad, hmac_key.data(), 64);
    for (int i = 0; i < 64; i++) { ipad[i] = kpad[i] ^ 0x36; opad[i] = kpad[i] ^ 0x5c; }
    Sha256 h1; h1.add(ipad, 64); h1.add(canon.data(), canon.size()); h1.end(digest);
    Sha256 h2; h2.add(opad, 64); h2.add(digest, 32); h2.end(digest);
    std::string want; want.reserve(64);
    for (uint8_t b : digest) { want += "0123456789abcdef"[b >> 4]; want += "0123456789abcdef"[b & 15]; }
    if (!same_sign(sig, want)) { why = "wrong signature"; return false; }
  }

  uint32_t at = 0;
  if (Json aj = j["at"]) at = (uint32_t) aj.number(0);
  std::string note;
  if (Json nj = j["note"]; nj && nj.is_text()) note = Memory::cut(nj.text(), 120);

  out.version = ver;
  out.at = at;
  out.note.assign(note.data(), note.size());
  out.vals = vals;
  out.has_rules = has_rules;
  out.rules = std::move(rules);

  // Build compact canonical JSON for NVS persistence (lives in PSRAM)
  BigText saved;
  std::string h = "{\"version\":" + std::to_string(ver) + ",\"at\":" + std::to_string(at) + ",\"note\":" + Json::quote(note) + ",\"values\":{";
  saved.append(h.data(), h.size());
  for (size_t i = 0; i < entries.size(); i++) {
    if (i) saved.push_back(',');
    const std::string kv = Json::quote(entries[i].key) + ":";
    saved.append(kv.data(), kv.size());
    saved.append(entries[i].json_val.data(), entries[i].json_val.size());
  }
  saved.append("}}", 2);
  out.raw_json = std::move(saved);
  return true;
}

/// Runtime config store owned by Rowlet. Numeric reads are lock-free atomics (safe from sound task).
/// Rules override and flash blobs live in PSRAM to keep fast RAM tiny (< 250 bytes).
class Config {
 public:
  // Lock-free getters used by sound task & brain task
  int ear1_limit_x100() const { return ear1_limit_x100_.load(); }
  int ear2_limit_x100() const { return ear2_limit_x100_.load(); }
  int weak_limit_x100() const { return weak_limit_x100_.load(); }
  int weak_gap_ms() const { return weak_gap_s_.load() * 1000; }
  int weak_per_hour() const { return weak_per_hour_.load(); }
  float weak_drop_db() const { return (float) weak_drop_db_.load(); }
  int weak_last_low_ms() const { return weak_last_low_ms_.load(); }
  int weak_end_ms() const { return weak_end_ms_.load(); }
  uint32_t name_long_ms() const { return (uint32_t) name_long_ms_.load(); }
  uint32_t join_ms() const { return (uint32_t) join_ms_.load(); }
  uint32_t split_ms() const { return (uint32_t) split_ms_.load(); }
  uint32_t most_ms() const { return (uint32_t) most_ms_.load(); }
  uint32_t song_ms() const { return (uint32_t) song_ms_.load(); }
  uint32_t last_quiet_ms() const { return (uint32_t) last_quiet_ms_.load(); }
  uint32_t patience_ms() const { return (uint32_t) patience_ms_.load(); }
  uint32_t patience_began_ms() const { return (uint32_t) patience_began_ms_.load(); }
  uint32_t patience_max_ms() const { return (uint32_t) patience_max_ms_.load(); }
  uint32_t music_listen_ms() const { return (uint32_t) music_listen_ms_.load(); }

  /// Active voice model rules. Called on brain task only (same task that applies configs).
  const char *rules() const { return has_rules_ ? rules_.c_str() : RULES; }

  uint32_t version() const { return version_.load(); }
  uint32_t prev_version() const { return prev_version_.load(); }
  uint32_t blocked_version() const { return blocked_version_.load(); }
  uint32_t rolled_back_version() const { return rolled_back_ver_.load(); }
  bool in_trial() const { return trial_active_.load(); }

  void apply_values(const ConfigValues &v, bool has_rules, const BigText &rules) {
    ear1_limit_x100_ = v.ear1_limit_x100;
    ear2_limit_x100_ = v.ear2_limit_x100;
    weak_limit_x100_ = v.weak_limit_x100;
    weak_gap_s_ = v.weak_gap_s;
    weak_per_hour_ = v.weak_per_hour;
    weak_drop_db_ = v.weak_drop_db;
    weak_last_low_ms_ = v.weak_last_low_ms;
    weak_end_ms_ = v.weak_end_ms;
    name_long_ms_ = v.name_long_ms;
    join_ms_ = v.join_ms;
    split_ms_ = v.split_ms;
    most_ms_ = v.most_ms;
    song_ms_ = v.song_ms;
    last_quiet_ms_ = v.last_quiet_ms;
    patience_ms_ = v.patience_ms;
    patience_began_ms_ = v.patience_began_ms;
    patience_max_ms_ = v.patience_max_ms;
    music_listen_ms_ = v.music_listen_ms;
    has_rules_ = has_rules;
    if (has_rules) rules_ = rules;
    else rules_.clear();
  }

  /// Load persisted current/previous/meta blobs from flash (called once on setup).
  /// Returns non-empty rollback reason if a crash within 10 minutes caused an automatic rollback.
  std::string load(const std::string &cur_s, const std::string &prev_s, const std::string &meta_s,
                   bool crashed_boot, uint32_t now_s, uint32_t now_ms_val) {
    // Parse meta: good_ver|trial_ver|trial_at_s|blocked_ver|rolled_back_ver
    uint32_t trial_ver = 0, trial_at_s = 0, blocked = 0, rolled = 0;
    if (!meta_s.empty()) {
      unsigned gv = 0, tv = 0, ta = 0, bl = 0, rb = 0;
      if (sscanf(meta_s.c_str(), "%u|%u|%u|%u|%u", &gv, &tv, &ta, &bl, &rb) >= 4) {
        trial_ver = tv; trial_at_s = ta; blocked = bl; rolled = rb;
      }
    }
    blocked_version_ = blocked;
    rolled_back_ver_ = rolled;

    ParsedConfig prev_p;
    std::string why;
    const bool has_prev = !prev_s.empty() && parse_and_check_config(prev_s.data(), prev_s.data() + prev_s.size(), "", 0, false, false, prev_p, why);
    if (has_prev) { prev_raw_ = prev_p.raw_json; prev_version_ = prev_p.version; }

    ParsedConfig cur_p;
    const bool has_cur = !cur_s.empty() && parse_and_check_config(cur_s.data(), cur_s.data() + cur_s.size(), "", 0, false, false, cur_p, why);
    if (has_cur) {
      cur_raw_ = cur_p.raw_json;
      version_ = cur_p.version;
      apply_values(cur_p.vals, cur_p.has_rules, cur_p.rules);
    } else {
      reset_to_normal_local_();
    }

    // Check crash rollback: if previous boot crashed while trial_ver was active within 10 minutes
    if (crashed_boot && trial_ver > 0 && version_ == trial_ver) {
      const bool within_window = !trial_at_s || !now_s || now_s < 1600000000 || (now_s >= trial_at_s && (now_s - trial_at_s) <= CONFIG_TRIAL_S);
      if (within_window) {
        const std::string msg = rollback("crashed within 10 minutes");
        return msg;
      }
    }
    // If still in trial after a clean restart, keep trial running until 10 min uptime
    if (trial_ver > 0 && version_ == trial_ver) {
      trial_active_ = true;
      trial_at_s_ = trial_at_s;
      trial_boot_ms_ = now_ms_val | 1;
    }
    return "";
  }

  /// Stage and apply a newly validated config (called between talks, never mid-talk).
  void adopt(const ParsedConfig &next, uint32_t now_s, uint32_t now_ms_val) {
    prev_raw_ = cur_raw_;
    prev_version_ = version_.load();
    cur_raw_ = next.raw_json;
    version_ = next.version;
    apply_values(next.vals, next.has_rules, next.rules);
    trial_active_ = true;
    trial_at_s_ = now_s;
    trial_boot_ms_ = now_ms_val | 1;
    bad_talks_ = 0;
    last_error_.clear();
  }

  /// Roll back to previous config (or built-in normal v0). Returns note message.
  std::string rollback(const char *reason) {
    const uint32_t bad_ver = version_.load();
    if (bad_ver > blocked_version_.load()) blocked_version_ = bad_ver;
    rolled_back_ver_ = bad_ver;
    trial_active_ = false;
    trial_at_s_ = 0;
    trial_boot_ms_ = 0;
    bad_talks_ = 0;
    std::string why;
    ParsedConfig prev_p;
    if (!prev_raw_.empty() && parse_and_check_config(prev_raw_.data(), prev_raw_.data() + prev_raw_.size(), "", 0, false, false, prev_p, why) && prev_p.version != bad_ver) {
      cur_raw_ = prev_p.raw_json;
      version_ = prev_p.version;
      apply_values(prev_p.vals, prev_p.has_rules, prev_p.rules);
      prev_raw_.clear();
      prev_version_ = 0;
    } else {
      reset_to_normal_local_();
      prev_raw_.clear();
      prev_version_ = 0;
    }
    const std::string msg = "config v" + std::to_string(bad_ver) + " rolled back to v" + std::to_string(version_.load()) + ": " + reason;
    last_error_.assign(msg.data(), std::min<size_t>(msg.size(), 180));
    return msg;
  }

  /// Explicit command `config normal`: returns to built-in values, blocks re-applying `seen_ver` until a higher one arrives.
  void reset_normal(uint32_t seen_ver) {
    prev_raw_ = cur_raw_;
    prev_version_ = version_.load();
    const uint32_t blk = std::max(blocked_version_.load(), std::max(version_.load(), seen_ver));
    blocked_version_ = blk;
    reset_to_normal_local_();
    trial_active_ = false;
    trial_at_s_ = 0;
    trial_boot_ms_ = 0;
    bad_talks_ = 0;
    last_error_.clear();
  }

  /// Called once per minute/loop tick. Returns true if the 10-minute trial just graduated (meta needs save).
  bool tick(uint32_t now_ms_val) {
    if (!trial_active_.load()) return false;
    if (now_ms_val - trial_boot_ms_ >= CONFIG_TRIAL_MS) {
      trial_active_ = false;
      trial_at_s_ = 0;
      bad_talks_ = 0;
      return true;
    }
    return false;
  }

  /// Record outcome of a non-weak online talk. Returns non-empty rollback message if 3 failed in a row.
  std::string note_talk_result(bool ok) {
    if (version_.load() == 0) { bad_talks_ = 0; return ""; }
    if (ok) { bad_talks_ = 0; return ""; }
    if (++bad_talks_ >= 3) return rollback("3 talks failed in a row");
    return "";
  }

  void set_last_error(const std::string &s) {
    const std::string c = Memory::cut(s, 180);
    last_error_.assign(c.data(), c.size());
  }

  std::string pack_cur() const { return std::string(cur_raw_.data(), cur_raw_.size()); }
  std::string pack_prev() const { return std::string(prev_raw_.data(), prev_raw_.size()); }
  std::string pack_meta() const {
    char b[96];
    snprintf(b, sizeof(b), "%u|%u|%u|%u|%u",
             (unsigned) version_.load(),
             (unsigned) (trial_active_.load() ? version_.load() : 0u),
             (unsigned) trial_at_s_,
             (unsigned) blocked_version_.load(),
             (unsigned) rolled_back_ver_.load());
    return b;
  }

  std::string status_json() const {
    std::string err(last_error_.data(), last_error_.size());
    char b[240];
    snprintf(b, sizeof(b),
             "{\"version\":%u,\"normal\":%s,\"trial\":%s,\"bad_talks\":%u,\"rolled_back\":%u,\"ear1\":%.2f,\"ear2\":%.2f,\"weak\":%.2f,\"weak_per_hour\":%d,\"weak_gap_s\":%d,\"last_error\":",
             (unsigned) version_.load(),
             version_.load() == 0 ? "true" : "false",
             trial_active_.load() ? "true" : "false",
             (unsigned) bad_talks_,
             (unsigned) rolled_back_ver_.load(),
             ear1_limit_x100_.load() / 100.0,
             ear2_limit_x100_.load() / 100.0,
             weak_limit_x100_.load() / 100.0,
             weak_per_hour_.load(),
             weak_gap_s_.load());
    return std::string(b) + Json::quote(err) + "}";
  }

 protected:
  void reset_to_normal_local_() {
    version_ = 0;
    cur_raw_.clear();
    ConfigValues def;
    BigText empty;
    apply_values(def, false, empty);
  }

  std::atomic<int> ear1_limit_x100_{75}, ear2_limit_x100_{93}, weak_limit_x100_{50};
  std::atomic<int> weak_gap_s_{8}, weak_per_hour_{20}, weak_drop_db_{12}, weak_last_low_ms_{450}, weak_end_ms_{600};
  std::atomic<int> name_long_ms_{620}, join_ms_{1400}, split_ms_{900}, most_ms_{10500}, song_ms_{3200}, last_quiet_ms_{520};
  std::atomic<int> patience_ms_{1600}, patience_began_ms_{3200}, patience_max_ms_{6000}, music_listen_ms_{2600};
  std::atomic<uint32_t> version_{0}, prev_version_{0}, blocked_version_{0}, rolled_back_ver_{0};
  std::atomic<bool> trial_active_{false};
  uint32_t trial_at_s_ = 0, trial_boot_ms_ = 0, bad_talks_ = 0;
  bool has_rules_ = false;
  BigText rules_, cur_raw_, prev_raw_, last_error_;
};

}  // namespace rowlet
