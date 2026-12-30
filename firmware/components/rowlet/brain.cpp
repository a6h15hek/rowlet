// The talk with Gemini: when somebody calls, the line to Google is opened while the sentence is still being said, the sound is sent,
// the answer is played, and actions are done. One task does all of this, one thing after the other.
#include "mind.h"
#include "rowlet.h"
#include <cmath>
#pragma GCC diagnostic ignored "-Wmisleading-indentation"

namespace rowlet {

void signal(Sound &s, char which);
static const char *const HOST = "generativelanguage.googleapis.com", *const LIVE = "/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent";
static const float CLEAR = 27;                                                 // dB: the fastest model does not notice a voice that is hardly louder than a fan. Below this the next one comes first: it always listens when Rowlet says so
static const uint32_t WARM = 600000;                                           // ms: so long after a talk the line for the next one is kept open. What was said and done is known for one hour, see memory.h

void keep_memory(const std::string &s); void count_answer(int model, uint32_t now); uint32_t answers_today(int model, uint32_t now);      // in body.cpp
static constexpr uint32_t LAST_WAIT = 850;                                      // ms. A sentence came right before the name: if nobody goes on speaking for so long, that sentence is the wish
static std::string low(std::string s) { for (auto &c : s) c = tolower((unsigned char) c); return s; }
static std::string bare(const std::string &s) { std::string o; for (unsigned char c : s) if (isalnum(c) || c > 127) o += (char) tolower(c); return o; }
static bool name_in(const std::string &heard);
static bool has(const std::string &s, const char *w) { return s.find(w) != std::string::npos; }
static bool has_any(const std::string &s, std::initializer_list<const char *> w) { for (auto i : w) if (has(s, i)) return true; return false; }
static std::string result(const std::string &s) { return "{\"result\":" + Json::quote(s) + "}"; }
static std::string trouble(const std::string &s) { return "{\"error\":" + Json::quote(s) + "}"; }
static std::string url(const std::string &s) { std::string o; char b[4]; for (unsigned char c : s) if (isalnum(c) || c == '-' || c == '.') o += (char) c; else { snprintf(b, sizeof(b), "%%%02X", c); o += b; } return o; }

/// a call of an action as text, no matter how its parts are ordered and spaced: some models call the same thing two or three times
static std::string call_of(const std::string &name, const std::string &raw) {
  std::vector<std::string> v(1); bool in = false; for (char c : raw) { if (c == '"') in = !in; if (!in && (c <= ' ' || c == '{' || c == '}')) continue; if (!in && c == ',') v.emplace_back(); else v.back() += c; }
  std::sort(v.begin(), v.end()); std::string o = name; for (auto &s : v) o += "|" + s; return o;
}

/// noise and whistles are sometimes written down as a word of a language that nobody speaks here ("\u00bfQu\u00e9?"). Here people speak with Latin and Devanagari letters
static bool foreign(const std::string &s) {
  for (size_t i = 0; i < s.size();) { const uint8_t a = s[i]; uint32_t c = a; int n = 1; if (a >= 0xF0) { c = a & 7; n = 4; } else if (a >= 0xE0) { c = a & 15; n = 3; } else if (a >= 0xC0) { c = a & 31; n = 2; } for (int k = 1; k < n && i + k < s.size(); k++) c = c << 6 | (s[i + k] & 63); i += n;
    if (c == 0xBF || c == 0xA1 || (c >= 0x370 && c < 0x900) || (c >= 0x980 && c < 0x1E00) || (c >= 0x3000 && c < 0xFE00)) return true; } return false;
}

/// the little signal for "I listen", and then a moment, so that it does not hear itself
void Rowlet::signal_and_wait_() { signal(sound_, 'c'); const uint32_t a = now_ms(); vTaskDelay(pdMS_TO_TICKS(100)); while (sound_.ringing() && now_ms() - a < 700) vTaskDelay(pdMS_TO_TICKS(10)); vTaskDelay(pdMS_TO_TICKS(170)); }

/// Checks whether it is safe right now to start a firmware update. in_talk: the yes came by voice, the update itself waits until the talk is over
bool Rowlet::can_update_(std::string &why, bool in_talk) {
  bool timer_soon = false;
  {
    std::lock_guard<std::mutex> l(m_);
    const uint32_t s_now = now_s_();
    for (const auto &q : timers_.list) {
      if (s_now > 0 && q.end_s <= s_now + 120) { timer_soon = true; break; }
    }
  }
  return Updater::safe_to_start(
    !in_talk && (phase_ != REST || sound_.speaking()),
    ringing_.load(),
    next_.load(),
    timer_soon,
    heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
    online_.load(),
    why);
}

void Rowlet::apply_pending_config_() {
  ParsedConfig p;
  if (!phone_.take_pending_config(p)) return;
  config_.adopt(p, now_s_(), now_ms());
  phone_.set_config_state(config_.version(), config_.blocked_version());
  phone_.ask_state_push();
  config_dirty_ = true; config_meta_dirty_ = true;
  changed_at_ = now_ms(); stale_ = true;
  if (line_.is_open()) { line_.close(); ready_ = false; }
  const std::string msg = "config v" + std::to_string(p.version) + " applied";
  log_("%s", msg.c_str());
  add_note_("action", msg);
}

void Rowlet::record_config_talk_(bool ok) {
  const std::string rb = config_.note_talk_result(ok);
  if (rb.empty()) return;
  phone_.set_config_state(config_.version(), config_.blocked_version());
  phone_.ask_state_push();
  config_dirty_ = true; config_meta_dirty_ = true;
  changed_at_ = now_ms(); stale_ = true;
  log_("%s", rb.c_str());
  add_note_("error", rb);
}

void Rowlet::brain_() {
  while (!online_) { Event e; if (xQueueReceive(events_, &e, pdMS_TO_TICKS(200)) == pdTRUE) signal(sound_, 'f'); }
  for (;;) {
    mac_news_(); apply_pending_config_(); Event e; if (xQueueReceive(events_, &e, pdMS_TO_TICKS(line_.is_open() ? 10 : 100)) == pdTRUE) {
      if (e.what == NAME && trial()) { log_("trial: %s", e.weak ? "it would check silently" : e.last ? "it would listen now (the name came last)" : "it would listen now (the name)"); add_note_("ear", e.weak ? "trial: would check silently" : e.last ? "trial: ear 2 would listen" : "trial: ear 1 would listen"); continue; }
      const bool soft = e.what != TEXT && !e.weak && mac_.plays && mac_.here(); if (soft) mac_.hint("~quiet");                                // the music on the Mac becomes low, so that I hear you
      converse_(e); if (soft || softened_) mac_.hint("~back"); softened_ = false; rest_after_(e.what <= TEXT); continue; }
    if (std::shared_ptr<Wish> *p; xQueueReceive(wishes_, &p, 0) == pdTRUE) { auto w = *p; delete p; wish_(*w); rest_after_(w->cmd == "say" || w->cmd == "tell"); w->done = true; continue; }
    if (line_.is_open()) { Turn t; const int r = line_.hear(40); if (r > 0) message_(t); if (r < 0 || t.leave) { line_.close(); ready_ = false; } }
    // the Mac came or went: what was said about it before is not true any more, so the next talk starts with the new state
    const uint8_t mac = !mac_.known() ? 0 : mac_.here() ? 2 : 1; if (mac == mac_told_) mac_change_ = 0; else if (!mac_change_) mac_change_ = now_ms() | 1; else if (now_ms() - mac_change_ > (mac == 2 ? 200 : 8000)) { mac_told_ = mac; mac_change_ = 0; const char *w = mac == 2 ? "online" : mac ? "offline" : "not connected"; log_("the Mac is %s", w); happened_("mac", std::string("the Mac is ") + w + " now"); add_note_("mac", std::string("Mac is ") + w); }
    ready_for_the_next_();
  }
}

void Rowlet::rest_after_(bool talked) { if (talked) { line_.close(); ready_ = false; stale_ = false; warm_until_ = (now_ms() + WARM) | 1; tried_at_ = 0; try_wait_ = 300; } phase_ = REST; judge_ = false; if (!ringing_) mood_(sound_.muted ? MUTED : online_ ? IDLE : OFFLINE); }

// ---------------------------------------------------------------------------------------------------- what the phone wants
/// gives a wish to the brain and waits for it. false: it did not work, or it took too long
bool Rowlet::wish_soon_(const std::string &cmd, const std::string &arg, uint32_t wait_ms, std::string &reply) {
  auto w = std::make_shared<Wish>(); w->cmd = cmd; w->arg = arg; if (!give_(w)) { reply = "too many wishes at once"; return false; }
  const uint32_t t = now_ms(); while (!w->done && now_ms() - t < wait_ms) vTaskDelay(pdMS_TO_TICKS(20)); if (!w->done) { reply = "Rowlet is busy right now"; return false; } reply = w->reply; return w->ok;
}
bool Rowlet::give_(const std::shared_ptr<Wish> &w) { auto *p = new std::shared_ptr<Wish>(w); if (xQueueSend(wishes_, &p, 0) == pdTRUE) return true; delete p; return false; }
/// does one wish. Runs in the brain, so nothing else uses the lights and the line to Google at the same time
void Rowlet::wish_(Wish &w) {
  log_("the phone: %s %s", w.cmd.c_str(), w.arg.substr(0, 120).c_str()); hushed_ = w.hush; volume_now_(); auto take = [&](const std::string &r) { Json j(r.data(), r.data() + r.size()); w.ok = !j["error"]; w.reply = j[w.ok ? "result" : "error"].text(); for (const char *x : {". Say ", " Say the name"}) if (const size_t i = w.reply.find(x); i != std::string::npos) w.reply.resize(i); };      // hints for Google are nothing for the phone
  const std::string &a = w.arg; Json j(a.data(), a.data() + a.size());
  if (w.cmd == "say" || w.cmd == "tell") { said_last_.clear(); test_text_ = a; wish_next_ = true; mac_hush_ = false; converse_({TEXT, sound_.heard}); wish_next_ = false; w.reply = said_last_; w.ok = !said_last_.empty(); if (!w.ok) w.reply = online_ ? "Google did not answer" : "Rowlet has no internet"; }
  else if (w.cmd == "ac") {                                                    // {"on":true,"temp":24,"mode":"cool","fan":"auto"}, every part may be missing
    std::string q; auto add = [&](const std::string &n, const std::string &v) { q += (q.empty() ? "\"" : ",\"") + n + "\":" + v; }; if (Json v = j["on"]) add("power", v.yes() ? "\"on\"" : "\"off\""); const bool off = j["on"] && !j["on"].yes();
    if (!off) { if (Json v = j["temp"]) add("temperature", std::to_string((int) v.number())); if (Json v = j["mode"]) add("mode", Json::quote(v.text())); if (Json v = j["fan"]) add("fan", Json::quote(v.text())); if (Json v = j["swing_up_down"]) add("swing_up_down", v.yes() ? "true" : "false"); if (Json v = j["swing_sideways"]) add("swing_sideways", v.yes() ? "true" : "false"); } q = "{" + q + "}"; take(climate_(Json(q.data(), q.data() + q.size()))); if (w.ok) happened_("ac", "from the phone: " + w.reply);
  } else if (w.cmd == "timer") {                                               // add|300|Tea|DEVICE|GOAL, edit|ID|{...}, cancel|ID|all|kind:alarm
    const size_t x = a.find('|'), y = x == std::string::npos ? x : a.find('|', x + 1);
    const std::string op = a.substr(0, x);
    const std::string p1 = x == std::string::npos ? "" : a.substr(x + 1, y == std::string::npos ? y : y - x - 1);
    const std::string rest = y == std::string::npos ? "" : a.substr(y + 1);
    Turn t;
    if (op == "add") {
      const size_t z1 = rest.find('|'), z2 = z1 == std::string::npos ? z1 : rest.find('|', z1 + 1);
      const std::string nm = z1 == std::string::npos ? rest : rest.substr(0, z1);
      const std::string dev = z1 == std::string::npos ? "" : (z2 == std::string::npos ? rest.substr(z1 + 1) : rest.substr(z1 + 1, z2 - z1 - 1));
      const std::string goal = z2 == std::string::npos ? "" : rest.substr(z2 + 1);
      std::string q = "{\"seconds\":" + std::to_string(atoi(p1.c_str())) + ",\"label\":" + Json::quote(nm);
      if (!dev.empty()) q += ",\"device\":" + Json::quote(dev);
      if (!goal.empty()) q += ",\"goal\":" + Json::quote(goal);
      q += "}";
      take(act_("set_timer", Json(q.data(), q.data() + q.size()), t));
    } else if (op == "edit") {
      Json ej(rest.data(), rest.data() + rest.size());
      std::string q = "{\"number\":" + std::to_string(atoi(p1.c_str()));
      if (ej["seconds"]) q += ",\"seconds\":" + std::to_string((int) ej["seconds"].number());
      if (ej["delta_s"]) q += ",\"delta_seconds\":" + std::to_string((int) ej["delta_s"].number());
      if (ej["name"]) q += ",\"new_label\":" + Json::quote(ej["name"].text());
      if (ej["device"]) q += ",\"device\":" + Json::quote(ej["device"].text());
      if (ej["goal"]) q += ",\"goal\":" + Json::quote(ej["goal"].text());
      if (ej["why"]) q += ",\"why\":" + Json::quote(ej["why"].text());
      q += "}";
      take(act_("edit_timer", Json(q.data(), q.data() + q.size()), t));
    } else if (op == "cancel") {
      std::string q;
      if (p1 == "all") q = "{\"all\":true}";
      else if (p1.rfind("kind:", 0) == 0) q = "{\"kind\":" + Json::quote(p1.substr(5)) + "}";
      else q = "{\"number\":" + std::to_string(atoi(p1.c_str())) + "}";
      take(act_("cancel_timer", Json(q.data(), q.data() + q.size()), t));
    } else { w.reply = "unknown timer command"; }
    save_timers_if_dirty_();
  } else if (w.cmd == "send") { const size_t x = a.find('|'), y = a.find('|', x + 1); if (x == std::string::npos) { w.reply = "which button?"; } else take(press_(a.substr(0, x), a.substr(x + 1, y == std::string::npos ? y : y - x - 1), y == std::string::npos ? 1 : atoi(a.c_str() + y + 1))); }
  else if (w.cmd == "mac") { mac_hush_ = w.hush; take(ask_mac_(a, "")); }
  else if (w.cmd == "volume") { set_volume_(atoi(a.c_str())); w.ok = true; w.reply = std::to_string(volume_) + " percent"; }
  else if (w.cmd == "mute") { const bool off = a.empty() ? !sound_.muted : a == "1"; sound_.muted = off; log_("microphones %s", off ? "off" : "on"); w.ok = true; w.reply = off ? "the microphones are off" : "the microphones are on"; }
  else if (w.cmd == "talk") { chat_ = a == "1"; cuts_ = 0; w.ok = true; w.reply = chat_ ? "talk mode is on" : "talk mode is off"; if (chat_) { Event e{BUTTON, sound_.heard}; xQueueSend(events_, &e, 0); } }
  else if (w.cmd == "model") model_choice_(a, w);
  else if (w.cmd == "config") {
    if (a == "normal") {
      config_.reset_normal(phone_.seen_config_version());
      phone_.set_config_state(0, config_.blocked_version());
      phone_.ask_state_push();
      config_dirty_ = true; config_meta_dirty_ = true;
      changed_at_ = now_ms(); stale_ = true;
      if (line_.is_open()) { line_.close(); ready_ = false; }
      add_note_("action", "config reset to normal");
      w.ok = true; w.reply = "settings reset to normal";
    } else if (a == "check") {
      phone_.ask_config_check(); w.ok = true; w.reply = "checking for new settings";
    } else if (a.empty() || a == "status") {
      w.ok = true; w.reply = config_.status_json();
    } else {
      w.reply = "unknown config command";
    }
  }
  else if (w.cmd == "update") {
    if (a == "check") {
      phone_.ask_update_check(); w.ok = true; w.reply = "checking for updates";
    } else if (a == "status" || a.empty()) {
      w.ok = true; w.reply = phone_.update_status_json();
    } else {
      // Must be an explicit version number from the owner's tap in the app
      char *end = nullptr;
      const unsigned long ver = strtoul(a.c_str(), &end, 10);
      if (!end || *end != '\0' || ver == 0 || ver > 1000000000UL) {
        w.reply = "bad update version";
      } else {
        std::string rep;
        w.ok = phone_.request_update_install((uint32_t) ver, rep);
        w.reply = rep;
      }
    }
  }
  else if (w.cmd == "line") { line_.close(); ready_ = false; warm_until_ = (now_ms() + WARM) | 1; tried_at_ = 0; try_wait_ = 300; w.ok = online_; w.reply = w.ok ? "a new line to Google" : "no internet"; }
  else if (w.cmd == "press") { button(false); w.ok = true; } else if (w.cmd == "silent") { quiet_test_ = a == "1"; w.ok = true; } else if (w.cmd == "ping") { w.ok = true; w.reply = "pong"; }
  else if (w.cmd == "restart") { restart_at_ = (now_ms() + 1500) | 1; w.ok = true; w.reply = "Rowlet restarts now"; }
  else w.reply = "I do not know this command: " + w.cmd;
  if (w.hush && !sound_.speaking() && !ringing_) sound_.stop_notes(); hushed_ = false; volume_now_();
}

/// the person chooses the model that answers, or "auto": then Rowlet takes the quickest one that has not reached its limit
void Rowlet::model_choice_(const std::string &a, Wish &w) {
  int c = a.empty() || a == "auto" ? -1 : -2; for (int i = 0; i < 3; i++) if (low(a) == TALKERS[i].id || low(a) == low(TALKERS[i].tag)) c = i; if (c == -2) { w.reply = "I do not know this model"; return; }
  choice_ = c; save_("talker", c < 0 ? "" : std::to_string(c + 1)); if (c >= 0) TALKERS[c].rest_until = TALKERS[c].rest = 0; line_.close(); ready_ = false; warm_until_ = (now_ms() + WARM) | 1; tried_at_ = 0; try_wait_ = 300;
  w.ok = true; w.reply = c < 0 ? "I choose the model myself now" : std::string("I answer with ") + TALKERS[c].id + " now";
}
/// which model answers, which ones rest because their limit is reached, and how many answers each gave today. Google does not tell how much of this limit is left
std::string Rowlet::answers_text_() {
  const uint32_t t = now_ms(), s = now_s_(); auto free = [&](const Model &m) { return !m.rest_until || (int32_t) (t - m.rest_until) >= 0; }; const int c = choice_; int now = c >= 0 && free(TALKERS[c]) ? c : 0; if (c < 0 || !free(TALKERS[c])) { while (now < 2 && !free(TALKERS[now])) now++; if (talk_model_ && free(*talk_model_) && c < 0) now = talk_model_ - TALKERS; }
  std::string o = std::string(",\"answers\":{\"choice\":\"") + (c < 0 ? "auto" : TALKERS[c].id) + "\",\"now\":\"" + TALKERS[now].id + "\",\"models\":["; for (int i = 0; i < 3; i++) { const Model &m = TALKERS[i]; char b[180]; snprintf(b, sizeof(b), "%s{\"id\":\"%s\",\"tag\":\"%s\",\"free\":%s,\"until\":%u,\"today\":%u}", i ? "," : "", m.id, m.tag, free(m) ? "true" : "false", free(m) ? 0u : (unsigned) (s + (m.rest_until - t) / 1000), (unsigned) answers_today(i, s)); o += b; } return o + "]}";
}

/// Every talk is a new one for Google. So that this costs no time, the line for the next talk is opened right after the last one, with everything that is true now.
/// If something changes in the meantime (somebody uses a remote control, the Mac goes to sleep), it is opened again
void Rowlet::ready_for_the_next_() {
  if (!google_ok_ && online_ && !warm_until_ && phone_.update_unproven()) { warm_until_ = (now_ms() + 170000) | 1; log_("a new program: it tries the line to Google"); }
  if (!warm_until_) return; const uint32_t t = now_ms(); if ((int32_t) (t - warm_until_) > 0) { warm_until_ = 0; if (line_.is_open()) line_.close(); ready_ = false; return; }
  if (line_.is_open() && stale_ && t - changed_at_ > 1500) { line_.close(); ready_ = false; }
  if (line_.is_open() || !online_ || key_.empty() || ringing_ || t - tried_at_ < try_wait_) return; tried_at_ = t; stale_ = false; Turn n; n.clear = 84 - sound_.ears.quiet; ahead_ = true; const bool ok = connect_(n); ahead_ = false; tried_at_ = now_ms(); try_wait_ = ok ? 2000 : std::min<uint32_t>(120000, std::max<uint32_t>(8000, try_wait_ * 3));
}

/// something happened without a talk: it belongs to the memory too
void Rowlet::happened_(const std::string &kind, const std::string &what) { if (kind == "timer") add_note_("timer", what); const uint32_t s = now_s_(); { std::lock_guard<std::mutex> l(m_); memory_.event(s, kind, what); } changed_at_ = now_ms(); stale_ = true; }

/// does the answer say that something was done, after a wish (not after a question)?
static bool claims(const std::string &heard, const std::string &said) {
  const std::string h = low(heard), s = low(said), first = h.substr(0, 34); if (h.size() < 5 || s.empty() || s.find_last_of('?') != std::string::npos) return false;
  for (const char *w : {"what", "who ", "when ", "where", "why", "which", "how ", "did ", " is ", " are ", "do you", "does ", "tell ", "summar", "explain", "\u0915\u094d\u092f\u093e", "\u0915\u093f\u0924", "\u092c\u0924\u093e"}) if (has(first, w)) return false;
  for (const char *w : {"done", "is now", "now at", " set ", "turned", "switched", "start", "in a moment", "right now", "making", "playing", "stopp", "paus", "louder", "quieter", "lower", "increas", "decreas", "kar diya", "kar di", "\u0939\u094b \u0917\u092f\u093e", "\u0915\u0930 \u0926\u093f\u092f\u093e", "\u0915\u0930 \u0926\u0940"}) if (has(s, w)) return true; return false;
}
/// sometimes the model says "done" and forgets to do it. Then it is told so, without a sound, and does it now
void Rowlet::mend_(Turn &t) {
  if (!ready_ || !line_.is_open()) return; log_("it said so, but it did nothing. Once more, without a sound"); Turn n; n.what = TEXT; n.sent = n.over = n.started = n.mute = true; n.heard = t.heard; n.t_sent = now_ms();
  if (!line_.say("{\"realtimeInput\":{\"text\":" + Json::quote("This is a check by Rowlet's program, nobody said it: you told the person that it is done, but you called no action, so nothing has happened. Call the right action for the last wish now, once. Say nothing.") + "}}")) return;
  while (now_ms() - n.t_sent < 6000 && n.calls.empty() && !n.done && !uxQueueMessagesWaiting(events_)) { const int r = line_.hear(20); if (r < 0) { ready_ = false; break; } if (r > 0 && message_(n) < 0) break; }
  if (n.calls.empty()) log_("nothing came"); else { t.calls = n.calls; t.did = n.did; t.t_action = n.t_action; }
}

// ---------------------------------------------------------------------------------------------------- one talk
void Rowlet::converse_(Event e) {
  if (ringing_ && !e.weak && e.what != TEXT) { stop_ring_("somebody called"); if (e.what == BUTTON || e.what == WHISTLE) { person_at_ = now_ms(); return; } }
  if (e.what == TEACH) { teach_(); return; }
  if (e.what == AIM) { aim_(aim_next_.exchange(0)); return; }
  if (e.what == PRESS) { const size_t a = test_text_.find('|'), b = test_text_.find('|', a + 1); if (a != std::string::npos && b != std::string::npos) { const size_t c = test_text_.find('|', b + 1); const int n = atoi(test_text_.c_str() + b + 1), g = c == std::string::npos ? 0 : atoi(test_text_.c_str() + c + 1), old = step_gap_; if (g) step_gap_ = g; const int i = find_(test_text_.substr(0, a), test_text_.substr(a + 1, b - a - 1)); if (i >= 0) { const bool ok = n < 0 ? send_(i, 1, -n) : send_(i, n); log_("test: %d times, gap %d: %s", n, (int) step_gap_, ok ? "sent" : "not sent"); } step_gap_ = old; } test_text_.clear(); return; }
  if (e.what == SPEED) { Block b; const uint32_t t = now_ms(); const int r = web_.ask("speed.cloudflare.com", "/__down?bytes=600000", "", nullptr, b, 700000); const uint32_t ms = now_ms() - t; log_("internet: %u bytes in %u ms, %u kB a second (answer %d)", (unsigned) b.n, (unsigned) ms, (unsigned) (b.n / std::max<uint32_t>(ms, 1)), r); return; }
  if (e.what == BUTTON && sound_.speaking()) { sound_.hush(); return; }
  if (key_.empty()) { if (e.weak) return; log_("no key yet"); add_note_("ear", "ear hit dropped: no key"); note_("KEY IS MISSING"); feel_(CONFUSED, 3000); signal(sound_, 'f'); vTaskDelay(pdMS_TO_TICKS(3000)); note_(""); return; }
  if (!online_) { if (e.weak) return; add_note_("ear", "ear hit dropped: offline"); feel_(SAD, 2500); signal(sound_, 'f'); return; }
  for (bool again = true; again;) {
    again = false; Turn t; t.what = e.what; t.weak = e.weak != 0; weak_turn_ = t.weak; t.t_name = now_ms(); if (!t.weak) sound_.hush(); if (e.what == TEXT) { t.tell = tell_next_; tell_next_ = false; } if (!t.weak && (e.what != TEXT || wish_next_)) { person_at_ = now_ms(); if (e.what != TEXT) stop_ring_("somebody called"); }
    // a call with the name: what was said since a second before belongs to it, so that nothing of "Lexa, turn on ..." is lost
    t.from = t.pos = e.pos - (e.what == NAME ? 17600 : e.what == AGAIN ? 1600 : 0); bool asked = e.what != NAME || (rang_at_ && (int32_t) (now_ms() - rang_at_) < 300); uint32_t goes_on = 0; t.bell = asked && e.what == NAME;      // asked: nobody has to be asked "yes?". Also not somebody who only wanted to stop the bell of a timer
    if (e.what == NAME && e.back) {                                            // "play some music, Lexa": the sentence before the name goes along. Not what Rowlet said itself, and not the wish before this one
      uint32_t from = e.pos - e.back * 16 - 4000; for (const uint32_t edge : {own_pos_.load(), end_pos_.load()}) if ((int32_t) (edge - from) > 0 && (int32_t) (e.pos - edge) > 0) from = edge;
      if ((int32_t) (t.from - from) > 4800) { t.from = t.pos = from; t.before = (e.pos - from) / 16; }
    }
    if (e.what == TEXT) { t.over = t.started = t.sent = true; std::swap(t.text, test_text_); t.t_over = now_ms(); if (wish_next_) { wish_next_ = false; t.wish = true; t.hush = hushed_; t.heard = t.text; } }
    else if (e.last == 1) { t.over = t.tail = true; t.end = sound_.heard; t.t_over = now_ms(); end_pos_ = t.end; if (!t.weak) { phase_ = WAITING; mood_(THINK); feel_(NOTICE, 320); } }      // it is quiet since the name: the sentence is over. Weak hit stays invisible until name_in(heard)
    else { const bool song = e.what == NAME && mac_.plays && mac_.here(); listen_least_ = song ? (now_ms() + config_.music_listen_ms()) | 1 : 0;
      verdict_ = Sentence::WAITING; listen_first_ = e.what == NAME ? (song ? 2600 : t.before && !e.last ? LAST_WAIT : 1700) : chat_ ? 12000 : 6000; if (e.what == WHISTLE || e.what == BUTTON) { phase_ = LISTENING; mood_(LISTEN); feel_(NOTICE, 320); signal_and_wait_(); t.from = t.pos = sound_.heard; }      // the end of a whistle and its own signal are no sentence
      listen_start_ = true; phase_ = LISTENING; mood_(LISTEN); if (e.what == NAME) feel_(NOTICE, 320); }
    t.clear = e.clear >= 0 ? e.clear : 84 - sound_.ears.quiet; if (ready_ && t.what != TEXT && t.clear < CLEAR && talk_model_ == TALKERS && choice_ < 0) { line_.close(); ready_ = false; }     // too noisy for the model on this line
    log_("talk starts (%s), %.0f dB louder than the room", e.what == NAME ? t.weak ? "weak hit, silent check" : e.last == 1 ? "the name came last" : e.last == 2 ? "the name, and it goes on" : t.before ? "name, with the sentence before it" : "name" : e.what == WHISTLE ? "whistle" : e.what == BUTTON ? "button" : e.what == TEXT ? "text" : "goes on", t.clear);
    for (;;) {
      // called again, or the button
      Event n; if (xQueueReceive(events_, &n, 0) == pdTRUE) {
        if (n.what == BUTTON) { log_("stopped by the button"); sound_.hush(); if (t.sent && !t.done) { line_.close(); ready_ = false; } weak_turn_ = false; chat_ = false; return; }
        if (t.weak && (n.what == NAME || n.what == WHISTLE || n.what == TEXT)) { log_("weak hit superseded"); line_.close(); ready_ = false; weak_turn_ = false; e = n; again = true; break; }
        if (t.over && (n.what == NAME || n.what == WHISTLE || n.what == TEXT)) { log_("called again"); sound_.hush(); hushed_ = false; e = n; again = true; break; }
      }
      if (std::shared_ptr<Wish> *p; t.sent && !t.wish && xQueuePeek(wishes_, &p, 0) == pdTRUE && (*p)->cmd != "say" && (*p)->cmd != "tell" && (*p)->cmd != "talk") { xQueueReceive(wishes_, &p, 0); auto w = *p; delete p; w->hush = false; wish_(*w); w->done = true; if (!t.weak) mood_(t.sound ? SPEAK : THINK); continue; }      // somebody taps on the phone while Rowlet talks
      if (chat_ && t.sound && !t.silent && sound_.speaking() && sound_.ears.interrupts && cuts_ < 2) { cuts_ = now_ms() - t.t_sound < 1500 ? cuts_ + 1 : 0; log_("interrupted: %.0f dB over %.0f%s", sound_.ears.level, sound_.ears.rest, cuts_ == 2 ? ". Two times right at the beginning: perhaps it hears itself. In this talk it speaks to the end now" : ""); sound_.hush(); e = {AGAIN, sound_.heard - 8000}; again = true; break; }   // in a real talk it stops when somebody starts to speak
      // nothing seemed to come after the name, but now somebody goes on speaking: then all of it is the wish. The sound is still there, so nothing is lost
      if (t.tail && !t.weak && !t.t_action && !t.done && !sound_.making_sound() && now_ms() - t.t_over < 3500) { if (!sound_.ears.speaking()) goes_on = 0; else if (!goes_on) goes_on = now_ms() | 1; if (goes_on && now_ms() - goes_on > 110) { sound_.hush(); log_("somebody goes on speaking"); line_.close(); ready_ = false; e.last = 2; again = true; break; } }
      // is the sentence over?
      if (!t.over && !listen_start_) {
        const int v = verdict_; if (v == Sentence::DONE) { t.over = true; t.end = over_at_; end_pos_ = t.end; t.t_over = now_ms(); phase_ = WAITING; mood_(THINK); log_("sentence over, %d numbers not sent yet", (int) (t.end - t.pos)); }
        else if (v == Sentence::NOTHING) {
          if (asked) { log_("nobody said anything"); add_note_("ear", "ear hit: nothing said after name"); chat_ = false; if (t.started) { line_.close(); ready_ = false; } return; }
          if (t.before && !e.last) { t.over = t.tail = true; t.end = over_at_; end_pos_ = t.end; t.t_over = now_ms(); phase_ = WAITING; mood_(THINK); log_("nothing came after the name: the sentence before it counts, %.1f s", t.before / 1000.0f); continue; }
          asked = true; signal_and_wait_(); t.pos = sound_.heard; verdict_ = Sentence::WAITING; listen_first_ = 5000; listen_least_ = 0; listen_start_ = true;                     // only "Lexa": it shows that it listens, and waits
        }
      }
      // the line to Google
      if (!ready_ && !connect_(t)) { if (t.weak) { weak_turn_ = false; return; } if (t.over || !online_) { if (online_ && !key_.empty()) record_config_talk_(false); if (!pet_failed_shown_()) feel_(CONFUSED, 3000); signal(sound_, 'f'); return; } vTaskDelay(pdMS_TO_TICKS(300)); if (++t.tries > 4) { if (online_ && !key_.empty()) record_config_talk_(false); signal(sound_, 'f'); return; } continue; }
      if (!t.t_ready) t.t_ready = now_ms();
      if (!t.text.empty()) { line_.say("{\"realtimeInput\":{\"text\":" + Json::quote(t.text) + "}}"); t.t_sent = now_ms(); t.text.clear(); phase_ = WAITING; mood_(THINK); }
      if (!t.sent && !send_audio_(t)) { ready_ = false; continue; }
      // what comes back
      line_.calm = sound_.waiting_ms() > 4000 ? 25 : 0; const int r = line_.hear(t.sent ? 20 : 4);
      if (r > 0) { const int m = message_(t); if (m < 0) { if (t.weak) { weak_turn_ = false; line_.close(); ready_ = false; return; } sound_.hush(); if (!t.called || (t.tail && !name_in(t.heard))) return; e = {BUTTON, sound_.heard}; again = true; break; } }      // only the name was meant: it shows that it listens
      if (r < 0) {
        ready_ = false; log_("line closed: %d %s", line_.code, line_.why.c_str());
        if (t.weak) { weak_turn_ = false; return; }
        if (t.sound || t.done) { t.done = true; sound_.end(); } else if (++t.tries > 2 || t.what == TEXT) { add_note_("error", "line closed: " + line_.why); record_config_talk_(false); feel_(CONFUSED, 3000); signal(sound_, 'f'); return; } else { if (has(line_.why, "quota")) rest_(*talk_model_, 60000); t.pos = t.from; t.started = t.sent = false; continue; }     // everything once more
      }
      if (t.sound && phase_ != ANSWERING && !t.silent) { phase_ = ANSWERING; mood_(SPEAK); }
      if (t.wait_until && !t.done && (int32_t) (now_ms() - t.wait_until) > 0) { t.done = true; sound_.end(); }   // an action was done and nothing more is said about it
      // a long sentence takes Google longer. "not heard" says nothing about the limit of a model: it only waits a minute (tired), and never all of them at once (see connect_)
      const uint32_t heard_ms = (t.end - t.from) / 16, patience = std::min<uint32_t>(config_.patience_max_ms(), (t.began ? config_.patience_began_ms() : config_.patience_ms()) + (heard_ms > 4000 && heard_ms < 60000 ? (heard_ms - 4000) * 2 / 5 : 0));
      if (t.sent && !t.alive && !t.sound && !t.done && t.what != TEXT && now_ms() - t.t_sent > patience && t.tries < 3) {
        log_("%s did not hear it, the next one (%s)", talk_model_->id, line_.left().c_str()); t.tries++; line_.close(); ready_ = false; tired_(*talk_model_); t.pos = t.from; t.started = t.sent = t.began = false; continue;
      }
      if (t.sound && !t.done && sound_.waiting_ms() == 0 && now_ms() - t.t_last > 6000) { log_("the answer stopped in the middle"); t.done = true; sound_.end(); }
      if (t.sent && !t.sound && !t.done && !t.wait_until && now_ms() - std::max(t.t_sent, line_.used) > (t.t_action ? 14000 : 7000)) {
        log_("no answer (%s)", line_.left().c_str()); line_.close(); ready_ = false; if (t.weak) { weak_turn_ = false; return; } if (!t.t_action && t.what != TEXT && ++t.tries < 3) { tired_(*talk_model_); t.pos = t.from; t.started = t.sent = t.began = false; continue; } add_note_("error", "no answer from model"); record_config_talk_(false); feel_(CONFUSED, 3000); signal(sound_, 'f'); return;
      }
      if (t.done && !sound_.speaking()) break;
    }
    if (again) continue;
    if (t.weak) { weak_turn_ = false; line_.close(); ready_ = false; return; }
    weak_turn_ = false;
    if (t.leave) { line_.close(); ready_ = false; }
    {
      char b[420]; snprintf(b, sizeof(b), "{\"model\":\"%s\",\"line_ready_ms\":%d,\"spoken_ms\":%d,\"sent_ms\":%d,\"action_ms\":%d,\"first_sound_ms\":%d,\"heard\":", talk_model_ ? talk_model_->id : "", (int) (t.t_ready - t.t_name), (int) (t.t_over - t.t_name), t.t_sent ? (int) (t.t_sent - t.t_over) : -1, t.t_action ? (int) (t.t_action - t.t_sent) : -1, t.t_sound ? (int) (t.t_sound - t.t_sent) : -1);
      std::lock_guard<std::mutex> l(m_); last_ = std::string(b) + Json::quote(t.heard) + ",\"said\":" + Json::quote(t.said) + "}";
    }
    if (t.sound && talk_model_) count_answer(talk_model_ - TALKERS, now_s_()); record_config_talk_(t.sound || !t.calls.empty() || t.silent); said_last_ = t.said; log_("heard '%s' said '%s' | ready %d ms, over %d ms, first sound %d ms after it was sent", t.heard.c_str(), t.said.c_str(), (int) (t.t_ready - t.t_name), (int) (t.t_over - t.t_name), t.t_sound ? (int) (t.t_sound - t.t_sent) : -1);
    if (t.sound && t.numbers && talk_model_) { log_("voice: %.1f s came in %.1f s, pieces up to %d ms late, reserve %u ms, %u gaps. Its own voice arrives with %.0f dB, %.0f dB below the speaker are left", t.numbers / 24000.0f, (t.t_piece - t.t_sound) / 1000.0f, t.uneven, (unsigned) talk_model_->uneven + 70, (unsigned) (sound_.late - t.late), sound_.ears.own_top, -sound_.ears.leak); if (t.numbers > 24000) talk_model_->uneven = std::min<uint32_t>(930, std::max<uint32_t>(150, t.uneven > (int) talk_model_->uneven ? t.uneven : (talk_model_->uneven * 3 + t.uneven) / 4)); }
    if (t.calls.empty() && (t.what != TEXT || t.wish) && claims(wish_of_(t), t.said)) mend_(t);
    after_(t); remember_talk_(t); { std::unique_lock<std::mutex> l(m_); if (!teach_names_.empty()) { l.unlock(); teach_(); return; } } if (aim_next_) { aim_(aim_next_.exchange(0)); return; }
    const bool question = !t.said.empty() && t.said.find_last_of('?') != std::string::npos && t.said.find_last_of('?') + 3 > t.said.size();
    if (((question && t.what != TEXT) || chat_) && !t.silent) { vTaskDelay(pdMS_TO_TICKS(120)); e = {AGAIN, sound_.heard}; again = true; }            // Rowlet has asked something, or it is a real talk: nobody has to say the name now
  }
}

/// a little more than two times louder: Google hears a voice in noise better then. What would be too loud is pressed together softly
static void louder(int16_t *x, size_t n) { for (size_t i = 0; i < n; i++) { float v = x[i] * 2.2f; const float a = fabsf(v); if (a > 20000) v = copysignf(20000 + 12000 * tanhf((a - 20000) / 12000), v); x[i] = (int16_t) v; } }

/// sends what was said since the last time, in pieces of 40 ms, or of 200 ms when there is much to catch up. False: the line is broken
bool Rowlet::send_audio_(Turn &t) {
  static auto *x = (int16_t *) heap_caps_malloc(6400, MALLOC_CAP_SPIRAM); static auto *b = (char *) heap_caps_malloc(8800, MALLOC_CAP_SPIRAM); static const char HEAD[] = "{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
  if (!t.started) { if (!line_.say("{\"realtimeInput\":{\"activityStart\":{}}}")) return false; t.started = true; }
  for (int k = 0; k < 4; k++) {
    const uint32_t to = t.over ? t.end : sound_.heard.load(); const int32_t left = to - t.pos; if (left < 640 && !(t.over && left > 0)) break;
    const size_t n = sound_.get(t.pos, x, left >= 3200 ? 3200 : std::min<int32_t>(640, left)); if (!n) { t.pos = to; break; } louder(x, n); size_t p = sizeof(HEAD) - 1; memcpy(b, HEAD, p); p += to_base64((const uint8_t *) x, n * 2, b + p); memcpy(b + p, "\"}}}", 4); if (!line_.say(b, p + 4)) return false; t.pos += n;
  }
  if (t.over && (int32_t) (t.end - t.pos) <= 0) { if (!line_.say("{\"realtimeInput\":{\"activityEnd\":{}}}")) return false; t.sent = true; t.alive = false; t.t_sent = now_ms(); std::string v; for (uint32_t p = t.from; (int32_t) (t.end - p) >= 3200 && v.size() < 90; p += 3200) { size_t n = sound_.get(p, x, 3200); double s = 1; for (size_t i = 0; i < n; i++) s += (double) x[i] * x[i]; char c[8]; snprintf(c, 8, " %d", (int) (123 + 10 * log10(s / std::max<size_t>(1, n) / 1073741824.0))); v += c; }
    log_("all sent, %.2f s, loudness%s", (t.end - t.from) / 16000.0f, v.c_str()); }
  return true;
}

/// opens the line with the first model that has not reached its limit
bool Rowlet::connect_(Turn &t) {
  static const int CALM[] = {0, 1, 2}, NOISY[] = {1, 2, 0};
  int order[4], n = 0; const int first = choice_; if (first >= 0) order[n++] = first; for (int i : t.clear < CLEAR ? NOISY : CALM) if (i != first) order[n++] = i;      // the model that the person has chosen comes first. If it has reached its limit, the others help out
  line_.calm = 0; for (int k = 0; k < n; k++) { const int i = order[k];
    if (only_ >= 0 && i != only_) continue; Model &m = TALKERS[i]; if (ahead_ && events_ && uxQueueMessagesWaiting(events_)) return false; if (m.rest_until && (int32_t) (now_ms() - m.rest_until) < 0) continue; talk_model_ = &m; model_(m.tag); const uint32_t a = now_ms(); if (!line_.open(HOST)) { log_("%s", line_.why.c_str()); return false; }
    const uint32_t b = now_ms(); if (!line_.talk(LIVE, "x-goog-api-key: " + key_ + "\r\n")) { log_("%s", line_.why.c_str()); return false; }
    greet_(m); const uint32_t c = now_ms(); int r = 0; while (r == 0 && now_ms() - c < 9000) r = line_.hear(100);
    if (r > 0 && Json(line_.message().p, line_.message().p + line_.message().n)["setupComplete"]) { ready_ = true; google_ok_ = true; m.rest = 0; log_("line open%s: %s, secure after %u ms, ready after %u ms", ahead_ ? " for the next talk" : "", m.id, (unsigned) (b - a), (unsigned) (now_ms() - a)); return true; }
    log_("%s refused: %d %s", m.id, line_.code, line_.why.c_str()); const std::string w = line_.why; line_.close();
    if (has(w, "API key") || has(w, "key not valid")) { if (!weak_turn_) note_("KEY DOES NOT WORK"); return false; } rest_(m, has(w, "quota") ? 60000 : 20000);
  }
  { bool any = false; for (Model &m : TALKERS) if (m.tired && (only_ < 0 || &m == &TALKERS[only_])) { m.tired = false; m.rest_until = 0; any = true; } if (any && !t.anew) { t.anew = true; log_("no model is left, so those that only did not hear it get another chance"); const bool r = connect_(t); t.anew = false; return r; } }
  log_("all models have reached their limit"); add_note_("error", "all models reached limit"); if (ahead_ || weak_turn_) return false; mood_(LIMIT); note_("LIMIT REACHED"); vTaskDelay(pdMS_TO_TICKS(2500)); note_(""); return false;
}
void Rowlet::tired_(Model &m) { m.tired = true; m.rest_until = (now_ms() + 60000) | 1; }
void Rowlet::rest_(Model &m, uint32_t ms) { m.tired = false; m.rest = std::min<uint32_t>(std::max(ms, m.rest * 3), 3600000); m.rest_until = now_ms() + m.rest; if (!m.rest_until) m.rest_until = 1; log_("%s rests for %u s", m.id, (unsigned) (m.rest / 1000)); }
bool Rowlet::pet_failed_shown_() { std::lock_guard<std::mutex> l(m_); return pet_.mood == LIMIT || pet_.mood == OFFLINE; }

/// the first message to Google: which model, which voice, the rules, and everything it should know right now
bool Rowlet::greet_(const Model &m) {
  const std::string r = now_text_(); Block b; b.need(24000); b.add(std::string("{\"setup\":{\"model\":\"models/") + m.id + "\",\"generationConfig\":{\"responseModalities\":[\"AUDIO\"],\"speechConfig\":{\"voiceConfig\":{\"prebuiltVoiceConfig\":{\"voiceName\":" + Json::quote(voice_) + "}}}},\"systemInstruction\":{\"parts\":[{\"text\":\"");
  for (const char *p : {config_.rules(), r.c_str()}) for (; *p; p++) { if (*p == '"' || *p == '\\') b.add("\\", 1); if (*p == '\n') b.add("\\n", 2); else b.add(p, 1); }
  b.add(std::string("\"}]},\"tools\":")); b.add(ACTIONS, strlen(ACTIONS)); b.add(std::string(",\"realtimeInputConfig\":{\"automaticActivityDetection\":{\"disabled\":true}},\"inputAudioTranscription\":{},\"outputAudioTranscription\":{}}}")); return line_.say(b.p, b.n);
}

/// how the devices are called when somebody speaks about them
static std::string nice(const std::string &d) { return d == "THEATRE" ? "home theatre" : d == "MAC" ? "Mac" : d == "ROWLET" ? "own voice" : d == "AC" ? "AC" : low(d); }

static std::string capital(std::string s) { if (!s.empty()) s[0] = toupper((unsigned char) s[0]); return s; }
/// music that should end
static bool stops_music(const TimerItem &t) { return t.kind == TimerKind::MAC && (t.goal.empty() ? t.wish != "on" : has_any(low(t.goal), {"pause", "stop", "off", "quiet", "mute"})); }
/// the power of a device: 1 on, 0 off, -1: the timer is for something else
static int power_wish(const TimerItem &t) {
  const std::string g = low(t.goal); if (t.wish == "off" || has(g, "off") || g == "stop") return 0; if (g == "on" || g == "start" || has(g, "switch on") || has(g, "turn on") || g == "power on") return 1;
  return g.empty() || g == "power" ? t.wish == "on" ? 1 : 0 : -1;
}
/// what the AC should do at the end of a timer, for climate_: "off", "24", "cool 24", "dry", "fan 3". Empty: not understood
static std::string ac_wish(const TimerItem &t) {
  const int p = power_wish(t); if (p >= 0) return p ? "{\"power\":\"on\"}" : "{\"power\":\"off\"}"; const std::string g = low(t.goal); std::string q; auto add = [&](const std::string &x) { q += (q.empty() ? "" : ",") + x; };
  for (size_t i = 0; i < g.size(); i++) if (isdigit((unsigned char) g[i])) { const int n = atoi(g.c_str() + i); if (n >= 16 && n <= 30) add("\"temperature\":" + std::to_string(n)); else if (n >= 1 && n <= 5 && has(g, "fan")) add("\"fan\":\"" + std::to_string(n) + "\""); while (i < g.size() && isdigit((unsigned char) g[i])) i++; }
  if (has(g, "dry")) add("\"mode\":\"dry\""); else if (has(g, "fan only")) add("\"mode\":\"fan only\""); else if (has(g, "cool")) add("\"mode\":\"cool\""); if (has(g, "auto")) add("\"fan\":\"auto\""); return q.empty() ? "" : "{" + q + "}";
}
/// what a timer does at its end, in words that fit after "I": "switch the AC off", "stop the music"
static std::string task_of(const TimerItem &t) {
  const int p = power_wish(t); int want = 0; if (t.kind == TimerKind::MAC) return stops_music(t) ? "stop the music" : has_any(low(t.goal), {"play", "open", "show", "search"}) ? t.goal : "start the music";
  if (t.kind != TimerKind::DEVICE) return "ring"; if (Timers::is_temp_goal(t, want)) return "set the AC to " + std::to_string(want) + " degrees"; if (p >= 0 && (t.device == "AC" || t.device == "THEATRE")) return "switch the " + nice(t.device) + (p ? " on" : " off");
  return t.device == "AC" ? "set the AC to " + t.goal : "press " + t.goal + " on the " + nice(t.device);
}
/// the same very short, for the display: "AC OFF"
static std::string task_short(const TimerItem &t) { const int p = power_wish(t); return t.kind == TimerKind::MAC ? stops_music(t) ? "MUSIC OFF" : "MUSIC ON" : t.device + " " + (p >= 0 ? p ? "ON" : "OFF" : t.goal); }

static std::string percent_of(const Device &d) { return std::to_string((int) lround(100.0 * d.level / std::max(1, d.steps))); }

/// everything that is true now, and what happened in the last hour
std::string Rowlet::now_text_() {
  std::string r; r.reserve(7000); r = "\nRIGHT NOW\n- "; const uint32_t s = now_s_(); auto n = time_(); if (n.is_valid()) r += "It is " + n.strftime("%A, %d %B %Y, about %H:%M") + " (for the exact time call get_time). "; r += "Home is in " + place_ + "."; if (!people_.empty()) r += " " + people_;
  if (!call_me_.empty()) r += "\n- Call the person \"" + call_me_ + "\". Say it in almost every answer, mostly at the start: \"OK " + call_me_ + ", ...\", \"Sure " + call_me_ + "\", \"Done " + call_me_ + "\". This is important to them.";
  if (next_) r += "\n- A timer is just over, and in a second your program does this by itself: " + task_of(next_due_) + ". If the person does not want it, call cancel_timer at once, before you speak.";
  if (rang_at_ && (int32_t) (now_ms() - rang_at_) < 60000) { std::lock_guard<std::mutex> l(m_); r += "\n- " + capital(rang_) + " rang until a moment ago. The person has stopped it by calling you: it is off, and nothing is left to do. If they say only your name (it may be written wrongly, like Lecon), call the action stop. If they say stop, okay, thanks, or that you can close the timer: say only OK, without an action."; }
  if (mac_.here() && find_("THEATRE", "power") >= 0) r += std::string("\n- The home theatre and the Mac are ") + (mac_.theatre ? "connected by Bluetooth" : start_wait_ || connect_soon_ ? "just connecting, this takes some seconds" : "not connected with each other now") + ".";
  if (const std::string o = mac_.open(); !o.empty()) r += "\n- Open on the Mac at this moment: " + o; if (const std::string w = mac_.paused(); !w.empty()) r += "\n- On the Mac a song waits, paused: " + w + ". \"Play the music\" and \"go on\" mean this one.";
  r += std::string("\n- The Mac: ") + (!mac_.known() ? "not connected yet" : !mac_.here() ? "offline at this moment" : mac_.plays ? "online. It plays music from YouTube now" + (mac_.title().empty() ? "" : ": \"" + mac_.title() + "\"") + (mac_.theatre ? ", and the sound comes out of the home theatre" : ", and the sound comes out of the Mac itself") : "online, the Rowlet app runs on it. It plays nothing now"); r += "\n- Learned buttons: " + buttons_text_() + "\n";
  std::string list; { std::lock_guard<std::mutex> l(m_); for (auto &d : devices_) if (!d.shows.empty() || d.level >= 0) {
      const HomeDevice *hd = home_.find(d.name);
      const std::string hs = hd && hd->sure != Sure::UNKNOWN && hd->sure != Sure::SURE ? std::string(" [") + sure_name(hd->sure) + ", " + source_name(hd->source) + "]" : (hd && hd->since && s >= hd->since ? " [since " + std::to_string((s - hd->since) / 60) + "m]" : "");
      r += "- The " + nice(d.name) + ": " + (d.name == "AC" ? (hd && hd->sure == Sure::NOT_SURE ? "not sure if on, last thought " : hd && hd->sure == Sure::PROBABLY ? "probably " : "") + low(d.shows) + (is_number(d.shows) ? " degrees" : "") : (d.shows.empty() ? "not known if it is on" : (hd && hd->sure == Sure::NOT_SURE ? "not sure if on" : (hd && hd->sure == Sure::PROBABLY ? "probably " : "") + low(d.shows))) + (d.name == "THEATRE" && by_mac_() ? (mac_.vol >= 0 ? ", loudness " + std::to_string((int) mac_.vol) + " percent" : "") : d.level >= 0 ? ", loudness " + percent_of(d) + " percent" : "") + (d.muted ? ", muted" : "")) + hs + "\n";
    }
    if (!timers_.list.empty()) r += "- Timers " + timers_text_() + "\n"; if (!notes_.empty()) r += "- Notes you made for good:\n" + notes_ + "\n"; list = memory_.text(s, 3800, [this](uint32_t at) { auto t = esphome::ESPTime::from_epoch_local(at); return at > 1600000000 ? t.strftime("%H:%M") : std::string("earlier"); }); }
  r += "- Your own loudness: " + std::to_string(volume_) + " percent.\n\nWHAT SHORT WISHES MEAN NOW\n" + meaning_();
  if (!list.empty()) r += "\nTHE LAST HOUR, the oldest first. You did and said this yourself. It is done: never do it again just because it stands here\n" + list; return r;
}

/// what "louder", "stop" and "it" mean at this moment. Rowlet works it out itself, so that the model does not have to guess
std::string Rowlet::meaning_() {
  std::string why; const std::string loud = sound_of_(&why); std::string r = "- Louder, quieter, volume, max, mute, without a name: ";
  if (loud == "MAC") r += "the Mac, because " + why + ". That is ask_mac with \"volume up\", \"volume down\" or \"volume 40\".\n"; else if (loud == "THEATRE") r += "the home theatre, because " + why + ". That is press_button or set_loudness.\n"; else if (loud == "ROWLET") r += "your own voice, because " + why + ". That is set_volume.\n"; else r += "not clear, because nothing plays now. Ask in one short question: the Mac, the home theatre or your own voice?\n";
  if (mac_.here() && mac_.plays) r += "- Stop, pause, go on, next, another one, \"what song is this?\", \"more like this\": the music on the Mac. That is ask_mac.\n";
  std::lock_guard<std::mutex> l(m_); const std::string it = memory_.thing(now_s_()); if (!it.empty()) r += "- \"It\", \"that\", \"switch it off\", \"a bit more\", \"the same again\": " + it + ", because you used it last.\n"; return r;
}

/// the device that makes the sound now. Empty: nothing plays, and nobody changed a loudness in the last hour
std::string Rowlet::sound_of_(std::string *why) {
  auto is = [&](const char *d, const char *w) { if (why) *why = w; return std::string(d); }; const uint32_t s = now_s_();
  if (mac_.here() && mac_.plays) return mac_.theatre ? is("THEATRE", "the music from the Mac comes out of it now") : is("MAC", "its music comes out of its own loudspeakers now");
  std::lock_guard<std::mutex> l(m_); if (loud_at_ && s - loud_at_ < Memory::HOUR && !loud_last_.empty()) return is(loud_last_.c_str(), "its loudness was changed last"); for (auto &d : devices_) if (d.name == "THEATRE" && d.shows == "ON") return is("THEATRE", "it is on"); return "";
}

std::string Rowlet::buttons_text_() {                                          // for every device: temperatures as a range, then the names
  std::lock_guard<std::mutex> l(m_); if (buttons_.empty() && !ac_.kind) return "none yet"; std::vector<std::string> done; std::string s; if (ac_.kind) { done.push_back("AC"); s = "\n  AC: everything, with set_ac"; std::string n; for (auto &q : buttons_) if (q.device == "AC") n += (n.empty() ? "" : ", ") + q.name; if (!n.empty()) s += ". With press_button only: " + n; }
  for (auto &b : buttons_) { bool old = false; for (auto &d : done) old |= d == b.device; if (old) continue; done.push_back(b.device); int lo = 99, hi = 0; std::string n; for (auto &q : buttons_) if (q.device == b.device) { if (is_number(q.shows)) { const int v = atoi(q.shows.c_str()); lo = std::min(lo, v); hi = std::max(hi, v); } else n += (n.empty() ? "" : ", ") + q.name; } s += "\n  " + b.device + ": " + (hi ? "temperatures " + std::to_string(lo) + " to " + std::to_string(hi) + (n.empty() ? "" : ", ") : "") + n; }
  return s;
}

/// the part of what was heard that is the wish: what stands behind the name, or, when the name came last, the sentence before it
std::string Rowlet::wish_of_(const Turn &t) {
  if (!t.before) return t.heard; const std::string h = low(t.heard); size_t a = std::string::npos, e = 0; auto letter = [&](size_t i) { return isalnum((unsigned char) h[i]) || ((unsigned char) h[i] & 0x80); };
  for (const char *w : {"lexa", "leksa", "lexus", "lexi", "alex", "\u0932\u0947\u0915\u094d\u0938", "\u0932\u0948\u0915\u094d\u0938", "\u0932\u0947\u0915\u0938"}) { const size_t i = h.rfind(w); if (i != std::string::npos && (a == std::string::npos || i > a)) { a = i; e = i + strlen(w); } }
  if (a == std::string::npos) return t.heard; while (e < h.size() && letter(e)) e++; size_t b = e; while (b < h.size() && !letter(b)) b++; if (h.size() - b >= 3) return t.heard.substr(b);
  while (a > 0 && letter(a - 1)) a--; while (a > 0 && !letter(a - 1)) a--; size_t s = a; while (s > 0 && h[s - 1] != '.' && h[s - 1] != '?' && h[s - 1] != '!' && !(s > 2 && h.compare(s - 3, 3, "\u0964") == 0)) s--; return t.heard.substr(s, a - s);
}

/// was the name really said? Google writes it as Alexa, Lexus, Leksa ... Without it, and with a longer sentence, somebody talked to somebody else
/// is the name really in the text, in one of the ways that Google writes it?
static bool name_in(const std::string &heard) { const std::string s = low(heard); for (const char *w : {"lexa", "leksa", "lexus", "lexi", "alex", "alek", "laksa", "luxa", "lexo", "lexe", "l'ex", "l\u2019ex", "elex", "lecsa", "legsa", "lektion", "lex,", "lex.", "\u0932\u0947\u0915", "\u0932\u0948\u0915", "\u090f\u0932\u0947", "\u0905\u0932\u0947"}) if (has(s, w)) return true; return false; }
/// the second ear also takes other words for the name. While music plays, the words of a song would be a wish for Rowlet, perhaps in the middle of the night. So then the name has to stand in the text
bool Rowlet::only_a_song_(const Turn &t) const { return t.tail && t.what == NAME && !t.heard.empty() && (mac_.plays || foreign(t.heard)) && !name_in(t.heard); }
bool Rowlet::named_(const std::string &heard, bool whole) {
  std::string s = low(heard); if (whole) {                                     // the name may stand anywhere now. If it was not written down, only the last sentence counts: is it a wish or a question?
    if (name_in(s)) return true;
    size_t e = s.size(); while (e > 0 && !isalnum((unsigned char) s[e - 1]) && !((unsigned char) s[e - 1] & 0x80)) e--; const size_t i = e ? s.find_last_of(".?!", e - 1) : std::string::npos; if (i != std::string::npos) s = s.substr(i + 1); s = " " + s;
  }
  int words = 0; size_t cut = s.size(); for (size_t i = 1; i < s.size(); i++) if (s[i] == ' ' && s[i - 1] != ' ') { if (++words == 5) { cut = i; break; } } if (words < 4 && !whole) return true;
  for (const char *w : {"home th", "volume", "bluetooth", " mac", "youtube", "music", "song", "speaker", "louder", " ac ", "air con", "degree", "timer", "alarm", "weather", "temperature", "remote", "sound bar", "soundbar", "can you", "could you", "tell me", "please", "what", "how ", "who ", "when ", "where", "why", "which", " set ", " make ", " turn ", "switch", " play", " stop", "pause", " open ", " close ", " start ", " show ", " give ", " check ", "search", " find ", "remind", "connect", "increase", "decrease", "karo", " kar ", "chalao", "bajao", "batao", "gaana", "awaz", "aawaz", "\u0915\u0930", "\u092c\u091c\u093e", "\u091a\u0932\u093e", "\u092c\u0924\u093e", "\u0915\u094d\u092f\u093e", "\u0915\u093f\u0924", "\u092c\u0902\u0926", "\u0906\u0935\u093e\u091c"}) if (has(s, w)) return true;      // with loud music Google writes the name wrongly ("Me levanto. Connect to the home theater", "Like to increase the volume"). A wish or a question is enough then
  if (!whole) s.resize(cut); else { size_t i = s.size(); for (int n = 0; i > 0 && n < 3; i--) if (s[i - 1] == ' ') n++; s = " " + s.substr(i); }      // the first words, or the last ones
  for (const char *w : {"lex", "lek", "alex", "alek", "lax", "lak", "lux", "les", "rex", "lecs", "lec", "lev", "lix", "leg", "next", "let's", "\u0932\u0947\u0915", "\u0932\u0948\u0915", "\u090f\u0932\u0947", "\u0905\u0932\u0947", "\u0932\u0947\u0938", "\u0932\u0915"}) if (has(s, w)) return true; return false;
}

/// what an action did, in a few words for the memory
static std::string deed(const std::string &name, const Json &a, const std::string &r) {
  Json j(r.data(), r.data() + r.size()); const bool bad = (bool) j["error"]; std::string s = (bad ? j["error"] : j["result"]).text(), o; for (const char *w : {". The devices now", " Say the name", ". Say "}) { const size_t i = s.find(w); if (i != std::string::npos) s.resize(i); }
  if (name == "ask_mac") { o = "Mac: \"" + a["task"].text() + "\"" + (a["speaker"] ? ", sound on the " + a["speaker"].text() : ""); if (!bad && s.rfind("the Mac has it", 0) == 0) return o; return o + (bad ? ", did not work: " : ", ") + Memory::cut(s, 120); }
  if (name.rfind("get_", 0) == 0 || name == "look_up" || name == "think_hard") { for (Json i = a.first(); i; i = a.next(i)) o += (o.empty() ? "" : ", ") + i.text(); return "looked up" + (o.empty() ? "" : " \"" + Memory::cut(o, 100) + "\"") + ": " + Memory::cut(s, 260); }
  if (name == "show_feeling" || name == "talk_mode") return name == "talk_mode" ? "real talk " + s.substr(0, 3) : ""; return (bad ? name + " did not work: " : "") + Memory::cut(s, 170);
}

/// one message from Google. -1: the talk is over, silently
int Rowlet::message_(Turn &t) {
  const Block &b = line_.message(); Json m(b.p, b.p + b.n); t.alive = true; t.t_last = now_ms(); if (m["sessionResumptionUpdate"] || m["goAway"]) t.alive = false; if (m["voiceActivity"] || m["serverContent"]["voiceActivity"]) t.began = true;
  if (tests_ && !has(std::string(b.p, std::min<size_t>(b.n, 400)), "inlineData")) { std::string s; bool gap = false; for (size_t i = 0; i < b.n && s.size() < 330; i++) { const char c = b.p[i]; if (c == ' ' || c == '\n') { gap = true; continue; } if (gap && !s.empty() && isalnum((unsigned char) s.back()) && isalnum((unsigned char) c)) s += ' '; gap = false; s += c; } log_("< %s", s.c_str()); }
  if (Json c = m["serverContent"]) {
    if (c["interrupted"].yes()) sound_.hush();
    if (Json x = c["inputTranscription"]["text"]) {
      t.heard += x.text();
      if (t.weak && name_in(t.heard)) { t.weak = false; weak_turn_ = false; person_at_ = now_ms(); stop_ring_("somebody called"); if (mac_.plays && mac_.here()) { mac_.hint("~quiet"); softened_ = true; } phase_ = WAITING; mood_(THINK); feel_(NOTICE, 320); log_("weak hit confirmed: '%s'", t.heard.c_str()); }
    }
    if (t.what != TEXT && !t.before && !t.sound && foreign(t.heard)) { log_("only noise: '%s'", t.heard.c_str()); add_note_("ear", "not for me (noise)"); if (!t.weak) feel_(CURIOUS, 1200); line_.close(); ready_ = false; return -1; }
    if (Json x = c["outputTranscription"]["text"]; x && t.sent) t.said += x.text();      // before that it is still the end of an answer that was interrupted
    if (!t.sent) return 0;                                                     // still the end of the answer before
    if (t.mute) { if (c["turnComplete"].yes()) t.done = true; return 0; }
    Json parts = c["modelTurn"]["parts"]; for (Json p = parts.first(); p; p = parts.next(p)) if (Json d = p["inlineData"]["data"]) {
      if (t.weak) { log_("weak hit, not for me (audio): '%s'", t.heard.c_str()); add_note_("ear", "not for me (weak hit)"); line_.close(); ready_ = false; return -1; }
      if (t.hush) { t.fresh = true; t.wait_until = 0; if (!t.sound) { t.sound = true; t.t_sound = now_ms(); } continue; }      // the answer goes to the phone as text, nobody has to hear it in the room
      t.fresh = true; t.wait_until = 0; if (!t.sound) {
        if (t.what == NAME && !t.t_action && (only_a_song_(t) || !named_(t.heard, t.before > 0))) {      // once it has done something for you, it also says so, even if Google wrote the name wrongly ("Posit Lektion" was "Pause it, Lexa")
          log_("not for me: '%s'", t.heard.c_str()); add_note_("ear", only_a_song_(t) ? "not for me (song)" : "not for me"); feel_(CURIOUS, 1500); line_.close(); ready_ = false; return -1; }
        t.sound = true; t.t_sound = now_ms(); t.late = sound_.late; sound_.begin(std::min<uint32_t>(1000, (talk_model_ ? talk_model_->uneven : 300) + 70)); sound_.stop_notes(); log_("first sound, %d ms after it was sent", (int) (t.t_sound - t.t_sent));
      }
      t.t_piece = now_ms(); t.uneven = std::max(t.uneven, (int) (now_ms() - t.t_sound) - (int) (t.numbers / 24));                      // how much later this piece comes than it is needed
      int16_t x[256]; int k = 0; uint8_t lo = 0; bool odd = false; auto out = [&] { t.numbers += k; for (int a = 0; a < k;) { const size_t q = sound_.say(x + a, k - a); a += q; if (!q) vTaskDelay(pdMS_TO_TICKS(20)); } k = 0; };
      from_base64(d.p + 1, d.e - 1, [&](uint8_t v) { if (!odd) lo = v; else { x[k++] = (int16_t) (lo | v << 8); if (k == 256) out(); } odd = !odd; }); out();
    }
    if (c["turnComplete"].yes()) {
      if (t.weak) { log_("weak hit, not for me (done): '%s'", t.heard.c_str()); add_note_("ear", "not for me (weak hit)"); line_.close(); ready_ = false; return -1; }
      if (t.more && !t.fresh) { t.more = false; t.wait_until = now_ms() + 3500; } else { t.done = true; sound_.end(); }
    }
  }
  if (Json c = m["toolCall"]["functionCalls"]) {
    if (t.weak) {
      if (name_in(t.heard)) { t.weak = false; weak_turn_ = false; person_at_ = now_ms(); stop_ring_("somebody called"); if (mac_.plays && mac_.here()) { mac_.hint("~quiet"); softened_ = true; } phase_ = WAITING; mood_(THINK); feel_(NOTICE, 320); log_("weak hit confirmed (action): '%s'", t.heard.c_str()); }
      else { log_("weak hit, not for me (action): '%s'", t.heard.c_str()); add_note_("ear", "not for me (weak hit)"); line_.close(); ready_ = false; return -1; }
    }
    if (only_a_song_(t)) { log_("not for me, only a song: '%s'", t.heard.c_str()); add_note_("ear", "not for me (song)"); line_.close(); ready_ = false; return -1; }
    if (t.tell) {                                                              // it says something by itself (a timer is over): the sentence must not switch anything, the program does that
      std::string a; for (Json f = c.first(); f; f = c.next(f)) { log_("no action in this sentence: %s", f["name"].text().c_str()); a += std::string(a.empty() ? "" : ",") + "{\"id\":" + (f["id"] ? f["id"].raw() : std::string("\"\"")) + ",\"name\":" + Json::quote(f["name"].text()) + ",\"response\":" + result("not needed: your program does it by itself. Only say the sentence now") + "}"; }
      line_.say("{\"toolResponse\":{\"functionResponses\":[" + a + "]}}"); t.more = true; t.fresh = false; t.wait_until = 0; if (m["goAway"]) t.leave = true; return 0;
    }
    std::string a; bool quiet = false; if (!t.t_action) t.t_action = now_ms();
    for (Json f = c.first(); f; f = c.next(f)) {
      const std::string name = f["name"].text(); log_("action %s %s", name.c_str(), f["args"].raw().c_str()); const std::string call = call_of(name, f["args"].raw()); const bool asks = name.rfind("get_", 0) == 0 || name == "look_up" || name == "think_hard", twice = !asks && std::find(t.calls.begin(), t.calls.end(), call) != t.calls.end();
      const std::string r = twice ? result("you did exactly this a moment ago, and it worked. Once is enough: do not call it again") : act_(name, f["args"], t); if (r.rfind("{\"error\"", 0) != 0) { t.calls.push_back(call); if (!twice && !t.aimed) used_(name, f["args"]); } if (!twice && !t.silent) { const std::string d = deed(name, f["args"], r); if (!d.empty()) t.did += (t.did.empty() ? "" : "; ") + d; } if (t.silent) { quiet = true; continue; } log_("   %s", r.substr(0, 200).c_str());
      const std::string twice_said = !asks && t.sound && r.size() > 2 && r.rfind("{\"error\"", 0) != 0 ? r.substr(0, r.size() - 1) + ",\"note\":\"You have already told the person that you do it. Say nothing more now\"}" : r;      // it spoke first and acted then: one answer is enough
      a += std::string(a.empty() ? "" : ",") + "{\"id\":" + (f["id"] ? f["id"].raw() : std::string("\"\"")) + ",\"name\":" + Json::quote(name) + ",\"response\":" + twice_said + "}";
    }
    if (quiet) { line_.close(); ready_ = false; return -1; }
    line_.say("{\"toolResponse\":{\"functionResponses\":[" + a + "]}}"); t.more = true; t.fresh = false; t.wait_until = 0; if (!t.sound) { phase_ = WAITING; mood_(THINK); }
  }
  if (m["goAway"]) t.leave = true;
  return 0;
}

/// a talk is over: into the memory with it. A copy stays in the small memory that a restart does not clear
void Rowlet::remember_talk_(const Turn &t) {
  const uint32_t s = now_s_(); std::string p; std::string h; { std::lock_guard<std::mutex> l(m_); h = t.what == TEXT && !t.wish ? "" : t.heard; while (!h.empty() && h[0] == ' ') h.erase(0, 1); if (t.before && h.size() > 210) { size_t k = h.size() - 200; while (k < h.size() && ((unsigned char) h[k] & 0xC0) == 0x80) k++; h = "..." + h.substr(k); } memory_.talk(s, h, t.did, t.said); keep_memory(memory_.pack(2500)); }
  if (!t.silent && !t.weak) {
    if (!h.empty()) add_note_("heard", h);
    if (!t.did.empty()) add_note_("action", t.did);
    if (!t.said.empty()) add_note_("said", t.said, t.t_sound ? (int) (t.t_sound - t.t_sent) : -1);
  }
}

/// what its face does after an answer
void Rowlet::after_(const Turn &t) {
  talked_at_ = now_ms(); const std::string s = low(t.said), h = low(wish_of_(t)); { std::lock_guard<std::mutex> l(m_); pet_.set(IDLE, now_ms()); }
  if (has(h, "good night")) feel_(SLEEPY, 5000); else if (has(s, "haha") || has(s, "joke") || has(s, "funny") || has(s, "hehe")) feel_(LAUGH); else if (has(h, "love you") || has(h, "cute") || has(h, "good boy") || has(h, "well done") || has(h, "shabash")) feel_(LOVE, 3500);
  else if (has(s, "sorry") || has(s, "can't") || has(s, "cannot") || has(s, "unable")) feel_(SAD, 2200); else if (has(s, "?")) feel_(CURIOUS, 1800); else if (t.t_action) feel_(PROUD, 1800); else if (esp_random() % 3 == 0) feel_(HAPPY, 1800);
}

// ---------------------------------------------------------------------------------------------------- actions
static int number_in(const std::string &s) { for (size_t i = 0; i < s.size(); i++) if (isdigit((unsigned char) s[i])) return atoi(s.c_str() + i); return -1; }
int Rowlet::find_(const std::string &device, const std::string &name) {        // the learned button that fits best
  const std::string w = bare(name), dev = bare(device); const int num = number_in(name); int best = -1, points = 0;
  for (size_t i = 0; i < buttons_.size(); i++) {
    const std::string a = bare(buttons_[i].name), d = bare(buttons_[i].device); if (!dev.empty() && !has(d, dev.c_str()) && !has(dev, d.c_str())) continue; int p = 0;
    if (a == w || d + a == w || a + d == w || dev + a == w) p = 100; else if (num >= 0 && isdigit((unsigned char) buttons_[i].shows[0])) p = atoi(buttons_[i].shows.c_str()) == num ? 90 : 0; else if (a.size() > 1 && (has(w, a.c_str()) || (w.size() > 1 && has(a, w.c_str())))) p = 60 - std::min(40, std::abs((int) a.size() - (int) w.size())); if (p > points) { points = p; best = i; }
  } return best;
}
/// gives something to the infrared light and waits until it was sent
bool Rowlet::shoot_(Shot *s, uint32_t wait_ms) { const int before = sent_; if (xQueueSend(sends_, &s, pdMS_TO_TICKS(100)) != pdTRUE) { delete s; return false; } const uint32_t t = now_ms(); while (sent_ == before && now_ms() - t < wait_ms) vTaskDelay(pdMS_TO_TICKS(10)); return sent_ != before; }
bool Rowlet::send_(int button, int times, int hold) {
  auto *s = new Shot; { std::lock_guard<std::mutex> l(m_); const Button &b = buttons_[button]; for (int16_t k : b.code) s->code.push_back(k * 2); s->device = b.device; s->shows = b.shows; } if (s->shows == "+1" || s->shows == "-1") s->gap = step_gap_;
  for (int i = 0; i < hold; i++) { s->code.push_back(i ? -96000 + 0 : -40000); s->code.push_back(9000); s->code.push_back(-2250); s->code.push_back(560); }      // like a finger that stays on the button (NEC remotes)
  s->times = times; return shoot_(s, 4000 + times * (400u + step_gap_) + hold * 120u);
}

/// sends a command to the air conditioner and listens for its beep. No beep: once more. Returns after how many times it answered, 0: it never did, -1: the infrared light did not start
int Rowlet::ac_shot_(uint16_t c, int tries, const std::function<void()> &shown) {
  const uint16_t first = c; for (int i = 1; i <= tries; i++) {
    c = LgAc::ordinary(first) && !(i & 1) ? first ^ 0x0800 : first; auto *q = new Shot; q->code = LgAc::light(c, ac_.kind); const uint32_t before = whistle_.beeps; if (!shoot_(q, 3000)) return -1; const uint32_t t = now_ms(); ac_shots_++; if (i == 1 && shown) shown();
    while (now_ms() - t < 700) { if (whistle_.beeps != before && !sound_.ringing()) { ac_beeps_++; learn_beep_(); log_("AC %04X: a beep %d ms after the light (%.0f Hz, %.0f dB over the noise, %.0f %% one tone), try %d", c, (int) (now_ms() - t), whistle_.beep_hz, whistle_.beep_db, 100 * whistle_.beep_pure, i); return i; } vTaskDelay(pdMS_TO_TICKS(8)); }
    log_("AC %04X: no beep, try %d", c, i);
  }
  return 0;
}
/// how the beeps of this air conditioner sound here: the tone and how loud. Learned whenever it answers Rowlet, so that a voice or another machine is never taken for it
void Rowlet::learn_beep_() {
  const float hz = whistle_.beep_hz, db = whistle_.beep_db; if (whistle_.beep_pure < 0.85f || db < 35) return; Beep *b = nullptr; bool fresh = false;
  for (auto &k : beeps_) if (k.hz > 0 && fabsf(k.hz - hz) < 40) b = &k;
  if (!b) { for (auto &k : beeps_) if (!b || k.db < b->db) b = &k; if (b->hz > 0 && db < b->db + 6) return; *b = {hz, db}; fresh = true; }      // a new tone: into an empty place, or instead of the softest one
  const float was = b->db; b->db += (db - b->db) * 0.25f; if (!fresh && fabsf(was - b->db) < 1) return;
  std::string s; for (auto &k : beeps_) if (k.hz > 0) { char t[24]; snprintf(t, sizeof(t), "%.0f %.0f ", k.hz, k.db); s += t; } save_("beep", s); log_("the AC beeps like this: %s", s.c_str());
}
/// was the last beep one of this AC?
bool Rowlet::own_ac_beep_() const { if (whistle_.beep_pure > 0.8f) for (auto &k : beeps_) if (k.hz > 0 && fabsf(k.hz - whistle_.beep_hz) < 40 && whistle_.beep_db > k.db - 12) return true; return false; }

/// sends one degree more, one degree less, and so on, and counts the beeps of the AC: to find the best place for Rowlet
void Rowlet::aim_(int n) {
  const uint32_t a = now_ms(); while (sound_.speaking() && now_ms() - a < 15000) vTaskDelay(pdMS_TO_TICKS(30)); if (!ac_.kind) { log_("the AC is not known yet"); return; }
  log_("AC test, %d times", n); phase_ = WORKING; ac_.on = true; int good = 0, i = 0; char b[24];
  uint32_t last = 0; while (i < n && !uxQueueMessagesWaiting(events_)) {
    const uint32_t t = now_ms(); LgAc n = ac_; if (i & 1) n.temperature += n.temperature < 30 ? 1 : -1; const bool ok = ac_shot_(n.command(i > 0), 1, nullptr) > 0; good += ok; i++; last = last << 1 | (ok ? 1 : 0); const int k = std::min(i, 5); snprintf(b, sizeof(b), "%d OF %d", __builtin_popcount(last & ((1u << k) - 1)), k); { Gauge g; g.kind = Gauge::WORD; g.name(ok ? "AC HEARD IT" : "AC NO ANSWER", b); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 2600); pet_.feel(ok ? HAPPY : SAD, now_ms(), 1500); }
    while (now_ms() - t < 1900) vTaskDelay(pdMS_TO_TICKS(20));
  }
  log_("AC test: %d of %d answered", good, i); climate_keep_(); show_devices_();
}

/// the air conditioner: everything that is not named stays as it is
std::string Rowlet::climate_(const Json &a) {
  if (!ac_.kind) return trouble("I have not seen the remote control of the AC yet. The person should hold it close to me and press any button once"); const LgAc before = ac_; LgAc n = ac_; std::vector<uint16_t> go; std::string said; const std::string power = low(a["power"].text()), mode = low(a["mode"].text()), fan = low(a["fan"].text()); const int t = (int) a["temperature"].number(0);
  if (!mode.empty()) { const int m = LgAc::mode_by_name(mode); if (m < 0) return trouble("modes: cool, dry, fan only"); n.mode = m; n.on = true; n.fan = m == LgAc::DRY ? 0 : m == LgAc::WIND ? 4 : 5; } if (t) { if (t < 16 || t > 30) return trouble("the temperature can be 16 to 30"); n.temperature = t; n.on = true; } if (!fan.empty()) { const int f = LgAc::fan_by_name(fan); if (f < 0) return trouble("fan: auto or 1 to 5"); n.fan = f; n.on = true; } if (power == "on") n.on = true; if (power == "off") n.on = false;
  const Json u = a["swing_up_down"], s = a["swing_sideways"]; if (!n.on) go.push_back(0xC005); else { if (!power.empty() || !mode.empty() || t || !fan.empty()) go.push_back(n.command(before.on)); if (u) go.push_back(u.yes() ? 0x1314 : 0x1315); if (s) go.push_back(s.yes() ? 0x1316 : 0x1317); if (a["light"]) go.push_back(0xC00A); if (const Json w = a["air_flow"]) { const int c = LgAc::flow_by_name(low(w.text())); if (c > 0) go.push_back(c); } if (const Json w = a["strength"]) { const int c = LgAc::strength_by_name(low(w.text())); if (c > 0) { if (n.mode != LgAc::COOL) { n.mode = LgAc::COOL; go.push_back(n.command()); } go.push_back(c); } } } if (go.empty()) return trouble("nothing to change");
  { std::lock_guard<std::mutex> l(m_); pet_.set(SEND, now_ms()); } int silent = 0; bool any_beep = false; for (size_t i = 0; i < go.size(); i++) {
    if (i) vTaskDelay(pdMS_TO_TICKS(250)); const uint16_t c = go[i]; const LgAc b = i ? ac_ : before; const int r = ac_shot_(c, c == 0xC00A ? 2 : 4, [&] { if (c == 0xC005) ac_.on = false; else if (LgAc::ordinary(c)) ac_.take(c); climate_shown_(b, c); }); if (r < 0) return trouble("the infrared light did not start"); silent += r == 0; if (r > 0) any_beep = true;
  }
  if (silent && ac_beeps_ * 2 > ac_shots_ / 2) { { std::lock_guard<std::mutex> l(m_); home_.own_ac_ir(ac_.on, ac_.temperature, ac_.mode, ac_.fan, false, true, now_s_()); home_dirty_ = true; } climate_keep_(); return result("I sent it 4 times, but I did not hear the AC beep. So maybe it did not get it. Say this in a few words, and that something may stand between me and the AC"); }
  const bool beeped = silent == 0 && any_beep;
  { std::lock_guard<std::mutex> l(m_); home_.own_ac_ir(ac_.on, ac_.temperature, ac_.mode, ac_.fan, beeped, ac_beeps_ * 2 > ac_shots_ / 2, now_s_()); home_dirty_ = true; }
  const std::string rec = reconcile_timers_(true);
  climate_keep_(); if (!ac_.on) return result("the AC is off" + rec); return result("the AC is on: " + std::to_string(ac_.temperature) + " degrees, mode " + LgAc::mode_name(ac_.mode) + ", fan " + LgAc::fan_name(ac_.fan) + (ac_.up_down >= 0 ? std::string(", swing up and down ") + (ac_.up_down ? "on" : "off") : "") + (ac_.sideways >= 0 ? std::string(", swing sideways ") + (ac_.sideways ? "on" : "off") : "") + rec);
}
std::string Rowlet::press_(const std::string &device, const std::string &name, int times) {
  const int i = find_(device, name); if (i < 0) return trouble("this button is not learned yet. Learned: " + buttons_text_()); times = std::max(1, std::min(20, times)); { std::lock_guard<std::mutex> l(m_); pet_.set(SEND, now_ms()); } const std::string dev = buttons_[i].device, b = buttons_[i].name, n = nice(dev);
  if (const std::string w = buttons_[i].shows; dev == "THEATRE" && by_mac_() && (w == "+1" || w == "-1" || w == "MUTE")) return ask_mac_(w == "MUTE" ? "mute" : std::string("volume ") + (w == "+1" ? "up" : "down") + " by " + (times <= 2 ? "6" : times >= 7 ? "20" : "10"), "");
  log_("infrared: %s %s, %d times", dev.c_str(), b.c_str(), times); if (!send_(i, times)) return trouble("the infrared light did not start"); std::string now, level; { std::lock_guard<std::mutex> l(m_); now = left_text_; const Device &d = device_(dev); if (d.level >= 0) level = ", now " + percent_of(d) + " percent"; }
  if (buttons_[i].shows == "+1" || buttons_[i].shows == "-1") return result("the " + n + " is " + (buttons_[i].shows == "+1" ? "louder" : "quieter") + " now, " + std::to_string(times) + (times > 1 ? " steps" : " step") + level + ". Say the name of the device in your answer: " + n);
  return result("sent to the " + n + ": " + b + (times > 1 ? ", " + std::to_string(times) + " times" : "") + (now.empty() ? "" : ". The devices now: " + now));
}
/// does somebody want it on (1) or off (0)? -1: nobody said it
static int on_or_off(const std::string &heard) {
  const std::string h = low(heard); for (const char *w : {"still off", "is off", "not on", "it's off"}) if (has(h, w)) return 1; for (const char *w : {"switch off", "turn off", "power off", "switch it off", "turn it off", " off ", " off.", "band kar", "\u0911\u092b", "\u092c\u0902\u0926"}) if (has(h, w)) return 0;
  for (const char *w : {"switch on", "turn on", "power on", "switch it on", "turn it on", "start the home", " on karo", "chalu", "\u091a\u093e\u0932\u0942", "\u0911\u0928"}) if (has(h, w)) return 1; return -1;
}
/// is it the home theatre that should go on? "Switch on some music on the home theatre" does not mean its button
static bool names_theatre(const std::string &s) { const std::string h = low(s); for (const char *w : {"theat", "soundbar", "sound bar", "boat", "aavante", "\u0925\u093f\u090f\u091f", "\u0925\u093f\u092f\u0947\u091f", "\u092c\u094b\u091f"}) if (has(h, w)) return true; return false; }
static bool theatre_on(const std::string &heard) {
  const std::string h = low(heard); if (!names_theatre(h)) return false; for (const char *w : {"still off", "is off", "it's off", "not on", "not switched on"}) if (has(h, w)) return true;
  for (const char *w : {"switch on", "turn on", "power on", "start the", "switch it on", "turn it on", "chalu", "\u091a\u093e\u0932\u0942", "\u0911\u0928"}) if (const size_t p = h.find(w); p != std::string::npos) { const std::string q = h.substr(p > 40 ? p - 40 : 0, 95); if (names_theatre(q) && !has(q, "music") && !has(q, "song")) return true; }
  for (const char *w : {"switch the", "turn the", "put the"}) if (const size_t p = h.find(w); p != std::string::npos) { const size_t t = h.find("theat", p); if (t != std::string::npos && t - p < 30 && has(h.substr(t, 14), " on")) return true; } return false;
}
/// power is one button for on and off, and infrared gives no answer: Rowlet only believes that it is on or off. Somebody who says "switch it on" sees that it is off, so the button is pressed, whatever Rowlet believes.
/// Only right after the last time it is left alone, because it needs some seconds to start
std::string Rowlet::power_(const std::string &device, bool on, bool connect) {
  const int i = find_(device, "power"); if (i < 0) return trouble("the power button is not learned yet. Learned: " + buttons_text_()); const std::string dev = buttons_[i].device, n = nice(dev);
  if (on && dev == "THEATRE" && by_mac_()) return result("the home theatre is on already, the Mac is connected with it at this moment");
  {
    std::lock_guard<std::mutex> l(m_);
    Device &d = device_(dev);
    if (d.power_at && now_ms() - d.power_at < 12000 && (d.shows == "ON") == on) return result("the " + n + " was switched " + (on ? "on" : "off") + " a moment ago and needs some seconds. It is done");
    const HomeDevice *hd = home_.find(dev);
    if (hd && hd->toggle) {
      bool already = false;
      if (!home_.can_toggle(dev, on, already)) {
        if (already) return result("the " + n + " is " + (hd->sure == Sure::PROBABLY ? "probably " : "") + "already " + (on ? "on" : "off"));
        if (hd->sure == Sure::NOT_SURE) return trouble("I am not sure whether the " + n + " is on or off right now, and its power button only toggles. Ask the person one short question: is it on or off?");
      }
    }
    d.shows = on ? "OFF" : "ON";
  }
  if (!on && dev == "THEATRE" && mac_.here() && mac_.plays && mac_.theatre && !off_at_ && mac_.give("pause the music")) { { std::lock_guard<std::mutex> l(m_); device_("THEATRE").power_at = now_ms(); } off_at_ = (now_ms() + 9000) | 1; return result("the music stops first, then the home theatre goes off, in some seconds. Say that it goes off"); }      // else the music would go on out of the Mac
  const std::string r = press_(dev, "power", 1); if (r.rfind("{\"error\"", 0) == 0) return r;
  { std::lock_guard<std::mutex> l(m_); Device &d = device_(dev); d.shows = on ? "ON" : "OFF"; d.power_at = now_ms() | 1; home_.own_toggle_sent(dev, on, now_s_()); home_dirty_ = true; }
  const std::string rec = reconcile_timers_(true);
  show_devices_(); if (on && connect && dev == "THEATRE" && mac_.here()) connect_soon_ = true; return result("the " + n + " is switched " + (on ? "on" : "off") + " now" + (on && dev == "THEATRE" ? ". It needs some seconds, then it starts with " + std::to_string(theatre_start_) + " percent" + (connect_soon_ ? ", and the Mac connects with it by itself" : "") : "") + rec);
}
/// after it was switched on, the home theatre always starts with the same loudness (theatre_start in rowlet.yaml), never louder. sure: go down to zero first, because nobody knows how loud it was left
void Rowlet::start_loudness_(bool sure) {
  if (by_mac_()) { start_at_ = 0; return; }                                       // the Mac has set it already
  int now, steps; { std::lock_guard<std::mutex> l(m_); Device &d = device_("THEATRE"); if (sure) d.level = -1; now = d.level; steps = d.steps; } const int start = steps * theatre_start_ / 100; start_at_ = 0;
  if (now < 0 || now > start) { log_("the home theatre starts with %d percent", theatre_start_); loudness_("THEATRE", start, theatre_start_); }
}
/// the loudness of a device as a number. Rowlet counts its steps; if it does not know where it is, it goes down to zero first
std::string Rowlet::loudness_(const std::string &device, int level, int said) {
  const int up = find_(device, "volume up"), down = find_(device, "volume down"); if (up < 0 || down < 0) return trouble("volume up and volume down are not learned yet. Learned: " + buttons_text_()); const std::string name = buttons_[up].device; int now, steps; { std::lock_guard<std::mutex> l(m_); Device &d = device_(name); now = d.level; steps = d.steps; } if (said >= 0) level = (int) lround(steps * std::min(100, said) / 100.0); level = std::max(0, std::min(steps, level));
  if (name == "THEATRE" && start_wait_ && !by_mac_() && mac_.here()) {             // the Mac connects with it at this moment: it gets the wish, and starts with it
    const int v = said >= 0 ? std::min(100, said) : (int) lround(100.0 * level / std::max(1, steps)); if (mac_.give("volume " + std::to_string(v) + " for the home theatre")) return result("the home theatre starts with " + std::to_string(v) + " percent. Say the name of the device and the number in your answer: home theatre");
  }
  if (name == "THEATRE" && by_mac_()) return ask_mac_("volume " + std::to_string(said >= 0 ? std::min(100, said) : (int) lround(100.0 * level / std::max(1, steps))), "");
  log_("infrared: the loudness of %s from %d to %d of %d", name.c_str(), now, level, steps); { std::lock_guard<std::mutex> l(m_); pet_.set(SEND, now_ms()); } if (now < 0) { if (!send_(down, steps)) return trouble("the infrared light did not start"); std::lock_guard<std::mutex> l(m_); device_(name).level = now = 0; }
  if (level != now && !send_(level > now ? up : down, std::abs(level - now))) return trouble("the infrared light did not start"); if (level == now) changed_(name, ""); return result("the loudness of the " + nice(name) + " is now " + std::to_string(said >= 0 ? std::min(100, said) : (int) lround(100.0 * level / std::max(1, steps))) + " percent. Say the name of the device and the number in your answer: " + nice(name));
}

/// waits for a signal of a remote control. 1: it came, 0: nothing came, -1: somebody pressed Rowlet's own button, -2: pressed it long
int Rowlet::wait_code_(std::vector<int32_t> &x, uint32_t ms) {
  { std::lock_guard<std::mutex> l(m_); seen_.clear(); seen_at_ = 0; learning_ = true; } const uint32_t t = now_ms(); int r = 0;
  while (now_ms() - t < ms) {
    { std::lock_guard<std::mutex> l(m_); pet_.progress = (now_ms() - t) / (float) ms; pet_.touch(now_ms()); } Event e; if (xQueueReceive(events_, &e, pdMS_TO_TICKS(25)) == pdTRUE && e.what == BUTTON) { r = -1; break; } if (sound_.muted) { sound_.muted = false; r = -2; break; }
    if (seen_at_) { const uint32_t a = now_ms(); while (now_ms() - seen_last_ < 260 && now_ms() - a < 3000) vTaskDelay(pdMS_TO_TICKS(20)); r = 1; break; }                       // until the finger is off the button
  }
  std::lock_guard<std::mutex> l(m_); learning_ = false; if (r == 1) x.swap(seen_); return r;
}
/// keeps a button for good. Returns its place, or -1
int Rowlet::store_(const std::string &device, const std::string &name, const std::string &shows, const std::vector<int32_t> &x) {
  Button b; b.name = name; b.device = device; b.shows = shows; for (auto &c : b.device) c = toupper((unsigned char) c); for (auto &c : b.shows) c = toupper((unsigned char) c); for (int32_t v : x) b.code.push_back((int16_t) std::max<int32_t>(-32000, std::min<int32_t>(32000, v / 2))); if (!b.code.empty() && b.code.back() < 0) b.code.pop_back();
  for (size_t i = 0; i < buttons_.size(); i++) if (buttons_[i].device == b.device && bare(buttons_[i].name) == bare(name)) { drop_button_(i); break; } if (buttons_.size() >= 140) return -1; { std::lock_guard<std::mutex> l(m_); buttons_.push_back(b); } save_button_(buttons_.back()); return buttons_.size() - 1;
}
/// what the display shows after a button, seen from its name
static std::string shows_after(const std::string &name) {
  const std::string w = low(name), b = bare(name); const int n = number_in(w); if (n >= 10 && n <= 35 && b.size() <= 12 && !has(w, "min") && !has(w, "hour")) return std::to_string(n); if (b == "off" || has(w, "switch off") || has(w, "power off")) return "OFF"; if (b == "on" || has(w, "power on")) return "ON"; if (b == "power" || has(w, "on/off") || has(w, "on off")) return "TOGGLE";
  if (has(w, "vol") && (has(w, "up") || has(w, "+") || has(w, "plus"))) return "+1"; if (has(w, "vol") && (has(w, "down") || has(w, "-") || has(w, "minus"))) return "-1"; if (b == "mute") return "MUTE"; std::string s; for (char c : name) s += toupper((unsigned char) c); if (s.size() > 3 && s.rfind(" UP") == s.size() - 3) s.replace(s.size() - 3, 3, " +"); else if (s.size() > 5 && s.rfind(" DOWN") == s.size() - 5) s.replace(s.size() - 5, 5, " -");
  for (const char *k : {" +", " -", "next", "prev", "play", "pause", "pair", "input", "source", "home", "back", "menu", "ok", "left", "right", "up", "down"}) if (has(low(s), k)) { s = "!" + s; break; } return s.substr(0, 20);
}
static std::vector<std::string> usual(const std::string &device) {             // the buttons that such a remote control usually has
  const std::string d = low(device); std::vector<std::string> v; auto add = [&](const char *s) { for (const char *p = s; *p;) { const char *e = strchr(p, '|'); if (!e) e = p + strlen(p); v.emplace_back(p, e); p = *e ? e + 1 : e; } };
  if (d == "ac" || has(d, "air") || has(d, "ac ")) { for (int i = 16; i <= 30; i++) v.push_back(std::to_string(i) + " degrees"); add("off|on|mode cool|mode dry|mode fan|mode auto|fan low|fan medium|fan high|fan auto|swing|turbo|sleep"); }
  else if (has(d, "fan")) add("power|speed up|speed down|speed 1|speed 2|speed 3|speed 4|speed 5|boost|timer"); else if (has(d, "light")) add("on|off|brighter|darker|warm|cold"); else if (d == "tv" || has(d, "tv")) add("power|volume up|volume down|mute|source|home|back|ok|up|down|left|right|channel up|channel down|menu");
  else add("power|mute|pair|input|volume up|volume down|previous|play / pause|next|music|news|movie|treble up|treble down|3D|bass up|bass down"); return v;
}
std::string Rowlet::learn_(const std::string &device, const std::string &button, const std::string &shows) {
  if (button.empty()) return trouble("which button?"); while (sound_.speaking()) vTaskDelay(pdMS_TO_TICKS(30)); phase_ = WORKING; mood_(LEARN); { Gauge g; g.kind = Gauge::PRESS; g.name("PRESS", button.c_str()); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 25000); } signal(sound_, 'c');
  std::vector<int32_t> x; const int r = wait_code_(x, 20000); { std::lock_guard<std::mutex> l(m_); pet_.hide(now_ms()); } mood_(THINK); if (r != 1) { signal(sound_, 'f'); return trouble(r ? "stopped by the person" : "no signal came from a remote control within 20 seconds"); }
  const std::string s = shows.empty() || has(low(button), "vol") ? shows_after(button) : shows; const int i = store_(device, button, s, x); if (i < 0) return trouble("the memory for buttons is full"); signal(sound_, 'g'); changed_(buttons_[i].device, buttons_[i].shows == "TOGGLE" ? "ON" : buttons_[i].shows); feel_(HAPPY, 1500); return result("learned '" + button + "', " + std::to_string(buttons_[i].code.size()) + " parts. Offer to try it out");
}
/// a whole remote control: the display names one button after the other, and the person presses it
void Rowlet::teach_() {
  std::string device; std::vector<std::string> names; { std::lock_guard<std::mutex> l(m_); device = teach_device_; names.swap(teach_names_); } if (names.empty()) names = usual(device); for (auto &c : device) c = toupper((unsigned char) c); const uint32_t a = now_ms(); while (sound_.speaking() && now_ms() - a < 15000) vTaskDelay(pdMS_TO_TICKS(30));
  log_("learning %u buttons of %s", (unsigned) names.size(), device.c_str()); phase_ = WORKING; mood_(LEARN); int got = 0, nothing = 0; bool stop = false; std::vector<std::pair<std::string, std::vector<int16_t>>> mine;
  auto show = [&](Gauge::Kind k, const char *label, const char *text, uint32_t ms) { Gauge g; g.kind = k; g.name(label, text); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), ms); };
  for (size_t i = 0; i < names.size() && !stop; i++) {
    std::vector<int32_t> x; int r = 0; char b[20]; snprintf(b, sizeof(b), "%u/%u", (unsigned) i + 1, (unsigned) names.size());
    std::string shown = names[i]; const size_t eq = shown.find('='); if (eq != std::string::npos) { names[i] = shown.substr(0, eq); shown.erase(0, eq + 1); }      // "volume up=VOL+": the name, and what is written on the button
    const bool numbered = names[i].find(" #") != std::string::npos; shown = shown.substr(0, shown.find(" #"));
    for (int k = 0; k < 3; k++) { const uint32_t wait = i ? 25000 : 180000 /* plenty of time for the first one */; show(Gauge::PRESS, b, shown.c_str(), wait + 5000); signal(sound_, 't'); r = wait_code_(x, wait); if (r != 1) break; const std::string *same = nullptr; if (!numbered) for (auto &m : mine) if (same_code(m.second, x)) same = &m.first; if (!same || k == 2) break; log_("%s: the same as %s", names[i].c_str(), same->c_str()); show(Gauge::WORD, "SAME AS", same->c_str(), 1500); signal(sound_, 'f'); vTaskDelay(pdMS_TO_TICKS(1400)); }
    if (r == 1) { const int p = store_(device, names[i], shows_after(names[i]), x); if (p < 0) { log_("the memory for buttons is full"); break; } mine.push_back({names[i], buttons_[p].code}); got++; nothing = 0; log_("learned %s, %u parts", names[i].c_str(), (unsigned) x.size()); signal(sound_, 'g'); feel_(HAPPY, 550); vTaskDelay(pdMS_TO_TICKS(600)); }
    else { log_("%s: %s", names[i].c_str(), r == 0 ? "nothing came" : r == -1 ? "left out" : "stopped"); if (r == -2) stop = true; else if (r == 0 && ++nothing >= 3) stop = true; else if (r < 0) nothing = 0; vTaskDelay(pdMS_TO_TICKS(250)); }
  }
  char b[24]; snprintf(b, sizeof(b), "%d LEARNED", got); show(Gauge::WORD, device.c_str(), b, 6000); signal(sound_, got ? 'h' : 'f'); feel_(got ? PROUD : SAD, 3000); log_("%d of %u buttons learned", got, (unsigned) names.size()); mood_(IDLE);
}
std::string Rowlet::timer_(const Json &a, const std::string &words) {
  const uint32_t s_now = now_s_();
  double s = a["minutes"].number() * 60 + a["seconds"].number();
  const std::string at = a["at"].text();
  if (!at.empty()) {
    int h = 0, m = 0; auto n = time_();
    if (sscanf(at.c_str(), "%d:%d", &h, &m) < 1 || !n.is_valid()) return trouble("I do not know the time");
    s = (h * 60 + m) * 60 - (n.hour * 3600 + n.minute * 60 + n.second);
    if (s <= 5) s += 86400;
  }
  if (s < 1 || s > 86400) return trouble("a timer can be 1 second to 24 hours long");
  TimerItem item;
  item.name = a["label"].text();
  item.device = a["device"].text();
  item.goal = a["goal"] ? a["goal"].text() : a["button"].text();
  item.wish = a["wish"].text();
  item.why = a["why"].text();
  item.words = words;
  item.count = a["count"].yes();
  item.end_s = s_now + (uint32_t) std::max(1.0, s);
  item.set_s = s_now;
  // only a timer, or a task at its end? What decides is whether there is a device and something to do, not what Google calls it
  std::string dev = Timers::norm_device(item.device); const TimerKind called = a["kind"] ? timer_kind_parse(a["kind"].text()) : TimerKind::ALARM; const std::string g = low(item.goal);
  if (dev.empty() && !g.empty() && (called == TimerKind::MAC || has_any(g, {"music", "song", "play", "youtube"}))) dev = "MAC";
  if (!dev.empty() && dev != "AC" && dev != "THEATRE" && dev != "MAC" && find_(dev, item.goal) < 0) { if (!g.empty()) return trouble("I have no button for that: " + item.device + " " + item.goal + ". Learned: " + buttons_text_()); dev.clear(); }
  if (!dev.empty() && g.empty() && item.wish.empty()) return trouble("what should happen with the " + nice(dev) + " at the end? Call set_timer again with goal: off, on" + (dev == "AC" ? ", or a temperature like 24" : dev == "MAC" ? ", pause the music, or play the music" : "") + ". If it is only a timer, leave device out");
  if (dev.empty()) item.goal.clear(), item.wish.clear();
  item.device = dev; item.kind = dev == "MAC" ? TimerKind::MAC : !dev.empty() ? TimerKind::DEVICE : a["remind"].yes() || called == TimerKind::REMINDER ? TimerKind::REMINDER : TimerKind::ALARM;
  if (item.kind == TimerKind::REMINDER && item.name.empty()) { item.name = !item.why.empty() ? item.why : a["goal"].text(); if (item.name.empty()) item.kind = TimerKind::ALARM; }

  TimerChange res;
  std::string summary;
  {
    std::lock_guard<std::mutex> l(m_);
    res = timers_.add(std::move(item), s_now, &home_, mac_.here(), music_());
    summary = timers_text_();
  }
  if (!res.ok) return trouble(res.message);
  save_timers_if_dirty_();
  return result(res.message + std::string(a["count"].yes() ? ", the display counts the last minute with big numbers and ticks" : "") + ". Timers " + summary);
}

std::string Rowlet::edit_timer_(const Json &a) {
  const uint32_t s_now = now_s_();
  uint32_t id = (uint32_t) std::max(0.0, a["number"].number(0));
  const std::string match_label = a["label"].text();
  if (!id && !match_label.empty()) {
    std::lock_guard<std::mutex> l(m_);
    const std::string w = Timers::bare(match_label);
    std::vector<uint32_t> hits;
    for (const auto &t : timers_.list) if (has(Timers::bare(Timers::display_name(t)), w.c_str()) || has(Timers::bare(t.words), w.c_str())) hits.push_back(t.id);
    if (hits.size() == 1) id = hits[0];
    else if (hits.size() > 1) return trouble("more than one timer matches \"" + match_label + "\". Say its number or full name. Timers " + timers_text_());
    else return trouble("no timer matches \"" + match_label + "\". Timers " + timers_text_());
  }
  if (!id) {
    std::lock_guard<std::mutex> l(m_);
    if (timers_.list.size() == 1) id = timers_.list[0].id;
    else return trouble("which timer should I change? Timers " + timers_text_());
  }
  bool has_end = false, has_delta = false;
  uint32_t new_end = 0; int32_t delta_s = 0;
  if (a["minutes"] || a["seconds"]) { has_end = true; new_end = s_now + (uint32_t) std::max(1.0, a["minutes"].number() * 60 + a["seconds"].number()); }
  if (a["at"]) {
    int h = 0, m = 0; auto n = time_();
    if (sscanf(a["at"].text().c_str(), "%d:%d", &h, &m) < 1 || !n.is_valid()) return trouble("I do not know the time");
    double d = (h * 60 + m) * 60 - (n.hour * 3600 + n.minute * 60 + n.second);
    if (d <= 5) d += 86400;
    has_end = true; new_end = s_now + (uint32_t) d;
  }
  if (a["delta_minutes"] || a["delta_seconds"]) { has_delta = true; delta_s = (int32_t) lround(a["delta_minutes"].number() * 60 + a["delta_seconds"].number()); }
  TimerChange res; std::string summary;
  {
    std::lock_guard<std::mutex> l(m_);
    res = timers_.edit(id, s_now, has_end, new_end, has_delta, delta_s,
                       (bool) a["new_label"], a["new_label"].text(),
                       (bool) a["device"], a["device"].text(),
                       (bool) a["goal"], a["goal"].text(),
                       (bool) a["why"], a["why"].text());
    summary = timers_text_();
  }
  if (!res.ok) return trouble(res.message);
  save_timers_if_dirty_();
  return result(res.message + ". Timers " + summary);
}

std::string Rowlet::set_device_state_(const Json &a) {
  const std::string dev = Timers::norm_device(a["device"].text());
  if (dev.empty() || !a["on"]) return trouble("say which device and whether it is on or off");
  const bool on = a["on"].yes();
  const uint32_t s_now = now_s_();
  {
    std::lock_guard<std::mutex> l(m_);
    home_.person_says(dev, on, s_now);
    home_dirty_ = true;
    Device &d = device_(dev);
    if (dev == "AC") { ac_.on = on; d.shows = on ? std::to_string(ac_.temperature) : "OFF"; }
    else d.shows = on ? "ON" : "OFF";
  }
  show_devices_();
  const std::string rec = reconcile_timers_(true);
  happened_(low(dev), "you told me the " + nice(dev) + " is " + (on ? "on" : "off"));
  return result("understood, I noted that the " + nice(dev) + " is " + (on ? "on" : "off") + rec);
}

/// Somebody did the task before its timer was over (the AC went off by its remote control): then the timer goes too, and the person is told.
/// in_answer: the text goes into an answer that the person hears anyway. Else Rowlet says it by itself, as soon as nobody talks
std::string Rowlet::reconcile_timers_(bool in_answer) {
  std::vector<TimerItem> removed;
  {
    std::lock_guard<std::mutex> l(m_);
    removed = timers_.reconcile(home_, mac_.here(), music_());
  }
  if (removed.empty()) return "";
  std::string note; const uint32_t s = now_s_();
  for (const auto &t : removed) {
    const std::string to = task_of(t), left = t.end_s > s ? Timers::span(t.end_s - s) : "", now = state_of_(t);
    log_("%s, so its timer is cancelled: %s", now.c_str(), to.c_str());
    happened_("timer", now + " before its timer was over, so you cancelled the timer that would " + to);
    if (in_answer && !alone_) note += ". And its timer (\"" + to + "\"" + (left.empty() ? "" : ", " + left + " were left") + ") is not needed any more: you have cancelled it now. Say that too";
    else tell_soon_(capital(now) + " already, before its timer was over (" + to + (left.empty() ? "" : ", " + left + " were left") + "). So you cancel this timer now. Tell the person that, like: \"" + capital(now) + " already, " + (call_me_.empty() ? "" : call_me_ + ", ") + "so I cancel its timer.\"");
  }
  save_timers_if_dirty_();
  return note;
}

/// all timers as text. Only call it while m_ is held
std::string Rowlet::timers_text_() {
  return timers_.summary(now_s_());
}
static const char *sky(int c) { return c == 0 ? "clear" : c <= 2 ? "partly cloudy" : c == 3 ? "cloudy" : c <= 48 ? "fog" : c <= 57 ? "drizzle" : c <= 67 ? "rain" : c <= 77 ? "snow" : c <= 82 ? "rain showers" : c <= 86 ? "snow showers" : "thunderstorm"; }
std::string Rowlet::weather_(std::string place) {
  float la = lat_, lo = lon_; Block b; std::string p = place_; if (!place.empty() && !has(low(place_), low(place).c_str())) { if (web_.ask("geocoding-api.open-meteo.com", "/v1/search?count=1&name=" + url(place), "", nullptr, b) != 200) return trouble("the weather service does not answer"); Json r = Json(b.p, b.p + b.n)["results"].first(); if (!r) return trouble("I do not know this place"); la = r["latitude"].number(); lo = r["longitude"].number(); p = r["name"].text() + ", " + r["country"].text(); }
  char q[420]; snprintf(q, sizeof(q), "/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset&timezone=auto&forecast_days=4", la, lo); if (web_.ask("api.open-meteo.com", q, "", nullptr, b) != 200) return trouble("the weather service does not answer");
  Json j(b.p, b.p + b.n), c = j["current"], d = j["daily"]; if (!c || !d) return trouble("the weather service gave no numbers"); char o[300]; snprintf(o, sizeof(o), "%s now: %s, %.0f degrees, feels like %.0f, humidity %.0f percent, wind %.0f km/h. ", p.c_str(), sky((int) c["weather_code"].number()), c["temperature_2m"].number(), c["apparent_temperature"].number(), c["relative_humidity_2m"].number(), c["wind_speed_10m"].number()); std::string s = o;
  Json day = d["time"].first(), w = d["weather_code"].first(), hi = d["temperature_2m_max"].first(), lw = d["temperature_2m_min"].first(), r = d["precipitation_probability_max"].first(); for (int i = 0; i < 4 && day; i++) { snprintf(o, sizeof(o), "%s: %s, %.0f to %.0f degrees, rain %.0f percent. ", i == 0 ? "Today" : i == 1 ? "Tomorrow" : day.text().c_str(), sky((int) w.number()), lw.number(), hi.number(), r.number()); s += o; day = d["time"].next(day); w = d["weather_code"].next(w); hi = d["temperature_2m_max"].next(hi); lw = d["temperature_2m_min"].next(lw); r = d["precipitation_probability_max"].next(r); }
  return result(s);
}
static std::string plain(std::string s) { for (auto &p : {std::pair<const char *, const char *>{"&amp;", "&"}, {"&#39;", "'"}, {"&quot;", "\""}, {"&lt;", "<"}, {"&gt;", ">"}, {"&nbsp;", " "}}) for (size_t i; (i = s.find(p.first)) != std::string::npos;) s.replace(i, strlen(p.first), p.second); return s; }
std::string Rowlet::news_(std::string topic) {
  Block b; const std::string p = topic.empty() ? "/rss?hl=en-IN&gl=IN&ceid=IN:en" : "/rss/search?q=" + url(topic) + "&hl=en-IN&gl=IN&ceid=IN:en"; const int r = web_.ask("news.google.com", p, "", nullptr, b, 60000); if (r != 200 || !b.n) return trouble("the news do not answer"); std::string s; int n = 0;
  for (const char *q = strstr(b.p, "<item>"); q && n < 6; q = strstr(q + 6, "<item>")) { const char *a = strstr(q, "<title>"), *e = a ? strstr(a, "</title>") : nullptr; if (!e) break; s += std::to_string(++n) + ". " + plain(std::string(a + 7, e)) + " "; } return n ? result(s) : trouble("no news about it");
}
std::string Rowlet::look_up_(const std::string &words) {
  Block b; if (web_.ask("en.wikipedia.org", "/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrlimit=2&prop=extracts&exintro=1&explaintext=1&exchars=1000&gsrsearch=" + url(words), "", nullptr, b) != 200) return trouble("Wikipedia does not answer");
  Json p = Json(b.p, b.p + b.n)["query"]["pages"]; std::string s; for (Json i = p.first(); i; i = p.next(i)) s += i["title"].text() + ": " + i["extract"].text() + "\n"; return s.empty() ? trouble("nothing found") : result(s);
}
std::string Rowlet::think_(const std::string &question) {
  phase_ = WORKING; mood_(DEEP); auto n = time_(); const std::string body = "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":" + Json::quote(question + "\n\nAnswer in at most 80 words of plain text, without any formatting. " + (n.is_valid() ? "Today is " + n.strftime("%A, %d %B %Y") + ". " : "") + "The person lives in " + place_ + ".") + "}]}]}"; std::string o;
  for (Model &m : THINKERS) {
    if (m.rest_until && (int32_t) (now_ms() - m.rest_until) < 0) continue; model_(m.tag); Block b; const uint32_t t = now_ms(); const int r = web_.ask(HOST, std::string("/v1beta/models/") + m.id + ":generateContent", "x-goog-api-key: " + key_ + "\r\n", &body, b, 200000, 12000); log_("%s: %d after %u ms", m.id, r, (unsigned) (now_ms() - t));
    if (r == 200) { m.rest = 0; Json p = Json(b.p, b.p + b.n)["candidates"].first()["content"]["parts"]; for (Json i = p.first(); i; i = p.next(i)) if (!i["thought"].yes()) o += i["text"].text(); if (!o.empty()) break; } rest_(m, r == 429 ? 300000 : 60000);
  }
  if (talk_model_) model_(talk_model_->tag); phase_ = WAITING; mood_(THINK); return o.empty() ? trouble("the bigger models have no time right now. Answer it yourself") : result(o);
}

// ---------------------------------------------------------------------------------------------------- the Mac
/// gives a wish to the helper on the Mac. It answers at once that it has it; the work itself takes some seconds
std::string Rowlet::ask_mac_(std::string task, const std::string &speaker, bool theatre_goes_on) {
  if (task.empty()) return trouble("what should the Mac do?"); const bool loud = low(task).rfind("volume", 0) == 0 || has(low(task), "mute"), theatre = has(low(speaker), "theat");
  const bool one = by_mac_(); if (loud && theatre && !one) {                      // the Mac is not connected with it: the loudness goes by infrared
    const int v = number_in(task); return v >= 0 ? loudness_("THEATRE", (int) lround([&] { std::lock_guard<std::mutex> l(m_); return device_("THEATRE").steps; }() * std::min(100, v) / 100.0), v) : press_("THEATRE", has(low(task), "mute") ? "mute" : has(low(task), "down") ? "volume down" : "volume up", has(low(task), "mute") ? 1 : 4);
  }
  if (loud && one && !has(low(task), " by ") && number_in(task) < 0 && !has(low(task), "mute")) task += " by 10";      // one loudness for everything: the home theatre follows the Mac
  if (theatre && !loud) {
    if (!has_any(low(task), {"play", "song", "music", "video", "watch", "listen", "window", " tab", "open", "search", "youtube", "next", "mix"})) task = "move the sound";      // it is only about the home theatre: the app on the Mac does this itself, without Claude
    bool off; { std::lock_guard<std::mutex> l(m_); off = device_("THEATRE").shows == "OFF"; }      // it was switched off by me, by its remote control, or the Mac has lost it: then power comes first, that saves 15 seconds
    const bool starts = (theatre_goes_on || off) && !one; if (starts) { const std::string r = power_("THEATRE", true, false); if (r.rfind("{\"error\"", 0) == 0) return r; } task += starts ? " [sound: home theatre, starts]" : " [sound: home theatre, on]";
  } else if (!speaker.empty() && !loud) task += " [sound: mac]"; mac_.theatre_new = false;
 if (!mac_.known()) return trouble("no Mac is connected yet. The Rowlet app has to be started on the Mac once. This can change at any moment: with the next wish ask again"); const bool ok = mac_.give(task); if (ok && theatre && !loud) { start_wait_ = start_at_ != 0; start_at_ = 0; }      // the Mac sets its loudness as soon as it is connected
  log_("the Mac %s: %s", ok ? "has it" : "is offline", task.c_str());
  if (!ok) return trouble("the Mac is offline: it is switched off or asleep, or the Rowlet app on it was closed. Say in one short sentence that the Mac is offline. This can change at any moment: with the next wish call ask_mac again"); Gauge g; g.kind = Gauge::WORD; g.name("MAC", "WORKS");
  if (loud) {          // the app does this itself, at once
    const uint32_t t = now_ms(); while (mac_.loud < 0 && now_ms() - t < 2500) vTaskDelay(pdMS_TO_TICKS(20)); const int v = mac_.loud; if (v >= 0) { MacLink::State s; std::string say; mac_.news(s, say); g.kind = Gauge::LOUDNESS; g.name(one ? "THEATRE" : "MAC", v ? std::to_string(v).c_str() : "MUTE"); g.part = v / 100.0f; g.way = has(low(task), "up") ? 1 : has(low(task), "down") ? -1 : 0; { std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 4200); } const std::string n = one ? "home theatre" : "Mac"; return result(v ? "the loudness of the " + n + " is now " + std::to_string(v) + " percent" + (one ? ", and the Mac has the same, because they are connected" : "") + ". Say the name of the device and the number in your answer: " + n : "the " + n + " is muted now"); }
  }
  { std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 4500); }
  if (theatre && !loud) {                                                      // the Mac looks if it is connected already. If not, I switch the home theatre on
    std::string d, b; const uint32_t t = now_ms(); while (now_ms() - t < 3000 && !(mac_.theatre_new && mac_.theatre)) { if (mac_.press(d, b)) { mac_press_(d, b); break; } vTaskDelay(pdMS_TO_TICKS(20)); }
    return result("the Mac has it: it connects with the home theatre and sends the sound there, this takes about 20 seconds. Say one very short sentence, that it comes in a moment. Do not say that it is connected or plays already");
  }
  const std::string w = low(task); auto begins = [&](std::initializer_list<const char *> l) { for (auto i : l) if (w.rfind(i, 0) == 0) return true; return false; };
  if (begins({"what", "which", "who", "is ", "are ", "how", "check", "tell", "look ", "find out"})) return result("the Mac looks now. You get its answer in some seconds and say it then. Say only that you look, in two or three words");
  if (begins({"pause", "stop", "go on", "resume", "continue", "close", "next", "skip", "previous"})) return result("the Mac does it now. Say it in two or three words");
  if (has_any(w, {"play", "music", "song", "video"})) return result("the Mac has it and starts now. Say one very short sentence, that it comes in a moment. Do not say that it plays already");
  return result("the Mac does it now. You get its answer in some seconds. Say one very short sentence, what it does. Do not say that it is done already");
}
/// the Mac asks for a button of the home theatre while it connects
void Rowlet::mac_press_(const std::string &device, const std::string &button) { log_("the Mac wants: %s %s", device.c_str(), button.c_str()); press_(device, button, 1); if (device == "THEATRE" && button == "power") { start_wait_ = true; start_at_ = 0; } }      // the Mac sets the loudness when it is connected: 38 presses now would only disturb the home theatre
// ---------------------------------------------------------------------------------------------------- timers at their end
/// how it is now, in words: "the AC is off"
std::string Rowlet::state_of_(const TimerItem &t) {
  if (t.kind == TimerKind::MAC) return "the music is off"; std::lock_guard<std::mutex> l(m_); const HomeDevice *d = home_.find(t.device); if (!d) return "it is done"; int want = 0;
  return "the " + nice(t.device) + (d->source == Source::SOUND_ROOM ? " seems to be " : " is ") + (!d->on ? "off" : Timers::is_temp_goal(t, want) ? "at " + std::to_string(d->temp) + " degrees" : "on");
}
/// Rowlet says something by itself: a small bell, then one sentence. Only the brain calls it, while nobody talks and nothing rings.
/// The sentence can never switch anything: actions are refused in it (see message_). Without internet there is only the bell, and the display
void Rowlet::tell_(const std::string &what) {
  log_("it says by itself: %s", what.c_str()); whisper_ = night_() && now_ms() - person_at_ > 1800000; volume_now_();      // at night, when nobody has talked with it for half an hour, it is quiet
  const bool soft = mac_.plays && mac_.here(); if (soft) mac_.hint("~quiet"); signal(sound_, 'b'); const uint32_t a = now_ms(); while (sound_.ringing() && now_ms() - a < 1500) vTaskDelay(pdMS_TO_TICKS(20));
  if (online_ && !key_.empty()) { test_text_ = "This comes from your own program. Nobody said it, and nobody waits for an action. " + what + " Say it in one short, natural sentence and nothing else. Call no action: your program does everything by itself."; tell_next_ = true; converse_({TEXT, sound_.heard}); tell_next_ = false; test_text_.clear(); }
  whisper_ = false; volume_now_(); if (soft) mac_.hint("~back"); rest_after_(true);
}
void Rowlet::tell_soon_(const std::string &what) { std::lock_guard<std::mutex> l(m_); if (tells_.size() < 6) tells_.push_back(what); }
/// the bell of a timer stops. The timer itself has left the list already when it began to ring
void Rowlet::stop_ring_(const char *why) { if (!ringing_.exchange(false)) return; sound_.stop_notes(); note_(""); rang_at_ = now_ms() | 1; log_("it does not ring any more: %s", why); if (phase_ == REST) mood_(IDLE); }

/// the time of a task is over ("AC off in one hour"). First Rowlet says so. The task itself follows two seconds later (see work_timers_): enough for "Lexa, leave it on"
void Rowlet::due_(const TimerItem &t) {
  const std::string boss = call_me_.empty() ? "" : ", " + call_me_;
  if (t.kind == TimerKind::REMINDER) {
    const std::string what = "The person wanted to be reminded at this moment. Of what: \"" + t.name + "\"." + (t.words.empty() ? "" : " Their words were: \"" + t.words + "\".") + " Remind them now."; log_("a reminder: %s", t.name.c_str()); happened_("timer", "you reminded the person: " + t.name);
    { Gauge g; g.kind = Gauge::WORD; g.name("REMINDER", t.name.c_str()); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 8000); } remind_seen_ = person_at_; tell_(what); if (person_at_ == remind_seen_) { remind_ = "Once more, because maybe nobody heard it. " + what; remind_at_ = (now_ms() + 30000) | 1; } return;
  }
  const std::string to = task_of(t); int done; { std::lock_guard<std::mutex> l(m_); done = Timers::reached(t, home_, mac_.here(), music_()); } log_("the time is over: %s", to.c_str());
  { Gauge g; g.kind = Gauge::WORD; g.name("TIMER", task_short(t).c_str()); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 7000); }
  if (done == 1) { happened_("timer", "the time was over to " + to + ", but there was nothing to do any more"); tell_("The time of a timer is over (" + to + "), but " + state_of_(t) + " already, so there is nothing to do. The timer is closed."); return; }
  if (t.kind == TimerKind::MAC && !mac_.here()) {
    log_("the Mac is offline"); if (stops_music(t)) { happened_("timer", "the time was over to stop the music, but the Mac was offline"); tell_("The time of a timer is over (stop the music), but the Mac is offline, so no music plays there. The timer is closed."); return; }
    TimerItem r; r.end_s = r.set_s = now_s_(); r.name = t.name.empty() ? "wake up" : t.name; std::lock_guard<std::mutex> l(m_); timers_.add(std::move(r), now_s_()); return;      // no music for the alarm: then it rings
  }
  next_due_ = t; next_ = true; next_at_ = 0; tell_("The time of a timer is over. In two seconds your program does this: " + to + ". Tell the person, like: \"The time is over" + boss + ", I " + to + " now.\""); next_at_ = (now_ms() + 2000) | 1;      // if the person said no in the meantime, next_ is false
}
/// does what the timer was for
void Rowlet::do_task_(const TimerItem &t) {
  const std::string to = task_of(t); std::string r; const int p = power_wish(t); alone_ = true;
  if (t.kind == TimerKind::MAC) { const std::string task = stops_music(t) ? "pause the music" : has_any(low(t.goal), {"play", "open", "show", "search", "volume"}) ? t.goal : "play some music"; const bool ok = mac_.give(task); if (ok) still_ = stops_music(t); r = ok ? result("the Mac has it") : trouble("the Mac did not take it"); }      // still: its answer is not said as well
  else if (t.device == "AC") { const std::string q = ac_wish(t); r = q.empty() ? trouble("I do not understand what the AC should do: " + t.goal) : climate_(Json(q.data(), q.data() + q.size())); }
  else if (t.device == "THEATRE" && p >= 0) r = power_("THEATRE", p == 1); else r = press_(t.device, t.goal, 1);
  alone_ = false; Json j(r.data(), r.data() + r.size()); const bool bad = (bool) j["error"]; const std::string said = j[bad ? "error" : "result"].text(); log_("%s: %s", to.c_str(), Memory::cut(said, 160).c_str()); mood_(IDLE);
  happened_("timer", bad ? "the time was over to " + to + ", but it did not work: " + Memory::cut(said, 120) : "the time was over, so you did this: " + to);
  if (bad || has(said, "did not hear the AC beep")) tell_soon_("The time of a timer was over, and your program tried to " + to + ". It did not work: " + Memory::cut(said, 200) + ". Tell the person.");
}
/// everything about timers that needs a voice or takes time. Runs in the brain while nobody talks
void Rowlet::work_timers_() {
  // between two songs nothing plays for a moment. Only after 15 seconds the music is really over
  if (mac_.here()) { const bool p = mac_.plays; if (p != played_) { played_ = p; music_end_ = p ? 0 : now_ms() | 1; if (p) reconcile_timers_(false); } else if (const uint32_t e = music_end_; e && (int32_t) (now_ms() - e) > 15000) { music_end_ = 0; reconcile_timers_(false); } }
  // while a timer rings, the music on the Mac is low. The Mac makes it loud again by itself after 45 seconds, so it is told again
  if (ringing_ && mac_.here() && mac_.plays) { if (!low_at_ || (int32_t) (now_ms() - low_at_) > 30000) { mac_.hint("~quiet"); low_at_ = now_ms() | 1; } } else if (low_at_ && !ringing_) { low_at_ = 0; mac_.hint("~back"); }
  if (next_ && next_at_ && (int32_t) (now_ms() - next_at_) > 0) { next_ = false; do_task_(next_due_); }
  TimerItem t; std::string say; bool any = false; { std::lock_guard<std::mutex> l(m_); for (size_t i = 0; i < dues_.size() && !any && !next_; i++) if (!ringing_ || dues_[i].kind != TimerKind::REMINDER) { t = dues_[i]; dues_.erase(dues_.begin() + i); any = true; } if (!any && !next_ && !ringing_ && !tells_.empty()) { say = tells_[0]; tells_.erase(tells_.begin()); } }
  if (any && ringing_) { log_("another timer rings, so this one is done without a word first: %s", task_of(t).c_str()); do_task_(t); tell_soon_("While another timer rang, the time of a second one was over, and your program has done this already: " + task_of(t) + "."); } else if (any) due_(t); else if (!say.empty()) tell_(say);
  if (const uint32_t r = remind_at_; r && !ringing_ && (int32_t) (now_ms() - r) > 0) { remind_at_ = 0; if (person_at_ == remind_seen_) tell_(remind_); }      // nobody has said anything since: once more
}
/// the Mac has finished: music needs no words, anything else is told
void Rowlet::mac_news_() {
  work_timers_(); MacLink::State s; std::string say, dev, but; if (mac_.press(dev, but)) { mac_press_(dev, but); mood_(IDLE); }
  if (mac_.theatre_new.exchange(false) && (mac_.theatre || mac_.gone)) { { std::lock_guard<std::mutex> l(m_); device_("THEATRE").shows = mac_.theatre ? "ON" : "OFF"; if (mac_.theatre) home_.mac_bt_connected(now_s_()); else if (mac_.here()) home_.mac_bt_lost(now_s_()); home_dirty_ = true; } show_devices_(); reconcile_timers_(false); changed_at_ = now_ms(); stale_ = true; }      // the Mac is connected with it, so it is on for sure. Or the Mac has lost it: then probably off
  if (connect_soon_) { connect_soon_ = false; if (!by_mac_() && mac_.give("move the sound [sound: home theatre, starts]")) { log_("the Mac connects with the home theatre"); start_wait_ = true; start_at_ = 0; } }
  if (const uint32_t s = start_at_; s && (int32_t) (now_ms() - s) > 0) { start_loudness_(true); mood_(IDLE); }
  if (off_at_ && (!mac_.plays || (int32_t) (now_ms() - off_at_) > 0)) { off_at_ = 0; { std::lock_guard<std::mutex> l(m_); device_("THEATRE").shows = "ON"; } press_("THEATRE", "power", 1); { std::lock_guard<std::mutex> l(m_); device_("THEATRE").power_at = now_ms() | 1; } mood_(IDLE); }      // the music has stopped, now the home theatre may go off
  if (ringing_ || !mac_.news(s, say)) return; if (still_ && s >= MacLink::DONE) { still_ = false; say.clear(); } if (start_wait_ && s >= MacLink::DONE) { start_wait_ = false; if (!mac_.theatre) start_at_ = now_ms() | 1; }      // it did not connect: then the loudness goes by infrared
  if (s == MacLink::GOT) { log_("the Mac asks: %s", say.c_str()); { Gauge g; g.kind = Gauge::WORD; g.name("MAC", "ASKS YOU"); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 6000); pet_.feel(CURIOUS, now_ms(), 2500); } test_text_ = "A window on the Mac asks the person: " + say + "\nTell them in one short sentence to look at the Mac and to click Allow or Don't allow there. You cannot answer it yourself."; converse_({TEXT, sound_.heard}); phase_ = REST; judge_ = false; if (!ringing_) mood_(sound_.muted ? MUTED : online_ ? IDLE : OFFLINE); return; }
  const bool good = s == MacLink::DONE; const std::string did = mac_.did(); happened_("mac " + std::to_string(now_ms()), good && !did.empty() ? "the Mac has done it: " + did : good && say.empty() ? (mac_.plays ? "the Mac plays now" + (mac_.title().empty() ? std::string(" the music") : ": " + mac_.title()) + (mac_.theatre ? ", on the home theatre" : "") : std::string("the Mac has done it")) : std::string(good ? "the Mac has done it: " : "the Mac could not do it: ") + say); log_("the Mac %s: %s", good ? "is done" : "could not do it", say.c_str());
  { Gauge g; g.kind = Gauge::WORD; g.name("MAC", good ? "DONE" : "FAILED"); std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 4000); pet_.feel(good ? DANCE : SAD, now_ms(), 4000); } if (say.empty()) return;
  if (mac_hush_) { mac_hush_ = false; std::lock_guard<std::mutex> l(m_); last_ = "{\"model\":\"mac\",\"heard\":\"\",\"said\":" + Json::quote(say) + "}"; return; }      // the wish came from the phone: the answer goes there, not into the room
  test_text_ = std::string("The helper on the Mac ") + (good ? "has finished" : "could not do it") + ". It reports: " + say + "\nTell this to the person in one short sentence."; converse_({TEXT, sound_.heard}); phase_ = REST; judge_ = false; if (!ringing_) mood_(sound_.muted ? MUTED : online_ ? IDLE : OFFLINE);
}

/// the number of a loudness wish. goal: "to 30", "40 percent", "volume 5". step: "by 10", "10 more". Both -1: no number was said. Google writes "2:30" when somebody says "to thirty"
struct Said { int goal = -1, step = -1; };
static Said said_in(const std::string &heard) {
  const std::string h = low(heard); size_t i = 0; while (i < h.size() && !isdigit((unsigned char) h[i])) i++; if (i == h.size()) return {};
  if (h[i] == '2' && i + 3 < h.size() + 1 && h.compare(i + 1, 1, ":") == 0 && isdigit((unsigned char) h[i + 2])) i += 2; size_t e = i; while (e < h.size() && isdigit((unsigned char) h[e])) e++;
  const int n = atoi(h.c_str() + i); const std::string before = h.substr(i > 4 ? i - 4 : 0, i > 4 ? 4 : i), after = h.substr(e, 18);
  if (n > 100 || has_any(after, {"time", "step", "minute", "hour", "second", "degree", "clock", "\u00b0"})) return {}; if (has(before, "by ") || has_any(after, {"more", "less", "up", "down", "louder", "quieter", "higher", "lower"})) return {-1, n}; return {n, -1};
}

/// the guard at the door to the Mac. The Mac has no infrared: everything with a remote control is done here, or the model is told which action is the right one. Empty: the task is really for the Mac
std::string Rowlet::not_the_mac_(const std::string &task, const std::string &speaker, const std::string &heard) {
  const std::string w = " " + low(task) + " ", h = low(heard); if (has_any(w, {" play", "song", "music", "video", "youtube", "watch", "window", " tab", "chrome", "browser", "search", " app ", "file", "folder", "website"})) return "";
  const bool theatre = has_any(w, {"theat", "soundbar", "sound bar", " boat", "aavante"}) || (has(low(speaker), "theat") && !has(w, "move the sound")), loud = has_any(w, {"volume", "loud", "quiet", "mute"});
  if (has_any(w, {" ac ", "a/c", "air con", "aircon", "conditioner", "degree"}) || (!theatre && !loud && has_any(w, {"temperature of the room", "cooler", "warmer", "swing", "fan speed"}))) return trouble("the Mac cannot reach the AC, it has no infrared. Call set_ac now");
  if (has_any(w, {" timer", " alarm", "remind"})) return trouble("the Mac does not do this. Call set_timer now"); if (!theatre) return "";
  if (loud) { const int v = number_in(w); return v >= 0 || has_any(w, {" max", " full"}) ? loudness_("THEATRE", 0, v >= 0 ? v : 100) : press_("THEATRE", has(w, "mute") ? "mute" : has_any(w, {"down", "lower", "quiet", "decrease", "reduce"}) ? "volume down" : "volume up", has(w, "mute") ? 1 : 4); }
  const int on = on_or_off(w) >= 0 ? on_or_off(w) : on_or_off(h); if (on == 0) { log_("not for the Mac: the home theatre goes off by infrared"); return power_("THEATRE", false); }
  if (on == 1 || has_any(w, {"connect", "bluetooth", "pair", "move the sound", "sound to"})) return "";      // on: the infrared goes out first, then only the app connects it (see ask_mac_)
  return trouble("the Mac cannot press buttons of the home theatre, it has no infrared. Call press_button now, with device THEATRE");
}

/// "louder by 10": exactly ten percent, whatever the model thinks how many presses that are
std::string Rowlet::step_(const std::string &device, const std::string &way, int percent) {
  if (device == "THEATRE" && by_mac_()) return ask_mac_("volume " + way + " by " + std::to_string(percent), ""); int steps; { std::lock_guard<std::mutex> l(m_); steps = device_(device).steps; } return press_(device, "volume " + way, std::max(1, (int) lround(steps * percent / 100.0)));
}

/// a loudness wish without the name of a device belongs to the one that makes the sound now, also when the model picks another one. Empty: everything is right
std::string Rowlet::aimed_(const std::string &name, const Json &a, const Turn &t) {
  std::string dev, way; int percent = -1, times = 3;
  if (name == "press_button") { const int i = find_(a["device"].text(), a["button"].text()); if (i < 0) return ""; std::lock_guard<std::mutex> l(m_); dev = buttons_[i].device; way = buttons_[i].shows == "+1" ? "up" : buttons_[i].shows == "-1" ? "down" : buttons_[i].shows == "MUTE" ? "mute" : ""; times = std::max(1, (int) a["times"].number(3)); }
  else if (name == "set_loudness") { const int i = find_(a["device"].text(), "volume up"); if (i < 0) return ""; std::lock_guard<std::mutex> l(m_); dev = buttons_[i].device; way = "to"; percent = a["percent"] ? (int) a["percent"].number() : (int) lround(100 * a["level"].number() / std::max(1, device_(dev).steps)); }
  else if (name == "set_volume") { dev = "ROWLET"; const std::string c = a["change"].text(); way = c == "louder" ? "up" : c == "quieter" ? "down" : "to"; percent = (int) a["percent"].number(50); }
  else if (name == "ask_mac" && !a["speaker"]) { const std::string w = low(a["task"].text()); if (w.rfind("volume", 0) != 0 && !has(w, "mute")) return ""; dev = mac_.theatre ? "THEATRE" : "MAC"; way = has(w, "mute") ? "mute" : has(w, "up") ? "up" : has(w, "down") ? "down" : "to"; percent = number_in(w); }
  if (way.empty()) return ""; const Said said = said_in(wish_of_(t)); if (said.goal >= 0 && (way == "up" || way == "down")) { way = "to"; percent = said.goal; } const std::string h = low(wish_of_(t)), to = sound_of_();
  if (to.empty() || to == dev || !has_any(h, {"volume", "loud", "quiet", "soft", "sound", "mute", "max", "full", "awaz", "awaaz", "aawaz", "low", "high", "increase", "decrease", "\u0935\u0949\u0932\u094d\u092f\u0942\u092e", "\u0906\u0935\u093e", "\u0924\u0947\u091c", "\u0927\u0940"})) return "";
  if (has_any(h, {"theat", "theâ", "boat", "boot", " both", "bot ", "soundbar", "sound bar", "speaker", "music system", "mac", "laptop", "computer", "your", "yourself", "you ", "rowlet", "voice", "tv", "television", "\u0925\u093f\u090f\u091f", "\u0925\u093f\u092f\u0947\u091f", "\u092c\u094b\u091f", "\u092e\u0948\u0915", "\u0905\u092a\u0928\u0940", "\u0924\u0947\u0930\u0940", "\u0924\u0941\u092e\u094d\u0939\u093e\u0930\u0940"})) return "";
  log_("nobody named a device: this is for the %s, not for the %s", nice(to).c_str(), nice(dev).c_str()); { const uint32_t s = now_s_(); std::lock_guard<std::mutex> l(m_); loud_last_ = to; loud_at_ = s; memory_.touch(s, to == "MAC" ? "the music on the Mac" : to == "ROWLET" ? "your own voice" : "the " + nice(to)); }
  if (to == "MAC") return ask_mac_(way == "to" ? "volume " + std::to_string(percent) : way == "mute" ? "mute" : "volume " + way + (said.step > 0 ? " by " + std::to_string(said.step) : ""), ""); if (to == "ROWLET") { set_volume_(way == "up" ? volume_ + 12 : way == "down" ? volume_ - 12 : way == "mute" ? 0 : percent); return result("your own voice is now at " + std::to_string(volume_) + " percent. Say that it is your own voice"); }
  if (way == "to") { int steps; { std::lock_guard<std::mutex> l(m_); steps = device_(to).steps; } return loudness_(to, (int) lround(steps * percent / 100.0), percent); } if (said.step > 0 && way != "mute") return step_(to, way, said.step); return press_(to, way == "mute" ? "mute" : "volume " + way, way == "mute" ? 1 : times);
}
/// what was used last: that is what "it" means
void Rowlet::used_(const std::string &name, const Json &a) {
  std::string thing, loud; if (name == "set_ac") thing = "the AC"; else if (name == "set_timer") thing = "the timer"; else if (name == "set_volume") loud = "ROWLET"; else if (name == "ask_mac") { const std::string w = low(a["task"].text()); thing = mac_.plays || has(w, "play") || has(w, "music") || has(w, "song") ? "the music on the Mac" : "the Mac"; if (w.rfind("volume", 0) == 0 || has(w, "mute")) loud = mac_.theatre ? "THEATRE" : "MAC"; }
  else if (name == "press_button" || name == "set_loudness") { const int i = find_(a["device"].text(), name == "set_loudness" ? "volume up" : a["button"].text()); if (i >= 0) { std::lock_guard<std::mutex> l(m_); thing = "the " + nice(buttons_[i].device); if (buttons_[i].shows == "+1" || buttons_[i].shows == "-1") loud = buttons_[i].device; } }
  const uint32_t s = now_s_(); std::lock_guard<std::mutex> l(m_); if (!thing.empty()) memory_.touch(s, thing); if (!loud.empty()) { loud_last_ = loud; loud_at_ = s; }
}

static bool is_step(const Button &b) { if (b.shows == "+1" || b.shows == "-1") return true; const std::string n = low(b.name); for (const char *w : {"up", "down", "+", "-", "next", "prev", "bass", "treble", "left", "right", "channel", "speed", "bright", "dark"}) if (has(n, w)) return true; return false; }
std::string Rowlet::act_(const std::string &name, const Json &a, Turn &t) {
  t.aimed = false; if (const std::string r = aimed_(name, a, t); !r.empty()) { t.aimed = true; return r; }
  if (name == "get_time") { auto n = time_(); return n.is_valid() ? result(n.strftime("it is %H:%M:%S on %A, %d %B %Y")) : trouble("the time is not known yet"); }
  if (name == "press_button") {                                                // on and off (or play and pause) are often the same button: twice would undo it. Only steps may come again
    const int i = find_(a["device"].text(), a["button"].text()); bool twice = false; { std::lock_guard<std::mutex> l(m_); if (i >= 0 && !is_step(buttons_[i])) { twice = std::find(t.pressed.begin(), t.pressed.end(), i) != t.pressed.end(); t.pressed.push_back(i); } } if (twice) return result("this was already sent a moment ago, and it is done. Do not press it again. The devices now: " + left_text_);
    if (i >= 0 && buttons_[i].shows == "TOGGLE") { const std::string wh = low(wish_of_(t)); const std::string w = a["wish"].text(); if (has(wh, "still off") || has(wh, "is off already") || has(wh, "it's off") || has(wh, "it is off")) { std::lock_guard<std::mutex> l(m_); home_.person_says(buttons_[i].device, false, now_s_()); home_dirty_ = true; } else if (has(wh, "still on") || has(wh, "is on already") || has(wh, "it's on") || has(wh, "it is on")) { std::lock_guard<std::mutex> l(m_); home_.person_says(buttons_[i].device, true, now_s_()); home_dirty_ = true; } const int on = w == "on" ? 1 : w == "off" ? 0 : on_or_off(wish_of_(t)); if (on >= 0) return power_(buttons_[i].device, on == 1); }
    if (const Said v = said_in(wish_of_(t)); i >= 0 && (buttons_[i].shows == "+1" || buttons_[i].shows == "-1")) { if (v.goal >= 0) { log_("a number was said: %d percent, not a step", v.goal); return loudness_(buttons_[i].device, 0, v.goal); } if (v.step > 0) return step_(buttons_[i].device, buttons_[i].shows == "+1" ? "up" : "down", v.step); }
    return press_(a["device"].text(), a["button"].text(), (int) a["times"].number(1));
  }
  if (name == "set_ac") return climate_(a);
  if (name == "ask_mac") { mac_hush_ = t.hush; if (const std::string r = not_the_mac_(a["task"].text(), a["speaker"].text(), wish_of_(t)); !r.empty()) return r; for (auto &c : t.calls) if (c.rfind("ask_mac|", 0) == 0) return result("the Mac has the task already. Once is enough"); std::string where = a["speaker"].text(); if (where.empty() && names_theatre(a["task"].text())) where = "home theatre"; const std::string w = low(a["task"].text()); if (w == "volume up" || w == "volume down") { const Said v = said_in(wish_of_(t)); if (v.goal >= 0) return ask_mac_("volume " + std::to_string(v.goal), where); if (v.step > 0) return ask_mac_(w + " by " + std::to_string(v.step), where); } return ask_mac_(a["task"].text(), where, theatre_on(wish_of_(t))); }
  if (name == "ask_update") {
    const uint32_t v = phone_.update_available_version();
    if (!v) return trouble("no new update is available right now");
    std::string why;
    if (!can_update_(why, true)) return trouble("cannot update right now: " + why);
    phone_.mark_update_asked(v, now_ms());
    t.asked_update = true;
    const std::string nt = phone_.update_available_note();
    return result("Version " + std::to_string(v) + " is ready" + (nt.empty() ? "" : ": " + nt) + ". Ask clearly: Shall I do it now, boss? Do NOT call install_update in this turn.");
  }
  if (name == "install_update") {
    if (t.asked_update) return trouble("wait for the person to say yes first");
    const uint32_t v = phone_.consume_update_asked(now_ms());
    if (!v) return trouble("ask the person first with ask_update and wait for a clear yes");
    std::string why;
    if (!phone_.request_update_install(v, why, true)) return trouble("cannot start update: " + why);
    return result("version " + std::to_string(v) + " is loaded after this sentence, that takes about half a minute. Then you start again by yourself. Say it in one short sentence");
  }
  if (name == "connect_phone") { phone_.open_door(300000); return result("for five minutes a phone can connect now. The person opens the Rowlet app on the phone, in the same Wi-Fi as I am, and taps Connect. Another phone that was connected before is locked out then"); }
  if (name == "connect_mac") { mac_.open_door(180000); return result("for three minutes a Mac can connect now. If the Rowlet app runs on the Mac (two small eyes at the top of the screen), it connects by itself within some seconds"); }
  if (name == "test_ac_signal") { if (!ac_.kind) return trouble("the remote control of the AC is not known yet"); aim_next_ = 40; return result("the test starts as soon as you have finished speaking: I send a signal every two seconds, for up to 80 seconds. Tell the person in one sentence: turn me a little, wait for two signals, turn again, until the AC beeps every time. My button stops the test"); }
  if (name == "set_loudness") { const std::string d = a["device"].text(); int steps = 30; { const int up = find_(d, "volume up"); if (up >= 0) { std::lock_guard<std::mutex> l(m_); steps = device_(buttons_[up].device).steps; } } return loudness_(d, a["percent"] ? (int) lround(steps * a["percent"].number() / 100) : (int) a["level"].number(steps / 3), a["percent"] ? (int) a["percent"].number() : -1); }
  if (name == "learn_remote") { std::vector<std::string> v; Json q = a["buttons"]; for (Json i = q.first(); i; i = q.next(i)) if (!i.text().empty()) v.push_back(i.text()); const std::string d = a["device"].text(); if (d.empty()) return trouble("which device?"); if (v.empty()) v = usual(d); std::lock_guard<std::mutex> l(m_); teach_device_ = d; teach_names_ = v; return result("It starts as soon as you have finished speaking: " + std::to_string(v.size()) + " buttons, my display names one after the other. Say now, in one sentence: hold the remote control close to me and press the button that my display shows; my own button leaves one out"); }
  if (name == "learn_button") return learn_(a["device"].text(), a["button"].text(), a["shows"].text());
  if (name == "forget_button") { const int i = find_(a["device"].text(), a["button"].text()); if (i < 0) return trouble("no such button"); const std::string n = buttons_[i].name; drop_button_(i); return result("forgot " + n); }
  if (name == "set_timer") return timer_(a, wish_of_(t));
  if (name == "edit_timer") return edit_timer_(a);
  if (name == "set_device_state") return set_device_state_(a);
  if (name == "cancel_timer") {
    TimerChange res; std::string summary; const uint32_t id = (uint32_t) std::max(0.0, a["number"].number(0)); const std::string l1 = a["label"].text(), k1 = a["kind"].text(); const bool all = a["all"].yes(), any = !id && l1.empty() && k1.empty() && !all;
    // the task whose sentence was just said, and that is not done yet: "no, leave it on"
    if (next_ && (any || id == next_due_.id || (!l1.empty() && has(bare(Timers::display_name(next_due_) + task_of(next_due_)), bare(l1).c_str())))) { next_ = false; log_("the person does not want it: %s", task_of(next_due_).c_str()); happened_("timer", "the person did not want it any more, so you did not " + task_of(next_due_)); return result("it is cancelled: you do not " + task_of(next_due_) + ", everything stays as it is"); }
    // the one that rings, or that rang until the person said the name
    if (ringing_ || (rang_at_ && (int32_t) (t.t_name - rang_at_) < 1500 && (int32_t) (now_ms() - rang_at_) < 60000)) { const bool it = any || id == ringing_id_ || (!id && k1 == "alarm") || (!l1.empty() && has(bare(rang_), bare(l1).c_str())); if (it || all) { stop_ring_("it was cancelled"); rang_at_ = 0; bool more; { std::lock_guard<std::mutex> l(m_); more = !timers_.list.empty(); } if (it || !more) return result("the timer that rang is off now. Say only one or two words"); } }
    {
      std::lock_guard<std::mutex> l(m_);
      res = timers_.cancel(id, l1, k1, all);
      summary = timers_text_();
    }
    if (!res.ok) return trouble(res.message);
    save_timers_if_dirty_();
    return result(res.message + ". Timers " + summary);
  }
  if (name == "set_volume") { const std::string c = a["change"].text(); set_volume_(c == "louder" ? volume_ + 12 : c == "quieter" ? volume_ - 12 : (int) a["percent"].number(volume_)); return result("your own voice is now at " + std::to_string(volume_) + " percent. Say that it is your own voice"); }
  if (name == "get_weather") return weather_(a["place"].text());
  if (name == "get_news") return news_(a["topic"].text());
  if (name == "look_up") return look_up_(a["words"].text());
  if (name == "think_hard") return think_(a["question"].text());
  if (name == "remember") { const std::string n = a["note"].text(); if (n.empty()) return trouble("nothing to note"); std::lock_guard<std::mutex> l(m_); notes_ += (notes_.empty() ? "  - " : "\n  - ") + n; while (notes_.size() > 3000) { const size_t i = notes_.find('\n'); if (i == std::string::npos) break; notes_.erase(0, i + 1); } save_("notes", notes_); return result("noted"); }
  if (name == "forget") { const std::string w = low(a["words"].text()); std::lock_guard<std::mutex> l(m_); std::string o; int n = 0; for (size_t i = 0; i < notes_.size();) { size_t e = notes_.find('\n', i); if (e == std::string::npos) e = notes_.size(); const std::string q = notes_.substr(i, e - i); if (!w.empty() && has(low(q), w.c_str())) n++; else o += (o.empty() ? "" : "\n") + q; i = e + 1; } notes_ = o; save_("notes", notes_); return n ? result("forgotten") : trouble("no such note"); }
  if (name == "show_feeling") { const int m = mood_by_name(a["feeling"].text().c_str()); if (m < HAPPY) return trouble("unknown feeling"); feel_((Mood) m, 4500); return result("shown"); }
  if (name == "talk_mode") { chat_ = a["on"].yes(); cuts_ = 0; return result(chat_ ? "on. Nobody has to say Lexa now" : "off"); }
  if (name == "set_voice") { const std::string v = a["voice"].text(); if (v.empty() || !has(VOICES, v.c_str())) return trouble(std::string("known voices: ") + VOICES); voice_ = v; save_("voice", v); t.leave = true; return result("ready. The new voice comes with the next talk"); }
  if (name == "stop") { t.silent = true; chat_ = false; add_note_("ear", "stopped by user"); feel_(HAPPY, 1200); return ""; }
  if (name == "just_called") { t.silent = t.called = true; add_note_("ear", "only the name was called"); if (t.bell) t.called = false; return ""; }      // the name alone stopped the bell of a timer: nothing more is meant
  if (name == "not_for_me") { t.silent = true; add_note_("ear", "not for me"); feel_(CURIOUS, 1500); return ""; }
  return trouble("there is no such action");
}

}  // namespace rowlet
