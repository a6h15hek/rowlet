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
  std::lock_guard<std::mutex> l(m_); return std::string("{\"known\":") + (host_.empty() || pass_.empty() ? "false" : "true") + ",\"paired\":" + (phone_.empty() ? "false" : "true") + ",\"linked\":" + (linked_ ? "true" : "false") + ",\"door\":" + (door() ? "true" : "false") + ",\"open\":" + (here() ? "true" : "false") + "}";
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
  const bool here_ = here(); std::string small; if (here_ && t - pushed_ > 700) small = state(true); const size_t is = std::hash<std::string>()(small); const bool fresh = here_ && !small.empty() && is != was_; if (out_.empty() && !tell_phone_ && !fresh && t - pushed_ < (here_ ? 5000u : 60000u) && pushed_) return;
  if (!line_.is_open() && busy() && out_.empty() && t - pushed_ < 90000) return;                                                                                   // the voice comes first: no greeting of a new line while somebody talks
  std::string token, host, home, phone; std::vector<std::pair<std::string, std::string>> out; { std::lock_guard<std::mutex> l(m_); token = token_; host = news_host_.empty() ? host_ : news_host_; home = home_; out.swap(out_); if (tell_phone_) phone = phone_; }
  const uint32_t now = clock(); std::string s = "{\"state\":" + state(false) + ",\"presence\":{\"online\":true,\"at\":" + std::to_string(now) + ",\"via\":\"rowlet\"}"; if (here_ && !small.empty()) was_ = is;
  if (here_ || t - talked_ > 300000) { const std::string k = talks(); const size_t w = std::hash<std::string>()(k); if (w != was_talks_ || t - talked_ > 300000) { s += ",\"talks\":" + (k.empty() ? std::string("null") : k); was_talks_ = w; talked_ = t; } } if (const std::string g = limit ? limit() : ""; !g.empty()) s += ",\"gemini_limit\":" + g;
  if (!phone.empty()) s += ",\"phone_uid\":" + Json::quote(phone); for (auto &o : out) s += ",\"acks/" + o.first + "\":" + o.second + ",\"cmds/" + o.first + "\":null"; s += "}";
  Block b; const int n = line_.call("PATCH", host, "/devices/" + home + ".json?print=silent&auth=" + token, s, b); pushed_ = t | 1;
  if (n == 200 || n == 204) { linked_ = true; if (!phone.empty()) tell_phone_ = false; return; }
  linked_ = false; { std::lock_guard<std::mutex> l(m_); out_.insert(out_.begin(), out.begin(), out.end()); if (out_.size() > 20) out_.resize(20); } note("the phone's meeting point did not take the state (" + std::to_string(n) + (n ? " " + Json(b.p, b.p + b.n)["error"].text().substr(0, 60) : " " + line_.why) + ")"); if (n == 401) token_.clear(); rest_ = std::min<uint32_t>(60000, rest_ * 2 + 2000); rest_until_ = now_ms() + rest_; line_.close();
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
