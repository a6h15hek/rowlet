#pragma once
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
// The way to the app on the phone. At home the phone talks with Rowlet directly. From far away both meet in a small database of Google (Firebase), and both only call out,
// so no door into the home network is open.
//
// Two locks:
//  1. The rules of the database let only this one phone and this Rowlet in.
//  2. Every command carries a signature that only the paired phone can make (see sign.h), with the time and a random number. Too old, seen before or wrong: nothing happens.
//
//   /devices/main/state       what Rowlet knows, and what its face is doing           (Rowlet writes)
//   /devices/main/presence    {"online":true,"at":TIME,"via":"rowlet"}                (Rowlet writes)
//   /devices/main/talks       the last hour, nothing older                            (Rowlet writes)
//   /devices/main/notes/ID    short notes of the last hour, nothing older             (Rowlet writes)
//   /devices/main/config      settings signed by the phone or Mac                     (the phone writes)
//   /devices/main/update/meta signed update metadata (phone & Rowlet read)            (Mac admin writes)
//   /devices/main/update/pieces/N 64 kB base64 pieces (Rowlet reads/deletes ONLY)     (Mac admin writes)
//   /devices/main/cmds/ID     a command   -> done, answered and taken away            (the phone writes)
//   /devices/main/acks/ID     its answer                                              (Rowlet writes)
//
// At home, without the internet: POST /app/cmd with the same signed command, GET /app/state?t=TIME&n=RANDOM&s=SIGN("state|TIME|RANDOM"), POST /app/pair {"phoneUid":"..."} while the door is open.
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "config.h"
#include "line.h"
#include "memory.h"
#include "update.h"

namespace rowlet {

/// something that the phone wants. The brain does it when it has time, and then done is true. hush: without a sound in the room
struct Wish { std::string cmd, arg, reply; bool hush = true, ok = false; std::atomic<bool> done{false}; };

/// an encrypted line for many questions one after the other, or for news that come by themselves
class Rest : public Line {
 public:
  /// one question. The line stays open for the next one. Returns the number of the answer (200 or 204: good), 0: no connection
  int call(const char *way, const std::string &host, const std::string &path, const std::string &body, Block &answer, int wait_ms = 12000);
  /// opens the line on which a database tells every change. 200: good. moved: it wants to be asked at another address
  int listen(const std::string &host, const std::string &path, std::string &moved);
  /// the next line of text. 1: there is one, 0: nothing new yet, -1: closed
  int row(std::string &s, int wait_ms);

 protected:
  bool take_();
  std::string text_; bool parts_ = false, head_ = true; size_t left_ = 0; std::string size_;      // the pieces of a long answer: how much of this piece is still to come
};

/// One cloud note kept in slow memory (PSRAM) until flushed.
struct CloudNote {
  uint32_t at = 0, boot_ms = 0;   // at == 0 means recorded before SNTP synced
  char kind[8] = {};              // ear, heard, said, action, timer, mac, error, start
  int32_t ms = -1;                // optional milliseconds to first sound
  BigText text;                   // UTF-8 safe, <= 200 bytes
};
struct SentNote { uint32_t at = 0; BigText id; };

class PhoneLink {
 public:
  static constexpr size_t NOTES_BUF_MAX = 100;
  static constexpr size_t NOTES_PER_HOUR = 300;
  static constexpr uint32_t NOTES_FLUSH_MS = 5000;
  static constexpr uint32_t NOTES_CLEAN_MS = 60000;
  static constexpr uint32_t NOTES_KEEP_S = 3600;
  static constexpr uint32_t CFG_CHECK_MS = 30000;
  static constexpr uint32_t UPD_CHECK_MS = 60000;

  // what Rowlet gives: the clock (seconds since 1970, 0: not known yet), is there internet, is somebody talking right now, the notes, what is true now
  std::function<uint32_t()> clock; std::function<bool()> online, busy; std::function<void(const std::string &)> note, save; std::function<std::string(bool)> state;      // true: only what matters, to see if something is new
  std::function<bool(const std::string &, const std::string &)> check;         // was this signed with the key of the Mac?
  std::function<std::string()> talks, limit; std::function<bool(const std::shared_ptr<Wish> &)> give;
  std::function<bool(std::string &why, bool in_talk)> can_update;               // in_talk: the yes came by voice, so of course somebody is talking
  std::function<size_t()> free_ram;
  std::function<void(uint32_t ver)> on_update_restart;
  std::unique_ptr<FlashOps> flash;
  void set_flash_ops(FlashOps f) { flash = std::make_unique<FlashOps>(std::move(f)); }

  void load(const std::string &s);                                             // what was kept in the memory
  void run();                                                                  // its own task
  void routes(void *server);
  bool ready() const { return !host_.empty() && !pass_.empty() && !key_.empty(); }
  bool here() const { return (int32_t) (awake_ - now_ms()) > 0; }              // the app is open somewhere
  bool linked() const { return linked_; }                                      // the way over the internet works
  void open_door(uint32_t ms) { door_ = (now_ms() + ms) | 1; }
  bool door() const { const uint32_t d = door_; return d && (int32_t) (d - now_ms()) > 0; }
  std::string pack() const;                                                    // for the memory. Changes: see dirty
  std::atomic<bool> dirty{false};
  std::string status() const;                                                  // for the test page, without any secret

  // Part 2: cloud notes (never blocks, dedicated notes_m_ mutex, all storage in PSRAM)
  void add_note(const char *kind, const std::string &text, int ms = -1);
  void set_secret_hint(const std::string &gemini_key);
  size_t notes_queued() const;
  static std::string scrub_note(std::string s, const std::string &extra_secret = "");
  static std::string cut_note(const std::string &s, size_t max_bytes = 200);
  static bool valid_note_kind(const char *kind);

  // Part 1: cloud settings (never blocks brain/sound, verified before staging)
  void set_config_state(uint32_t active_ver, uint32_t blocked_ver);
  void ask_config_check() { cfg_check_now_ = true; }
  void ask_state_push() { state_push_now_ = true; }
  bool take_pending_config(ParsedConfig &out);
  uint32_t seen_config_version() const { return cfg_seen_ver_.load(); }
  /// Public helper for unit tests / bench validation of a raw config JSON
  bool test_stage_config(const std::string &raw_json, std::string &why);

  // Part 3: safe firmware updates over the internet (never auto-installs!)
  std::string init_updater(const std::string &saved_meta, bool ota_pending_verify, uint32_t now_ms_val);
  std::string pack_update_meta() const;
  void set_update_pubkey(const uint8_t k[32]);
  void set_running_version(uint32_t v);
  int tick_update_health(uint32_t now_ms_val, const UpdateHealth &h);
  void ask_update_check() { upd_check_now_ = true; }
  void update_delete_pieces_soon() { upd_del_pieces_ = true; }
  bool request_update_install(uint32_t version, std::string &why, bool in_talk = false);
  bool update_busy() const { return upd_busy_.load(); }
  int update_progress() const { if (!upd_busy_.load()) return -1; std::lock_guard<std::mutex> l(upd_m_); return upd_().progress; }      // percent, -1: no update is going on
  bool update_unproven() const { std::lock_guard<std::mutex> l(upd_m_); return upd_().updater.rollback_pending; }                          // this program runs for the first time and has not shown yet that it works
  bool update_from_internet() const { std::lock_guard<std::mutex> l(upd_m_); return upd_().updater.from_internet; }
  void update_roll_back() { if (flash && flash->rollback_and_reboot) flash->rollback_and_reboot(); }                                       // does not come back, if there is an older program
  uint32_t update_available_version() const;
  std::string update_available_note() const;
  void mark_update_asked(uint32_t ver, uint32_t now_ms_val);
  uint32_t consume_update_asked(uint32_t now_ms_val);
  std::string update_status_json() const;

 protected:
  struct Job { std::shared_ptr<Wish> w; std::string id, node; uint32_t since = 0; void *q = nullptr; bool late = false; };      // node: its place in the database. q: it came over the home network, and this question still waits for its answer
  struct Answer { std::string id, text; uint32_t at; };
  static int cmd_(void *q); static int state_(void *q); static int pair_(void *q); static int identity_(void *q);
  bool take_(const std::string &raw, const std::string &node, void *q);        // a command came. true: it was started
  std::string judge_(const Json &c, uint32_t now);                             // empty: the command is good
  std::string answer_(const std::string &id, bool ok, const std::string &text) const; void done_(const Job &j);
  bool sign_in_(); void news_(const std::string &event, const std::string &data); void push_(uint32_t t);
  void notes_clean_boot_(const std::string &host, const std::string &home, const std::string &token, uint32_t now_s);
  void notes_clean_tick_(uint32_t t, uint32_t now_s);
  void notes_collect_batch_(std::vector<std::pair<std::string, std::string>> &entries, std::vector<CloudNote> &rollback_items, std::vector<SentNote> &sent_items, uint32_t now_s);
  void notes_restore_batch_(const std::vector<CloudNote> &rollback_items);
  void notes_record_sent_(const std::vector<SentNote> &sent_items);
  void notes_drain_dels_(std::vector<BigText> &dels, size_t max_n);
  void notes_restore_dels_(const std::vector<BigText> &dels);
  void config_check_(uint32_t t);
  void update_check_(uint32_t t);
  void update_install_(uint32_t target_ver);
  void update_delete_pieces_();
  void set_upd_err_(const std::string &why, bool log_note = true);
  /// the database said no (401). Either the pass is over: then a new one. Or its rules are older than this program and do not know notes and settings: then only these two wait for a quarter of an hour, and the state for the phone goes on as always
  void refused_(const Block &b, bool update = false); bool update_off_() const { const uint32_t u = upd_wait_; return u && (int32_t) (u - now_ms()) > 0; } std::atomic<uint32_t> upd_wait_{0}; bool upd_told_ = false; bool room_for_update_(); bool cloud_off_() const { const uint32_t u = cloud_wait_; return u && (int32_t) (u - now_ms()) > 0; } std::atomic<uint32_t> cloud_wait_{0}; bool cloud_told_ = false;
  std::string scrub_with_secrets_(const std::string &in, const std::string &k, const std::string &p, const std::string &a, const std::string &tok) const;

  mutable std::mutex m_; std::string api_, host_, pass_, uid_, key_, phone_, home_ = "main";      // pass_: with it Google gives a new token every hour. key_: for the signatures
  std::string token_, news_host_, event_; uint32_t token_until_ = 0, rest_until_ = 0, rest_ = 0, awake_ = 0, pushed_ = 0, talked_ = 0, waited_ = 0, heard_ = 0, new_phone_ = 0; size_t was_ = 0, was_talks_ = 0; std::atomic<uint32_t> door_{0}; std::atomic<bool> linked_{false}; bool tell_phone_ = false;
  Rest news_line_, line_; std::vector<Job> jobs_; std::deque<Answer> answers_; std::deque<std::string> seen_; std::vector<std::pair<std::string, std::string>> out_;      // out_: answers that have to go into the database

  // Part 2: notes state (dedicated lock notes_m_ never held during network I/O; queues in PSRAM)
  mutable std::mutex notes_m_;
  std::deque<CloudNote, Big<CloudNote>> notes_q_;
  std::deque<SentNote, Big<SentNote>> notes_sent_;
  std::deque<uint32_t, Big<uint32_t>> notes_times_;
  std::deque<BigText, Big<BigText>> notes_del_;
  uint32_t notes_seq_ = 0, notes_flushed_ = 0, notes_cleaned_ = 0;
  bool notes_boot_cleaned_ = false;
  char secret_hint_[20] = {};   // first 16 chars of Gemini key for redaction (not the key itself)

  // Part 1: config state (dedicated lock cfg_m_ never held during network I/O; payload in PSRAM)
  mutable std::mutex cfg_m_;
  std::atomic<uint32_t> cfg_ver_{0}, cfg_blocked_{0}, cfg_seen_ver_{0};
  std::atomic<bool> cfg_check_now_{false}, state_push_now_{false};
  uint32_t cfg_checked_ = 0, cfg_bad_ver_ = 0;
  bool has_pending_cfg_ = false;
  std::unique_ptr<ParsedConfig> pending_cfg_;

  // Part 3: updater state (dedicated lock upd_m_ never held during network I/O; cold fields heap-allocated, FW buffer in PSRAM)
  struct UpdateBox {
    Updater updater;
    uint32_t checked = 0, bad_ver = 0, pieces_done = 0;
    int progress = 0;
    bool has_avail = false;
    UpdateMeta avail;
    std::string state = "idle";
    std::string last_err, raw;                                                  // raw: what was checked last, so the signature is not worked out every minute
  };
  UpdateBox &upd_() const { if (!upd_box_) upd_box_ = std::make_unique<UpdateBox>(); return *upd_box_; }
  mutable std::mutex upd_m_;
  mutable std::unique_ptr<UpdateBox> upd_box_;
  std::atomic<bool> upd_busy_{false}, upd_check_now_{false}, upd_del_pieces_{false};
  std::atomic<uint32_t> upd_req_ver_{0};
};

}  // namespace rowlet
