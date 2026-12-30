#pragma once
// What Rowlet remembers of the last hour. It goes along with every talk, so that nobody has to explain things twice:
// "louder", "stop it", "the same again" or "and tomorrow?" are understood from what was said and done before.
//
// Why like this (looked up on 29 December 2026):
// - Google goes through the whole talk again with every sentence. A talk that goes on for an hour becomes slow, uses up the free limit and keeps old mistakes.
//   So every talk is new, and gets this short list instead. Google's own advice: one summary instead of many old turns.
// - Amazon had the best results with Alexa by saying clearly what "it" and "there" mean before the wish is understood. That is what meaning() in brain.cpp does.
// - Things are written down after the answer, never before: remembering costs no time.
#include <algorithm>
#include <esp_heap_caps.h>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>
#include "json.h"
#include <vector>

namespace rowlet {

/// texts that live in the big memory (8 MB), so that the small fast one stays free for Wi-Fi and sound
template<class T> struct Big {
  using value_type = T; Big() = default; template<class U> Big(const Big<U> &) {}
  T *allocate(size_t n) { return (T *) heap_caps_malloc_prefer(n * sizeof(T), 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT); } void deallocate(T *p, size_t) { heap_caps_free(p); }
  template<class U> bool operator==(const Big<U> &) const { return true; } template<class U> bool operator!=(const Big<U> &) const { return false; }
};
using BigText = std::basic_string<char, std::char_traits<char>, Big<char>>;

class Memory {
 public:
  static constexpr uint32_t HOUR = 3600;
  struct Entry { uint32_t at; BigText heard, did, said; };                 // at: seconds since 1970. Without heard and said it is something that happened by itself

  /// one question and its answer
  void talk(uint32_t now, const std::string &heard, const std::string &did, const std::string &said) { if (heard.empty() && did.empty() && said.empty()) return; add_({now, big(cut(heard, 220)), big(cut(did, 420)), big(cut(said, 260))}); }
  /// something that happened without a talk. The same kind again within two minutes takes its place: volume 10, volume 11, volume 12
  void event(uint32_t now, const std::string &kind, const std::string &what) {
    if (kind == kind_ && !list_.empty() && list_.back().heard.empty() && list_.back().said.empty() && now - list_.back().at < 120) { list_.back().did = big(what); list_.back().at = now; return; } add_({now, BigText(), big(cut(what, 200)), BigText()}); kind_ = kind;
  }
  /// "it": the thing that was changed last
  void touch(uint32_t now, const std::string &thing) { thing_ = thing; thing_at_ = now; }
  std::string thing(uint32_t now) const { return thing_.empty() || now - thing_at_ > HOUR ? "" : thing_; }

  /// the list for the talk, the oldest first. The last ones in full, older ones shorter, and never more than this many letters
  template<typename CLOCK> std::string text(uint32_t now, size_t most, CLOCK clock) const {
    std::string all; all.reserve(most + 16); int n = 0; for (auto i = list_.rbegin(); i != list_.rend(); ++i, n++) {
      if (now > i->at && now - i->at > HOUR) break; const size_t w = n < 6 ? 240 : 90; std::string s = "- " + clock(i->at) + " ";
      if (i->heard.empty() && i->said.empty()) s += "(" + cut(plain(i->did), w) + ")"; else { s += i->heard.empty() ? "" : "Person: \"" + cut(plain(i->heard), w) + "\""; if (!i->did.empty()) s += " > you did: " + cut(plain(i->did), n < 6 ? 400 : 160); if (!i->said.empty() && n < 12) s += " > you said: \"" + cut(plain(i->said), w) + "\""; }
      if (all.size() + s.size() > most) break; s += "\n"; all.insert(0, s);
    } return all;
  }
  /// for the app on the phone: the newest ones that fit, the oldest first, as a list in JSON
  std::string json(uint32_t now, size_t most) const {
    std::string all; for (auto i = list_.rbegin(); i != list_.rend(); ++i) { if (now > i->at && now - i->at > HOUR) break; const std::string s = "{\"at\":" + std::to_string(i->at) + ",\"heard\":" + Json::quote(plain(i->heard)) + ",\"did\":" + Json::quote(plain(i->did)) + ",\"said\":" + Json::quote(plain(i->said)) + "}"; if (all.size() + s.size() > most) break; all.insert(0, s + (all.empty() ? "" : ",")); } return "[" + all + "]";
  }
  /// for a restart: the newest ones that fit
  std::string pack(size_t most) const { std::string all; all.reserve(most + 8); for (auto i = list_.rbegin(); i != list_.rend(); ++i) { const std::string s = std::to_string(i->at) + "\t" + line(cut(plain(i->heard), 120)) + "\t" + line(cut(plain(i->did), 160)) + "\t" + line(cut(plain(i->said), 120)) + "\n"; if (all.size() + s.size() > most) break; all.insert(0, s); } return all; }
  void unpack(const std::string &s) {
    std::vector<Entry> old; for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) break; std::string p[4]; int k = 0; for (size_t j = i; j < e; j++) if (s[j] == '\t') { if (++k > 3) break; } else p[k] += s[j]; if (k == 3) old.push_back({(uint32_t) strtoul(p[0].c_str(), nullptr, 10), big(p[1]), big(p[2]), big(p[3])}); i = e + 1; }
    list_.insert(list_.begin(), old.begin(), old.end());
  }
  /// every entry is thrown away after one hour, also when nobody talks. true: something went
  bool forget(uint32_t now) { bool any = false; while (!list_.empty() && now > list_.front().at && now - list_.front().at > HOUR) { list_.pop_front(); any = true; } if (!thing_.empty() && now > thing_at_ && now - thing_at_ > HOUR) { thing_.clear(); any = true; } return any; }
  void clear() { list_.clear(); thing_.clear(); kind_.clear(); }
  bool empty() const { return list_.empty(); }

  static std::string cut(const std::string &s, size_t n) { if (s.size() <= n) return s; size_t k = n; while (k > 0 && ((unsigned char) s[k] & 0xC0) == 0x80) k--; return s.substr(0, k) + "..."; }      // never in the middle of a letter

 protected:
  void add_(Entry e) { kind_.clear(); while (!list_.empty() && (list_.size() >= 60 || (e.at > list_.front().at && e.at - list_.front().at > HOUR))) list_.pop_front(); list_.push_back(std::move(e)); }
  static std::string line(std::string s) { for (auto &c : s) if (c == '\n' || c == '\t') c = ' '; return s; }
  static BigText big(const std::string &s) { return BigText(s.data(), s.size()); } static std::string plain(const BigText &s) { return std::string(s.data(), s.size()); }
  std::deque<Entry, Big<Entry>> list_; std::string thing_, kind_; uint32_t thing_at_ = 0;
};

}  // namespace rowlet
