// Automated test of all 64 real-life situations in SITUATIONS.md.
#include "../../firmware/components/rowlet/timers.h"
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace rowlet;

static int passed = 0;
static void ok(int num, bool cond, const char *why) {
  if (!cond) { fprintf(stderr, "SITUATION #%d FAILED: %s\n", num, why); std::exit(1); }
  passed++;
}

int main() {
  const uint32_t T = 1767000000;
  Home h;
  Timers tm;
  bool already = false;

  // 1-8: Alarms, reminders, edit, rename, cancel, ringing stop, list
  {
    TimerItem w; w.kind = TimerKind::ALARM; w.name = "Wake up"; w.end_s = T + 1800; w.words = "wake me at 07:30"; w.why = "work";
    ok(1, tm.add(w, T).ok && tm.list.size() == 1, "alarm added");
    TimerItem c; c.kind = TimerKind::REMINDER; c.name = "Coffee"; c.end_s = T + 600;
    auto rc = tm.add(c, T);
    ok(2, rc.ok && tm.list.size() == 2, "reminder added");
    TimerItem e; e.kind = TimerKind::ALARM; e.name = "Eggs"; e.end_s = T + 240;
    auto re = tm.add(e, T);
    ok(3, re.ok && tm.list.size() == 3, "3 independent timers");
    ok(4, tm.edit(re.id, T, false, 0, false, 0, true, "Boiled eggs", false, "", false, "", false, "").ok, "rename eggs");
    ok(5, tm.edit(re.id, T, false, 0, true, 120, false, "", false, "", false, "", false, "").ok, "add 2 min to boiled eggs");
    ok(6, tm.cancel(0, "Coffee", "", false).ok && tm.list.size() == 2, "cancel coffee only");
    ok(7, tm.cancel(0, "", "", false, re.id).ok && tm.list.size() == 1, "stop ringing timer first");
    const std::string sum = tm.summary(T);
    ok(8, sum.find("Wake up") != std::string::npos && sum.find("work") != std::string::npos && sum.find("wake me at 07:30") != std::string::npos, "list includes context");
  }

  // 9-17: AC IR, replace duplicates, opposite goals, reconcile
  {
    h.own_ac_ir(true, 24, 0, 5, true, true, T);
    ok(9, h.device("AC").on && h.device("AC").sure == Sure::SURE && h.device("AC").source == Source::OWN_IR_BEEP, "AC on 24 SURE");
    TimerItem off1; off1.kind = TimerKind::DEVICE; off1.device = "AC"; off1.goal = "off"; off1.end_s = T + 3600;
    auto r1 = tm.add(off1, T);
    ok(10, r1.ok, "add AC off 1h");
    TimerItem off2 = off1; off2.end_s = T + 1800;
    auto r2 = tm.add(off2, T);
    ok(11, r2.ok && r2.replaced && r2.replaced_id == r1.id, "duplicate AC off replaced");
    TimerItem on1; on1.kind = TimerKind::DEVICE; on1.device = "AC"; on1.goal = "on"; on1.end_s = T + 25200;
    ok(12, tm.add(on1, T).ok && !tm.list.empty(), "opposite AC on coexists");
    h.remote_ac_ir(false, 24, 0, 5, T + 60);
    auto rem = tm.reconcile(h, false, false);
    ok(13, rem.size() == 1 && rem[0].goal == "off", "remote AC off removes AC off, keeps AC on");
    h.own_ac_ir(true, 25, 0, 5, true, true, T + 120);
    ok(14, h.device("AC").on && h.device("AC").temp == 25, "AC on 25 SURE");
    TimerItem t26; t26.kind = TimerKind::DEVICE; t26.device = "AC"; t26.goal = "26"; t26.end_s = T + 3600;
    ok(15, tm.add(t26, T + 120).ok, "add AC 26");
    h.remote_ac_ir(false, 25, 0, 5, T + 180);
    ok(16, tm.reconcile(h, false, false).size() == 1, "AC off removes AC 26 timer");
    h.remote_ac_ir(true, 24, 0, 5, T + 240);
    tm.add(t26, T + 240);
    h.remote_ac_ir(true, 26, 0, 5, T + 300);
    auto r17 = tm.reconcile(h, false, false);
    bool removed_26 = false;
    for (auto &x : r17) if (x.goal == "26") removed_26 = true;
    ok(17, removed_26, "reaching temp 26 removes AC 26 timer");
  }

  // 18-25: Phone commands, a name does not protect a task, an alarm never goes, Hindi/English
  {
    TimerItem tea; tea.kind = TimerKind::ALARM; tea.name = "Tea"; tea.end_s = T + 1800;
    auto rt = tm.add(tea, T);
    ok(18, rt.ok, "old phone add");
    TimerItem pac; pac.kind = TimerKind::DEVICE; pac.device = "AC"; pac.goal = "off"; pac.end_s = T + 3600;
    ok(19, tm.add(pac, T).ok, "new phone add device");
    ok(20, tm.edit(rt.id, T, false, 0, true, 300, true, "Green tea", false, "", false, "", false, "").ok, "phone edit");
    h.person_says("AC", false, T + 400);
    ok(21, tm.reconcile(h, false, false).size() == 1, "phone AC off removes unnamed AC off");
    TimerItem nap; nap.kind = TimerKind::DEVICE; nap.device = "AC"; nap.goal = "off"; nap.name = "Nap"; nap.named = true; nap.end_s = T + 4000;
    tm.add(nap, T + 400);
    ok(22, tm.reconcile(h, false, false).size() == 1, "a name does not protect a task that is done");
    TimerItem med; med.kind = TimerKind::ALARM; med.name = "Medicine"; med.end_s = T + 5000;
    tm.add(med, T + 400);
    ok(23, tm.reconcile(h, false, false).empty(), "alarm never auto-removed");
    TimerItem hi; hi.kind = TimerKind::DEVICE; hi.device = "AC"; hi.goal = "off"; hi.words = "AC band kar do 1 ghante mein"; hi.end_s = T + 3600;
    ok(24, tm.add(hi, T + 400).ok, "Hindi/English AC off timer");
    h.own_ac_ir(false, 24, 0, 5, true, true, T + 410);
    ok(25, tm.reconcile(h, false, false).size() == 1, "immediate AC off removes unnamed timer");
  }

  // 26-30: Unknown beep, NOT_SURE guard, absolute LG resend, self-correction
  {
    h.own_ac_ir(true, 24, 0, 5, true, true, T + 500);
    h.ac_unknown_beep(T + 510);
    ok(26, h.device("AC").sure == Sure::NOT_SURE && h.device("AC").source == Source::AC_BEEP_UNKNOWN, "unknown beep -> NOT_SURE");
    TimerItem o; o.kind = TimerKind::DEVICE; o.device = "AC"; o.goal = "off"; o.end_s = T + 3600;
    tm.add(o, T + 510);
    ok(27, tm.reconcile(h, false, false).empty(), "NOT_SURE keeps AC off timer");
    ok(28, h.describe("AC", T + 520).find("not sure") != std::string::npos, "says not sure honestly");
    h.own_ac_ir(false, 24, 0, 5, true, true, T + 530);
    ok(29, !h.device("AC").on && h.device("AC").sure == Sure::SURE, "absolute AC off sent safely");
    tm.reconcile(h, false, false);
    h.own_ac_ir(true, 24, 0, 5, true, true, T + 540);
    ok(30, h.device("AC").temp == 24, "final value 24 used");
  }

  // 31-34: >=20 timers, delete by kind, ambiguous stop, single stop
  {
    tm.cancel(0, "", "", true);
    for (int i = 0; i < 22; i++) {
      TimerItem a; a.kind = TimerKind::ALARM; a.name = "A" + std::to_string(i); a.end_s = T + 100 + i * 60;
      tm.add(a, T);
    }
    TimerItem d; d.kind = TimerKind::DEVICE; d.device = "AC"; d.goal = "off"; d.end_s = T + 5000;
    tm.add(d, T);
    ok(31, tm.list.size() == 23, "22 alarms + 1 device");
    ok(32, tm.cancel(0, "", "alarm", false).ok && tm.list.size() == 1, "delete all alarms keeps device");
    TimerItem x; x.kind = TimerKind::ALARM; x.name = "Extra"; x.end_s = T + 6000;
    tm.add(x, T);
    auto amb = tm.cancel(0, "", "", false, 0);
    ok(33, amb.ambiguous && amb.message.find("Extra") != std::string::npos, "asks short question with names");
    tm.cancel(x.id ? x.id : tm.list.back().id, "", "", false);
    ok(34, tm.cancel(0, "", "", false, 0).ok && tm.list.empty(), "stops only timer");
  }

  // 35-45: boAt toggle safety & Mac Bluetooth
  {
    Home h2;
    ok(35, !h2.can_toggle("THEATRE", true, already) && !already, "refuse blind toggle from UNKNOWN");
    h2.person_says("THEATRE", false, T);
    ok(36, h2.can_toggle("THEATRE", true, already) && !already, "person says off -> safe to toggle on");
    h2.own_toggle_sent("THEATRE", true, T + 5);
    ok(37, h2.device("THEATRE").on && h2.device("THEATRE").sure == Sure::PROBABLY, "own toggle -> PROBABLY ON");
    h2.mac_bt_connected(T + 10);
    ok(38, h2.device("THEATRE").on && h2.device("THEATRE").sure == Sure::SURE && h2.device("THEATRE").source == Source::MAC_BT, "Mac BT -> SURE ON");
    ok(39, !h2.can_toggle("THEATRE", true, already) && already, "already ON -> no toggle");
    TimerItem toff; toff.kind = TimerKind::DEVICE; toff.device = "THEATRE"; toff.goal = "off"; toff.end_s = T + 3600;
    ok(40, tm.add(toff, T + 10).ok, "add THEATRE off");
    h2.remote_toggle("THEATRE", T + 20);
    ok(41, !h2.device("THEATRE").on && tm.reconcile(h2, false, false).size() == 1, "remote toggle off removes THEATRE off");
    h2.mac_bt_lost(T + 30);
    ok(42, !h2.device("THEATRE").on && h2.device("THEATRE").sure == Sure::PROBABLY, "Mac BT lost -> PROBABLY OFF");
    h2.mac_bt_connected(T + 40);
    ok(43, h2.device("THEATRE").on && h2.device("THEATRE").sure == Sure::SURE, "Mac sleep does not call mac_bt_lost");
    Home h3;
    h3.remote_toggle("THEATRE", T + 50);
    ok(44, h3.device("THEATRE").sure == Sure::NOT_SURE, "remote toggle from UNKNOWN -> NOT_SURE");
    ok(45, !h3.can_toggle("THEATRE", false, already) && !already, "refuse blind toggle off when NOT_SURE");
  }

  // 46-49: Mac timers
  {
    tm.cancel(0, "", "", true);
    TimerItem ms; ms.kind = TimerKind::MAC; ms.device = "MAC"; ms.goal = "pause the music"; ms.end_s = T + 1200; ms.saw_active = true;
    ok(46, tm.add(ms, T).ok, "add MAC stop with saw_active");
    ok(47, tm.reconcile(h, true, false).size() == 1, "manual pause removes MAC stop");
    TimerItem ms2; ms2.kind = TimerKind::MAC; ms2.device = "MAC"; ms2.goal = "pause the music"; ms2.end_s = T + 1800; ms2.saw_active = false;
    tm.add(ms2, T);
    ok(48, tm.reconcile(h, true, false).empty(), "paused at creation not immediately dropped");
    TimerItem mp; mp.kind = TimerKind::MAC; mp.device = "MAC"; mp.goal = "play some music"; mp.end_s = T + 7200;
    ok(49, tm.add(mp, T).ok && tm.list.size() == 2, "play and pause coexist");
  }

  // 50-52: Sound learner (quiet vs loud fan vs SURE)
  {
    SoundLearner sl;
    int8_t on_q[16], off_q[16], on_f[16], off_f[16];
    for (int b = 0; b < 16; b++) { off_q[b] = -70; on_q[b] = (b >= 5 && b <= 10) ? -54 : -68; off_f[b] = -40; on_f[b] = -39; }
    for (int i = 0; i < 8; i++) {
      int8_t a[16], c[16], e[16], f[16];
      for (int b = 0; b < 16; b++) { a[b] = on_q[b] + (i % 3 - 1); c[b] = off_q[b] + (i % 3 - 1); e[b] = on_f[b] + (i % 3 - 1); f[b] = off_f[b] + (i % 3 - 1); }
      sl.add(T + i * 300, a, true, true, false); sl.add(T + i * 300 + 60, c, true, false, false);
      sl.add(T + i * 300 + 120, e, true, true, true); sl.add(T + i * 300 + 180, f, true, false, true);
    }
    h.ac_unknown_beep(T + 5000);
    ok(50, h.apply_room_sound(sl, on_q, false, T + 5000, false) && h.device("AC").sure == Sure::PROBABLY && h.device("AC").on, "quiet sound promotes NOT_SURE -> PROBABLY");
    h.ac_unknown_beep(T + 5100);
    ok(51, !h.apply_room_sound(sl, on_f, true, T + 5100, false) && h.device("AC").sure == Sure::NOT_SURE, "loud fan refuses honestly");
    h.remote_ac_ir(false, 24, 0, 5, T + 5200);
    ok(52, !h.apply_room_sound(sl, on_q, false, T + 5200, false) && !h.device("AC").on, "never overrides SURE");
  }

  // 53-64: >1h context, edit, beep rules, power cut, restart, ambiguous half sentence, good night, no double fire, clear all
  {
    tm.cancel(0, "", "", true);
    TimerItem long_t; long_t.kind = TimerKind::ALARM; long_t.name = "Flight"; long_t.end_s = T + 10800; long_t.words = "remind me in 3 hours"; long_t.why = "airport";
    auto rl = tm.add(long_t, T);
    ok(53, tm.summary(T + 5400).find("Flight") != std::string::npos && tm.summary(T + 5400).find("airport") != std::string::npos, "survives >1h with context");
    ok(54, tm.edit(rl.id, T + 5400, true, T + 6600, false, 0, false, "", false, "", false, "", false, "").ok, "edit time");
    ok(55, tm.edit(rl.id, T + 5400, false, 0, false, 0, true, "Laundry", false, "", false, "", false, "").ok, "edit goal/name");

    h.own_ac_ir(false, 24, 0, 5, false, true, T + 6000);
    ok(56, h.device("AC").sure == Sure::NOT_SURE, "missing beep -> NOT_SURE");
    h.own_ac_ir(false, 24, 0, 5, false, false, T + 6010);
    ok(57, h.device("AC").sure == Sure::PROBABLY, "no beep history -> PROBABLY");

    TimerItem p1; p1.kind = TimerKind::ALARM; p1.name = "ShortOut"; p1.end_s = T + 1000;
    TimerItem p2; p2.kind = TimerKind::ALARM; p2.name = "LongOut"; p2.end_s = T + 100;
    tm.add(p1, T); tm.add(p2, T);
    Timers boot; boot.unpack(tm.pack());
    auto missed = boot.on_boot(T + 1300);
    ok(58, boot.pop_due(T + 1300).size() == 1, "<=10m late still fires");
    ok(59, missed.size() == 1 && missed[0].name == "LongOut", ">10m late dropped once");

    h.remote_ac_ir(true, 24, 0, 5, T + 1400);
    Home hboot; hboot.unpack(h.pack());
    ok(60, hboot.device("AC").sure == Sure::PROBABLY && hboot.device("AC").on, "restart caps SURE to PROBABLY");

    Timers amb_t;
    TimerItem z1; z1.kind = TimerKind::ALARM; z1.name = "Tea"; z1.end_s = T + 100;
    TimerItem z2; z2.kind = TimerKind::ALARM; z2.name = "Milk"; z2.end_s = T + 200;
    amb_t.add(z1, T); amb_t.add(z2, T);
    auto ar = amb_t.cancel(0, "", "", false, 0);
    ok(61, ar.ambiguous && ar.message.find("Tea") != std::string::npos && ar.message.find("Milk") != std::string::npos, "half sentence asks with names");

    Timers gn;
    TimerItem ga; ga.kind = TimerKind::DEVICE; ga.device = "AC"; ga.goal = "off"; ga.end_s = T + 2700;
    TimerItem gb; gb.kind = TimerKind::ALARM; gb.name = "Wake"; gb.end_s = T + 25200;
    gn.add(ga, T); gn.add(gb, T);
    ok(62, gn.list.size() == 2, "good night AC off + wake alarm");

    auto d1 = gn.pop_due(T + 2700);
    auto d2 = gn.pop_due(T + 2700);
    ok(63, d1.size() == 1 && d2.empty(), "never fires twice");

    gn.dirty = false;
    ok(64, gn.cancel(0, "", "", true).ok && gn.list.empty() && gn.dirty, "clear all sets dirty once");
  }

  printf("SITUATIONS: %d/64 PASSED\n", passed);
  return 0;
}
