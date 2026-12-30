#include "phone.h"
#include "json.h"
#include "sign.h"
#include <esp_http_server.h>
#pragma GCC diagnostic ignored "-Wmisleading-indentation"

namespace rowlet {

static std::string low_(std::string s) { for (auto &c : s) c = tolower((unsigned char) c); return s; }

// ---------------------------------------------------------------------------------------------------- the line
int Rest::call(const char *way, const std::string &host, const std::string &path, const std::string &body, Block &answer, int wait_ms) {
  answer.clear(); const std::string q = std::string(way) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: rowlet\r\nAccept: application/json\r\nConnection: keep-alive\r\n" + (body.empty() ? "" : "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n") + "\r\n";
  for (int go = 0; go < 2; go++) {
    const bool old = is_open() && host_ == host; if (!old && !open(host.c_str())) return 0; in_.clear(); at_ = 0;
    if (!send(q.data(), q.size()) || (!body.empty() && !send(body.data(), body.size()))) { close(); if (old) continue; return 0; }      // the other side had closed the old line
    const uint32_t t = now_ms(); size_t head = 0, len = SIZE_MAX; int got = 0; bool parts = false, over = false, lost = false;
    for (;;) {
      if (now_ms() - t > (uint32_t) wait_ms) { why = "took too long"; close(); return 0; } const int r = more(100);
      if (!head && in_.n) if (const char *z = strstr(in_.p, "\r\n\r\n")) { head = z + 4 - in_.p; got = atoi(in_.p + 9); const std::string h = low_(std::string(in_.p, head)); parts = h.find("transfer-encoding: chunked") != std::string::npos; over = h.find("connection: close") != std::string::npos; const size_t l = h.find("content-length: "); if (l != std::string::npos) len = strtoul(h.c_str() + l + 16, nullptr, 10); else if (got == 204 || got == 304) len = 0; }
      if (head && (in_.n - head >= len || (parts && in_.n >= head + 5 && !memcmp(in_.p + in_.n - 5, "0\r\n\r\n", 5)))) break; if (r < 0) { lost = !head; break; } if (in_.n > 120000) break;
    }
    if (lost && old) { close(); continue; } if (!head) { close(); return 0; }
    if (!parts) answer.add(in_.p + head, std::min(in_.n - head, len)); else for (size_t i = head; i < in_.n;) { char *z; const size_t k = strtoul(in_.p + i, &z, 16); while (z < in_.p + in_.n && *z != '\n') z++; i = z + 1 - in_.p; if (!k || i >= in_.n) break; answer.add(in_.p + i, std::min(k, in_.n - i)); i += k + 2; }
    in_.clear(); at_ = 0; if (over || !is_open()) close(); return got;
  }
  return 0;
}

int Rest::listen(const std::string &host, const std::string &path, std::string &moved) {
  moved.clear(); text_.clear(); size_.clear(); left_ = 0; parts_ = false; head_ = true; if (!open(host.c_str())) return 0;
  const std::string q = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: rowlet\r\nAccept: text/event-stream\r\nCache-Control: no-cache\r\n\r\n"; if (!send(q.data(), q.size())) { close(); return 0; }
  const uint32_t t = now_ms(); const char *z = nullptr; while (!(in_.n && (z = strstr(in_.p, "\r\n\r\n")))) { if (now_ms() - t > 10000) { why = "no answer"; close(); return 0; } if (more(200) < 0 && !in_.n) { close(); return 0; } }
  const std::string h(in_.p, z + 2 - in_.p), l = low_(h); const int got = atoi(h.c_str() + 9); parts_ = l.find("transfer-encoding: chunked") != std::string::npos; at_ = z + 4 - in_.p;
  if (got >= 300 && got < 400) { const size_t i = l.find("\r\nlocation: https://"); if (i != std::string::npos) { const size_t a = i + 20, b = h.find_first_of("/:\r?", a); moved = h.substr(a, b - a); } } if (got != 200) close(); return got;
}
/// what has arrived goes into text_, without the numbers that stand between the pieces. false: the answer is over
bool Rest::take_() {
  const char *p = in_.p + at_, *e = in_.p + in_.n; bool good = true;
  if (!parts_) { text_.append(p, e - p); p = e; }
  while (p < e) {
    if (head_) { const char c = *p++; if (c == '\n') { if (size_.empty()) continue; left_ = strtoul(size_.c_str(), nullptr, 16); size_.clear(); head_ = false; if (!left_) { good = false; break; } } else if (c != '\r' && size_.size() < 12) size_ += c; continue; }
    const size_t k = std::min<size_t>(left_, e - p); text_.append(p, k); p += k; left_ -= k; if (!left_) head_ = true;
  }
  at_ = in_.n; return good;
}
int Rest::row(std::string &s, int wait_ms) {
  for (;;) {
    const size_t i = text_.find('\n'); if (i != std::string::npos) { s.assign(text_, 0, i); if (!s.empty() && s.back() == '\r') s.pop_back(); text_.erase(0, i + 1); return 1; }
    if (text_.size() > 60000) { fail("too much at once"); return -1; } if (in_.n > at_) { if (!take_()) { close(); return -1; } continue; }
    const int r = more(wait_ms); if (r < 0) return -1; if (!r) return 0; wait_ms = 0;
  }
}

// ---------------------------------------------------------------------------------------------------- what is kept
void PhoneLink::load(const std::string &s) {
  std::string v[7]; int k = 0; for (char c : s) if (c == '\t') { if (++k > 6) break; } else v[k] += c; std::lock_guard<std::mutex> l(m_); api_ = v[0]; host_ = v[1]; pass_ = v[2]; uid_ = v[3]; key_ = v[4]; phone_ = v[5]; if (!v[6].empty()) home_ = v[6];
}
std::string PhoneLink::pack() const { std::lock_guard<std::mutex> l(m_); return api_ + "\t" + host_ + "\t" + pass_ + "\t" + uid_ + "\t" + key_ + "\t" + phone_ + "\t" + home_; }
std::string PhoneLink::status() const {
  std::lock_guard<std::mutex> l(m_); return std::string("{\"known\":") + (host_.empty() || pass_.empty() ? "false" : "true") + ",\"paired\":" + (phone_.empty() ? "false" : "true") + ",\"linked\":" + (linked_ ? "true" : "false") + ",\"door\":" + (door() ? "true" : "false") + ",\"open\":" + (here() ? "true" : "false") + ",\"notes_queued\":" + std::to_string(notes_queued()) + "}";
}

// ---------------------------------------------------------------------------------------------------- Part 2: cloud notes
bool PhoneLink::valid_note_kind(const char *kind) {
  if (!kind) return false;
  static const char *const K[] = {"ear", "heard", "said", "action", "timer", "mac", "error", "start"};
  for (const char *w : K) if (!strcmp(kind, w)) return true;
  return false;
}

std::string PhoneLink::cut_note(const std::string &s, size_t max_bytes) {
  std::string clean;
  clean.reserve(std::min(s.size(), max_bytes));
  for (size_t i = 0; i < s.size() && clean.size() < max_bytes; i++) {
    const unsigned char c = (unsigned char) s[i];
    clean += (c < 32 && c != '\n') ? ' ' : (c == '\n' ? ' ' : (char) c);
  }
  if (s.size() <= max_bytes) return clean;
  size_t k = max_bytes >= 3 ? max_bytes - 3 : 0;
  while (k > 0 && ((unsigned char) clean[k] & 0xC0) == 0x80) k--;
  clean.resize(k);
  if (max_bytes >= 3) clean += "...";
  return clean;
}

static void replace_all_(std::string &s, const std::string &needle, const char *repl) {
  if (needle.size() < 8) return;
  size_t pos = 0;
  while ((pos = s.find(needle, pos)) != std::string::npos) {
    s.replace(pos, needle.size(), repl);
    pos += strlen(repl);
  }
}

std::string PhoneLink::scrub_note(std::string s, const std::string &extra_secret) {
  if (!extra_secret.empty()) replace_all_(s, extra_secret, "[key]");
  // Redact Google API keys (AIza...)
  for (size_t p = 0; (p = s.find("AIza", p)) != std::string::npos;) {
    size_t e = p + 4;
    while (e < s.size() && (isalnum((unsigned char) s[e]) || s[e] == '_' || s[e] == '-')) e++;
    if (e - p >= 12) { s.replace(p, e - p, "[key]"); p += 5; } else p += 4;
  }
  // Redact URL/query parameters holding secrets
  static const char *const PARAMS[] = {"auth=", "key=", "token=", "refresh_token=", "apiKey=", "hmacKey=", "sig="};
  for (const char *par : PARAMS) {
    const size_t pl = strlen(par);
    for (size_t p = 0; (p = s.find(par, p)) != std::string::npos;) {
      size_t vs = p + pl, e = vs;
      while (e < s.size() && s[e] != '&' && s[e] != ' ' && s[e] != '"' && s[e] != '\'' && s[e] != '}' && s[e] != ',' && s[e] != '\n') e++;
      if (e - vs >= 8) { s.replace(vs, e - vs, "[redacted]"); p = vs + 10; } else p = e;
    }
  }
  return s;
}

std::string PhoneLink::scrub_with_secrets_(const std::string &in, const std::string &k, const std::string &p, const std::string &a, const std::string &tok) const {
  std::string s = scrub_note(in);
  replace_all_(s, k, "[key]");
  replace_all_(s, p, "[token]");
  replace_all_(s, a, "[key]");
  if (tok.size() >= 16) replace_all_(s, tok.substr(0, 16), "[token]");
  return cut_note(s, 200);
}

void PhoneLink::set_secret_hint(const std::string &gemini_key) {
  std::lock_guard<std::mutex> l(notes_m_);
  memset(secret_hint_, 0, sizeof(secret_hint_));
  if (gemini_key.size() >= 8) {
    const size_t n = std::min<size_t>(16, gemini_key.size());
    memcpy(secret_hint_, gemini_key.data(), n);
  }
}

void PhoneLink::add_note(const char *kind, const std::string &text, int ms) {
  const char *k = valid_note_kind(kind) ? kind : "error";
  std::string hint;
  { std::lock_guard<std::mutex> l(notes_m_); hint = secret_hint_; }
  const std::string clean = cut_note(scrub_note(text, hint), 200);
  if (clean.empty()) return;
  CloudNote e;
  e.boot_ms = now_ms();
  const uint32_t s = clock ? clock() : 0;
  e.at = s > 1600000000 ? s : 0;
  strncpy(e.kind, k, sizeof(e.kind) - 1);
  e.ms = ms >= 0 ? ms : -1;
  e.text.assign(clean.data(), clean.size());
  std::lock_guard<std::mutex> l(notes_m_);
  while (notes_q_.size() >= NOTES_BUF_MAX) notes_q_.pop_front();
  notes_q_.push_back(std::move(e));
}

size_t PhoneLink::notes_queued() const {
  std::lock_guard<std::mutex> l(notes_m_);
  return notes_q_.size();
}

void PhoneLink::notes_collect_batch_(std::vector<std::pair<std::string, std::string>> &entries,
                                     std::vector<CloudNote> &rollback_items,
                                     std::vector<SentNote> &sent_items, uint32_t now_s) {
  std::string k, p, a, tok;
  { std::lock_guard<std::mutex> l(m_); k = key_; p = pass_; a = api_; tok = token_; }
  std::lock_guard<std::mutex> l(notes_m_);
  while (!notes_times_.empty() && now_s > notes_times_.front() && now_s - notes_times_.front() >= NOTES_KEEP_S) notes_times_.pop_front();
  const uint32_t ms_now = now_ms();
  while (!notes_q_.empty() && entries.size() < 30) {
    CloudNote e = std::move(notes_q_.front());
    notes_q_.pop_front();
    if (notes_times_.size() >= NOTES_PER_HOUR) continue;   // hard cap: <= 300 notes/hour
    uint32_t at = e.at;
    if (!at) {
      const uint32_t age_s = (ms_now - e.boot_ms) / 1000;
      at = now_s > age_s ? now_s - age_s : now_s;
    }
    const std::string raw(e.text.data(), e.text.size());
    const std::string safe = scrub_with_secrets_(raw, k, p, a, tok);
    const std::string id = "n" + std::to_string(at) + "_" + std::to_string(notes_seq_++);
    std::string j = "{\"at\":" + std::to_string(at) + ",\"kind\":" + Json::quote(e.kind) + ",\"text\":" + Json::quote(safe);
    if (e.ms >= 0) j += ",\"ms\":" + std::to_string((int) e.ms);
    j += "}";
    entries.push_back({id, std::move(j)});
    rollback_items.push_back(std::move(e));
    SentNote sn; sn.at = at; sn.id.assign(id.data(), id.size());
    sent_items.push_back(std::move(sn));
    notes_times_.push_back(now_s);
  }
}

void PhoneLink::notes_restore_batch_(const std::vector<CloudNote> &rollback_items) {
  std::lock_guard<std::mutex> l(notes_m_);
  for (auto it = rollback_items.rbegin(); it != rollback_items.rend(); ++it) {
    if (notes_q_.size() < NOTES_BUF_MAX) notes_q_.push_front(*it);
    if (!notes_times_.empty()) notes_times_.pop_back();
  }
}

void PhoneLink::notes_record_sent_(const std::vector<SentNote> &sent_items) {
  std::lock_guard<std::mutex> l(notes_m_);
  for (const auto &sn : sent_items) {
    notes_sent_.push_back(sn);
    while (notes_sent_.size() > 400) notes_sent_.pop_front();
  }
}

void PhoneLink::notes_drain_dels_(std::vector<BigText> &dels, size_t max_n) {
  std::lock_guard<std::mutex> l(notes_m_);
  while (!notes_del_.empty() && dels.size() < max_n) {
    dels.push_back(std::move(notes_del_.front()));
    notes_del_.pop_front();
  }
}

void PhoneLink::notes_restore_dels_(const std::vector<BigText> &dels) {
  std::lock_guard<std::mutex> l(notes_m_);
  for (auto it = dels.rbegin(); it != dels.rend(); ++it) {
    if (notes_del_.size() < 400) notes_del_.push_front(*it);
  }
}

void PhoneLink::notes_clean_tick_(uint32_t t, uint32_t now_s) {
  if (now_s < 1600000000) return;
  if (notes_cleaned_ && t - notes_cleaned_ < NOTES_CLEAN_MS) return;
  notes_cleaned_ = t | 1;
  std::lock_guard<std::mutex> l(notes_m_);
  while (!notes_sent_.empty() && now_s > notes_sent_.front().at && now_s - notes_sent_.front().at > NOTES_KEEP_S) {
    if (notes_del_.size() < 400) notes_del_.push_back(notes_sent_.front().id);
    notes_sent_.pop_front();
  }
}

void PhoneLink::refused_(const Block &b, bool update) {
  const bool rules = b.p && std::string(b.p, std::min<size_t>(b.n, 300)).find("ermission denied") != std::string::npos;
  if (rules && update) { upd_wait_ = (now_ms() + 900000) | 1; if (!upd_told_) { upd_told_ = true; if (note) note("the database does not know updates yet, its rules are older. Everything else works"); } return; }
  if (rules) { cloud_wait_ = (now_ms() + 900000) | 1; if (!cloud_told_) { cloud_told_ = true; if (note) note("the database does not know notes and settings yet, its rules are older. Everything else works"); } return; }
  std::lock_guard<std::mutex> l(m_); token_.clear();
}

void PhoneLink::notes_clean_boot_(const std::string &host, const std::string &home, const std::string &token, uint32_t now_s) {
  if (notes_boot_cleaned_ || now_s < 1600000000) return;
  Block b;
  const int n = line_.call("GET", host, "/devices/" + home + "/notes.json?shallow=true&auth=" + token, "", b, 8000);
  if (n != 200) { if (n == 401) refused_(b); return; }
  notes_boot_cleaned_ = true;
  if (!b.p || b.n == 0) return;
  const Json j(b.p, b.p + b.n);
  if (!j.is_object()) return;
  std::vector<BigText> stale;
  json_each_kv(j, [&](const std::string &key, const Json &) -> bool {
    if (key.size() > 3 && key[0] == 'n' && isdigit((unsigned char) key[1])) {
      char *end = nullptr;
      const unsigned long at = strtoul(key.c_str() + 1, &end, 10);
      if (end && *end == '_' && at > 0 && now_s > at && now_s - (uint32_t) at > NOTES_KEEP_S) {
        BigText id; id.assign(key.data(), key.size());
        stale.push_back(std::move(id));
      }
    }
    return true;
  });
  if (!stale.empty()) {
    std::lock_guard<std::mutex> l(notes_m_);
    for (auto &id : stale) if (notes_del_.size() < 400) notes_del_.push_back(std::move(id));
  }
}

// ---------------------------------------------------------------------------------------------------- Part 1: cloud settings
void PhoneLink::set_config_state(uint32_t active_ver, uint32_t blocked_ver) {
  cfg_ver_ = active_ver;
  cfg_blocked_ = blocked_ver;
  if (active_ver > cfg_seen_ver_.load()) cfg_seen_ver_ = active_ver;
  if (blocked_ver > cfg_seen_ver_.load()) cfg_seen_ver_ = blocked_ver;
}

bool PhoneLink::take_pending_config(ParsedConfig &out) {
  std::lock_guard<std::mutex> l(cfg_m_);
  if (!has_pending_cfg_ || !pending_cfg_) return false;
  out = std::move(*pending_cfg_);
  pending_cfg_.reset();
  has_pending_cfg_ = false;
  return true;
}

bool PhoneLink::test_stage_config(const std::string &raw_json, std::string &why) {
  std::string key;
  { std::lock_guard<std::mutex> l(m_); key = key_; }
  auto p = std::make_unique<ParsedConfig>();
  const uint32_t min_ver = std::max(cfg_ver_.load(), cfg_blocked_.load());
  if (!parse_and_check_config(raw_json.data(), raw_json.data() + raw_json.size(), key, min_ver, true, true, *p, why)) {
    add_note("error", "config rejected: " + why);
    return false;
  }
  if (p->version > cfg_seen_ver_.load()) cfg_seen_ver_ = p->version;
  std::lock_guard<std::mutex> l(cfg_m_);
  pending_cfg_ = std::move(p);
  has_pending_cfg_ = true;
  return true;
}

void PhoneLink::config_check_(uint32_t t) {
  const bool forced = cfg_check_now_.exchange(false);
  if (!forced && cfg_checked_ && t - cfg_checked_ < CFG_CHECK_MS) return;
  if ((busy && busy()) || (!forced && cloud_off_())) return;
  const uint32_t now_s = clock ? clock() : 0;
  if (now_s < 1600000000) return;
  cfg_checked_ = t | 1;

  std::string token, host, home, key;
  { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; key = key_; }
  if (token.empty() || host.empty()) return;

  Block bv;
  const int nv = line_.call("GET", host, "/devices/" + home + "/config/version.json?auth=" + token, "", bv, 6000);
  if (nv != 200) { if (nv == 401) refused_(bv); return; }
  std::string vs = bv.p ? std::string(bv.p, bv.n) : "";
  while (!vs.empty() && (unsigned char) vs.back() <= ' ') vs.pop_back();
  while (!vs.empty() && (unsigned char) vs.front() <= ' ') vs.erase(vs.begin());
  if (vs.empty() || vs == "null") return;
  char *end = nullptr;
  const unsigned long ver_ul = strtoul(vs.c_str(), &end, 10);
  if (!end || *end != '\0' || ver_ul == 0 || ver_ul > 1000000000UL) return;
  const uint32_t ver = (uint32_t) ver_ul;
  if (ver > cfg_seen_ver_.load()) cfg_seen_ver_ = ver;

  const uint32_t min_ver = std::max(cfg_ver_.load(), cfg_blocked_.load());
  if (ver <= min_ver) return;
  if (!forced && ver == cfg_bad_ver_) return;

  Block bc;
  const int nc = line_.call("GET", host, "/devices/" + home + "/config.json?auth=" + token, "", bc, 10000);
  if (nc != 200) { if (nc == 401) refused_(bc); return; }
  auto parsed = std::make_unique<ParsedConfig>();
  std::string why;
  if (!parse_and_check_config(bc.p, bc.p + bc.n, key, min_ver, true, true, *parsed, why)) {
    cfg_bad_ver_ = ver;
    add_note("error", "config v" + std::to_string(ver) + " rejected: " + why);
    if (note) note("config v" + std::to_string(ver) + " rejected: " + why);
    return;
  }
  cfg_bad_ver_ = 0;
  {
    std::lock_guard<std::mutex> l(cfg_m_);
    pending_cfg_ = std::move(parsed);
    has_pending_cfg_ = true;
  }
}

// ---------------------------------------------------------------------------------------------------- Part 3: firmware updates
std::string PhoneLink::init_updater(const std::string &saved_meta, bool ota_pending_verify, uint32_t now_ms_val) {
  std::lock_guard<std::mutex> l(upd_m_);
  auto &u = upd_();
  const std::string msg = u.updater.load_meta(saved_meta, ota_pending_verify, now_ms_val);
  if (!msg.empty()) { u.last_err = msg; u.state = "error"; }
  return msg;
}

std::string PhoneLink::pack_update_meta() const {
  std::lock_guard<std::mutex> l(upd_m_);
  return upd_().updater.pack_meta();
}

void PhoneLink::set_update_pubkey(const uint8_t k[32]) {
  std::lock_guard<std::mutex> l(upd_m_);
  upd_().updater.set_pubkey(k);
}

void PhoneLink::set_running_version(uint32_t v) {
  std::lock_guard<std::mutex> l(upd_m_);
  upd_().updater.running_version = v;
}

int PhoneLink::tick_update_health(uint32_t now_ms_val, const UpdateHealth &h) {
  int res;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    FlashOps *fp = (flash && (flash->mark_valid || flash->rollback_and_reboot)) ? flash.get() : nullptr;
    res = upd_().updater.check_boot_health(now_ms_val, h, fp);
  }
  if (res == 1) {
    upd_del_pieces_ = true;
    state_push_now_ = true;
  }
  return res;
}

uint32_t PhoneLink::update_available_version() const {
  std::lock_guard<std::mutex> l(upd_m_);
  auto &u = upd_();
  return u.has_avail ? u.avail.version : 0;
}

std::string PhoneLink::update_available_note() const {
  std::lock_guard<std::mutex> l(upd_m_);
  auto &u = upd_();
  return u.has_avail ? u.avail.note : "";
}

void PhoneLink::mark_update_asked(uint32_t ver, uint32_t now_ms_val) {
  std::lock_guard<std::mutex> l(upd_m_);
  upd_().updater.mark_asked(ver, now_ms_val);
}

uint32_t PhoneLink::consume_update_asked(uint32_t now_ms_val) {
  std::lock_guard<std::mutex> l(upd_m_);
  return upd_().updater.consume_asked(now_ms_val);
}

std::string PhoneLink::update_status_json() const {
  std::lock_guard<std::mutex> l(upd_m_);
  auto &u = upd_();
  return std::string("{\"running\":") + std::to_string(u.updater.running_version) +
         ",\"available\":" + (u.has_avail ? "true" : "false") +
         ",\"version\":" + std::to_string(u.has_avail ? u.avail.version : 0) +
         ",\"note\":" + Json::quote(u.has_avail ? u.avail.note : "") +
         ",\"size\":" + std::to_string(u.has_avail ? u.avail.size : 0) +
         ",\"state\":" + Json::quote(u.state) +
         ",\"progress\":" + std::to_string(u.progress) +
         ",\"pieces_done\":" + std::to_string(u.pieces_done) +
         ",\"pieces_total\":" + std::to_string(u.has_avail ? u.avail.pieces : 0) +
         ",\"rollback_pending\":" + (u.updater.rollback_pending ? "true" : "false") +
         ",\"blocked\":" + std::to_string(u.updater.blocked_ver) +
         ",\"last_error\":" + Json::quote(u.last_err) + "}";
}

void PhoneLink::set_upd_err_(const std::string &why, bool log_note) {
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.state = "error";
    u.last_err = why;
    u.progress = 0;
  }
  state_push_now_ = true;
  if (log_note) {
    add_note("error", "update refused: " + why);
    if (note) note("update refused: " + why);
  }
}

bool PhoneLink::request_update_install(uint32_t version, std::string &why, bool in_talk) {
  if (!version) { why = "missing version number"; return false; }
  if (upd_busy_.load() || upd_req_ver_.load()) {
    why = "an update is already running";
    return false;
  }
  if (can_update && !can_update(why, in_talk)) {
    set_upd_err_(why, true);
    return false;
  }
  uint32_t running, blocked;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    running = u.updater.running_version;
    blocked = u.updater.blocked_ver;
  }
  if (version <= running) {
    why = "old or same version (have v" + std::to_string(running) + ")";
    set_upd_err_(why, true);
    return false;
  }
  if (blocked && version == blocked) {
    why = "v" + std::to_string(version) + " rolled back before";
    set_upd_err_(why, true);
    return false;
  }
  if (update_off_()) {
    why = "database rules are older than this program";
    set_upd_err_(why, true);
    return false;
  }
  upd_req_ver_ = version;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.state = "downloading";
    u.last_err.clear();
    u.progress = 0;
    u.pieces_done = 0;
  }
  state_push_now_ = true;
  why = "starting update to v" + std::to_string(version);
  return true;
}

void PhoneLink::update_delete_pieces_() {
  if (!upd_del_pieces_.load() || update_off_()) return;
  std::string token, host, home;
  { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; }
  if (token.empty() || host.empty()) return;
  Block b;
  const int n = line_.call("DELETE", host, "/devices/" + home + "/update/pieces.json?auth=" + token, "", b, 8000);
  if (n == 200 || n == 204) {
    upd_del_pieces_ = false;
    if (note) note("update pieces deleted from database");
  } else if (n == 401) {
    refused_(b, true);
    if (update_off_()) upd_del_pieces_ = false;
  }
}

void PhoneLink::update_check_(uint32_t t) {
  const bool forced = upd_check_now_.exchange(false);
  if (upd_busy_.load()) return;
  uint32_t checked;
  { std::lock_guard<std::mutex> l(upd_m_); checked = upd_().checked; }
  if (!forced && checked && t - checked < UPD_CHECK_MS) return;
  if ((busy && busy()) || (!forced && update_off_())) return;
  const uint32_t now_s = clock ? clock() : 0;
  if (now_s < 1600000000) return;
  { std::lock_guard<std::mutex> l(upd_m_); upd_().checked = t | 1; }

  std::string token, host, home;
  { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; }
  if (token.empty() || host.empty()) return;

  Block bm;
  const int nm = line_.call("GET", host, "/devices/" + home + "/update/meta.json?auth=" + token, "", bm, 8000);
  if (nm != 200) { if (nm == 401) refused_(bm, true); return; }
  std::string raw = bm.p ? std::string(bm.p, bm.n) : "";
  if (raw.empty() || raw == "null") {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_(); u.raw.clear();
    if (u.has_avail) { u.has_avail = false; u.avail = UpdateMeta{}; u.state = "idle"; state_push_now_ = true; }
    return;
  }

  UpdateMeta meta;
  std::string why;
  bool ok;
  uint32_t running, bad_ver;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    if (!forced && raw == u.raw) return;                                       // known already: working out the signature takes the chip a third of a second
    u.raw = raw;
    running = u.updater.running_version;
    bad_ver = u.bad_ver;
    ok = u.updater.parse_meta(raw.data(), raw.data() + raw.size(), u.updater.blocked_ver, meta, why);
  }
  if (!ok) {
    // Do not spam errors for already-installed version or same rejected version
    const Json j(raw.data(), raw.data() + raw.size());
    const uint32_t v = (uint32_t) j["version"].number(0);
    if (v && v > running && (forced || v != bad_ver)) {
      { std::lock_guard<std::mutex> l(upd_m_); upd_().bad_ver = v; }
      set_upd_err_("v" + std::to_string(v) + ": " + why, true);
    }
    std::lock_guard<std::mutex> l(upd_m_);
    upd_().has_avail = false;
    return;
  }
  bool changed = false;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.bad_ver = 0;
    if (!u.has_avail || u.avail.version != meta.version || u.avail.sha256 != meta.sha256) {
      u.avail = meta;
      u.has_avail = true;
      u.state = "available";
      u.last_err.clear();
      changed = true;
    }
  }
  if (changed) {
    state_push_now_ = true;
    add_note("action", "new version v" + std::to_string(meta.version) + " available: " + meta.note);
    if (note) note("new version v" + std::to_string(meta.version) + " available (waiting for owner)");
  }
}

/// is there enough of the fast memory? When a new line to the internet opens, it is low for a second: so it looks up to five seconds long
bool PhoneLink::room_for_update_() {
  if (!free_ram) return true;
  for (int i = 0; i < 20; i++) { if (free_ram() >= Updater::MIN_FREE_RAM) return true; vTaskDelay(pdMS_TO_TICKS(250)); }
  return false;
}

void PhoneLink::update_install_(uint32_t target_ver) {
  if (!target_ver) return;
  bool expected = false;
  if (!upd_busy_.compare_exchange_strong(expected, true)) {
    add_note("error", "update refused: an update is already running");
    return;
  }
  auto done_guard = [&]() { upd_busy_ = false; };

  std::string why;
  // the yes may have come by voice: then it first lets Rowlet finish its sentence
  for (const uint32_t t0 = now_ms(); busy && busy() && now_ms() - t0 < 60000;) vTaskDelay(pdMS_TO_TICKS(200));
  if (can_update && !can_update(why, false)) { set_upd_err_(why); done_guard(); return; }
  if (!online || !online()) { set_upd_err_("no internet"); done_guard(); return; }
  if (!room_for_update_()) { set_upd_err_("less than 80 kB free memory"); done_guard(); return; }
  if (update_off_()) { set_upd_err_("database rules are older than this program"); done_guard(); return; }

  std::string token, host, home;
  { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; }
  if (token.empty() || host.empty()) { set_upd_err_("no internet"); done_guard(); return; }

  // 1. Fetch & verify metadata + Ed25519 signature FIRST (before downloading any piece)
  Block bm;
  const int nm = line_.call("GET", host, "/devices/" + home + "/update/meta.json?auth=" + token, "", bm, 10000);
  if (nm != 200) {
    if (nm == 401) refused_(bm, true);
    set_upd_err_(nm == 401 ? "not allowed to read update" : "no internet while reading update info");
    done_guard(); return;
  }
  const std::string raw(bm.p ? bm.p : "", bm.n);
  if (raw.empty() || raw == "null") { set_upd_err_("no update found"); done_guard(); return; }

  UpdateMeta meta;
  bool meta_ok;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    meta_ok = u.updater.parse_meta(raw.data(), raw.data() + raw.size(), u.updater.blocked_ver, meta, why);
  }
  if (!meta_ok) { set_upd_err_(why); done_guard(); return; }
  if (meta.version != target_ver) {
    set_upd_err_("version changed (wanted v" + std::to_string(target_ver) + ", found v" + std::to_string(meta.version) + ")");
    done_guard(); return;
  }

  // 2. Allocate whole-binary buffer in PSRAM (never in small internal RAM)
  uint8_t *fw = (uint8_t *) heap_caps_malloc_prefer(meta.size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT);
  if (!fw) { set_upd_err_("less than 80 kB free memory"); done_guard(); return; }
  auto free_fw = [&]() { heap_caps_free(fw); fw = nullptr; };

  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.avail = meta;
    u.has_avail = true;
    u.state = "downloading";
    u.progress = 0;
    u.pieces_done = 0;
    u.last_err.clear();
  }

  // 3. Download every 64 kB base64 piece and decode strictly
  Block bp;
  for (uint32_t i = 0; i < meta.pieces; i++) {
    if (!online || !online()) { free_fw(); set_upd_err_("internet lost during download"); done_guard(); return; }
    if (!room_for_update_()) { free_fw(); set_upd_err_("less than 80 kB free memory"); done_guard(); return; }
    const int np = line_.call("GET", host, "/devices/" + home + "/update/pieces/" + std::to_string(i) + ".json?auth=" + token, "", bp, 15000);
    if (np != 200) {
      if (np == 401) refused_(bp, true);
      free_fw();
      set_upd_err_(np == 0 ? "internet lost during download" : "missing piece " + std::to_string(i));
      done_guard(); return;
    }
    if (!bp.p || bp.n == 0 || (bp.n == 4 && !memcmp(bp.p, "null", 4))) {
      free_fw();
      set_upd_err_("missing piece " + std::to_string(i));
      done_guard(); return;
    }
    const size_t off = (size_t) i * meta.piece_size;
    const size_t expect = std::min<size_t>(meta.piece_size, meta.size - off);
    size_t got_len = 0;
    if (!b64_decode_strict(bp.p, bp.n, fw + off, expect, got_len) || got_len != expect) {
      free_fw();
      set_upd_err_("broken piece " + std::to_string(i));
      done_guard(); return;
    }
    {
      std::lock_guard<std::mutex> l(upd_m_);
      auto &u = upd_();
      u.pieces_done = i + 1;
      u.progress = (int) ((uint64_t) (i + 1) * 45 / meta.pieces);
    }
    if (i % 5 == 0) { state_push_now_ = true; push_(now_ms()); }                // the bar on the phone moves
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  // 4. First check: SHA-256 + Ed25519 over the WHOLE downloaded program (no lock held during hashing/Ed25519)
  Updater upd_copy;
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.state = "verifying";
    u.progress = 48;
    upd_copy = u.updater;
  }
  const bool whole_ok = upd_copy.verify_whole_binary(meta, fw, meta.size, why);
  if (!whole_ok) { free_fw(); set_upd_err_(why); done_guard(); return; }

  // 5. Re-check safety right before writing flash (nobody started talking, no timer ringing / < 2 min / next_)
  for (const uint32_t t0 = now_ms(); busy && busy() && now_ms() - t0 < 60000;) vTaskDelay(pdMS_TO_TICKS(200));
  if (can_update && !can_update(why, false)) { free_fw(); set_upd_err_(why); done_guard(); return; }

  // 6. Write to inactive flash slot + SECOND readback verification of what was written (no lock held during flash I/O!)
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.state = "installing";
    u.progress = 50;
  }
  if (!flash) { free_fw(); set_upd_err_("no flash backend"); done_guard(); return; }
  if (flash->free_mem == nullptr && free_ram) flash->free_mem = free_ram;
  state_push_now_ = true; push_(now_ms());
  bool write_ok = false;
  const std::function<void()> job = [&] {
    write_ok = upd_copy.write_and_verify_slot(
      meta, fw, meta.size, *flash,
      [this](int pct) { std::lock_guard<std::mutex> ll(upd_m_); upd_().progress = pct; },
      why);
  };
  if (!flash->run) job(); else if (!flash->run(job)) why = "no room for the task that writes";
  free_fw();
  if (!write_ok) { set_upd_err_(why); done_guard(); return; }

  // 7. Success: mark pending, delete pieces best-effort, notify, restart
  {
    std::lock_guard<std::mutex> l(upd_m_);
    auto &u = upd_();
    u.updater.mark_pending(meta.version);
    u.state = "ready";
    u.progress = 100;
    u.last_err.clear();
  }
  upd_del_pieces_ = true;
  update_delete_pieces_();
  add_note("action", "update v" + std::to_string(meta.version) + " written and verified, restarting");
  if (note) note("update v" + std::to_string(meta.version) + " written and verified, restarting");
  state_push_now_ = true;
  push_(now_ms());
  if (on_update_restart) on_update_restart(meta.version);
  done_guard();
}

// ---------------------------------------------------------------------------------------------------- commands
static bool plain_(const std::string &s, size_t from, size_t to) { if (s.size() < from || s.size() > to) return false; for (char c : s) if (!isalnum((unsigned char) c) && c != '_' && c != '-') return false; return true; }
static std::string random_() { uint8_t r[32]; esp_fill_random(r, 32); std::string o; for (uint8_t v : r) { o += "0123456789abcdef"[v >> 4]; o += "0123456789abcdef"[v & 15]; } return o; }

std::string PhoneLink::judge_(const Json &c, uint32_t now) {
  const std::string id = c["id"].text(), cmd = c["cmd"].text(), nonce = c["nonce"].text(), sig = low_(c["sig"].text()); if (!plain_(id, 4, 80) || !plain_(cmd, 2, 40) || !plain_(nonce, 16, 128) || sig.size() != 64) return "not a command"; const uint32_t ts = (uint32_t) c["ts"].number(0);
  if (!now) return "Rowlet does not know the time yet"; if ((int32_t) (now - ts) > 60 || (int32_t) (ts - now) > 60) return "too old, or the clock of the phone is wrong"; if (std::find(seen_.begin(), seen_.end(), nonce) != seen_.end()) return "seen before";
  if (key_.size() != 64 || !same_sign(sig, sign(key_, "cmd|" + id + "|" + std::to_string(ts) + "|" + nonce + "|" + (c["speak"].yes() ? "1" : "0") + "|" + cmd + "|" + (c["arg"] ? c["arg"].text() : std::string())))) return "wrong signature";
  seen_.push_back(nonce); if (seen_.size() > 80) seen_.pop_front(); return "";
}
std::string PhoneLink::answer_(const std::string &id, bool ok, const std::string &text) const {
  return "{\"id\":" + Json::quote(id) + ",\"ok\":" + (ok ? "true" : "false") + ",\"reply\":" + Json::quote(ok ? text : "") + ",\"error\":" + Json::quote(ok ? "" : text) + ",\"at\":" + std::to_string(clock ? clock() : 0) + "}";
}
static void reply_(void *x, const char *status, const std::string &s) { auto *q = (httpd_req_t *) x; httpd_resp_set_status(q, status); httpd_resp_set_type(q, "application/json"); httpd_resp_send(q, s.data(), s.size()); httpd_req_async_handler_complete(q); }

bool PhoneLink::take_(const std::string &raw, const std::string &node, void *q) {
  const Json c(raw.data(), raw.data() + raw.size()); std::string id = c["id"].text(), why; std::lock_guard<std::mutex> l(m_); auto say = [&](const std::string &a) { if (q) reply_(q, "200 OK", a); else if (!node.empty()) out_.push_back({node, a}); };
  for (auto &a : answers_) if (a.id == id) { say(a.text); return false; }      // it was done already: the answer once more, and never the thing itself
  for (auto &j : jobs_) if (j.id == id) { if (q) reply_(q, "409 Conflict", answer_(id, false, "it is being done right now")); return false; }
  why = judge_(c, clock ? clock() : 0); if (!why.empty()) { note("a command of the phone was refused: " + why); say(answer_(plain_(id, 1, 80) ? id : "x", false, why)); return false; }
  awake_ = (now_ms() + 60000) | 1; Job j; j.w = std::make_shared<Wish>(); j.id = id; j.node = node; j.q = q; j.since = now_ms(); j.w->cmd = c["cmd"].text(); j.w->arg = c["arg"] ? c["arg"].text() : ""; j.w->hush = !c["speak"].yes();
  if (j.w->cmd == "ping") { j.w->ok = true; j.w->reply = "pong"; j.w->done = true; } else if (!give(j.w)) { say(answer_(id, false, "too many wishes at once")); return false; } jobs_.push_back(j); return true;
}
void PhoneLink::done_(const Job &j) { const std::string a = answer_(j.id, j.w->ok, j.w->reply); answers_.push_back({j.id, a, now_ms()}); if (answers_.size() > 24) answers_.pop_front(); if (j.late) return; if (j.q) reply_(j.q, "200 OK", a); else if (!j.node.empty()) out_.push_back({j.node, a}); }

// ---------------------------------------------------------------------------------------------------- over the internet
bool PhoneLink::sign_in_() {
  std::string api, pass; { std::lock_guard<std::mutex> l(m_); api = api_; pass = pass_; } Block b; Rest r; const int n = r.call("POST", "securetoken.googleapis.com", "/v1/token?key=" + api, "{\"grant_type\":\"refresh_token\",\"refresh_token\":" + Json::quote(pass) + "}", b); std::fill(pass.begin(), pass.end(), 0);
  if (n != 200) { note("the phone's meeting point: no token (" + std::to_string(n) + (n ? " " + Json(b.p, b.p + b.n)["error"]["message"].text().substr(0, 60) : " " + r.why) + ")"); return false; }
  const Json j(b.p, b.p + b.n); std::lock_guard<std::mutex> l(m_); token_ = j["id_token"].text(); const std::string p = j["refresh_token"].text(), u = j["user_id"].text(); if (!p.empty() && p != pass_) { pass_ = p; dirty = true; } if (!u.empty() && u != uid_) { uid_ = u; dirty = true; } token_until_ = now_ms() + (uint32_t) std::max(300.0, j["expires_in"].number(3600) - 240) * 1000; if (b.p) std::fill(b.p, b.p + b.n, 0); return !token_.empty();
}
void PhoneLink::news_(const std::string &event, const std::string &data) {
  if (event == "auth_revoked" || event == "cancel") { note("the phone's meeting point: " + event); token_.clear(); news_line_.close(); return; } if (event != "put" && event != "patch") return;
  const Json j(data.data(), data.data() + data.size()), d = j["data"]; const std::string path = j["path"].text(); if (!d.is_object() || path.empty()) return;
  if (path == "/") {                                                           // all that is there: {"ID":{...},"ID":{...}}
    const char *p = d.p + 1; while (p < d.e) { while (p < d.e && *p != '"' && *p != '}') p++; if (p >= d.e || *p == '}') break; const char *k = p + 1, *e = (const char *) memchr(k, '"', d.e - k); if (!e) break; const std::string id(k, e); const Json c = d[id.c_str()]; if (!c) break; if (plain_(id, 4, 80) && c.is_object()) take_(c.raw(), id, nullptr); p = c.e; while (p < d.e && *p != ',') p++; p++; }
  } else if (path.find('/', 1) == std::string::npos && plain_(path.substr(1), 4, 80)) take_(d.raw(), path.substr(1), nullptr);
}
void PhoneLink::push_(uint32_t t) {
  const uint32_t now = clock ? clock() : 0;
  notes_clean_tick_(t, now);
  const bool want_notes = now > 1600000000 && (!notes_flushed_ || (int32_t) (t - notes_flushed_) >= (int32_t) NOTES_FLUSH_MS) && (notes_queued() > 0) && !cloud_off_();
  bool has_del = false; { std::lock_guard<std::mutex> l(notes_m_); has_del = !notes_del_.empty() && !cloud_off_(); }
  const bool here_ = here(); std::string small; if (here_ && t - pushed_ > 700) small = state(true); const size_t is = std::hash<std::string>()(small); const bool fresh = here_ && !small.empty() && is != was_;
  const bool want_state = state_push_now_.exchange(false) || !out_.empty() || tell_phone_ || fresh || t - pushed_ >= (here_ ? 5000u : 60000u) || !pushed_;
  if (!want_state && !want_notes && !has_del) return;
  if (!line_.is_open() && busy() && out_.empty() && t - pushed_ < 90000 && !want_notes) return;                                                                                   // the voice comes first: no greeting of a new line while somebody talks
  std::string token, host, home, phone; { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; }

  if (!notes_boot_cleaned_ && now > 1600000000 && !cloud_off_()) { notes_clean_boot_(host, home, token, now); bool gone; { std::lock_guard<std::mutex> l(m_); gone = token_.empty(); } if (gone) { if (want_state) state_push_now_ = true; return; } }      // the pass is over: a new one comes first
  std::vector<std::pair<std::string, std::string>> out; if (want_state) { std::lock_guard<std::mutex> l(m_); out.swap(out_); if (tell_phone_) phone = phone_; }
  const bool notes_now = want_notes && !cloud_off_(); has_del = has_del && !cloud_off_();

  std::vector<std::pair<std::string, std::string>> note_entries;
  std::vector<CloudNote> note_rb;
  std::vector<SentNote> note_sent;
  if (notes_now) { notes_collect_batch_(note_entries, note_rb, note_sent, now); notes_flushed_ = t | 1; }
  std::vector<BigText> dels;
  if (has_del) notes_drain_dels_(dels, 40);

  if (!want_state && note_entries.empty() && dels.empty()) return;

  std::string s = "{";
  bool comma = false;
  auto put_sep = [&] { if (comma) s += ","; comma = true; };
  if (want_state) {
    put_sep(); s += "\"state\":" + state(false) + ",\"presence\":{\"online\":true,\"at\":" + std::to_string(now) + ",\"via\":\"rowlet\"}";
    if (here_ && !small.empty()) was_ = is;
    if (here_ || t - talked_ > 300000) { const std::string k = talks(); const size_t w = std::hash<std::string>()(k); if (w != was_talks_ || t - talked_ > 300000) { s += ",\"talks\":" + (k.empty() ? std::string("null") : k); was_talks_ = w; talked_ = t; } }
    if (const std::string g = limit ? limit() : ""; !g.empty()) s += ",\"gemini_limit\":" + g;
    if (!phone.empty()) s += ",\"phone_uid\":" + Json::quote(phone);
    for (auto &o : out) s += ",\"acks/" + o.first + "\":" + o.second + ",\"cmds/" + o.first + "\":null";
  }
  s += "}";

  // the state for the phone first and alone. The notes go in a second message: if the database does not take them, nothing else is lost
  if (want_state) {
    Block b; const int n = line_.call("PATCH", host, "/devices/" + home + ".json?print=silent&auth=" + token, s, b); pushed_ = t | 1;
    if (n != 200 && n != 204) {
      linked_ = false; if (!out.empty()) { std::lock_guard<std::mutex> l(m_); out_.insert(out_.begin(), out.begin(), out.end()); if (out_.size() > 20) out_.resize(20); }
      if (!note_rb.empty()) notes_restore_batch_(note_rb); if (!dels.empty()) notes_restore_dels_(dels);
      note("the phone's meeting point did not take the state (" + std::to_string(n) + (n ? " " + Json(b.p, b.p + b.n)["error"].text().substr(0, 60) : " " + line_.why) + ")"); if (n == 401) token_.clear(); rest_ = std::min<uint32_t>(60000, rest_ * 2 + 2000); rest_until_ = now_ms() + rest_; line_.close(); return;
    }
    linked_ = true; if (!phone.empty()) tell_phone_ = false;
  }
  if (note_entries.empty() && dels.empty()) return;
  std::string q = "{"; for (auto &ne : note_entries) q += (q.size() > 1 ? ",\"" : "\"") + ne.first + "\":" + ne.second; for (auto &d : dels) q += (q.size() > 1 ? ",\"" : "\"") + std::string(d.data(), d.size()) + "\":null"; q += "}";
  Block b; const int n = line_.call("PATCH", host, "/devices/" + home + "/notes.json?print=silent&auth=" + token, q, b);
  if (n == 200 || n == 204) { if (!note_sent.empty()) notes_record_sent_(note_sent); return; }
  if (!note_rb.empty()) notes_restore_batch_(note_rb); if (!dels.empty()) notes_restore_dels_(dels);
  if (n == 401) refused_(b); else { notes_flushed_ = (t + 30000) | 1; line_.close(); }
}

void PhoneLink::run() {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(news_line_.is_open() ? 5 : 40)); const uint32_t t = now_ms();
    { std::lock_guard<std::mutex> l(m_); for (size_t i = 0; i < jobs_.size();) { Job &j = jobs_[i]; if (!j.late && !j.w->done && t - j.since > 45000) { if (j.q) reply_(j.q, "200 OK", answer_(j.id, false, "Rowlet is busy right now")); else if (!j.node.empty()) out_.push_back({j.node, answer_(j.id, false, "Rowlet is busy right now")}); j.late = true; } if (j.w->done) { done_(j); jobs_.erase(jobs_.begin() + i); } else i++; } }
    if (!ready() || !online() || !clock()) { if (news_line_.is_open()) news_line_.close(); if (line_.is_open()) line_.close(); linked_ = false; vTaskDelay(pdMS_TO_TICKS(200)); continue; }
    if ((int32_t) (rest_until_ - t) > 0) continue;
    const bool need = token_.empty() || (int32_t) (t - token_until_) > 0 || !news_line_.is_open(); if (need && busy()) { if (!waited_) waited_ = t | 1; if (t - waited_ < 30000) continue; } waited_ = 0;      // a new line costs a third of a second of work. It waits until nobody talks
    if (token_.empty() || (int32_t) (t - token_until_) > 0) { news_line_.close(); if (!sign_in_()) { linked_ = false; rest_ = std::min<uint32_t>(300000, rest_ * 2 + 3000); rest_until_ = now_ms() + rest_; continue; } }
    if (!news_line_.is_open()) {
      std::string moved, host = news_host_.empty() ? host_ : news_host_; int n = news_line_.listen(host, "/devices/" + home_ + "/cmds.json?auth=" + token_, moved); if (n >= 300 && n < 400 && !moved.empty()) { news_host_ = moved; n = news_line_.listen(moved, "/devices/" + home_ + "/cmds.json?auth=" + token_, moved); }
      if (n != 200) { note("the phone's meeting point does not open (" + std::to_string(n) + " " + news_line_.why + ")"); linked_ = false; if (n == 401) token_.clear(); news_host_.clear(); rest_ = std::min<uint32_t>(120000, rest_ * 2 + 2000); rest_until_ = now_ms() + rest_; continue; } if (!linked_) note("the phone can reach Rowlet over the internet now"); rest_ = 0; heard_ = now_ms(); event_.clear();
    }
    std::string s; const int r = news_line_.row(s, 40); if (r < 0) { news_line_.close(); rest_until_ = now_ms() + 400; continue; }
    if (r > 0) { heard_ = now_ms(); if (s.rfind("event:", 0) == 0) { event_ = s.substr(s.find_first_not_of(' ', 6)); } else if (s.rfind("data:", 0) == 0) news_(event_, s.substr(std::min(s.size(), s.find_first_not_of(' ', 5)))); continue; }
    if (now_ms() - heard_ > 90000) { news_line_.close(); continue; }           // every 30 seconds the database says "I am still here"
    config_check_(now_ms());
    update_delete_pieces_();
    if (const uint32_t rv = upd_req_ver_.exchange(0)) update_install_(rv);
    update_check_(now_ms());
    push_(now_ms()); if (line_.is_open() && !here() && now_ms() - line_.used > 15000) line_.close();
  }
}

// ---------------------------------------------------------------------------------------------------- at home
static std::string body_(httpd_req_t *q, size_t most) { std::string s; if (q->content_len > most) return s; s.resize(q->content_len); size_t at = 0; while (at < s.size()) { const int k = httpd_req_recv(q, s.data() + at, s.size() - at); if (k == HTTPD_SOCK_ERR_TIMEOUT) continue; if (k <= 0) return ""; at += k; } return s; }
static esp_err_t send_(httpd_req_t *q, const char *status, const std::string &s) { httpd_resp_set_status(q, status); httpd_resp_set_type(q, "application/json"); return httpd_resp_send(q, s.data(), s.size()); }
void PhoneLink::routes(void *server) {
  auto add = [&](const char *u, httpd_method_t m, int (*f)(void *)) { httpd_uri_t q = {}; q.uri = u; q.method = m; q.handler = (esp_err_t (*)(httpd_req_t *)) f; q.user_ctx = this; httpd_register_uri_handler((httpd_handle_t) server, &q); };
  add("/app/cmd", HTTP_POST, cmd_); add("/app/state", HTTP_GET, state_); add("/app/pair", HTTP_POST, pair_); add("/app/identity", HTTP_POST, identity_);
}
int PhoneLink::cmd_(void *x) {                                                 // the same signed command as over the internet. The answer comes when it is done
  auto *q = (httpd_req_t *) x; auto *r = (PhoneLink *) q->user_ctx; const std::string s = body_(q, 4000); if (s.empty()) return send_(q, "400 Bad Request", "{\"ok\":false,\"error\":\"empty\"}"); httpd_req_t *c = nullptr; if (httpd_req_async_handler_begin(q, &c) != ESP_OK) return ESP_FAIL; r->take_(s, "", c); return ESP_OK;
}
int PhoneLink::state_(void *x) {
  auto *q = (httpd_req_t *) x; auto *r = (PhoneLink *) q->user_ctx; char b[300], t[24] = "", n[132] = "", s[72] = ""; if (httpd_req_get_url_query_str(q, b, sizeof(b)) == ESP_OK) { httpd_query_key_value(b, "t", t, sizeof(t)); httpd_query_key_value(b, "n", n, sizeof(n)); httpd_query_key_value(b, "s", s, sizeof(s)); }
  std::string key; { std::lock_guard<std::mutex> l(r->m_); key = r->key_; } const uint32_t now = r->clock(); const int32_t d = (int32_t) (now - (uint32_t) strtoul(t, nullptr, 10)); if (key.size() != 64 || strlen(n) < 16 || (now && (d > 60 || d < -60)) || !same_sign(low_(s), sign(key, std::string("state|") + t + "|" + n))) return send_(q, "403 Forbidden", "{\"ok\":false,\"error\":\"not paired\"}");
  r->awake_ = (now_ms() + 60000) | 1; const std::string a = r->state(false), k = r->talks(); return send_(q, "200 OK", "{\"state\":" + a + ",\"talks\":" + (k.empty() ? "{}" : k) + ",\"via\":\"home\"}");
}
int PhoneLink::pair_(void *x) {                                                // only while the door is open: "Lexa, connect my phone". A new phone takes the place of the old one, and gets a new key
  auto *q = (httpd_req_t *) x; auto *r = (PhoneLink *) q->user_ctx; const std::string s = body_(q, 1000), uid = Json(s.data(), s.data() + s.size())["phoneUid"].text(); if (!r->door()) return send_(q, "403 Forbidden", "{\"ok\":false,\"why\":\"say: Lexa, connect my phone\"}"); if (!plain_(uid, 10, 128)) return send_(q, "400 Bad Request", "{\"ok\":false,\"why\":\"missing phoneUid\"}"); if (r->host_.empty()) return send_(q, "409 Conflict", "{\"ok\":false,\"why\":\"Rowlet has no meeting point yet\"}");
  std::string a; { std::lock_guard<std::mutex> l(r->m_); r->key_ = random_(); r->phone_ = uid; r->seen_.clear(); r->answers_.clear(); r->tell_phone_ = true; a = "{\"ok\":true,\"deviceId\":" + Json::quote(r->home_) + ",\"hmacKey\":\"" + r->key_ + "\",\"databaseURL\":" + Json::quote("https://" + r->host_) + ",\"apiKey\":" + Json::quote(r->api_) + ",\"rowletUid\":" + Json::quote(r->uid_) + "}"; } r->door_ = 0; r->dirty = true; r->note("a phone was connected"); const esp_err_t e = send_(q, "200 OK", a); std::fill(a.begin(), a.end(), 0); return e;
}
int PhoneLink::identity_(void *x) {                                            // the Mac gives Rowlet its place in the database: SIGNATURE with the key of the Mac, a new line, then the data. See rowlet.h: check
  auto *q = (httpd_req_t *) x; auto *r = (PhoneLink *) q->user_ctx; std::string s = body_(q, 5000); if (!r->check || s.size() < 80 || s[64] != '\n' || !r->check(s.substr(0, 64), s.substr(65))) return send_(q, "403 Forbidden", "{\"ok\":false,\"why\":\"wrong key\"}");
  const Json j(s.data() + 65, s.data() + s.size()); std::string host = j["databaseURL"].text(); if (host.rfind("https://", 0) == 0) host.erase(0, 8); while (!host.empty() && host.back() == '/') host.pop_back(); const std::string pass = j["refreshToken"].text(), api = j["apiKey"].text(), key = j["hmacKey"].text(); if (host.empty() || pass.size() < 20 || api.size() < 20) return send_(q, "400 Bad Request", "{\"ok\":false,\"why\":\"something is missing\"}");
  { std::lock_guard<std::mutex> l(r->m_); r->host_ = host; r->pass_ = pass; r->api_ = api; if (key.size() == 64) r->key_ = key; if (Json p = j["phoneUid"]) r->phone_ = p.text(); if (Json p = j["deviceId"]) r->home_ = p.text(); r->token_.clear(); r->news_host_.clear(); r->rest_until_ = 0; r->rest_ = 0; } r->dirty = true; std::fill(s.begin(), s.end(), 0); r->note("Rowlet has a meeting point for the phone now"); return send_(q, "200 OK", "{\"ok\":true}");
}

}  // namespace rowlet
