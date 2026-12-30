#pragma once
// The helper on the Mac: a small app that asks Rowlet "is there something to do?" and waits until there is.
// So the Mac never opens a door into the home network. Both sides sign every message with a key that only they know (see sign.h).
//   GET  /mac/next?n=RANDOM&t=TIME&s=SIGN    waits up to 8 seconds. Answer: {"id":1,"text":"play some music","s":SIGN}, or nothing (204)
//                    A text that starts with ~ is only a hint, without an answer: "~quiet" (Rowlet listens now, the music should be low) and "~back"
//   POST /mac/say    SIGN, a new line, then {"id":1,"state":"got","say":""}. state: got, asks (a window on the Mac waits for a click), done or failed.
//                    press: Rowlet should press a button of a remote control, {"id":1,"state":"press","device":"THEATRE","button":"pair"} say: what Rowlet should tell.
//                    did: what was really done. open: which windows and tabs are open now. music: {"title":...,"paused":true,"second":760,"length":2890}. worker: claude or gemini, step: what it does right now. gemini: how much of its limit is left
//                    plays: true while music from Lexa plays. loud: the new loudness, 0 to 100. theatre: true if its sound comes out of the home theatre. title: what plays
//   POST /mac/pair   the key, 64 letters. Only taken if there is none yet, or within two minutes after "Lexa, connect my Mac"
#include <atomic>
#include <functional>
#include <mutex>
#include <string>

namespace rowlet {

struct Json;

class MacLink {
 public:
  enum State : uint8_t { NOTHING, GOT, DONE, FAILED };
  std::string key;                                                             // empty: no Mac is connected yet
  std::function<void(const std::string &)> save; std::function<uint32_t()> clock; std::function<void(const char *)> note;      // keeps the key, tells the time (seconds since 1970, 0: not known yet), writes into the notes

  void routes(void *server);
  void tick();                                                                 // often: sends the Mac away that has waited long enough, so that it asks again
  bool known() const { return !key.empty(); }
  bool here() const;                                                           // the Mac is awake and the app runs
  void open_door(uint32_t ms);
  bool give(const std::string &text);                                          // true: the Mac has confirmed that it got it
  bool news(State &s, std::string &say);                                       // true once when the Mac has finished
  void hint(const char *text);                                                 // for "~quiet" and "~back"
  bool busy() const { return state_ == GOT; }
  std::string title() { std::lock_guard<std::mutex> l(m_); return title_; }
  std::string did() { std::lock_guard<std::mutex> l(m_); std::string s; s.swap(did_); return s; }      // once
  std::string worker() { std::lock_guard<std::mutex> l(m_); return worker_; } std::string step() { std::lock_guard<std::mutex> l(m_); return busy() ? step_ : std::string(); }
  std::string open();                                                          // what is open there now, in words. Empty: not known, or older than an hour
  std::string paused();                                                        // "TITLE" at 12:40, if a song waits there
  std::string limit();                                                         // how much of Gemini's limit is left, for the phone, in JSON
  bool press(std::string &device, std::string &button);                         // true once when the Mac wants a button to be pressed
  std::atomic<bool> plays{false}, theatre{false}, theatre_new{false}, gone{false}; std::atomic<int> loud{-1}, vol{-1};

 protected:
  void more_(const Json &j);
  static int next_(void *q); static int say_(void *q); static int pair_(void *q);
  std::mutex m_; void *waiting_ = nullptr; std::string nonce_, said_, hint_, device_, button_, title_, did_, open_, step_, worker_; bool waits_ = false; int second_ = 0; uint32_t open_at_ = 0; int left5_ = -1, left7_ = -1; uint32_t reset5_ = 0, reset7_ = 0, limit_at_ = 0; uint32_t since_ = 0, id_ = 0, door_until_ = 0; std::atomic<uint32_t> seen_{0}; std::atomic<uint8_t> state_{NOTHING}; std::atomic<bool> news_{false};
};

}  // namespace rowlet
