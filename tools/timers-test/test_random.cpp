// 100,000 random days stress test for home.h and timers.h invariants.
#include "../../firmware/components/rowlet/timers.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <unordered_set>

using namespace rowlet;

int main() {
  std::mt19937 rng(42);
  const int DAYS = 100000;
  uint64_t total_events = 0, total_fired = 0, total_reconciled = 0, total_writes = 0;

  for (int day = 0; day < DAYS; day++) {
    uint32_t t = 1767000000u + (uint32_t) (day % 365) * 86400u;
    Home h;
    Timers tm;
    bool mac_here = true, mac_plays = false;
    bool real_theatre_on = false;   // ground truth for verifying no wrong toggle when SURE
    std::unordered_set<uint32_t> fired_ids;
    std::unordered_set<uint32_t> protected_ids; // alarms, reminders, named timers

    // 12 random events across each day
    for (int step = 0; step < 12; step++) {
      total_events++;
      t += (rng() % 7200) + 1;
      const int ev = rng() % 11;

      if (ev == 0) {
        // Add alarm / reminder (protected)
        TimerItem it;
        it.kind = (rng() % 2) ? TimerKind::ALARM : TimerKind::REMINDER;
        it.name = "A" + std::to_string(step);
        it.end_s = t + 60 + (rng() % 20000);
        auto r = tm.add(it, t);
        if (r.ok) protected_ids.insert(r.id);
      } else if (ev == 1) {
        // Add unnamed device timer
        TimerItem it;
        it.kind = TimerKind::DEVICE;
        it.device = (rng() % 3 == 0) ? "THEATRE" : "AC";
        const int g = rng() % 3;
        it.goal = (it.device == "AC" && g == 2) ? std::to_string(16 + (rng() % 15)) : (g == 0 ? "off" : "on");
        it.end_s = t + 60 + (rng() % 20000);
        tm.add(it, t);
      } else if (ev == 2) {
        // Add named device timer (protected!)
        TimerItem it;
        it.kind = TimerKind::DEVICE;
        it.device = "AC";
        it.goal = "off";
        it.name = "Nap" + std::to_string(step);
        it.named = true;
        it.end_s = t + 60 + (rng() % 20000);
        auto r = tm.add(it, t);
        if (r.ok) protected_ids.insert(r.id);
      } else if (ev == 3) {
        // Add Mac stop/play timer
        TimerItem it;
        it.kind = TimerKind::MAC;
        it.device = "MAC";
        it.goal = (rng() % 2) ? "pause the music" : "play some music";
        it.saw_active = mac_here && mac_plays;
        it.end_s = t + 60 + (rng() % 10000);
        tm.add(it, t);
      } else if (ev == 4) {
        // LG AC remote IR (SURE)
        const bool on = rng() % 2;
        const int temp = 16 + (rng() % 15);
        h.remote_ac_ir(on, temp, 0, 5, t);
      } else if (ev == 5) {
        // AC unknown beep -> NOT_SURE
        h.ac_unknown_beep(t);
      } else if (ev == 6) {
        // Mac Bluetooth connected/lost
        if (rng() % 2) {
          real_theatre_on = true;
          h.mac_bt_connected(t);
        } else {
          real_theatre_on = false;
          h.mac_bt_lost(t);
        }
      } else if (ev == 7) {
        // Attempt guarded THEATRE power toggle -> invariant: NEVER toggle wrong when SURE!
        const bool want_on = rng() % 2;
        bool already = false;
        const bool sure_before = h.device("THEATRE").sure == Sure::SURE;
        const bool can = h.can_toggle("THEATRE", want_on, already);
        if (sure_before && can) {
          // Ground truth must differ from want_on, otherwise we toggled into wrong state!
          if (real_theatre_on == want_on) {
            fprintf(stderr, "INVARIANT BROKEN: THEATRE toggled into wrong state when SURE (day %d)\n", day);
            return 1;
          }
          real_theatre_on = !real_theatre_on;
          h.own_toggle_sent("THEATRE", want_on, t);
        }
        if (h.device("THEATRE").sure <= Sure::NOT_SURE && can) {
          fprintf(stderr, "INVARIANT BROKEN: THEATRE toggled when UNKNOWN/NOT_SURE (day %d)\n", day);
          return 1;
        }
      } else if (ev == 8) {
        // Music toggled
        mac_plays = !mac_plays;
      } else if (ev == 9) {
        // Edit random timer
        if (!tm.list.empty()) {
          const auto &pick = tm.list[rng() % tm.list.size()];
          tm.edit(pick.id, t, false, 0, true, (int32_t) (rng() % 600), false, "", false, "", false, "", false, "");
        }
      } else {
        // Cancel random timer
        if (!tm.list.empty()) {
          const uint32_t id = tm.list[rng() % tm.list.size()].id;
          tm.cancel(id, "", "", false);
          protected_ids.erase(id);
        }
      }

      // Invariant: reconcile never removes alarms/reminders/named timers
      auto rem = tm.reconcile(h, mac_here, mac_plays);
      total_reconciled += rem.size();
      for (const auto &r : rem) {
        if (r.kind == TimerKind::ALARM || r.kind == TimerKind::REMINDER || r.named || protected_ids.count(r.id)) {
          fprintf(stderr, "INVARIANT BROKEN: protected timer removed by reconcile (day %d, id %u)\n", day, r.id);
          return 1;
        }
      }

      // Invariant: no unnamed device timer stays when its goal is already reached (SURE/PROBABLY)
      for (const auto &it : tm.list) {
        if (it.named || it.kind != TimerKind::DEVICE) continue;
        const HomeDevice *d = h.find(it.device);
        if (!d || d->sure < Sure::PROBABLY) continue;
        const std::string gk = Timers::goal_key(it);
        int wt = 0;
        if ((gk == it.device + ":OFF" && !d->on) ||
            (gk == it.device + ":ON" && d->on) ||
            (Timers::is_temp_goal(it, wt) && (!d->on || (d->sure == Sure::SURE && d->temp == wt)))) {
          fprintf(stderr, "INVARIANT BROKEN: stale device timer remained (day %d, %s %s)\n", day, it.device.c_str(), it.goal.c_str());
          return 1;
        }
      }

      // Invariant: no timer fires twice
      auto due = tm.pop_due(t);
      for (const auto &d : due) {
        if (!fired_ids.insert(d.id).second) {
          fprintf(stderr, "INVARIANT BROKEN: timer %u fired twice (day %d)\n", d.id, day);
          return 1;
        }
        protected_ids.erase(d.id);
        total_fired++;
      }

      // Invariant: flash dirty cleared after save; no-op reconcile/pop_due must NOT re-dirty!
      if (tm.dirty) { total_writes++; tm.dirty = false; }
      tm.reconcile(h, mac_here, mac_plays);
      tm.pop_due(t);
      if (tm.dirty) {
        fprintf(stderr, "INVARIANT BROKEN: unnecessary flash write on no-op tick (day %d)\n", day);
        return 1;
      }
    }
  }

  printf("RANDOM TEST: %d days, %llu events, %llu fired, %llu reconciled, %llu flash writes — ALL INVARIANTS HELD\n",
         DAYS, (unsigned long long) total_events, (unsigned long long) total_fired,
         (unsigned long long) total_reconciled, (unsigned long long) total_writes);
  return 0;
}
