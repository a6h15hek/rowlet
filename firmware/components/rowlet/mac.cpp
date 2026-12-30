#include "mac.h"
#include "json.h"
#include "line.h"
#include "sign.h"
#include <esp_http_server.h>
#include <ctime>
#pragma GCC diagnostic ignored "-Wmisleading-indentation"

namespace rowlet {

static const uint32_t WAIT = 8000;                                             // short, so that the Mac soon notices when Rowlet was restarted

static std::string word_of(const std::string &query, const char *name) {       // n=abc&t=12 -> abc
  for (size_t i = 0; i < query.size();) { size_t e = query.find('&', i); if (e == std::string::npos) e = query.size(); const size_t k = query.find('=', i); if (k != std::string::npos && k < e && query.compare(i, k - i, name) == 0) return query.substr(k + 1, e - k - 1); i = e + 1; } return "";
}
static esp_err_t answer(httpd_req_t *q, const char *status, const std::string &text) { httpd_resp_set_status(q, status); httpd_resp_set_type(q, "application/json"); return httpd_resp_send(q, text.data(), text.size()); }
static std::string body_text(httpd_req_t *q, size_t most) { std::string s; if (q->content_len > most) return s; s.resize(q->content_len); size_t at = 0; while (at < s.size()) { const int k = httpd_req_recv(q, s.data() + at, s.size() - at); if (k == HTTPD_SOCK_ERR_TIMEOUT) continue; if (k <= 0) return ""; at += k; } return s; }
static bool in_time(uint32_t clock, const std::string &t) { if (!clock) return true; const int64_t d = (int64_t) strtoll(t.c_str(), nullptr, 10) - clock; return d > -600 && d < 600; }

void MacLink::routes(void *server) {
  auto add = [&](const char *u, httpd_method_t m, int (*f)(void *)) { httpd_uri_t q = {}; q.uri = u; q.method = m; q.handler = (esp_err_t (*)(httpd_req_t *)) f; q.user_ctx = this; httpd_register_uri_handler((httpd_handle_t) server, &q); };
  add("/mac/next", HTTP_GET, next_); add("/mac/say", HTTP_POST, say_); add("/mac/pair", HTTP_POST, pair_);
}

int MacLink::next_(void *x) {
  auto *q = (httpd_req_t *) x; auto *r = (MacLink *) q->user_ctx; char b[260]; if (httpd_req_get_url_query_str(q, b, sizeof(b)) != ESP_OK) return answer(q, "400 Bad Request", "{}"); const std::string s = b, n = word_of(s, "n"), t = word_of(s, "t");
  if (r->key.empty()) return answer(q, "409 Conflict", "{\"why\":\"not connected\"}"); if (n.size() < 16 || !same_sign(word_of(s, "s"), sign(r->key, "next|" + n + "|" + t)) || !in_time(r->clock(), t)) return answer(q, "403 Forbidden", "{\"why\":\"wrong key\"}");
  httpd_req_t *c = nullptr, *old; if (httpd_req_async_handler_begin(q, &c) != ESP_OK) return ESP_FAIL; { std::lock_guard<std::mutex> l(r->m_); old = (httpd_req_t *) r->waiting_; r->waiting_ = c; r->nonce_ = n; r->since_ = r->seen_ = now_ms(); }
  if (old) { answer(old, "204 No Content", ""); httpd_req_async_handler_complete(old); } if (!r->hint_.empty()) r->hint(""); return ESP_OK;
}
void MacLink::hint(const char *text) {                                         // goes out at once, or with the next question of the Mac
  httpd_req_t *q; std::string n, t; { std::lock_guard<std::mutex> l(m_); if (*text) hint_ = text; q = hint_.empty() ? nullptr : (httpd_req_t *) waiting_; if (!q) return; waiting_ = nullptr; n = nonce_; t.swap(hint_); hint_.clear(); seen_ = now_ms(); }
  answer(q, "200 OK", "{\"id\":0,\"text\":" + Json::quote(t) + ",\"s\":\"" + sign(key, "task|" + n + "|0|" + t) + "\"}"); httpd_req_async_handler_complete(q);
}
void MacLink::tick() { httpd_req_t *q = nullptr; { std::lock_guard<std::mutex> l(m_); if (waiting_ && now_ms() - since_ > WAIT) { q = (httpd_req_t *) waiting_; waiting_ = nullptr; seen_ = now_ms(); } } if (q) { answer(q, "204 No Content", ""); httpd_req_async_handler_complete(q); } }
bool MacLink::here() const { return waiting_ != nullptr || (seen_ && now_ms() - seen_ < 3000); }
void MacLink::open_door(uint32_t ms) { door_until_ = now_ms() + ms; if (!door_until_) door_until_ = 1; }

bool MacLink::give(const std::string &text) {
  const uint32_t t = now_ms(); while (!waiting_ && here() && now_ms() - t < 3000) vTaskDelay(pdMS_TO_TICKS(20));      // between two questions of the Mac there is a short moment
  httpd_req_t *q; std::string n; { std::lock_guard<std::mutex> l(m_); q = (httpd_req_t *) waiting_; waiting_ = nullptr; n = nonce_; if (q) { state_ = NOTHING; news_ = false; loud = -1; id_++; } } if (!q) return false;
  const std::string id = std::to_string(id_); const bool ok = answer(q, "200 OK", "{\"id\":" + id + ",\"text\":" + Json::quote(text) + ",\"s\":\"" + sign(key, "task|" + n + "|" + id + "|" + text) + "\"}") == ESP_OK; httpd_req_async_handler_complete(q);
  const uint32_t a = now_ms(); while (ok && state_ == NOTHING && now_ms() - a < 4000) vTaskDelay(pdMS_TO_TICKS(20)); if (state_ == NOTHING) seen_ = 0; return state_ != NOTHING;      // no answer: it fell asleep while it waited
}
int MacLink::say_(void *x) {
  auto *q = (httpd_req_t *) x; auto *r = (MacLink *) q->user_ctx; const std::string s = body_text(q, 6000); if (r->key.empty() || s.size() < 67 || s[64] != '\n' || !same_sign(s.substr(0, 64), sign(r->key, "say|" + s.substr(65)))) return answer(q, "403 Forbidden", "{\"why\":\"wrong key\"}");
  r->seen_ = now_ms(); Json j(s.data() + 65, s.data() + s.size()); if (Json p = j["plays"]) r->plays = p.yes(); if (Json p = j["loud"]) r->loud = (int) p.number(-1); if (Json p = j["vol"]) r->vol = (int) p.number(-1); if (Json p = j["title"]) { std::lock_guard<std::mutex> l(r->m_); r->title_ = p.text(); if (r->title_.size() > 140) r->title_.resize(140); while (!r->title_.empty() && ((unsigned char) r->title_.back() & 0xC0) == 0x80) r->title_.pop_back(); } if (Json p = j["theatre"]) { r->theatre = p.yes(); r->gone = j["gone"].yes(); r->theatre_new = true; } r->more_(j); const std::string w = j["state"].text(); const State n = w == "got" ? GOT : w == "done" ? DONE : w == "failed" ? FAILED : NOTHING;
  { std::lock_guard<std::mutex> l(r->m_); if ((uint32_t) j["id"].number(0) == r->id_ && n > r->state_) { if (n > GOT) { r->said_ = j["say"].text(); r->news_ = true; } r->state_ = n; } else if (w == "asks" && (uint32_t) j["id"].number(0) == r->id_ && r->state_ == GOT) { r->said_ = j["say"].text(); r->news_ = true; } else if (w == "press" && ((uint32_t) j["id"].number(0) == r->id_ || !(int) j["id"].number(0))) { r->device_ = j["device"].text(); r->button_ = j["button"].text(); } } return answer(q, "200 OK", "{}");
}
/// what the newer app on the Mac tells besides
static std::string part(const Json &p, size_t most) { std::string s = p.text(); if (s.size() > most) { s.resize(most); while (!s.empty() && ((unsigned char) s.back() & 0xC0) == 0x80) s.pop_back(); if (!s.empty() && ((unsigned char) s.back() & 0x80)) s.pop_back(); } for (auto &c : s) if ((unsigned char) c < ' ') c = ' '; return s; }
void MacLink::more_(const Json &j) {
  std::lock_guard<std::mutex> l(m_); if (Json p = j["did"]) did_ = part(p, 220); if (Json p = j["open"]) { open_ = part(p, 640); open_at_ = clock ? clock() : 0; } if (Json p = j["step"]) step_ = part(p, 130); if (Json p = j["worker"]) worker_ = part(p, 12);
  if (Json p = j["music"]) { if (Json q = p["title"]) title_ = part(q, 140); waits_ = p["paused"].yes(); second_ = (int) p["second"].number(0); if (waits_) open_at_ = clock ? clock() : 0; }
  if (Json p = j["gemini"]) { auto get = [](const Json &q, int &left, uint32_t &reset) { if (!q) return; left = std::max(0, std::min(100, (int) q["left"].number(-1))); reset = (uint32_t) q["reset"].number(0); }; get(p["h5"], left5_, reset5_); get(p["week"], left7_, reset7_); limit_at_ = clock ? clock() : 0; }
}
std::string MacLink::open() { const uint32_t t = clock ? clock() : 0; std::lock_guard<std::mutex> l(m_); return !here() || (t && open_at_ && t - open_at_ > 3600) ? std::string() : open_; }
std::string MacLink::paused() { const uint32_t t = clock ? clock() : 0; std::lock_guard<std::mutex> l(m_); if (!waits_ || plays || title_.empty() || (t && open_at_ && t - open_at_ > 3600)) return ""; char b[24]; snprintf(b, sizeof(b), "\" at %d:%02d", second_ / 60, second_ % 60); return "\"" + title_ + b; }
std::string MacLink::limit() {
  std::lock_guard<std::mutex> l(m_); if (left5_ < 0 && left7_ < 0) return ""; auto one = [](const char *n, int left, uint32_t reset) { char b[160], t[32] = ""; const time_t s = reset; tm g{}; if (reset && gmtime_r(&s, &g)) strftime(t, sizeof(t), "%Y-%m-%dT%H:%M:%SZ", &g); snprintf(b, sizeof(b), ",\"%s\":{\"remaining\":%.2f,\"percent\":%d,\"reset_time\":\"%s\",\"reset_at\":%u}", n, left / 100.0, left, t, (unsigned) reset); return std::string(b); };
  return "{\"updated_at\":" + std::to_string(limit_at_) + (left5_ >= 0 ? one("five_hour", left5_, reset5_) : "") + (left7_ >= 0 ? one("weekly", left7_, reset7_) : "") + "}";
}
bool MacLink::news(State &s, std::string &say) { if (!news_.exchange(false)) return false; std::lock_guard<std::mutex> l(m_); s = (State) state_.load(); say.swap(said_); said_.clear(); return true; }
bool MacLink::press(std::string &d, std::string &b) { std::lock_guard<std::mutex> l(m_); if (button_.empty()) return false; d.swap(device_); b.swap(button_); device_.clear(); button_.clear(); return true; }
int MacLink::pair_(void *x) {
  auto *q = (httpd_req_t *) x; auto *r = (MacLink *) q->user_ctx; std::string s = body_text(q, 100); while (!s.empty() && (unsigned char) s.back() <= ' ') s.pop_back(); bool good = s.size() == 64; for (char c : s) good &= isxdigit((unsigned char) c) != 0; if (!good) return answer(q, "400 Bad Request", "{}");
  if (!r->key.empty() && !same_sign(r->key, s) && !(r->door_until_ && (int32_t) (r->door_until_ - now_ms()) > 0)) return answer(q, "403 Forbidden", "{\"why\":\"say: Lexa, connect my Mac\"}");
  if (r->key != s) { r->key = s; r->save(s); r->note("a Mac was connected"); } r->door_until_ = 0; return answer(q, "200 OK", "{}");
}

}  // namespace rowlet
