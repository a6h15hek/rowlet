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
#include "line.h"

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

class PhoneLink {
 public:
  // what Rowlet gives: the clock (seconds since 1970, 0: not known yet), is there internet, is somebody talking right now, the notes, what is true now
  std::function<uint32_t()> clock; std::function<bool()> online, busy; std::function<void(const std::string &)> note, save; std::function<std::string(bool)> state;      // true: only what matters, to see if something is new
  std::function<bool(const std::string &, const std::string &)> check;         // was this signed with the key of the Mac?
  std::function<std::string()> talks, limit; std::function<bool(const std::shared_ptr<Wish> &)> give;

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

 protected:
  struct Job { std::shared_ptr<Wish> w; std::string id, node; uint32_t since = 0; void *q = nullptr; bool late = false; };      // node: its place in the database. q: it came over the home network, and this question still waits for its answer
  struct Answer { std::string id, text; uint32_t at; };
  static int cmd_(void *q); static int state_(void *q); static int pair_(void *q); static int identity_(void *q);
  bool take_(const std::string &raw, const std::string &node, void *q);        // a command came. true: it was started
  std::string judge_(const Json &c, uint32_t now);                             // empty: the command is good
  std::string answer_(const std::string &id, bool ok, const std::string &text) const; void done_(const Job &j);
  bool sign_in_(); void news_(const std::string &event, const std::string &data); void push_(uint32_t t);

  mutable std::mutex m_; std::string api_, host_, pass_, uid_, key_, phone_, home_ = "main";      // pass_: with it Google gives a new token every hour. key_: for the signatures
  std::string token_, news_host_, event_; uint32_t token_until_ = 0, rest_until_ = 0, rest_ = 0, awake_ = 0, pushed_ = 0, talked_ = 0, waited_ = 0, heard_ = 0, new_phone_ = 0; size_t was_ = 0, was_talks_ = 0; std::atomic<uint32_t> door_{0}; std::atomic<bool> linked_{false}; bool tell_phone_ = false;
  Rest news_line_, line_; std::vector<Job> jobs_; std::deque<Answer> answers_; std::deque<std::string> seen_; std::vector<std::pair<std::string, std::string>> out_;      // out_: answers that have to go into the database
};

}  // namespace rowlet
