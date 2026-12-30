// Standalone unit tests for timers.h (capacity, persistence, power cut, replace, reconcile, stop rules).
#include "../../firmware/components/rowlet/timers.h"
#include <cstdio>
#include <cstdlib>

using namespace rowlet;

static void check(bool ok, const char *msg) {
  if (!ok) { fprintf(stderr, "FAIL: %s\n", msg); std::exit(1); }
}

int main() {
  uint32_t t = 1767000000;
  Home h;
  Timers tm;

  // At least 20 timers independently
  for (int i = 0; i < 25; i++) {
    TimerItem it;
    it.kind = TimerKind::ALARM;
    it.name = "Alarm " + std::to_string(i + 1);
    it.end_s = t + 60 * (i + 1);
    it.words = "set alarm " + std::to_string(i + 1);
    auto r = tm.add(it, t);
    check(r.ok, "add alarm up to 25");
  }
  check(tm.list.size() == 25, "25 timers active");

  // Edit independently
  auto e = tm.edit(3, t, false, 0, true, 300, true, "Tea", false, "", false, "", true, "green tea");
  check(e.ok, "edit timer 3");
  bool found = false;
  for (auto &x : tm.list) if (x.id == 3) { found = x.name == "Tea" && x.why == "green tea" && x.end_s == t + 480; }
  check(found, "timer 3 edited without touching others");

  // Delete one, delete by kind, delete all
  check(tm.cancel(1, "", "", false).ok, "cancel id 1");
  check(tm.list.size() == 24, "24 left");
  check(tm.cancel(0, "Tea", "", false).ok, "cancel by name Tea");
  check(tm.cancel(0, "", "alarm", false).ok, "cancel all alarms");
  check(tm.list.empty(), "all cleared");

  // Replace same device+goal; opposite goals stand side by side
  h.remote_ac_ir(true, 24, 0, 5, t);
  TimerItem ac_off1; ac_off1.kind = TimerKind::DEVICE; ac_off1.device = "AC"; ac_off1.goal = "off"; ac_off1.wish = "off"; ac_off1.end_s = t + 3600; ac_off1.words = "AC off in 1 hour";
  auto a1 = tm.add(ac_off1, t);
  check(a1.ok && !a1.replaced, "add AC off 1h");
  TimerItem ac_off2 = ac_off1; ac_off2.end_s = t + 1800; ac_off2.words = "AC off in 30 min";
  auto a2 = tm.add(ac_off2, t);
  check(a2.ok && a2.replaced && a2.replaced_id == a1.id, "AC off replaces old AC off");
  TimerItem ac_on; ac_on.kind = TimerKind::DEVICE; ac_on.device = "AC"; ac_on.goal = "on"; ac_on.wish = "on"; ac_on.end_s = t + 7200; ac_on.words = "AC on at 6";
  auto a3 = tm.add(ac_on, t);
  check(a3.ok && !a3.replaced, "opposite goal AC on stands side by side");
  check(tm.list.size() == 2, "both AC off and AC on coexist");

  // An alarm is NEVER removed by reconcile. A task goes when it is done already, also if it has a name
  TimerItem named_ac; named_ac.kind = TimerKind::DEVICE; named_ac.device = "AC"; named_ac.goal = "off"; named_ac.name = "Nap"; named_ac.named = true; named_ac.end_s = t + 2400;
  tm.add(named_ac, t);
  TimerItem alarm; alarm.kind = TimerKind::ALARM; alarm.name = "Milk"; alarm.end_s = t + 600;
  auto al = tm.add(alarm, t);
  TimerItem ac_temp; ac_temp.kind = TimerKind::DEVICE; ac_temp.device = "AC"; ac_temp.goal = "26"; ac_temp.end_s = t + 3000;
  tm.add(ac_temp, t);

  // Stop ambiguity question when >1 and no match
  auto amb = tm.cancel(0, "", "", false, 0);
  check(!amb.ok && amb.ambiguous && amb.message.find("Milk") != std::string::npos, "ambiguous stop asks with names");
  // Ringing timer wins over everything
  auto ring = tm.cancel(0, "", "", false, al.id);
  check(ring.ok && ring.id == al.id, "ringing timer stopped first");

  // Goal reached earlier: AC turned off via remote -> AC off, the named one ("Nap") and AC to 26 go; AC on stays
  h.remote_ac_ir(false, 24, 0, 5, t + 100);
  auto rem = tm.reconcile(h, false, false);
  check(rem.size() == 3, "AC off, Nap and AC 26 removed when AC turns off");
  bool has_nap = false, has_ac_on = false;
  for (auto &x : tm.list) { if (x.name == "Nap") has_nap = true; if (x.goal == "on") has_ac_on = true; }
  check(!has_nap && has_ac_on, "a name does not protect a task, AC on timer preserved");

  // AC off timer NOT removed when state is NOT_SURE
  TimerItem ac_off3; ac_off3.kind = TimerKind::DEVICE; ac_off3.device = "AC"; ac_off3.goal = "off"; ac_off3.end_s = t + 5000;
  tm.add(ac_off3, t);
  h.ac_unknown_beep(t + 150);
  check(tm.reconcile(h, false, false).empty(), "NOT_SURE must not remove AC off timer");

  // Power cut recovery: <=10m late still fires, >10m late dropped & reported once
  TimerItem late_ok; late_ok.kind = TimerKind::ALARM; late_ok.name = "Pills"; late_ok.end_s = t + 400;
  TimerItem late_drop; late_drop.kind = TimerKind::ALARM; late_drop.name = "Tea"; late_drop.end_s = t + 50;
  tm.add(late_ok, t);
  tm.add(late_drop, t);
  const std::string blob = tm.pack();
  Timers tm2;
  tm2.unpack(blob);
  uint32_t boot_t = t + 900;  // Pills is 500s late (<=600), Tea is 850s late (>600)
  auto missed = tm2.on_boot(boot_t);
  check(missed.size() == 1 && missed[0].name == "Tea", "Tea dropped (>10m late)");
  auto due = tm2.pop_due(boot_t);
  check(due.size() == 1 && due[0].name == "Pills", "Pills still fires (<=10m late)");
  check(tm2.pop_due(boot_t + 1).empty(), "never fires twice");

  // 30 December: "set a timer for 1 minute" came as a timer for a device without a device. It paused the music instead of ringing
  {
    Timers a; Home r; TimerItem p; p.kind = TimerKind::DEVICE; p.set_s = t; p.end_s = t + 60;
    a.add(p, t); p.kind = TimerKind::MAC; p.end_s = t + 300; a.add(p, t); p.kind = TimerKind::DEVICE; p.device = "ROWLET"; p.end_s = t + 90; a.add(p, t);
    check(a.list.size() == 3, "three plain timers stand side by side");
    for (auto &x : a.list) check(x.kind == TimerKind::ALARM && x.device.empty(), "without a task it is only a timer, and it rings");
    check(Timers::display_name(a.list[0]) == "Timer 1 min" && Timers::span(5400) == "1 h 30 min" && Timers::span(45) == "45 s", "the name says how long it was");
    Timers b; b.unpack("4\n1\t2\t0\t" + std::to_string(t + 60) + "\t" + std::to_string(t) + "\t0\t\t\t\t\t\t\n");
    check(b.list.size() == 1 && b.list[0].kind == TimerKind::ALARM, "one that an older program has saved wrongly rings too");
  }
  // "AC off at six", said while the AC is off, is for later: it stays until the AC was on and went off again
  {
    Timers a; Home r; r.remote_ac_ir(false, 24, 0, 5, t); TimerItem p; p.kind = TimerKind::DEVICE; p.device = "AC"; p.goal = "off"; p.end_s = t + 9000;
    a.add(p, t, &r); check(a.reconcile(r, false, false).empty() && a.list.size() == 1, "said for later: it stays while the AC is off");
    r.remote_ac_ir(true, 24, 0, 5, t + 60); check(a.reconcile(r, false, false).empty(), "the AC is on: there is something to do");
    Timers c; c.unpack(a.pack()); r.remote_ac_ir(false, 24, 0, 5, t + 120);
    check(c.reconcile(r, false, false).size() == 1 && c.list.empty(), "now somebody has done it, also after a restart");
  }
  // two temperatures are two timers
  {
    Timers a; Home r; TimerItem p; p.kind = TimerKind::DEVICE; p.device = "AC"; p.goal = "24"; p.end_s = t + 3600; a.add(p, t); p.goal = "27"; p.end_s = t + 7200; a.add(p, t); check(a.list.size() == 2, "24 in one hour and 27 in two hours");
    p.goal = "27"; p.end_s = t + 9000; check(a.add(p, t).replaced && a.list.size() == 2, "the same temperature again replaces the older one");
  }

  printf("timers.h tests: ALL PASSED\n");
  return 0;
}
