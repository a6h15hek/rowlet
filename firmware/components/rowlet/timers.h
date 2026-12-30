#pragma once
// Independent timers that survive restarts, hold their context past 1 hour,
// replace duplicates for the same device+goal, and auto-remove when a goal is reached early.
// Plain C++ with no ESP headers so it can be tested standalone alongside home.h.
#include "home.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace rowlet {

enum class TimerKind : uint8_t { ALARM = 0, REMINDER = 1, DEVICE = 2, MAC = 3 };

inline const char *timer_kind_name(TimerKind k) {
  switch (k) {
    case TimerKind::ALARM: return "alarm";
    case TimerKind::REMINDER: return "reminder";
    case TimerKind::DEVICE: return "device";
    case TimerKind::MAC: return "mac";
  }
  return "alarm";
}

inline TimerKind timer_kind_parse(const std::string &s) {
  std::string l = s; for (auto &c : l) c = (char) tolower((unsigned char) c);
  if (l == "reminder" || l == "remind" || l == "speak") return TimerKind::REMINDER;
  if (l == "device" || l == "ac" || l == "theatre") return TimerKind::DEVICE;
  if (l == "mac" || l == "music") return TimerKind::MAC;
  return TimerKind::ALARM;
}

struct TimerItem {
  uint32_t id = 0;
  std::string name;         // optional label given by person
  bool named = false;
  TimerKind kind = TimerKind::ALARM;
  std::string device;       // "AC", "THEATRE", "MAC", or ""
  std::string goal;         // "off", "on", "24", "pause the music", etc.
  std::string wish;         // explicit power wish: "on" / "off" / ""
  uint32_t end_s = 0;       // Unix epoch seconds when due
  uint32_t set_s = 0;       // Unix epoch seconds when created
  std::string words;        // words that set it
  std::string why;          // optional reason if given
  bool count = false;       // big numbers & ticks in last minute
  bool fired = false;       // safety invariant: never fire twice
  bool saw_active = false;  // a task that still had something to do was seen since it was set: the AC was on (for "AC off"), music played (for "music off"). Only then "it is off already" means that somebody did it earlier
};

struct TimerChange {
  bool ok = false;
  uint32_t id = 0;
  std::string message;
  bool replaced = false;
  uint32_t replaced_id = 0;
  bool ambiguous = false;
};

class Timers {
 public:
  static constexpr size_t MAX_TIMERS = 32;
  static constexpr uint32_t LATE_GRACE_S = 600;   // 10 minutes after power cut: still fires

  std::vector<TimerItem> list;
  uint32_t next_id = 1;
  bool dirty = false;       // true when flash save is needed (write sparingly)

  static std::string low(std::string s) { for (auto &c : s) c = (char) tolower((unsigned char) c); return s; }
  static std::string up(std::string s) { for (auto &c : s) c = (char) toupper((unsigned char) c); return s; }
  static std::string bare(const std::string &s) {
    std::string o;
    for (unsigned char c : s) if (isalnum(c) || c > 127) o += (char) tolower(c);
    return o;
  }
  static bool has(const std::string &s, const char *w) { return s.find(w) != std::string::npos; }
  static std::string clean_field(std::string s, size_t max_len) {
    for (auto &c : s) if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    if (s.size() > max_len) {
      size_t k = max_len;
      while (k > 0 && ((unsigned char) s[k] & 0xC0) == 0x80) k--;
      s.resize(k);
    }
    return s;
  }

  static std::string norm_device(const std::string &d) {
    const std::string l = low(d);
    if (l.empty()) return "";
    if (l == "ac" || has(l, "air con") || has(l, "aircon")) return "AC";
    if (has(l, "theat") || has(l, "boat") || has(l, "soundbar") || has(l, "sound bar") || has(l, "speaker")) return "THEATRE";
    if (has(l, "mac") || has(l, "music") || has(l, "youtube") || has(l, "laptop")) return "MAC";
    return up(d);
  }

  /// Categorizes a device/mac goal so duplicates replace each other while opposites stay side by side.
  static std::string goal_key(const TimerItem &t) {
    if (t.kind != TimerKind::DEVICE && t.kind != TimerKind::MAC) return "";
    const std::string g = low(t.goal);
    if (t.kind == TimerKind::MAC) {
      if (has(g, "pause") || has(g, "stop") || has(g, "off") || has(g, "mute")) return "MAC:STOP";
      if (has(g, "play") || has(g, "resume") || has(g, "start")) return "MAC:PLAY";
      return "MAC:" + bare(g);
    }
    if (t.wish == "off" || g == "off" || has(g, "switch off") || has(g, "turn off") || g == "power off") return t.device + ":OFF";
    if (t.wish == "on" || g == "on" || has(g, "switch on") || has(g, "turn on") || g == "power on") return t.device + ":ON";
    int n = 0;
    if (sscanf(g.c_str(), "%d", &n) == 1 && n >= 16 && n <= 30 && t.device == "AC") return "AC:TEMP:" + std::to_string(n);      // "24 in one hour and 27 in three hours" are two timers
    return t.device + ":" + bare(g);
  }

  static bool is_temp_goal(const TimerItem &t, int &temp_out) {
    if (t.device != "AC") return false;
    const std::string g = low(t.goal);
    if (has(g, "off") || has(g, "on")) return false;
    char *end = nullptr;
    const long v = strtol(g.c_str(), &end, 10);
    if (end != g.c_str() && v >= 16 && v <= 30) { temp_out = (int) v; return true; }
    return false;
  }

  /// "5 min", "1 h 30 min", "45 s"
  static std::string span(uint32_t s) {
    if (s < 60) return std::to_string(s) + " s";
    const uint32_t m = (s + 5) / 60;
    if (m < 60) return std::to_string(m) + " min" + (m < 5 && s % 60 > 5 && s % 60 < 55 ? " " + std::to_string(s % 60) + " s" : "");
    return std::to_string(m / 60) + " h" + (m % 60 ? " " + std::to_string(m % 60) + " min" : "");
  }

  /// Google sometimes calls a plain timer ("set a timer for 5 minutes") a timer for a device, but names no device and nothing to do.
  /// On 30 December such a timer did not ring at its end, it paused the music. So: without a task it is a plain timer, and it rings.
  static void only_a_timer(TimerItem &t) {
    if (t.kind != TimerKind::DEVICE && t.kind != TimerKind::MAC) return;
    if (t.device == "MAC" && t.kind == TimerKind::DEVICE) t.kind = TimerKind::MAC;
    if (!t.goal.empty() || !t.wish.empty()) return;
    if (!t.device.empty() && !(t.device == "ROWLET" || t.device == "PHONE" || t.device == "TIMER" || t.device == "ALARM" || t.device == "LEXA")) return;
    t.kind = TimerKind::ALARM; t.device.clear();
  }

  /// is the task of this timer done already? 1: yes, 0: no, there is still something to do, -1: not known
  static int reached(const TimerItem &t, const Home &home, bool mac_here, bool mac_plays) {
    const std::string gk = goal_key(t);
    if (t.kind == TimerKind::MAC) return gk == "MAC:STOP" && mac_here ? !mac_plays : -1;
    if (t.kind != TimerKind::DEVICE) return -1;
    const HomeDevice *d = home.find(t.device); int want = 0;
    if (!d || d->sure < Sure::PROBABLY) return -1;
    if (gk == t.device + ":OFF") return !d->on;
    if (gk == t.device + ":ON") return d->on;
    if (is_temp_goal(t, want)) return !d->on || (d->sure == Sure::SURE && d->temp == want);      // the AC is off: a new temperature must not switch it on
    return -1;
  }

  static std::string display_name(const TimerItem &t) {
    if (!t.name.empty()) return t.name;
    if (t.kind == TimerKind::DEVICE) return t.device + " " + t.goal;
    if (t.kind == TimerKind::MAC) return t.goal.empty() ? "Music" : t.goal;
    if (t.kind == TimerKind::REMINDER) return "Reminder";
    return t.set_s && t.end_s > t.set_s ? "Timer " + span(t.end_s - t.set_s) : "Timer";
  }

  /// Add a timer. Replaces an existing timer with the exact same device+goal (opposite goals stay side by side).
  /// home: how it is in the room now. "AC off in one hour" said while the AC is off is for later: then the timer does not go just because the AC is off
  TimerChange add(TimerItem item, uint32_t now_s, const Home *home = nullptr, bool mac_here = false, bool mac_plays = false) {
    TimerChange res;
    item.device = norm_device(item.device);
    item.name = clean_field(item.name, 48);
    item.goal = clean_field(item.goal, 80);
    item.words = clean_field(item.words, 96);
    item.why = clean_field(item.why, 64);
    item.wish = low(item.wish);
    if (item.kind == TimerKind::ALARM && !item.device.empty()) {
      item.kind = item.device == "MAC" ? TimerKind::MAC : TimerKind::DEVICE;
    }
    only_a_timer(item);
    if (!item.name.empty() && !item.named) item.named = true;
    if (item.set_s == 0) item.set_s = now_s;
    item.fired = false;
    if (home) item.saw_active = reached(item, *home, mac_here, mac_plays) != 1; else if (item.kind == TimerKind::DEVICE) item.saw_active = true;

    const std::string gk = item.named ? "" : goal_key(item);
    if (!gk.empty()) {
      for (size_t i = 0; i < list.size(); i++) {
        if (!list[i].named && goal_key(list[i]) == gk) {
          res.replaced = true;
          res.replaced_id = list[i].id;
          list.erase(list.begin() + i);
          break;
        }
      }
    }
    if (list.size() >= MAX_TIMERS) {
      res.message = "there are already " + std::to_string(MAX_TIMERS) + " timers";
      return res;
    }
    item.id = next_id++;
    res.id = item.id;
    list.push_back(std::move(item));
    sort_();
    dirty = true;
    res.ok = true;
    res.message = res.replaced
        ? "replaced the earlier timer for the same goal (number " + std::to_string(res.replaced_id) + ") with number " + std::to_string(res.id)
        : "started timer number " + std::to_string(res.id);
    return res;
  }

  /// Edit one timer independently. Any optional field may be changed.
  TimerChange edit(uint32_t id, uint32_t now_s,
                   bool has_end, uint32_t new_end_s,
                   bool has_delta, int32_t delta_s,
                   bool has_name, const std::string &new_name,
                   bool has_device, const std::string &new_device,
                   bool has_goal, const std::string &new_goal,
                   bool has_why, const std::string &new_why) {
    TimerChange res;
    TimerItem *t = find_by_id_(id);
    if (!t) { res.message = "there is no timer number " + std::to_string(id); return res; }
    if (has_end) {
      if (new_end_s <= now_s) { res.message = "that time is already in the past"; return res; }
      t->end_s = new_end_s;
    }
    if (has_delta) {
      const int64_t next = (int64_t) t->end_s + delta_s;
      if (next <= (int64_t) now_s) { res.message = "that would put the timer in the past"; return res; }
      t->end_s = (uint32_t) next;
    }
    if (has_name) {
      t->name = clean_field(new_name, 48);
      t->named = !t->name.empty();
    }
    if (has_device) {
      t->device = norm_device(new_device);
      if (!t->device.empty()) t->kind = t->device == "MAC" ? TimerKind::MAC : TimerKind::DEVICE;
    }
    if (has_goal) {
      t->goal = clean_field(new_goal, 80);
      const std::string gl = low(t->goal);
      if (gl == "off") t->wish = "off";
      else if (gl == "on") t->wish = "on";
    }
    if (has_why) t->why = clean_field(new_why, 64);
    only_a_timer(*t);
    sort_();
    dirty = true;
    res.ok = true;
    res.id = id;
    res.message = "updated timer number " + std::to_string(id);
    return res;
  }

  /// Remove one timer by ID, or by matching words/kind, or all.
  /// Follows the rule: ringing one -> only one -> matches words -> one short question with names.
  TimerChange cancel(uint32_t id, const std::string &words, const std::string &kind_filter,
                     bool cancel_all, uint32_t ringing_id = 0) {
    TimerChange res;
    if (id > 0) {
      for (size_t i = 0; i < list.size(); i++) {
        if (list[i].id == id) {
          const std::string n = display_name(list[i]);
          list.erase(list.begin() + i);
          dirty = true;
          res.ok = true; res.id = id;
          res.message = "stopped timer number " + std::to_string(id) + " (" + n + ")";
          return res;
        }
      }
      res.message = "there is no timer number " + std::to_string(id);
      return res;
    }
    if (cancel_all) {
      if (list.empty()) { res.message = "there are no timers"; return res; }
      const size_t n = list.size();
      list.clear();
      dirty = true;
      res.ok = true;
      res.message = "stopped all " + std::to_string(n) + " timers";
      return res;
    }
    if (!kind_filter.empty()) {
      const TimerKind k = timer_kind_parse(kind_filter);
      int n = 0;
      for (size_t i = 0; i < list.size();) {
        if (list[i].kind == k) { list.erase(list.begin() + i); n++; } else i++;
      }
      if (!n) { res.message = "there are no " + kind_filter + " timers"; return res; }
      dirty = true;
      res.ok = true;
      res.message = "stopped " + std::to_string(n) + " " + timer_kind_name(k) + " timer" + (n > 1 ? "s" : "");
      return res;
    }
    if (ringing_id > 0) {
      return cancel(ringing_id, "", "", false, 0);
    }
    if (list.empty()) { res.message = "there are no timers"; return res; }
    if (list.size() == 1 && words.empty()) {
      return cancel(list[0].id, "", "", false, 0);
    }
    const std::string w = bare(words);
    if (!w.empty()) {
      std::vector<size_t> matches;
      for (size_t i = 0; i < list.size(); i++) {
        const auto &t = list[i];
        if (has(bare(t.name), w.c_str()) || has(bare(t.device + t.goal), w.c_str()) ||
            has(bare(t.words), w.c_str()) || has(bare(t.why), w.c_str())) {
          matches.push_back(i);
        }
      }
      if (matches.size() == 1) return cancel(list[matches[0]].id, "", "", false, 0);
      if (matches.size() > 1) {
        res.ambiguous = true;
        res.message = "which timer: " + names_of_(matches) + "?";
        return res;
      }
      res.message = "no timer matches \"" + words + "\". Running: " + all_names_();
      return res;
    }
    res.ambiguous = true;
    res.message = "which timer: " + all_names_() + "?";
    return res;
  }

  /// Power-cut recovery: timers up to 10 minutes late still fire; older ones are dropped and returned once.
  std::vector<TimerItem> on_boot(uint32_t now_s) {
    std::vector<TimerItem> missed;
    if (now_s < 1600000000) return missed;
    for (size_t i = 0; i < list.size();) {
      if (list[i].end_s >= 1600000000 && list[i].end_s <= now_s && now_s - list[i].end_s > LATE_GRACE_S) {
        missed.push_back(list[i]);
        list.erase(list.begin() + i);
        dirty = true;
      } else {
        i++;
      }
    }
    return missed;
  }

  /// Convert any timers created before SNTP synced from monotonic seconds to epoch seconds.
  void shift_to_epoch(uint32_t last_mono_s, uint32_t epoch_s) {
    if (epoch_s < 1600000000 || last_mono_s >= 1600000000 || epoch_s <= last_mono_s) return;
    const uint32_t off = epoch_s - last_mono_s;
    for (auto &t : list) {
      if (t.end_s < 1600000000) { t.end_s += off; dirty = true; }
      if (t.set_s < 1600000000) t.set_s += off;
    }
  }

  /// Pop timers that are due right now. Guarantees each timer fires at most once.
  std::vector<TimerItem> pop_due(uint32_t now_s) {
    std::vector<TimerItem> due;
    for (size_t i = 0; i < list.size();) {
      if (!list[i].fired && list[i].end_s <= now_s) {
        list[i].fired = true;
        due.push_back(list[i]);
        list.erase(list.begin() + i);
        dirty = true;
      } else {
        i++;
      }
    }
    return due;
  }

  /// Auto-remove task timers whose goal was reached earlier or no longer makes sense.
  /// Alarms and reminders are NEVER removed by this. A name does not protect a task: "the AC timer" goes too when the AC was switched off by hand.
  /// Only when there was something to do since it was set: "AC off at six" said while the AC is still off stays.
  std::vector<TimerItem> reconcile(const Home &home, bool mac_here, bool mac_plays) {
    std::vector<TimerItem> removed;
    for (size_t i = 0; i < list.size();) {
      TimerItem &t = list[i];
      const int r = reached(t, home, mac_here, mac_plays);
      if (r == 0) t.saw_active = true;
      const bool drop = r == 1 && t.saw_active;
      if (drop) {
        removed.push_back(t);
        list.erase(list.begin() + i);
        dirty = true;
      } else {
        i++;
      }
    }
    return removed;
  }

  /// Human summary for RIGHT NOW (never bound to the 1-hour rule).
  std::string summary(uint32_t now_s) const {
    if (list.empty()) return "running now: none";
    std::string s = "running now: ";
    for (size_t i = 0; i < list.size(); i++) {
      const auto &t = list[i];
      const int64_t left = (int64_t) t.end_s - (int64_t) now_s;
      if (i) s += "; ";
      s += "number " + std::to_string(t.id) + " [" + timer_kind_name(t.kind) + "] " + display_name(t);
      if (left <= 0) s += ": due now";
      else if (left >= 3600) s += ": " + std::to_string(left / 3600) + " h " + std::to_string((left % 3600) / 60) + " min left";
      else if (left >= 60) s += ": " + std::to_string(left / 60) + " min " + std::to_string(left % 60) + " s left";
      else s += ": " + std::to_string(left) + " s left";
      if (!t.why.empty()) s += " (why: " + t.why + ")";
      if (!t.words.empty()) s += " (set with: \"" + t.words + "\")";
    }
    return s;
  }

  /// Compact tab-separated persistence for NVS flash.
  std::string pack() const {
    std::string o = std::to_string(next_id) + "\n";
    for (const auto &t : list) {
      o += std::to_string(t.id) + "\t" +
           std::to_string((int) t.kind) + "\t" +
           std::to_string((t.named ? 1 : 0) + (t.saw_active ? 2 : 0)) + "\t" +
           std::to_string(t.end_s) + "\t" +
           std::to_string(t.set_s) + "\t" +
           (t.count ? "1" : "0") + "\t" +
           clean_field(t.name, 48) + "\t" +
           clean_field(t.device, 16) + "\t" +
           clean_field(t.goal, 80) + "\t" +
           clean_field(t.wish, 8) + "\t" +
           clean_field(t.words, 96) + "\t" +
           clean_field(t.why, 64) + "\n";
    }
    return o;
  }

  void unpack(const std::string &s) {
    list.clear();
    dirty = false;
    size_t i = 0;
    const size_t first_nl = s.find('\n');
    if (first_nl == std::string::npos) return;
    next_id = std::max<uint32_t>(1, (uint32_t) strtoul(s.substr(0, first_nl).c_str(), nullptr, 10));
    i = first_nl + 1;
    while (i < s.size() && list.size() < MAX_TIMERS) {
      size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
      std::string p[12]; int k = 0;
      for (size_t j = i; j < e; j++) {
        if (s[j] == '\t') { if (++k >= 12) break; } else p[k] += s[j];
      }
      i = e + 1;
      if (k == 11) {
        TimerItem t;
        t.id = (uint32_t) strtoul(p[0].c_str(), nullptr, 10);
        t.kind = (TimerKind) std::min(3, std::max(0, atoi(p[1].c_str())));
        t.named = atoi(p[2].c_str()) & 1; t.saw_active = atoi(p[2].c_str()) & 2;
        t.end_s = (uint32_t) strtoul(p[3].c_str(), nullptr, 10);
        t.set_s = (uint32_t) strtoul(p[4].c_str(), nullptr, 10);
        t.count = p[5] == "1";
        t.name = p[6];
        t.device = p[7];
        t.goal = p[8];
        t.wish = p[9];
        t.words = p[10];
        t.why = p[11];
        only_a_timer(t);
        if (t.id >= next_id) next_id = t.id + 1;
        list.push_back(std::move(t));
      }
    }
    sort_();
  }

 private:
  TimerItem *find_by_id_(uint32_t id) {
    for (auto &t : list) if (t.id == id) return &t;
    return nullptr;
  }
  void sort_() {
    std::sort(list.begin(), list.end(), [](const TimerItem &a, const TimerItem &b) {
      if (a.end_s != b.end_s) return a.end_s < b.end_s;
      return a.id < b.id;
    });
  }
  std::string all_names_() const {
    std::string o;
    for (size_t i = 0; i < list.size(); i++) o += (i ? ", " : "") + display_name(list[i]);
    return o;
  }
  std::string names_of_(const std::vector<size_t> &idx) const {
    std::string o;
    for (size_t i = 0; i < idx.size(); i++) o += (i ? ", " : "") + display_name(list[idx[i]]);
    return o;
  }
};

}  // namespace rowlet
