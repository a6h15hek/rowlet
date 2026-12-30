// The body: ears, face, front light, infrared, button, memory, and a small page for tests.
#include "rowlet.h"
#include "sign.h"
#include "esphome/components/network/util.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"
#ifdef USE_ESP32_CRASH_HANDLER
#include "esphome/components/esp32/crash_handler.h"
#include "esphome/components/logger/logger.h"
#endif
#include <cstdarg>
#include <esp_attr.h>
#include <esp_http_server.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_wifi.h>
#include <lwip/stats.h>
#include <nvs.h>
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC optimize("O2")

namespace rowlet {

static const char *const TAG = "rowlet";
static const Note CHIRP[] = {{1319, 70, 45}, {1760, 110, 45}}, HELLO[] = {{784, 90, 40}, {988, 90, 40}, {1319, 90, 40}, {1568, 180, 40}}, FALL[] = {{988, 110, 40}, {740, 170, 40}}, TICK[] = {{2093, 45, 35}}, GOT[] = {{1568, 60, 45}, {2093, 120, 45}};
static const Note ALARM[] = {{1319, 130, 80}, {1568, 130, 80}, {2093, 200, 80}, {0, 140, 0}, {1319, 130, 80}, {1568, 130, 80}, {2093, 200, 80}, {0, 700, 0}}, BELL[] = {{1319, 380, 60}, {1047, 620, 60}};      // BELL: before it says something by itself
template<int N> static void play(Sound &s, const Note (&n)[N], int times = 1) { s.play(n, N, times); }
void signal(Sound &s, char which) { switch (which) { case 'c': play(s, CHIRP); break; case 'h': play(s, HELLO); break; case 'f': play(s, FALL); break; case 't': play(s, TICK); break; case 'g': play(s, GOT); break; case 'a': play(s, ALARM, 30); break; case 'b': play(s, BELL); break; } }

// the last lines of the notes stay in a small memory that a restart does not clear. So Rowlet can tell afterwards what happened before it
static constexpr uint32_t KEPT_SIZE = 3400, KEPT_MARK = 0x524F574C; static RTC_NOINIT_ATTR struct { uint32_t mark, n; char text[KEPT_SIZE]; } kept;
static void keep(const char *s) { if (kept.mark != KEPT_MARK) { kept.mark = KEPT_MARK; kept.n = 0; } for (; *s; s++) { kept.text[kept.n % KEPT_SIZE] = *s; kept.n = kept.n + 1; } }
static std::string kept_text() { std::string s; if (kept.mark != KEPT_MARK) return s; for (uint32_t i = kept.n > KEPT_SIZE ? kept.n - KEPT_SIZE : 0; i < kept.n; i++) { const char c = kept.text[i % KEPT_SIZE]; s += c == '\n' || (c >= ' ' && c < 127) ? c : '?'; } return s; }

// the same for the memory of the last hour, so that a new program does not forget what was said. Without power it is gone
static constexpr uint32_t MEMO_SIZE = 2600; static RTC_NOINIT_ATTR struct { uint32_t mark, n, sum; char text[MEMO_SIZE]; } memo;
static uint32_t sum_of(const char *s, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t) s[i]) * 16777619u; return h; }
// how often it fell over, one after the other. Three times: it goes on with a simple face, so that everything else still works and a new program can be loaded
static RTC_NOINIT_ATTR struct { uint32_t mark, n; } falls;
void keep_memory(const std::string &s) { const size_t n = std::min<size_t>(s.size(), MEMO_SIZE); memcpy(memo.text, s.data(), n); memo.n = n; memo.sum = sum_of(memo.text, n); memo.mark = KEPT_MARK; }
/// how many answers each model gave today. A restart does not forget them
static RTC_NOINIT_ATTR struct { uint32_t mark, day, n[3]; } counts; static void count_day(uint32_t now) { const uint32_t d = (now + 19800) / 86400; if (counts.mark != KEPT_MARK || (counts.day != d && now > 1600000000)) { counts.mark = KEPT_MARK; counts.day = d; for (auto &v : counts.n) v = 0; } }
void count_answer(int i, uint32_t now) { count_day(now); if (i >= 0 && i < 3) counts.n[i] = counts.n[i] + 1; } uint32_t answers_today(int i, uint32_t now) { count_day(now); return counts.n[i]; }
static std::string kept_memory() { return memo.mark == KEPT_MARK && memo.n <= MEMO_SIZE && memo.sum == sum_of(memo.text, memo.n) ? std::string(memo.text, memo.n) : ""; }

void Rowlet::log_(const char *f, ...) {
  char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a); ESP_LOGI(TAG, "%s", b); if (!tests_) return;
  std::lock_guard<std::mutex> l(m_); logged_at_ = now_ms(); char t[24]; snprintf(t, sizeof(t), "%.2f ", now_ms() / 1000.0f); log_text_ += t; log_text_ += b; log_text_ += '\n'; keep(t); keep(b); keep("\n"); if (log_text_.size() > 9000) log_text_.erase(0, 3000);
}

static const char *const WHY[] = {"?", "power on", "reset pin", "program", "crash", "interrupt watchdog", "task watchdog", "watchdog", "deep sleep", "power too low", "sdio"};
// ---------------------------------------------------------------------------------------------------- start
void Rowlet::setup() {
  memory_.unpack(kept_memory()); { const int why = esp_reset_reason(); if (falls.mark != KEPT_MARK || why < 4 || why > 7) falls.n = 0; else falls.n = falls.n + 1; falls.mark = KEPT_MARK; calm_ = falls.n >= 3; }      // 4 to 7: a crash or a watchdog
  if (tests_) {                                                                // why did it start? And what was before
    const int why = esp_reset_reason(); if (why != ESP_RST_POWERON) { before_ = kept_text(); }
    log_text_ = before_.empty() ? "" : "--- before the restart ---\n" + before_ + "\n--- after it ---\n"; kept.mark = 0; log_("started: %s%s", why >= 0 && why < 11 ? WHY[why] : "?", calm_ ? ". It fell over three times: the simple face" : "");
#ifdef USE_ESP32_CRASH_HANDLER
    if (esphome::esp32::crash_handler_has_data() && esphome::logger::global_logger) { esphome::logger::global_logger->add_log_callback(this, [](void *x, uint8_t, const char *tag, const char *m, size_t n) { if (tag && !strcmp(tag, esphome::esp32::CRASH_LOG_TAG)) { auto *r = (Rowlet *) x; std::lock_guard<std::mutex> l(r->m_); r->log_text_ += std::string(m, n) + "\n"; } }); esphome::esp32::crash_handler_log(); esphome::esp32::crash_handler_clear(); }
#endif
  }
  { esp_task_wdt_config_t w = {}; w.timeout_ms = 15000; w.trigger_panic = true; esp_task_wdt_reconfigure(&w); }      // 5 seconds are short for something that waits for the internet
  mac_.key = load_("mac"); mac_.save = [this](const std::string &k) { save_("mac", k); }; mac_.note = [this](const char *s) { log_("%s", s); }; mac_.clock = [this] { auto n = time_(); return n.is_valid() ? (uint32_t) n.timestamp : 0u; };
  events_ = xQueueCreate(8, sizeof(Event)); wishes_ = xQueueCreate(8, sizeof(std::shared_ptr<Wish> *)); sends_ = xQueueCreate(16, sizeof(Shot *)); model_text_ = "4-LIVE";
  key_ = load_("key"); phone_.set_secret_hint(key_); voice_ = load_("voice"); if (voice_.empty()) voice_ = "Leda"; notes_ = load_("notes"); const std::string v = load_("volume"); if (!v.empty()) volume_ = atoi(v.c_str()); { const std::string b = load_("beep"); sscanf(b.c_str(), "%f %f %f %f %f %f", &beeps_[0].hz, &beeps_[0].db, &beeps_[1].hz, &beeps_[1].db, &beeps_[2].hz, &beeps_[2].db); } choice_ = atoi(("0" + load_("talker")).c_str()) - 1; load_buttons_(); home_.unpack(load_("home")); timers_.unpack(load_("timers")); { const std::string a = load_("ac"); if (a.size() == 5) { ac_.kind = a[0]; ac_.on = a[1]; ac_.mode = a[2]; ac_.temperature = a[3]; ac_.fan = a[4]; if (ac_.kind) { Device &d = device_("AC"); d.level = ac_.temperature; d.shows = ac_.on ? std::to_string(ac_.temperature) : "OFF"; if (home_.device("AC").sure == Sure::UNKNOWN) { home_.set_state("AC", ac_.on, 0, Source::SAVED, Sure::PROBABLY); home_.device("AC").temp = ac_.temperature; home_.device("AC").mode = ac_.mode; home_.device("AC").fan = ac_.fan; } } } } show_devices_(); volume_now_();
  { const int why = esp_reset_reason(); const std::string cfg_rb = config_.load(load_("cfg_cur"), load_("cfg_prev"), load_("cfg_meta"), why >= 4 && why <= 7, now_s_(), now_ms()); phone_.set_config_state(config_.version(), config_.blocked_version()); add_note_("start", std::string("started: ") + (why >= 0 && why < 11 ? WHY[why] : "?") + (calm_ ? " (simple face)" : "")); if (!cfg_rb.empty()) { config_dirty_ = true; config_meta_dirty_ = true; phone_.ask_state_push(); log_("%s", cfg_rb.c_str()); add_note_("error", cfg_rb); } }
#ifdef ESP_PLATFORM
  phone_.set_flash_ops(esp_flash_ops());
#endif
  { const bool pv = phone_.flash && phone_.flash->is_pending_verify && phone_.flash->is_pending_verify(); const std::string urb = phone_.init_updater(load_("upd_meta"), pv, now_ms()); if (!urb.empty()) { upd_meta_dirty_ = true; phone_.ask_state_push(); log_("%s", urb.c_str()); add_note_("error", urb); } }
  if (void *p = heap_caps_calloc(1, sizeof(SoundLearner), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) sound_learn_ = new (p) SoundLearner();
  if (void *p = heap_caps_calloc(1, sizeof(Feel), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) { room_ = new (p) Feel(); whistle_.seen = [this](const float *q) { room_->look(q); }; } pet_.life.seed(esp_random());
  sound_.on_sound = [this](int16_t *x, size_t n) { this->hear_(x, n); };
  if (!sound_.setup(pins_)) { this->mark_failed(); return; }
  xTaskCreatePinnedToCore([](void *x) { static_cast<Rowlet *>(x)->face_(); }, "face", 5120, this, 7, &face_task_, 0);      // above the brain: when a long answer arrives at once, the brain is busy for seconds, and everybody who needs the face would wait
  xTaskCreatePinnedToCore([](void *x) { static_cast<Rowlet *>(x)->brain_(); }, "brain", 13312, this, 6, &brain_task_, 0); phone_start_();
}

// ---------------------------------------------------------------------------------------------------- every 10 ms, in the sound task
// A sentence right before the name belongs to it. In ms: how long the name itself is, seen from the moment when it was noticed; the longest pause between the sentence and the name; the pause that divides two sentences;
// how far back it goes (about 20 words); and how long it has to be quiet after the name, until the name was the last word
static constexpr uint32_t NAME_LONG = 620, JOIN = 1400, SPLIT = 900, MOST = 10500, SONG = 3200, LAST_QUIET = 520, LAST_LOW = 450; static constexpr float DROP = 12;
void Rowlet::hear_(int16_t *x, size_t n) {
  if (mic_) mic_->push(x, n); const Ears &e = sound_.ears; levels_[level_n_++ & 255] = (uint8_t) std::max(0.0f, std::min(200.0f, e.level));
  if (e.level > std::max(e.quiet + 34, 88.0f) && slow_level_ < e.level - 22) bang_ = true;            // something fell, a door, a clap
  slow_level_ += (e.level - slow_level_) * 0.08f; talk_share_ = talk_share_ * 0.99f + (e.speaking() ? 0.01f : 0);
  if (whistle_.add(x, n) && !sound_.making_sound() && now_ms() - std::max<uint32_t>(sent_at_, known_at_) > 3500) {      // an AC beeps when it gets a command: that is no whistle
    Event q{WHISTLE, sound_.heard}; xQueueSend(events_, &q, 0); }
  if (listen_start_.exchange(false)) { sentence_.first = listen_first_; sentence_.start(); verdict_ = Sentence::WAITING; judge_ = true; }
  talk_before_.add(e.speaking()); if (sound_.making_sound()) own_pos_ = sound_.heard.load();
  // the name came right behind other words. If it is quiet now, it was the last word of the sentence: "play some music, Lexa". If somebody goes on speaking, it was another word that sounds like it.
  // Quiet is also: much softer than the name was. With a fan, music or other people in the room it never gets really silent. For a weak hit while music plays, weak_end_ms also ends it.
  if (const uint32_t m = maybe_at_) {
    const uint32_t elapsed = now_ms() - m; const bool was_weak = maybe_weak_;
    maybe_low_ = e.level < maybe_top_ - config_.weak_drop_db() ? maybe_low_ + 10 : std::max(0, maybe_low_ - 40);
    if (e.silent_ms() >= config_.last_quiet_ms() || maybe_low_ >= config_.weak_last_low_ms() || (was_weak && mac_.plays && mac_.here() && elapsed >= (uint32_t) config_.weak_end_ms())) { maybe_at_ = 0; maybe_weak_ = false; Event q = maybe_; q.last = 1; q.weak = was_weak ? 1 : 0; xQueueSend(events_, &q, 0); }
    else if (elapsed > 1150) { maybe_at_ = 0; maybe_weak_ = false; if (!was_weak) other_word_ = !maybe_last_; }
  }
  // While music plays, the Mac makes it quiet as soon as somebody calls. That sounds like the end of a sentence, so it listens for a while in any case
  if (judge_) { const auto w = sentence_.add(e); if (const uint32_t u = listen_least_; w == Sentence::DONE && u && (int32_t) (u - now_ms()) > 0) { if (e.speaking()) sentence_.goes_on(); } else { verdict_ = w; if (w >= Sentence::DONE) { over_at_ = sound_.heard.load(); judge_ = false; } } }
}

bool Rowlet::allow_silent_check_(uint32_t now) {
  std::lock_guard<std::mutex> l(m_);
  const uint32_t t = now | 1;
  const int gap_ms = config_.weak_gap_ms(), limit_hr = config_.weak_per_hour();
  if (limit_hr <= 0) return false;
  if (silent_last_at_ && (int32_t) (t - silent_last_at_) < gap_ms) return false;
  int recent = 0;
  for (uint32_t h : silent_hits_) if (h && (uint32_t) (t - h) < 3600000u) recent++;
  if (recent >= limit_hr) return false;
  silent_last_at_ = t; silent_hits_[silent_n_++ % 60] = t;
  return true;
}

void Rowlet::called(bool last) {                                                        // from the wake word part. Somebody who calls makes a short pause before the name; in the middle of a sentence it is another word
  const uint32_t t = level_n_; int top = 0; for (uint32_t i = 1; i < 90; i++) top = std::max(top, (int) levels_[(t - i) & 255]); int run = 0, best = 0; for (uint32_t i = 40; i < 170; i++) { if (levels_[(t - i) & 255] < top - 11) best = std::max(best, ++run); else run = 0; }
  const int need = mac_.plays || now_ms() - talked_at_ < 90000 ? 4 : 14;           // with music there is no silence, and in the middle of a talk people are quicker
  const uint32_t name_long = config_.name_long_ms(), join_ms = config_.join_ms(), split_ms = config_.split_ms(), most_ms = config_.most_ms(), song_ms = config_.song_ms();
  Event q{NAME, sound_.heard, top - sound_.ears.quiet}; if (!sound_.making_sound()) { const auto b = talk_before_.look(name_long, join_ms, split_ms, most_ms); if (b.spoken >= 350) q.back = (mac_.plays && mac_.here()) || b.from + 100 >= most_ms ? std::min(b.from, name_long + song_ms) : b.from; }      // music and the television never stop: that is no sentence, only the last seconds can be words for me
  auto wait = [&](bool weak) { float v = 0; for (uint32_t i = 1; i < 45; i++) v = std::max(v, (float) levels_[(t - i) & 255]); maybe_top_ = v; maybe_low_ = 0; maybe_ = q; maybe_last_ = last; maybe_weak_ = weak; maybe_at_ = now_ms() | 1; };      // how loud the name itself was, without the sentence before it
  if (trial()) log_("trial: ear %d, %.0f dB louder than the room, %u ms of speech up to it, pause before it %d ms", last ? 2 : 1, q.clear, (unsigned) q.back, best * 10);
  if (ringing_ && !trial()) { maybe_at_ = 0; maybe_weak_ = false; if (now_ms() - name_at_ > 1500) { name_at_ = now_ms(); q.back = 0; q.last = 0; xQueueSend(events_, &q, 0); } return; }      // a timer rings: the name stops it, whichever ear heard it, and without any other condition
  if (last) {                                                                 // the second ear finds many words, so it counts only if a sentence ran up to the name and it is quiet afterwards. When the first ear was quicker, nothing is left to do
    if (mac_.plays && mac_.here()) {                                          // while music plays, every hit of the second ear goes the weak way: no face, no sound, music stays loud, Gemini decides. At most 1 in weak_gap_s and weak_per_hour in an hour
      if (!q.back || maybe_at_ || now_ms() - name_at_ <= 1800 || phase_ != REST || sound_.making_sound()) { add_note_("ear", !q.back ? "ear 2 skipped: no sentence before name" : phase_ != REST ? "ear 2 skipped: busy" : sound_.making_sound() ? "ear 2 skipped: making sound" : "ear 2 skipped: already waiting"); return; }
      if (!allow_silent_check_(now_ms())) { log_("weak hit skipped (rate limit)"); add_note_("ear", "ear 2 skipped: weak hit rate limit"); return; }
      q.weak = 1; wait(true); log_("weak hit queued silently (%.0f dB clear, music)", q.clear); add_note_("ear", "ear 2 weak hit queued (" + std::to_string((int) q.clear) + " dB, music)"); return;
    }
    if (!q.back) { add_note_("ear", "ear 2 skipped: no sentence before name"); return; }
    if (q.clear < 14) { add_note_("ear", "ear 2 skipped: too quiet (" + std::to_string((int) q.clear) + " dB)"); return; }
    if (phase_ != REST) { add_note_("ear", "ear 2 skipped: busy"); return; }
    if ((!maybe_at_ || maybe_weak_) && now_ms() - name_at_ > 1800) { wait(false); add_note_("ear", "ear 2 queued (" + std::to_string((int) q.clear) + " dB)"); }
    return;
  }
  if (best < need && !sound_.making_sound()) { if (q.back) { wait(false); add_note_("ear", "ear 1 tail queued (" + std::to_string((int) q.clear) + " dB)"); } else { log_("something like Lexa, but in the middle of a sentence (pause %d ms)", best * 10); add_note_("ear", "ear 1 ignored: middle of sentence (" + std::to_string(best * 10) + " ms pause)"); feel_(CURIOUS, 1500); } return; }
  maybe_at_ = 0; maybe_weak_ = false; name_at_ = now_ms(); xQueueSend(events_, &q, 0);
}

void Rowlet::button(bool lng) {
  if (lng) { sound_.muted = !sound_.muted; log_("microphones %s", sound_.muted ? "off" : "on"); mood_(sound_.muted ? MUTED : IDLE); signal(sound_, sound_.muted ? 'f' : 'c'); return; }
  if (sound_.muted) { sound_.muted = false; mood_(IDLE); }
  Event q{BUTTON, sound_.heard}; xQueueSend(events_, &q, 0);
}

// ---------------------------------------------------------------------------------------------------- infrared
/// the same button? AC remotes send everything at once, and 24 and 25 degrees differ only in two or three parts: so not one part may be different
bool same_code(const std::vector<int16_t> &a, const std::vector<int32_t> &b) {
  if (a.size() < 12 || b.size() + 1 < a.size() || b.size() > a.size() + 1) return false; const size_t n = std::min(a.size(), b.size()) - 1;
  for (size_t i = 0; i < n; i++) { const int x = std::abs(a[i]) * 2, y = std::abs((int) b[i]); if ((a[i] > 0) != (b[i] > 0) || std::abs(x - y) > std::max(240, x * 3 / 10)) return false; } return true;
}
void Rowlet::infrared(const std::vector<int32_t> &x) {
  const uint32_t t = now_ms(); if (t - sent_at_ < 700 && sent_at_) return;    // its own light
  const bool held = x.size() >= 3 && x.size() <= 4 && x[0] > 8000 && x[1] < -1800 && x[1] > -2800; if (x.size() < 12 && !held) return;      // held: the short sign for "the button is still pressed"
  std::string device, name, shows;
  {
    std::lock_guard<std::mutex> l(m_); if (learning_) { if (!seen_at_ && !held) { seen_ = x; seen_at_ = t; } seen_last_ = t; return; }
    if (held) { if (known_ < 0 || t - known_at_ > 260 || known_ >= (int) buttons_.size() || (buttons_[known_].shows != "+1" && buttons_[known_].shows != "-1")) return; }
    else { known_ = -1; for (size_t i = 0; i < buttons_.size(); i++) if (same_code(buttons_[i].code, x)) { known_ = i; break; } }
    known_at_ = t; if (known_ >= 0) { device = buttons_[known_].device; name = buttons_[known_].name; shows = buttons_[known_].shows; }
  }
  uint16_t c; if (const uint8_t k = held ? 0 : LgAc::read(x, c)) {            // the remote control of the air conditioner: every press can be understood
    const LgAc before = ac_; ac_.kind = k; if (c == 0xC005) ac_.on = false; else if (LgAc::ordinary(c)) ac_.take(c); log_("saw the AC's remote control: %04X", c); { std::lock_guard<std::mutex> l(m_); home_.remote_ac_ir(ac_.on, ac_.temperature, ac_.mode, ac_.fan, now_s_()); home_dirty_ = true; } climate_shown_(before, c); climate_keep_(); reconcile_timers_(false); return;
  }
  if (device.empty()) { feel_(CURIOUS, 1200); return; } if (!held) log_("saw the remote control: %s %s", device.c_str(), name.c_str()); changed_(device, shows); if (!held && (shows == "TOGGLE" || shows == "ON" || shows == "OFF")) { { std::lock_guard<std::mutex> l(m_); if (shows == "TOGGLE") home_.remote_toggle(device, now_s_()); else home_.remote_discrete(device, shows == "ON", now_s_()); home_dirty_ = true; } reconcile_timers_(false); } { std::string now; { std::lock_guard<std::mutex> l(m_); const Device &d = device_(device); if (d.level >= 0 && (shows == "+1" || shows == "-1")) now = ", now " + std::to_string(d.level); } happened_("remote " + device, "somebody pressed " + name + " on the remote control of the " + (device == "THEATRE" ? "home theatre" : device) + now); }
}

Device &Rowlet::device_(const std::string &name) { for (auto &d : devices_) if (d.name == name) return d; devices_.push_back({name, ""}); const std::string s = load_(("d_" + name.substr(0, 12)).c_str()); if (!s.empty()) devices_.back().steps = atoi(s.c_str()); return devices_.back(); }

/// a button was pressed, by Rowlet or on the remote control itself: the display shows big what it does
void Rowlet::changed_(const std::string &device, const std::string &shows) {
  if (device.empty() || shows.empty()) return; const uint32_t t = now_ms(); Gauge g; Mood m = MOODS;
  {
    std::lock_guard<std::mutex> l(m_); Device &d = device_(device); char b[16];
    if (is_number(shows)) {                                   // a temperature
      const int v = atoi(shows.c_str()); g.kind = Gauge::TEMPERATURE; g.name(device.c_str(), std::to_string(v).c_str()); g.part = (v - g.low) / (float) (g.high - g.low); g.way = d.level < 0 || v == d.level ? 0 : v > d.level ? 1 : -1; d.level = v; d.shows = shows; if (v <= 19) m = FREEZING; else if (v >= 28) m = SWEATING;
    } else if (shows == "+1" || shows == "-1") {                               // one step louder or quieter
      g.way = shows[0] == '+' ? 1 : -1; d.muted = false; if (d.level >= 0) d.level = std::max(0, std::min(d.steps, d.level + g.way)); g.kind = Gauge::LOUDNESS; snprintf(b, sizeof(b), "%d", d.level); g.name(device.c_str(), d.level >= 0 ? b : ""); g.part = d.level >= 0 ? d.level / (float) d.steps : -1;
    } else {
      std::string s = shows; if (s == "TOGGLE") { s = d.shows == "ON" ? "OFF" : "ON"; if (device == "THEATRE") { d.level = -1; d.muted = false; start_at_ = s == "ON" ? (t + 7000) | 1 : 0; } } if (s == "MUTE") { d.muted = !d.muted; s = d.muted ? "MUTE" : "SOUND ON"; } else if (s[0] == '!') s.erase(0, 1); else d.shows = s; g.kind = Gauge::WORD; g.name(device.c_str(), s.c_str());      // with a ! it is only shown, not kept: next, bass +
    }
    pet_.show(g, t, 4200); if (m != MOODS) pet_.feel(m, t, 4000);
  }
  show_devices_();
}
/// what is new at the air conditioner, big on the display
void Rowlet::climate_shown_(const LgAc &before, uint16_t c) {
  Gauge g; Mood m = MOODS; const uint32_t t = now_ms(); g.kind = Gauge::WORD; std::string s; for (const char *p = LgAc::mode_name(ac_.mode); *p; p++) s += toupper((unsigned char) *p);
  if (c == 0xC005) g.name("AC", "OFF"); else if (c == 0xC00A) g.name("AC", "LIGHT"); else if (c == 0x1314 || c == 0x1315 || c == 0x1000) { ac_.up_down = c == 0x1314 ? 1 : 0; g.name("SWING UP/DOWN", c == 0x1315 ? "OFF" : "ON"); } else if (c == 0x1316 || c == 0x1317) { ac_.sideways = c == 0x1316; g.name("SWING SIDEWAYS", ac_.sideways ? "ON" : "OFF"); }
  else if (const char *f = LgAc::flow_name(c)) { ac_.up_down = 0; g.name("AIR FLOW", f); } else if (const char *d = LgAc::side_name(c)) { ac_.sideways = 0; g.name("AIR SIDEWAYS", d); } else if (const char *p = LgAc::strength_name(c)) g.name("AC POWER", p);
  else if (LgAc::ordinary(c)) {
    if (before.on && before.mode != ac_.mode) g.name("AC MODE", s.c_str()); else if (before.on && before.temperature == ac_.temperature && before.fan != ac_.fan) g.name("AC FAN", LgAc::fan_name(ac_.fan));
    else { g.kind = Gauge::TEMPERATURE; g.name(ac_.mode == LgAc::COOL ? "AC" : ("AC " + s).c_str(), std::to_string(ac_.temperature).c_str()); g.part = (ac_.temperature - g.low) / (float) (g.high - g.low); g.way = before.temperature == ac_.temperature ? 0 : ac_.temperature > before.temperature ? 1 : -1; if (ac_.temperature <= 19) m = FREEZING; else if (ac_.temperature >= 28) m = SWEATING; }
  } else { std::string n = "SET"; for (auto &b : buttons_) { if (b.device != "AC") continue; std::vector<int32_t> x; for (int16_t k : b.code) x.push_back(k * 2); uint16_t q; if (LgAc::read(x, q) && q == c) n = b.shows.substr(0, b.shows.find(" #")); } g.name("AC", n.c_str()); }
  { std::lock_guard<std::mutex> l(m_); Device &d = device_("AC"); d.level = ac_.temperature; d.shows = !ac_.on ? "OFF" : ac_.mode == LgAc::COOL ? std::to_string(ac_.temperature) : s + " " + std::to_string(ac_.temperature); pet_.show(g, t, 4200); if (m != MOODS) pet_.feel(m, t, 4000); }
  show_devices_();
}
void Rowlet::climate_keep_() { save_("ac", std::string({(char) ac_.kind, (char) ac_.on, (char) ac_.mode, (char) ac_.temperature, (char) ac_.fan})); }

void Rowlet::show_devices_() { std::string s; std::lock_guard<std::mutex> l(m_); for (auto &d : devices_) { std::string v = d.muted ? "MUTE" : d.shows; if (d.name != "AC" && d.level >= 0 && d.shows != "OFF" && !is_number(d.shows) && !d.muted) v += (v.empty() ? "VOL " : " ") + std::to_string(d.level); if (v.empty()) continue; if (!s.empty()) s += "  "; s += d.name + " " + v; } for (auto &c : s) c = toupper((unsigned char) c); left_text_ = s; }

// ---------------------------------------------------------------------------------------------------- ESPHome's own loop
void Rowlet::loop() {
  static uint32_t slow = 0, before = 0; const uint32_t t = now_ms(); if (before && t - before > pause_) pause_ = t - before; before = t;
  // infrared: one press after the other, so that nothing else has to wait
  if (!job_ && xQueueReceive(sends_, &job_, 0) == pdTRUE) job_at_ = t;
  if (job_ && (int32_t) (t - job_at_) >= 0) {
    if (job_->times > 0) { sent_at_ = now_ms(); auto c = sender_->transmit(); c.get_data()->set_carrier_frequency(38000); c.get_data()->set_data(job_->code); c.perform(); sent_at_ = now_ms(); job_at_ = now_ms() + job_->gap; changed_(job_->device, job_->shows); }
    if (--job_->times <= 0) { delete job_; job_ = nullptr; sent_ = sent_ + 1; }
  }
  light_(); if (t - slow < 250) return; slow = t;
  const bool on = esphome::network::is_connected(); if (on != online_) { online_ = on; log_("Wi-Fi %s", on ? "connected" : "lost"); if (on) server_(); }
  if (phase_ == REST && !ringing_ && !sound_.muted) { std::lock_guard<std::mutex> l(m_); if (!on && pet_.mood != OFFLINE && t > 20000) pet_.set(OFFLINE, t); else if (on && pet_.mood == OFFLINE) { pet_.set(IDLE, t); pet_.feel(HAPPY, t); } }
  if (falls.n && t > 300000) falls.n = 0; react_(t); clockwork_(); if (other_word_.exchange(false)) { log_("something like Lexa, but in the middle of a sentence"); add_note_("ear", "ear hit ignored: speech went on after name"); feel_(CURIOUS, 1500); } volume_now_(); mac_.tick(); if (phone_.dirty.exchange(false)) save_("phone", phone_.pack()); if (config_.tick(t)) config_meta_dirty_ = true; save_config_if_dirty_(); if (upd_meta_dirty_.exchange(false)) save_("upd_meta", phone_.pack_update_meta()); if (const int well = phone_.tick_update_health(t, {(bool) online_, level_n_ > 100 && sound_.ears.level > 20, frames_ > 5, google_ok_ || key_.empty()}); well) {
    save_("upd_meta", phone_.pack_update_meta());
    if (well > 0) { log_("update v%d confirmed healthy", (int) ROWLET_VERSION); add_note_("start", "update v" + std::to_string(ROWLET_VERSION) + " confirmed healthy"); if (phone_.update_from_internet()) tell_soon_("The new version of your program is on you now, and it works. Say in one short sentence that you are up to date"); }
    else { log_("the new program does not work as it should: the old one comes back"); phone_.update_roll_back(); }      // comes back only if there is no older program
  }
  if (const int part = phone_.update_progress(); part != upd_shown_) { if (part >= 0) note_("NEW PROGRAM " + std::to_string(part) + "%"); else if (upd_shown_ >= 0) note_(""); upd_shown_ = part; } if (const uint32_t r = restart_at_; r && (int32_t) (t - r) > 0) { { std::lock_guard<std::mutex> l(m_); keep_memory(memory_.pack(2500)); } esp_restart(); } static uint32_t lost = 0; if (sound_.lost != lost) { log_("%u pieces of sound lost (longest wait %u ms, phase %d)", (unsigned) (sound_.lost - lost), (unsigned) (sound_.longest / 1000), (int) phase_); lost = sound_.lost; sound_.longest = 0; }
}

/// what a pet does when something happens around it
void Rowlet::react_(uint32_t t) {
  if (phase_ != REST || ringing_ || sound_.muted || sound_.making_sound() || t < 9000) { bang_ = false; return; } const bool deep = night_(); std::lock_guard<std::mutex> l(m_); if (pet_.mood != IDLE && pet_.mood != ASLEEP) return;
  if (bang_.exchange(false) && t - reacted_ > 3000) { reacted_ = t; pet_.bang(t); }
}
/// what it feels of the room, for the eyes: music and its beat, talk, the fan, the time of day. Nothing of this is kept or sent
void Rowlet::sense_(uint32_t t, const esphome::ESPTime &n) {
  if (calm_) { pet_.senses = Senses(); pet_.life.id = Life::NONE; return; } Senses &e = pet_.senses; e.hour = n.is_valid() ? n.hour : -1; e.minute = n.minute; e.month = n.is_valid() ? n.month : 0; e.day = n.day_of_month; if (!room_) return; const Beat &b = room_->beat; const bool own = sound_.making_sound();
  e.music = room_->music(mac_.plays) && !own; e.step = b.step * 0.016f; e.beat = (b.count & 0x3FFF) + b.phase + 0.055f / e.step; e.sure = b.sure; e.drive = room_->strong(); e.voice = room_->voice(); e.hit = b.hit; e.wow = room_->wow(); e.fan = room_->noisy();      // 0.055 s: so long the display needs
  // somebody talks: it listens with one ear, until it has been quiet for a while
  if (talk_share_ > (e.talk ? 0.2f : 0.5f) && !own && t > 9000) talk_until_ = t + 1500; e.talk = (int32_t) (talk_until_ - t) > 0;
  if (e.month == 1 && e.day == 1 && e.hour == 0 && e.minute == 0 && !new_year_) { new_year_ = true; if (pet_.mood == ASLEEP) pet_.set(IDLE, t); pet_.life.start(Life::FIREWORK); } else if (e.hour > 0) new_year_ = false;
}

bool Rowlet::night_() { auto n = time_(); return n.is_valid() && (n.hour >= 23 || n.hour < 7); }
esphome::ESPTime Rowlet::time_() { return clock_ ? clock_->now() : esphome::ESPTime{}; }
void Rowlet::volume_now_() {                                                   // louder when the room is loud (the fan), quieter at night in a quiet room
  const bool rings = ringing_; const int p = quiet_test_ || (hushed_ && !rings) ? 0 : rings ? std::max(volume_, 75) : whisper_ ? std::min(volume_, 45) : volume_; const float noise = sound_.ears.quiet;      // a timer rings loud, also when its voice is set low
  float db = -28 + 0.275f * p + std::max(0.0f, std::min(6.0f, (noise - 55) * 0.4f)) - (night_() && noise < 58 && !rings ? 5 : 0);
  if (chat_) db = std::min(db, -5.0f);                                            // in a real talk it speaks a little quieter. Louder than this its own voice fills its microphones (118 dB at full volume with the fan on), and it could not hear you when you speak into it
  sound_.top = p <= 0 ? 0.0f : powf(10, std::min(-0.5f, db) / 20); sound_.push = db > -0.5f ? std::min(1.6f, powf(10, (db + 0.5f) / 20)) : 1.0f;
}
void Rowlet::set_volume_(int p) {
  const int before = volume_; volume_ = std::max(10, std::min(100, p)); save_("volume", std::to_string(volume_)); volume_now_();
  Gauge g; g.kind = Gauge::LOUDNESS; g.name("ROWLET", std::to_string((volume_ + 5) / 10).c_str()); g.part = volume_ / 100.0f; g.way = volume_ > before ? 1 : volume_ < before ? -1 : 0; std::lock_guard<std::mutex> l(m_); pet_.show(g, now_ms(), 4200);
}

void Rowlet::clockwork_() {
  const uint32_t t = now_ms(), s_now = now_s_();
  // Source 4: AC beeped, but Rowlet saw no IR and sent nothing -> state is not sure now.
  if (const uint32_t b = whistle_.beeps.load(); b != seen_beeps_) {
    seen_beeps_ = b;
    if (!sound_.making_sound() && !sound_.ringing() && !mac_.plays && ac_.kind && own_ac_beep_() &&
        t - std::max<uint32_t>(sent_at_, known_at_) > 3500) {      // only the beep that it knows from its own commands. Before, every long vowel of a voice counted
      { std::lock_guard<std::mutex> l(m_); home_.ac_unknown_beep(s_now); home_dirty_ = true; }
      log_("AC beeped without seeing infrared: AC state is not sure now");
      happened_("ac", "heard the AC beep without seeing a remote control, so I am not sure if the AC is on or off now");
    }
  }
  // Source 5: sample steady room noise every 5 minutes (never audio, only 16 band numbers in PSRAM).
  if (sound_learn_ && s_now > 1600000000 && (!last_noise_s_ || s_now - last_noise_s_ >= 300)) {
    last_noise_s_ = s_now; record_room_noise_(s_now);
  }
  // Power-cut recovery & pre-SNTP timer shift: run once when clock becomes valid.
  static uint32_t last_s_now = 0;
  if (!boot_timers_checked_ && s_now > 1600000000) {
    boot_timers_checked_ = true;
    std::vector<TimerItem> missed;
    {
      std::lock_guard<std::mutex> l(m_);
      if (last_s_now > 0 && last_s_now < 1600000000) timers_.shift_to_epoch(last_s_now, s_now);
      missed = timers_.on_boot(s_now);
    }
    for (const auto &mt : missed) {
      const std::string n = Timers::display_name(mt);
      log_("missed timer while power was off: %s", n.c_str());
      happened_("timer", "missed timer while power was off (more than 10 minutes late): " + n);
    }
  }
  last_s_now = s_now;
  std::string r; int64_t next = 0; bool any = false, due = false, tick = false; std::string label; TimerItem over; const TimerItem *soon = nullptr;
  {
    std::lock_guard<std::mutex> l(m_);
    auto due_list = timers_.pop_due(s_now);
    if (!due_list.empty()) {
      for (auto &d : due_list) {                                               // only a timer: it rings. A task or a reminder: the brain says a sentence first, and then does it
        if (d.kind != TimerKind::ALARM) dues_.push_back(d); else if (!due) { due = true; over = d; label = d.name; } else { d.fired = false; timers_.list.push_back(d); }
      }
    }
    if (!timers_.list.empty()) {
      any = true; soon = &timers_.list[0];
      next = std::max<int64_t>(0, (int64_t) soon->end_s - (int64_t) s_now);
      char b[24];
      if (next >= 3600) snprintf(b, sizeof(b), "%u:%02u:%02u", (unsigned) (next / 3600), (unsigned) (next / 60 % 60), (unsigned) (next % 60));
      else snprintf(b, sizeof(b), "%u:%02u", (unsigned) (next / 60), (unsigned) (next % 60));
      r = b;
    }
    right_text_ = r;
    if (any && !due && soon && phase_ == REST && !ringing_) {
      const unsigned sec = (unsigned) next;
      if (sec != told_ && sec > 0 && (sec <= 5 || (soon->count && sec <= 60))) {
        told_ = sec; Gauge g; g.kind = Gauge::WORD;
        std::string n = soon->name.empty() ? "TIMER" : soon->name.substr(0, 12);
        for (auto &c : n) c = toupper((unsigned char) c);
        g.name(n.c_str(), std::to_string(sec).c_str()); pet_.show(g, t, 1300); tick = true;
      }
    }
  }
  save_timers_if_dirty_();
  save_home_if_dirty_();
  static uint32_t swept = 0; if (t - swept > 60000) {                          // once a minute: what is older than one hour goes, from every place (timers stay!)
    swept = t; std::lock_guard<std::mutex> l(m_); if (memory_.forget(s_now)) keep_memory(memory_.pack(2500)); if (memory_.empty()) { last_.clear(); said_last_.clear(); }
    if (t - logged_at_ > 3600000) { log_text_.clear(); before_.clear(); kept.n = 0; } else if (t > 3600000) { size_t i = 0; while (i < log_text_.size() && (!isdigit((unsigned char) log_text_[i]) || strtof(log_text_.c_str() + i, nullptr) < t / 1000.0f - 3600)) { const size_t e = log_text_.find('\n', i); if (e == std::string::npos) { i = log_text_.size(); break; } i = e + 1; } log_text_.erase(0, i); }
  }
  if (tick) signal(sound_, 't');                                               // the last seconds: big numbers and ticks
  if (due) {
    std::string what; { std::lock_guard<std::mutex> l(m_); rang_name_ = over.name; rang_ = what = over.name.empty() ? "the timer for " + (over.set_s && over.end_s > over.set_s ? Timers::span(over.end_s - over.set_s) : std::string("now")) : "the timer \"" + over.name + "\""; }
    happened_("timer", what + " was over, and it rang"); for (auto &c : label) c = toupper((unsigned char) c);
    note_(label.empty() ? "TIME IS OVER" : label); log_("%s is over: it rings", what.c_str());
    ringing_id_ = over.id; ring_since_ = t; rang_at_ = 0; ringing_ = true; volume_now_();
  }
  if (ringing_) {                                                              // until somebody says the name, presses the button, or three minutes are over
    if (t - ring_since_ > RING_MS) { stop_ring_("three minutes are over"); rang_at_ = 0; happened_("timer", "it rang for three minutes, and nobody stopped it"); }
    else { if (!sound_.ringing()) signal(sound_, 'a'); std::lock_guard<std::mutex> l(m_); if (phase_ == REST && pet_.mood != RING) pet_.set(RING, t); }      // something else made a sound in between: it goes on
  }
}

void Rowlet::save_timers_if_dirty_() {
  std::string blob;
  { std::lock_guard<std::mutex> l(m_); if (!timers_.dirty) return; timers_.dirty = false; blob = timers_.pack(); }
  save_("timers", blob);
}

void Rowlet::save_home_if_dirty_() {
  std::string blob;
  { std::lock_guard<std::mutex> l(m_); if (!home_dirty_) return; home_dirty_ = false; blob = home_.pack(); }
  save_("home", blob);
}

void Rowlet::save_config_if_dirty_() {
  if (config_dirty_.exchange(false)) {
    save_("cfg_cur", config_.pack_cur());
    save_("cfg_prev", config_.pack_prev());
  }
  if (config_meta_dirty_.exchange(false)) {
    save_("cfg_meta", config_.pack_meta());
  }
}

void Rowlet::record_room_noise_(uint32_t now_s) {
  int8_t bands[SoundLearner::BANDS];
  SoundLearner::make_bands([this](int k) { return whistle_.noise(k); }, bands);
  const bool fan = room_ && room_->noisy();
  bool promoted = false, pred_on = false;
  {
    std::lock_guard<std::mutex> l(m_);
    promoted = home_.apply_room_sound(*sound_learn_, bands, fan, now_s, true);
    if (promoted) { pred_on = home_.device("AC").on; home_dirty_ = true; }
  }
  if (promoted) {
    log_("room sound suggests the AC is probably %s", pred_on ? "on" : "off");
    reconcile_timers_(false);
  }
}

void Rowlet::light_() {                                                        // the RGB light in front
  if (!red_) return; const uint32_t t = now_ms(); float r = 0, g = 0, b = 0; const float wave = 0.5f + 0.5f * sinf(t * 0.004f), fast = (t / 180) % 2 ? 1 : 0;
  if (ringing_) { r = fast; g = fast * 0.35f; } else if (learning_) { r = 0.6f * wave; b = 0.6f * wave; } else if (now_ms() - sent_at_ < 350 && sent_at_) { r = 0.8f; b = 0.8f; }
  else switch (phase_) { case LISTENING: g = 0.75f; break; case WAITING: b = 0.25f + 0.6f * wave; break; case WORKING: b = 0.2f + 0.7f * wave; r = 0.35f * wave; break; case ANSWERING: g = 0.15f + 0.55f * sound_.mouth; b = 0.15f + 0.55f * sound_.mouth; break;
    default: if (sound_.muted) r = 0.35f; else if (!online_ && t > 20000) r = 0.25f * wave; }
  if (night_()) { r *= 0.4f; g *= 0.4f; b *= 0.4f; } red_->set_level(r * r); green_->set_level(g * g); blue_->set_level(b * b);
}

// ---------------------------------------------------------------------------------------------------- the display (SH1106, 128 x 64)
void Rowlet::screen_start_() {
  static const uint8_t C[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0xAD, 0x8B, 0xA1, 0xC8, 0xDA, 0x12, 0xD9, 0xF1, 0xDB, 0x35, 0xA4, 0xA6, 0x81, 0x99};
  for (uint8_t c : C) { const uint8_t q[2] = {0, c}; this->write(q, 2); } all_ = true; screen_send_(); const uint8_t on[2] = {0, 0xAF}; this->write(on, 2);
}
void Rowlet::screen_send_() {                                                  // only what is different from the picture before
  for (int p = 0; p < 8; p++) {
    const uint8_t *a = now_.dots + p * 128; uint8_t *b = shown_.dots + p * 128; int x0 = 0, x1 = 127; if (!all_) { while (x0 < 128 && a[x0] == b[x0]) x0++; if (x0 == 128) continue; while (a[x1] == b[x1]) x1--; }
    const uint8_t c[4] = {0, (uint8_t) (0xB0 + p), (uint8_t) ((x0 + 2) & 15), (uint8_t) (0x10 | ((x0 + 2) >> 4))}; uint8_t d[129]; d[0] = 0x40; memcpy(d + 1, a + x0, x1 - x0 + 1);
    if (this->write(c, 4) != esphome::i2c::ERROR_OK || this->write(d, x1 - x0 + 2) != esphome::i2c::ERROR_OK) { all_ = true; return; } memcpy(b + x0, a + x0, x1 - x0 + 1);
  }
  all_ = false;
}
void Rowlet::face_() {
  vTaskDelay(pdMS_TO_TICKS(150)); now_.clear(); shown_.clear(); screen_start_(); { std::lock_guard<std::mutex> l(m_); pet_.mood = ASLEEP; } int dim = -1; TickType_t next = xTaskGetTickCount(); uint32_t woke = 0;
  for (;;) {
    const uint32_t t = now_ms(); char clock[8] = "", model[16], left[72], right[16], note[72]; auto n = time_(); if (n.is_valid()) snprintf(clock, sizeof(clock), "%d:%02d", n.hour, n.minute); int rssi = online_ ? esphome::wifi::global_wifi_component->wifi_rssi() : -127; bool sleeping;
    if (!woke && t > 2600) { woke = t; std::lock_guard<std::mutex> l(m_); pet_.set(IDLE, t); pet_.feel(YAWN, t, 2300); } if (woke == t && esp_reset_reason() != ESP_RST_SW) signal(sound_, 'h');      // after a new program it wakes up without a sound
    {
      std::lock_guard<std::mutex> l(m_); const int ph = phase_; pet_.night = n.is_valid() && (n.hour >= 23 || n.hour < 6); pet_.level = ph == LISTENING ? std::max(0.0f, std::min(1.0f, (sound_.ears.level - sound_.ears.quiet - 4) / 34)) : (float) sound_.mouth;
      sense_(t, n); pet_.tick(t); now_.clear(); now_.ox = (t / 60000) % 2; pet_.draw(now_); now_.ox = 0;
      snprintf(model, sizeof(model), "%s", model_text_.c_str()); snprintf(left, sizeof(left), "%s", left_text_.c_str()); snprintf(right, sizeof(right), "%s", right_text_.c_str()); snprintf(note, sizeof(note), "%s", note_text_.c_str()); sleeping = pet_.mood == ASLEEP;
    }
    Signs g; g.time = clock; g.model = model; g.left = left; g.right = right; g.note = note; g.wifi = rssi > -60 ? 3 : rssi > -72 ? 2 : rssi > -90 ? 1 : 0; g.mic_off = sound_.muted; g.link = ready_; draw_signs(now_, g, t);
    const int want = sleeping ? 4 : night_() ? 40 : 150; if (want != dim) { dim = want; const uint8_t q[3] = {0, 0x81, (uint8_t) dim}; this->write(q, 3); }
    screen_send_(); frames_++; frame_ms_ = now_ms() - t; vTaskDelayUntil(&next, pdMS_TO_TICKS(40)); if (xTaskGetTickCount() - next > pdMS_TO_TICKS(200)) next = xTaskGetTickCount();
  }
}

// ---------------------------------------------------------------------------------------------------- what stays when the power is off
std::string Rowlet::load_(const char *key) { nvs_handle_t h; std::string o; if (nvs_open("rowlet", NVS_READONLY, &h) != ESP_OK) return o; size_t n = 0; if (nvs_get_blob(h, key, nullptr, &n) == ESP_OK && n) { o.resize(n); nvs_get_blob(h, key, o.data(), &n); } nvs_close(h); return o; }
void Rowlet::save_(const char *key, const std::string &v) { nvs_handle_t h; if (nvs_open("rowlet", NVS_READWRITE, &h) != ESP_OK) return; if (v.empty()) nvs_erase_key(h, key); else nvs_set_blob(h, key, v.data(), v.size()); nvs_commit(h); nvs_close(h); }
void Rowlet::load_buttons_() {
  buttons_.clear(); for (int i = 0; i < 140; i++) { char k[16]; snprintf(k, sizeof(k), "b%02d", i); const std::string s = load_(k); if (s.empty()) continue; Button b; b.slot = i; size_t a = s.find('\n'), c = s.find('\n', a + 1), d = s.find('\n', c + 1); if (d == std::string::npos) continue; b.name = s.substr(0, a); b.device = s.substr(a + 1, c - a - 1); b.shows = s.substr(c + 1, d - c - 1); b.code.resize((s.size() - d - 1) / 2); memcpy(b.code.data(), s.data() + d + 1, b.code.size() * 2); buttons_.push_back(std::move(b)); }
}
void Rowlet::save_button_(Button &b) {
  for (int i = 0; i < 140 && b.slot < 0; i++) { bool used = false; for (auto &q : buttons_) used |= q.slot == i; if (!used) b.slot = i; } if (b.slot < 0) return;
  char k[16]; snprintf(k, sizeof(k), "b%02d", b.slot); save_(k, b.name + "\n" + b.device + "\n" + b.shows + "\n" + std::string((const char *) b.code.data(), b.code.size() * 2));
}
void Rowlet::drop_button_(int i) { char k[16]; snprintf(k, sizeof(k), "b%02d", buttons_[i].slot); save_(k, ""); std::lock_guard<std::mutex> l(m_); buttons_.erase(buttons_.begin() + i); }

/// all learned buttons as text, one in every line: device|name|shows|light and dark in microseconds. To look at them, and to keep a copy
std::string Rowlet::codes_() { std::string s; std::lock_guard<std::mutex> l(m_); for (auto &b : buttons_) { s += b.device + "|" + b.name + "|" + b.shows + "|"; for (size_t i = 0; i < b.code.size(); i++) s += (i ? " " : "") + std::to_string(b.code[i] * 2); s += "\n"; } return s; }
/// takes such lines. A line that starts with - forgets the button. Returns how many there were
int Rowlet::take_codes_(const std::string &s) {
  int n = 0; for (size_t i = 0; i < s.size();) {
    size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string q = s.substr(i, e - i); i = e + 1; const bool drop = !q.empty() && q[0] == '-'; if (drop) q.erase(0, 1); const size_t a = q.find('|'), b = q.find('|', a + 1), c = b == std::string::npos ? b : q.find('|', b + 1); if (a == std::string::npos) continue; const std::string d = q.substr(0, a), k = q.substr(a + 1, b == std::string::npos ? b : b - a - 1);
    if (drop) { for (size_t j = 0; j < buttons_.size(); j++) if (buttons_[j].device == d && buttons_[j].name == k) { drop_button_(j); n++; break; } continue; } if (c == std::string::npos) continue; std::vector<int32_t> x; const char *p = q.c_str() + c + 1; char *z; for (;;) { const long v = strtol(p, &z, 10); if (z == p) break; x.push_back(v); p = z; } if (x.size() >= 12 && store_(d, k, q.substr(b + 1, c - b - 1), x) >= 0) n++;
  } return n;
}

// ---------------------------------------------------------------------------------------------------- a page for tests and for the key. It can never give the key or a recording back
std::string Rowlet::status_(bool all) {
  const std::string phone = phone_.status();
  sound_.ask_delay = true; vTaskDelay(pdMS_TO_TICKS(15)); std::lock_guard<std::mutex> l(m_); char b[900]; int q = 0; for (char c : key_) q += c != 0;
  snprintf(b, sizeof(b), "{\"rowlet\":1,\"up\":%u,\"key\":%d,\"online\":%s,\"rssi\":%d,\"phase\":%d,\"mood\":\"%s\",\"model\":\"%s\",\"line\":%s,\"volume\":%d,\"level\":%.1f,\"quiet\":%.1f,\"own\":%.1f,\"speaking\":%d,\"sound_us\":%u,\"parts\":[%u,%u,%u],\"late\":%u,\"lost\":%u,\"clipped\":%u,\"echo\":%d,\"frames\":%u,\"frame_ms\":%u,\"pause\":%u,\"ram\":%u,\"ram_low\":%u,\"block\":%u,\"psram\":%u,\"buttons\":%u,\"ears\":%d,\"ac\":[%d,%d],\"stacks\":[%u,%u,%u],\"start\":\"%s\",\"own_top\":%.0f,\"leak\":%.0f,\"last\":",
           (unsigned) (now_ms() / 1000), q, online_ ? "true" : "false", online_ ? esphome::wifi::global_wifi_component->wifi_rssi() : 0, (int) phase_, pet_.doing(now_ms()), model_text_.c_str(), ready_ ? "true" : "false", volume_, sound_.ears.level, sound_.ears.quiet, sound_.ears.own, (int) sound_.ears.speaking(), (unsigned) sound_.busy, (unsigned) sound_.t_ears, (unsigned) sound_.t_name, (unsigned) sound_.t_voice, (unsigned) sound_.late, (unsigned) sound_.lost, (unsigned) sound_.clipped, (int) sound_.echo_delay, (unsigned) frames_, (unsigned) frame_ms_, (unsigned) pause_.exchange(0),
           (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned) heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned) buttons_.size(), ears_on_, ac_beeps_, ac_shots_, (unsigned) uxTaskGetStackHighWaterMark(sound_.task()), (unsigned) uxTaskGetStackHighWaterMark(brain_task_), (unsigned) uxTaskGetStackHighWaterMark(face_task_), WHY[std::min(10, std::max(0, (int) esp_reset_reason()))], sound_.ears.own_top, sound_.ears.leak);
  return std::string(b) + (last_.empty() ? "{}" : last_) + ",\"phone\":" + phone + more_state_(all) + "}";
}
/// what the app on the phone shows besides: only what is known for sure. m_ is held
std::string Rowlet::more_state_(bool talks) {
  auto yes = [](bool v) { return v ? "true" : "false"; }; std::string s = std::string(",\"muted\":") + yes(sound_.muted) + ",\"silent\":" + yes(quiet_test_) + ",\"talk\":" + yes(chat_); char b[360];
  static const char *const M[] = {"cool", "dry", "fan", "auto", "heat"};
  const HomeDevice *hac = home_.find("AC"), *hth = home_.find("THEATRE");
  const std::string rs = sound_learn_ ? sound_learn_->status(room_ && room_->noisy()) : "off";
  snprintf(b, sizeof(b), ",\"ac_state\":{\"known\":%s,\"on\":%s,\"temp\":%d,\"mode\":\"%s\",\"fan\":\"%s\",\"sure\":\"%s\",\"source\":\"%s\",\"since\":%u,\"room_sound\":\"%s\"}",
           yes(ac_.kind || (hac && hac->sure != Sure::UNKNOWN)), yes(hac && hac->sure != Sure::UNKNOWN ? hac->on : ac_.on), ac_.temperature, M[std::min<int>(ac_.mode, 4)], LgAc::fan_name(ac_.fan),
           hac ? sure_name(hac->sure) : "unknown", hac ? source_name(hac->source) : "none", hac ? (unsigned) hac->since : 0u, rs.c_str());
  s += b;
  const bool by = mac_.theatre && mac_.here(); const Device *th = nullptr; for (auto &d : devices_) if (d.name == "THEATRE") th = &d;
  const bool th_known = by || (hth && hth->sure != Sure::UNKNOWN) || (th && !th->shows.empty());
  const bool th_on = by || (hth && hth->sure != Sure::UNKNOWN ? hth->on : (th && !th->shows.empty() && th->shows != "OFF"));
  s += std::string(",\"theatre\":{\"known\":") + yes(th_known) + ",\"on\":" + yes(th_on) + ",\"muted\":" + yes(th && th->muted) + ",\"viaMac\":" + yes(by) +
       ",\"sure\":" + Json::quote(by ? "sure" : (hth ? sure_name(hth->sure) : "unknown")) +
       ",\"source\":" + Json::quote(by ? "mac bluetooth" : (hth ? source_name(hth->source) : "none")) +
       ",\"since\":" + std::to_string(hth ? hth->since : 0u) +
       (by && mac_.vol >= 0 ? ",\"volume\":" + std::to_string((int) mac_.vol) : "") + "}";
  s += std::string(",\"mac\":{\"known\":") + yes(mac_.known()) + ",\"online\":" + yes(mac_.here()) + ",\"busy\":" + yes(mac_.busy()) + (mac_.worker().empty() ? "" : ",\"worker\":" + Json::quote(mac_.worker())) + ",\"step\":" + Json::quote(mac_.step()) + "},\"music\":{\"known\":" + yes(mac_.here()) + ",\"playing\":" + yes(mac_.plays && mac_.here()) + ",\"title\":" + Json::quote(mac_.title()) + ",\"volume\":" + std::to_string((int) mac_.vol) + "},\"timers\":[";
  const uint32_t s_now = now_s_(); bool more = false;
  for (auto &q : timers_.list) {
    const int rem = std::max(0, (int) ((int64_t) q.end_s - (int64_t) s_now));
    s += std::string(more ? "," : "") + "{\"id\":" + std::to_string(q.id) +
         ",\"name\":" + Json::quote(q.name) +
         ",\"label\":" + Json::quote(Timers::display_name(q)) +
         ",\"kind\":" + Json::quote(timer_kind_name(q.kind)) +
         ",\"device\":" + Json::quote(q.device) +
         ",\"goal\":" + Json::quote(q.goal) +
         ",\"end\":" + std::to_string(q.end_s) +
         ",\"remaining_s\":" + std::to_string(rem) +
         ",\"words\":" + Json::quote(q.words) +
         ",\"why\":" + Json::quote(q.why) + "}";
    more = true;
  }
  if (ringing_) s += std::string(more ? "," : "") + "{\"id\":" + std::to_string(ringing_id_) + ",\"name\":" + Json::quote(rang_name_) + ",\"label\":" + Json::quote(!rang_name_.empty() ? rang_name_ : rang_.rfind("the t", 0) == 0 ? "T" + rang_.substr(5) : rang_) + ",\"kind\":\"alarm\",\"device\":\"\",\"goal\":\"\",\"remaining_s\":0,\"ringing\":true}";
  s += "]" + answers_text_() + ",\"config\":" + config_.status_json() + ",\"update\":" + phone_.update_status_json(); if (const std::string g = mac_.limit(); talks && !g.empty()) s += ",\"gemini_limit\":" + g; return s + (talks ? ",\"talks\":" + memory_.json(s_now, 4000) : "");
}
/// for the phone over the internet. small: only what matters, to see if something is new
std::string Rowlet::for_phone_(bool small) {
  if (small) { std::lock_guard<std::mutex> l(m_); std::string s = std::string(pet_.doing(now_ms())) + "|" + std::to_string((int) phase_) + "|" + std::to_string(volume_) + more_state_(false) + last_ + model_text_; std::string o; for (size_t i = 0, k; i < s.size(); i++) { if (s.compare(i, 13, "remaining_s\":") == 0) { for (k = i + 13; k < s.size() && isdigit((unsigned char) s[k]); k++) {} i = k - 1; continue; } o += s[i]; } return o; }
  std::string s = status_(false); s.pop_back(); const std::string f = face_copy_(); std::string b((f.size() + 2) / 3 * 4 + 1, 0); b.resize(to_base64((const uint8_t *) f.data(), f.size(), &b[0])); return s + ",\"face\":\"" + b + "\",\"source\":\"real\",\"updated_at\":" + std::to_string(now_s_()) + "}";
}
void Rowlet::phone_start_() {
  phone_.load(load_("phone")); phone_.clock = [this] { auto n = time_(); return n.is_valid() ? (uint32_t) n.timestamp : 0u; }; phone_.online = [this] { return (bool) online_; }; phone_.busy = [this] { return phase_ != REST || sound_.speaking() || ringing_; }; phone_.note = [this](const std::string &s) { log_("%s", s.c_str()); };
  phone_.state = [this](bool small) { return for_phone_(small); }; phone_.give = [this](const std::shared_ptr<Wish> &w) { return give_(w); }; phone_.check = [this](const std::string &s, const std::string &t) { return !mac_.key.empty() && same_sign(s, sign(mac_.key, "phone|" + t)); };
  phone_.limit = [this] { return mac_.limit(); }; phone_.talks = [this] { std::lock_guard<std::mutex> l(m_); const std::string s = memory_.json(now_s_(), 7000); Json j(s.data(), s.data() + s.size()); std::string o; int i = 0; for (Json k = j.first(); k; k = j.next(k), i++) o += std::string(o.empty() ? "" : ",") + "\"t" + std::to_string((uint32_t) k["at"].number()) + "_" + std::to_string(i) + "\":" + k.raw(); return o.empty() ? std::string() : "{" + o + "}"; };
  phone_.free_ram = []() -> size_t { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); };
  phone_.can_update = [this](std::string &why, bool in_talk) { return can_update_(why, in_talk); };
  phone_.on_update_restart = [this](uint32_t) { upd_meta_dirty_ = true; restart_at_ = (now_ms() + 1500) | 1; };
  xTaskCreatePinnedToCoreWithCaps([](void *x) { static_cast<PhoneLink *>(x)->run(); }, "phone", 10240, &phone_, 2, nullptr, 0, MALLOC_CAP_SPIRAM);      // its stack lies in the big memory, so it must never write into the flash itself: see dirty in loop()
}
/// everything the face is doing right now, so that the phone can do the same
std::string Rowlet::face_copy_() { FaceHead h; h.now = now_ms(); std::string s(sizeof(h) + sizeof(Face), 0); memcpy(&s[0], &h, sizeof(h)); std::lock_guard<std::mutex> l(m_); memcpy(&s[sizeof(h)], (const void *) &pet_, sizeof(Face)); return s; }
static std::string body_of(httpd_req_t *q, size_t most) { std::string s; if (q->content_len > most) return s; s.resize(q->content_len); size_t at = 0; while (at < s.size()) { const int k = httpd_req_recv(q, s.data() + at, s.size() - at); if (k == HTTPD_SOCK_ERR_TIMEOUT) continue; if (k <= 0) return ""; at += k; } return s; }
void Rowlet::server_() {
  static httpd_handle_t h = nullptr; if (h) return; httpd_config_t c = HTTPD_DEFAULT_CONFIG(); c.server_port = 8080; c.ctrl_port = 32790; c.stack_size = 7168; c.max_open_sockets = 5; c.lru_purge_enable = true; c.max_uri_handlers = 24; if (httpd_start(&h, &c) != ESP_OK) { h = nullptr; return; }
  auto add = [this](const char *u, httpd_method_t m, esp_err_t (*f)(httpd_req_t *)) { httpd_uri_t q = {}; q.uri = u; q.method = m; q.handler = f; q.user_ctx = this; httpd_register_uri_handler(h, &q); };
  add("/state", HTTP_GET, [](httpd_req_t *q) { const std::string s = ((Rowlet *) q->user_ctx)->status_(); httpd_resp_set_type(q, "application/json"); return httpd_resp_send(q, s.data(), s.size()); });
  add("/log", HTTP_GET, [](httpd_req_t *q) { auto *r = (Rowlet *) q->user_ctx; std::string s; { std::lock_guard<std::mutex> l(r->m_); s = r->log_text_; } httpd_resp_set_type(q, "text/plain; charset=utf-8"); return httpd_resp_send(q, s.data(), s.size()); });
  add("/face", HTTP_GET, [](httpd_req_t *q) { const std::string s = ((Rowlet *) q->user_ctx)->face_copy_(); httpd_resp_set_type(q, "application/octet-stream"); return httpd_resp_send(q, s.data(), s.size()); });
  add("/screen", HTTP_GET, [](httpd_req_t *q) { auto *r = (Rowlet *) q->user_ctx; httpd_resp_set_type(q, "application/octet-stream"); return httpd_resp_send(q, (const char *) r->shown_.dots, sizeof(r->shown_.dots)); });
  add("/key", HTTP_POST, [](httpd_req_t *q) { auto *r = (Rowlet *) q->user_ctx; std::string s = body_of(q, 400); while (!s.empty() && (unsigned char) s.back() <= ' ') s.pop_back(); if (s.size() < 20) return httpd_resp_sendstr(q, "no key"); r->key_ = s; r->phone_.set_secret_hint(s); r->save_("key", s); std::fill(s.begin(), s.end(), 0); r->log_("a key was saved"); return httpd_resp_sendstr(q, "saved"); });
  mac_.routes(h); phone_.routes(h); if (!tests_) return;
  add("/net", HTTP_GET, [](httpd_req_t *q) {                                   // how good the way to the internet is
    wifi_ap_record_t a = {}; esp_wifi_sta_get_ap_info(&a); char b[420]; const auto &t = lwip_stats.tcp; const auto &i = lwip_stats.ip; const int n = snprintf(b, sizeof(b), "{\"rssi\":%d,\"channel\":%d,\"second\":%d,\"n\":%d,\"ax\":%d,\"tcp_in\":%u,\"tcp_out\":%u,\"tcp_thrown_away\":%u,\"tcp_no_memory\":%u,\"tcp_bad\":%u,\"tcp_other\":%u,\"ip_in\":%u,\"ip_thrown_away\":%u}", a.rssi, a.primary, (int) a.second, (int) a.phy_11n, (int) a.phy_11ax, (unsigned) t.recv, (unsigned) t.xmit, (unsigned) t.drop, (unsigned) t.memerr, (unsigned) t.chkerr, (unsigned) t.err, (unsigned) i.recv, (unsigned) i.drop); httpd_resp_set_type(q, "application/json"); return httpd_resp_send(q, b, n); });
  add("/noise", HTTP_GET, [](httpd_req_t *q) { auto *r = (Rowlet *) q->user_ctx; std::string s; char b[16]; for (int k = 1; k < 256; k++) { snprintf(b, sizeof(b), "%.1f ", r->whistle_.noise(k)); s += b; } httpd_resp_set_type(q, "text/plain"); return httpd_resp_send(q, s.data(), s.size()); });      // the steady noise at the microphone (a fan), tone by tone
  add("/codes", HTTP_GET, [](httpd_req_t *q) { const std::string s = ((Rowlet *) q->user_ctx)->codes_(); httpd_resp_set_type(q, "text/plain; charset=utf-8"); return httpd_resp_send(q, s.data(), s.size()); });
  add("/codes", HTTP_POST, [](httpd_req_t *q) { const std::string s = body_of(q, 200000); return httpd_resp_sendstr(q, (std::to_string(((Rowlet *) q->user_ctx)->take_codes_(s)) + " buttons").c_str()); });
  add("/hear", HTTP_POST, [](httpd_req_t *q) {                                 // recorded sound (16 bit, 16 000 a second) that is heard as if somebody said it
    auto *r = (Rowlet *) q->user_ctx; const size_t n = q->content_len / 2; if (r->sound_.feeding() || n > 480000) return httpd_resp_sendstr(q, "busy"); auto *p = (int16_t *) heap_caps_malloc(n * 2 + 2, MALLOC_CAP_SPIRAM); if (!p) return httpd_resp_sendstr(q, "no memory");
    size_t at = 0; while (at < n * 2) { const int k = httpd_req_recv(q, (char *) p + at, std::min<size_t>(8192, n * 2 - at)); if (k == HTTPD_SOCK_ERR_TIMEOUT) continue; if (k <= 0) { heap_caps_free(p); return ESP_FAIL; } at += k; }
    int16_t *old = r->test_sound_; r->test_sound_ = p; r->sound_.feed(p, n); vTaskDelay(3); heap_caps_free(old); r->log_("test sound, %.1f s", n / 16000.0f); return httpd_resp_sendstr(q, "ok"); });
  add("/do", HTTP_POST, [](httpd_req_t *q) {                                   // one word of command, then what belongs to it
    auto *r = (Rowlet *) q->user_ctx; std::string s = body_of(q, 2000); const size_t k = s.find(' '); const std::string w = s.substr(0, k), v = k == std::string::npos ? "" : s.substr(k + 1); int m;
    if (w == "say") { r->test_text_ = v; Event e{TEXT, r->sound_.heard}; xQueueSend(r->events_, &e, 0); } else if (w == "mood" && (m = mood_by_name(v.c_str())) >= 0) r->mood_((Mood) m); else if (w == "feel" && (m = mood_by_name(v.c_str())) >= 0) r->feel_((Mood) m, 4000);
    else if (w == "press") r->button(false); else if (w == "mute") r->button(true); else if (w == "volume") r->set_volume_(atoi(v.c_str())); else if (w == "silent") { r->quiet_test_ = v == "1"; r->volume_now_(); } else if (w == "echo") r->sound_.echo_after = atoi(v.c_str()); else if (w == "call") r->called(); else if (w == "changed" && v.find('|') != std::string::npos) r->changed_(v.substr(0, v.find('|')), v.substr(v.find('|') + 1));
    else if (w == "teach") { std::lock_guard<std::mutex> l(r->m_); r->teach_names_.clear(); for (size_t i = 0, e; i <= v.size(); i = e + 1) { e = v.find('|', i); if (e == std::string::npos) e = v.size(); if (!i) r->teach_device_ = v.substr(0, e); else if (e > i) r->teach_names_.push_back(v.substr(i, e - i)); } Event e{TEACH, r->sound_.heard}; xQueueSend(r->events_, &e, 0); }
    else if (w == "aim" || w == "speed") { if (w == "aim") r->aim_next_ = std::max(1, std::min(60, atoi(v.c_str()))); Event e{w == "aim" ? AIM : SPEED, r->sound_.heard}; xQueueSend(r->events_, &e, 0); }
    else if (w == "send") { r->test_text_ = v; Event e{PRESS, r->sound_.heard}; xQueueSend(r->events_, &e, 0); }      // send THEATRE|volume down|1
    else if (w == "ac" || w == "timer" || w == "mac" || w == "restart" || w == "talk" || w == "line" || w == "tell" || w == "model" || w == "config" || w == "update") { std::string a; const bool ok = r->wish_soon_(w, v, w == "tell" ? 25000 : 6000, a); if (!ok) httpd_resp_set_status(q, "500 Internal Server Error"); return httpd_resp_sendstr(q, a.empty() ? ok ? "ok" : "it did not work" : a.c_str()); }
    else if (w == "trial") r->trial_ = atoi(v.c_str()) > 0 ? (now_ms() + 1000 * std::min(900, atoi(v.c_str()))) | 1 : 0;      // trial 60: for a minute it only notes when it heard its name
    else if (w == "talker") { r->only_ = v.empty() ? -1 : atoi(v.c_str()); r->sound_.hush(); }
    else if (w == "signal" && !v.empty()) signal(r->sound_, v[0]); else return httpd_resp_sendstr(q, "?");
    return httpd_resp_sendstr(q, "ok"); });
}

}  // namespace rowlet
