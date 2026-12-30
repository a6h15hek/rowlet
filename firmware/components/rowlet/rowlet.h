#pragma once
// Rowlet: ears, voice, face, infrared and the talk with Gemini, put together.
//
//   sound task   (every 10 ms)  microphone and speaker, echo remover, whistle, the end of a sentence
//   wake word    (ESPHome)      listens for "Lexa" in the clean sound
//   brain task                  the talk: line to Google, actions, answers
//   face task    (25 a second)  draws the pet and sends only the changed dots to the display
//   loop()       (ESPHome)      infrared, front light, timers, button
#include "esphome/components/i2c/i2c.h"
#include "esphome/components/microphone/microphone.h"
#include "esphome/components/output/float_output.h"
#include "esphome/components/remote_base/remote_base.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "face.h"
#include "feel.h"
#include "home.h"
#include "json.h"
#include "lg.h"
#include "mac.h"
#include "memory.h"
#include "line.h"
#include "phone.h"
#include "sound.h"
#include "timers.h"
#include "whistle.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <freertos/queue.h>

namespace rowlet {

/// the cleaned sound, given to ESPHome's wake word part as if it were a microphone
class CleanMic : public esphome::microphone::Microphone {
 public:
  CleanMic() { this->audio_stream_info_ = esphome::audio::AudioStreamInfo(16, 1, 16000); }
  void start() override { this->state_ = esphome::microphone::STATE_RUNNING; }
  void stop() override { this->state_ = esphome::microphone::STATE_STOPPED; }
  void push(int16_t *x, size_t n) { if (this->state_ == esphome::microphone::STATE_RUNNING) this->publish_audio_(std::span<uint8_t>((uint8_t *) x, n * 2), this->audio_stream_info_, esp_timer_get_time()); }
};

struct Model;
struct Button { std::string name, device, shows; std::vector<int16_t> code; int slot = -1; };      // code: lengths of light and dark, in steps of 2 microseconds
bool same_code(const std::vector<int16_t> &a, const std::vector<int32_t> &b);
inline bool is_number(const std::string &s) { if (s.empty()) return false; for (char c : s) if (c < '0' || c > '9') return false; return true; }      // "24" is a temperature, "3D" is not
struct Device { std::string name, shows; int level = -1, steps = 30; bool muted = false; uint32_t power_at = 0; };         // level: the temperature or the loudness as far as Rowlet knows, -1: it does not know

class Rowlet : public esphome::Component, public esphome::i2c::I2CDevice {
 public:
  // ---- set up by ESPHome
  void set_mic(CleanMic *m) { mic_ = m; }
  void set_sender(esphome::remote_base::RemoteTransmitterBase *t) { sender_ = t; }
  void set_lights(esphome::output::FloatOutput *r, esphome::output::FloatOutput *g, esphome::output::FloatOutput *b) { red_ = r; green_ = g; blue_ = b; }
  void set_clock(esphome::time::RealTimeClock *c) { clock_ = c; }
  void set_pins(int ws, int sck, int sd, int bclk, int lrc, int din, bool front_left) { pins_ = {ws, sck, sd, bclk, lrc, din, front_left}; }
  void set_home(const std::string &place, float lat, float lon, const std::string &people, const std::string &call_me) { place_ = place; lat_ = lat; lon_ = lon; people_ = people; call_me_ = call_me; }
  void set_tests(bool on) { tests_ = on; } void set_theatre_start(int percent) { theatre_start_ = percent; }
  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return esphome::setup_priority::DATA; }

  // ---- called from the YAML file
  int ear_limit(int ear) const { return ear == 1 ? config_.ear1_limit_x100() : config_.ear2_limit_x100(); }      // how sure an ear must be, in percent. The phone can change it
  void ears(int n) { if (n != ears_on_) { ears_on_ = n; log_("%d of 2 ears listen for the name", n); } }      // how many networks for the name are switched on
  void called(bool last = false);                                              // somebody said "Lexa". last: the second ear noticed it, which knows the name as the last word of a sentence
  void button(bool lng);                                                       // the old WPS button: short = talk or stop, long = microphones off and on
  void infrared(const std::vector<int32_t> &x);                                // the receiver saw a remote control

 protected:
  enum What : uint8_t { NAME, WHISTLE, BUTTON, TEXT, AGAIN, TEACH, AIM, SPEED, PRESS };           // how a talk starts. TEACH: learn many buttons. AIM: try the way to the AC. SPEED: measure the internet
  struct Event { What what; uint32_t pos; float clear = -1; uint32_t back = 0; uint8_t last = 0; uint8_t weak = 0; };      // clear: how much louder the voice was than the room, in dB. -1: not measured. back: a sentence ran right up to the name, and began so many ms before pos. last: 1: nothing came after the name, 2: it seemed so, but then somebody went on speaking. weak: 1: silent check while music plays, act only if name_in(heard)
  enum Phase : uint8_t { REST, LISTENING, WAITING, ANSWERING, WORKING };
  struct Shot { std::vector<int32_t> code; int times = 1, gap = 95; std::string device, shows; };                  // something for the infrared light
  struct Turn {                                                                // one question and its answer
    uint32_t from = 0, pos = 0, end = 0; bool started = false, over = false, sent = false, sound = false, done = false, silent = false, more = false, fresh = false, alive = false, leave = false, aimed = false, mute = false, wish = false, hush = false, tail = false, called = false, began = false, anew = false, weak = false, tell = false, bell = false, asked_update = false; uint32_t before = 0; What what = NAME; uint32_t t_name = 0, t_over = 0, t_ready = 0, t_sent = 0, t_sound = 0, t_piece = 0, t_action = 0, t_last = 0, wait_until = 0; std::string heard, said, did, text; int tries = 0; float clear = 40; uint32_t numbers = 0, late = 0; int uneven = 0; std::vector<int> pressed; std::vector<std::string> calls;      // pressed: buttons that switch between two things, already sent in this turn. calls: what was already done in it. before: so many ms of sound from before the name belong to it. tail: the name came last. called: only the name was meant. weak: silent check until name_in(heard)
  };

  // brain.cpp
  void apply_pending_config_(); void record_config_talk_(bool ok);
  void wish_(Wish &w); bool wish_soon_(const std::string &cmd, const std::string &arg, uint32_t wait_ms, std::string &reply); void rest_after_(bool talked); std::string more_state_(bool talks = true); std::string face_copy_(); std::string for_phone_(bool small); bool give_(const std::shared_ptr<Wish> &w); void phone_start_(); PhoneLink phone_; QueueHandle_t wishes_ = nullptr; bool wish_next_ = false, mac_hush_ = false; std::atomic<bool> hushed_{false}; std::string said_last_; std::atomic<uint32_t> restart_at_{0};
  static std::string wish_of_(const Turn &t); void model_choice_(const std::string &a, Wish &w); std::string answers_text_();
  void brain_(); void signal_and_wait_(); void converse_(Event e); bool connect_(Turn &t); bool greet_(const Model &m); bool send_audio_(Turn &t); int message_(Turn &t); std::string act_(const std::string &name, const Json &args, Turn &t); void after_(const Turn &t); void mend_(Turn &t); void remember_talk_(const Turn &t); void ready_for_the_next_(); std::string now_text_(); std::string meaning_(); std::string sound_of_(std::string *why = nullptr); std::string aimed_(const std::string &name, const Json &a, const Turn &t); void used_(const std::string &name, const Json &a); bool named_(const std::string &heard, bool whole = false); bool only_a_song_(const Turn &t) const; bool pet_failed_shown_(); void tired_(Model &m); void rest_(Model &m, uint32_t ms);
  std::string press_(const std::string &device, const std::string &name, int times); std::string learn_(const std::string &device, const std::string &button, const std::string &shows); std::string loudness_(const std::string &device, int level, int said = -1); std::string step_(const std::string &device, const std::string &way, int percent); std::string power_(const std::string &device, bool on, bool connect = true); std::string not_the_mac_(const std::string &task, const std::string &speaker, const std::string &heard); bool connect_soon_ = false, start_wait_ = false; void start_loudness_(bool sure); bool by_mac_() const { return mac_.theatre && mac_.here(); }      // the home theatre is connected with the Mac: then it follows the loudness of the Mac exactly
  uint32_t off_at_ = 0; std::atomic<uint32_t> start_at_{0}; int theatre_start_ = 25; int wait_code_(std::vector<int32_t> &x, uint32_t ms); int store_(const std::string &device, const std::string &name, const std::string &shows, const std::vector<int32_t> &x); void teach_(); bool send_(int button, int times, int hold = 0); std::atomic<int> step_gap_{200};      // ms between two presses of "louder". Measured: with 95 the home theatre takes them for one long press and ignores them, from 150 on it counts every one
  bool shoot_(Shot *s, uint32_t wait_ms); int ac_shot_(uint16_t c, int tries, const std::function<void()> &shown); void aim_(int n); std::string climate_(const Json &a); void climate_shown_(const LgAc &before, uint16_t c); void climate_keep_(); void due_(const TimerItem &t); std::vector<TimerItem> dues_; bool still_ = false; std::string timer_(const Json &a, const std::string &words = ""); std::string edit_timer_(const Json &a); std::string set_device_state_(const Json &a); std::string timers_text_(); std::string reconcile_timers_(bool in_answer); void save_timers_if_dirty_(); void save_home_if_dirty_(); void record_room_noise_(uint32_t now_s); std::string weather_(std::string place); std::string news_(std::string topic); std::string look_up_(const std::string &words); std::string ask_mac_(std::string task, const std::string &speaker, bool theatre_goes_on = false); void mac_news_(); void mac_press_(const std::string &device, const std::string &button); std::string think_(const std::string &question);
  // timers at their end. dues_: tasks whose time is over. next_: the one whose sentence is said, and which is done in two seconds. tells_: what Rowlet says by itself as soon as nobody talks. alone_: what comes back from an action is not heard by anybody
  static constexpr uint32_t RING_MS = 180000; void work_timers_(); void do_task_(const TimerItem &t); void tell_(const std::string &what); void tell_soon_(const std::string &what); void stop_ring_(const char *why); std::string state_of_(const TimerItem &t); bool music_() const { const uint32_t e = music_end_; return mac_.plays || (e && (int32_t) (now_ms() - e) < 15000); }
  TimerItem next_due_; std::atomic<bool> next_{false}; bool tell_next_ = false, played_ = false; uint32_t next_at_ = 0, low_at_ = 0, person_at_ = 0, remind_at_ = 0, remind_seen_ = 0; std::string remind_, rang_, rang_name_; std::vector<std::string> tells_; std::atomic<bool> alone_{false}, whisper_{false}, google_ok_{false}, upd_meta_dirty_{false}; std::atomic<uint32_t> music_end_{0}, rang_at_{0};
  bool can_update_(std::string &why, bool in_talk); int upd_shown_ = -1;
  // body.cpp
  void hear_(int16_t *x, size_t n); void face_(); void screen_start_(); void screen_send_(); void light_(); void clockwork_(); void react_(uint32_t t); void sense_(uint32_t t, const esphome::ESPTime &n); void show_devices_(); void server_(); void log_(const char *f, ...) __attribute__((format(printf, 2, 3)));
  void mood_(Mood m) { std::lock_guard<std::mutex> l(m_); pet_.set(m, now_ms()); } void feel_(Mood m, uint32_t ms = 2600) { std::lock_guard<std::mutex> l(m_); pet_.feel(m, now_ms(), ms); }
  void note_(const std::string &s) { std::lock_guard<std::mutex> l(m_); note_text_ = s; } void model_(const char *tag) { std::lock_guard<std::mutex> l(m_); model_text_ = tag; }
  void add_note_(const char *kind, const std::string &text, int ms = -1) { phone_.add_note(kind, text, ms); }
  void save_config_if_dirty_();
  void set_volume_(int p); void volume_now_(); bool night_(); esphome::ESPTime time_(); uint32_t now_s_() { auto n = time_(); return n.is_valid() ? (uint32_t) n.timestamp : now_ms() / 1000; } void happened_(const std::string &kind, const std::string &what); int find_(const std::string &device, const std::string &name); void changed_(const std::string &device, const std::string &shows); Device &device_(const std::string &name); std::string codes_(); int take_codes_(const std::string &s); std::string buttons_text_(); std::string status_(bool all = true);
  // what stays in the memory when the power is off
  std::string load_(const char *key); void save_(const char *key, const std::string &v); void load_buttons_(); void save_button_(Button &b); void drop_button_(int i);

  CleanMic *mic_ = nullptr; esphome::remote_base::RemoteTransmitterBase *sender_ = nullptr; esphome::output::FloatOutput *red_ = nullptr, *green_ = nullptr, *blue_ = nullptr; esphome::time::RealTimeClock *clock_ = nullptr; Sound::Pins pins_{}; std::string place_, people_, call_me_; float lat_ = 0, lon_ = 0; bool tests_ = false;
  Memory memory_; std::string loud_last_; uint32_t loud_at_ = 0, warm_until_ = 0, tried_at_ = 0, try_wait_ = 300; std::atomic<bool> stale_{false}; std::atomic<uint32_t> changed_at_{0}; bool ahead_ = false;      // what was said and done. stale: something changed since the line for the next talk was opened
  Before talk_before_; Event maybe_{}; std::atomic<uint32_t> maybe_at_{0}, own_pos_{0}, end_pos_{0}; std::atomic<bool> other_word_{false}, maybe_last_{false}, maybe_weak_{false}, weak_turn_{false}; bool softened_ = false; float maybe_top_ = 0; int maybe_low_ = 0; uint32_t name_at_ = 0; uint32_t silent_hits_[60] = {}; uint8_t silent_n_ = 0; uint32_t silent_last_at_ = 0; std::atomic<int> choice_{-1}; uint32_t logged_at_ = 0;      // maybe_: the name came in the middle of speech: is it the last word? own_pos_: until where Rowlet itself made a sound. end_pos_: the end of the last wish. choice_: the model that the person wants, -1: Rowlet chooses
  Config config_; std::atomic<bool> config_dirty_{false}, config_meta_dirty_{false};
  bool allow_silent_check_(uint32_t now);
  Sound sound_; Whistle whistle_; Sentence sentence_; Line line_, web_; MacLink mac_; uint8_t mac_told_ = 0; uint32_t mac_change_ = 0;
  std::mutex m_;                                                               // for the texts and the face, which more than one task uses
  Face pet_; Canvas now_, shown_; bool all_ = true; std::string model_text_, note_text_, left_text_, right_text_;
  QueueHandle_t events_ = nullptr; std::atomic<int> phase_{REST}; std::atomic<bool> judge_{false}, listen_start_{false}; std::atomic<int> verdict_{Sentence::WAITING}; std::atomic<uint32_t> listen_first_{1700}, listen_least_{0}, over_at_{0};
  uint8_t levels_[256] = {}; uint32_t level_n_ = 0;                            // how loud it was in the last 2.5 seconds, every 10 ms
  std::atomic<bool> online_{false}, ready_{false}, chat_{false}, ringing_{false}, quiet_test_{false}; int cuts_ = 0; uint32_t talked_at_ = 0; Model *talk_model_ = nullptr;          // cuts_: how often somebody stopped it right at the beginning of an answer, in this talk
  std::string key_, voice_, notes_; int volume_ = 80;
  std::vector<Button> buttons_; std::vector<Device> devices_; Home home_; Timers timers_; SoundLearner *sound_learn_ = nullptr; bool home_dirty_ = false, boot_timers_checked_ = false; uint32_t seen_beeps_ = 0, last_noise_s_ = 0, ringing_id_ = 0; std::string reconcile_note_; unsigned told_ = 0; LgAc ac_;
  std::vector<int32_t> seen_; std::atomic<uint32_t> seen_at_{0}, seen_last_{0}, sent_at_{0}; int known_ = -1; uint32_t known_at_ = 0; std::string teach_device_; std::vector<std::string> teach_names_; std::atomic<bool> learning_{false};
  QueueHandle_t sends_ = nullptr; Shot *job_ = nullptr; uint32_t job_at_ = 0; std::atomic<int> sent_{0}, aim_next_{0}, only_{-1}; int ac_shots_ = 0, ac_beeps_ = 0; struct Beep { float hz = 0, db = 0; } beeps_[3]; void learn_beep_(); bool own_ac_beep_() const;      // beeps_: how this AC sounds here. It has more than one tone      // how often the AC got a command, and how often it answered with a beep
  std::atomic<bool> bang_{false}; int ears_on_ = 0; std::atomic<uint32_t> trial_{0}; bool trial() const { const uint32_t u = trial_; return u && (int32_t) (u - now_ms()) > 0; }      // trial_: until then the name is only written down, and nothing happens. For testing the ears with recorded sentences
  float slow_level_ = 60, talk_share_ = 0; uint32_t reacted_ = 0; Feel *room_ = nullptr; uint32_t talk_until_ = 0; bool new_year_ = false, calm_ = false;     // what happens around it. room_: the beat of music, in the big memory
  uint32_t ring_since_ = 0, button_at_ = 0; std::string test_text_; int16_t *test_sound_ = nullptr;
  std::string log_text_, before_; std::string last_;                                    // for the test page
  uint32_t frames_ = 0, frame_ms_ = 0; std::atomic<uint32_t> pause_{0}; TaskHandle_t brain_task_ = nullptr, face_task_ = nullptr;
};

}  // namespace rowlet
