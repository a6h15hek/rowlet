// Standalone unit tests for home.h (all 6 sources, toggle safety, sound learner, persistence).
#include "../../firmware/components/rowlet/home.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace rowlet;

static void check(bool ok, const char *msg) {
  if (!ok) { fprintf(stderr, "FAIL: %s\n", msg); std::exit(1); }
}

int main() {
  uint32_t t = 1767000000;
  Home h;

  // Initial state: unknown
  check(h.device("AC").sure == Sure::UNKNOWN, "AC starts unknown");
  check(h.device("THEATRE").sure == Sure::UNKNOWN, "THEATRE starts unknown");
  bool already = false;
  check(!h.can_toggle("THEATRE", true, already) && !already, "never toggle THEATRE when unknown");
  check(!h.can_toggle("THEATRE", false, already) && !already, "never toggle THEATRE off when unknown");

  // Source 1: Own AC IR with and without beep
  h.own_ac_ir(true, 24, 0, 5, true, true, t);
  check(h.device("AC").on && h.device("AC").sure == Sure::SURE && h.device("AC").source == Source::OWN_IR_BEEP, "AC beep -> SURE");
  check(h.device("AC").since == t, "AC since set");
  h.own_ac_ir(true, 22, 0, 5, true, true, t + 300);
  check(h.device("AC").since == t && h.device("AC").temp == 22, "same ON keeps since");
  h.own_ac_ir(false, 22, 0, 5, false, true, t + 600);
  check(h.device("AC").sure == Sure::NOT_SURE && h.device("AC").source == Source::OWN_IR, "missing beep when usually beeps -> NOT_SURE");
  h.own_ac_ir(false, 22, 0, 5, false, false, t + 610);
  check(h.device("AC").sure == Sure::PROBABLY, "no beep history -> PROBABLY");

  // Source 2: Remote IR
  h.remote_ac_ir(true, 25, 0, 4, t + 900);
  check(h.device("AC").on && h.device("AC").sure == Sure::SURE && h.device("AC").source == Source::REMOTE_IR && h.device("AC").temp == 25, "LG remote -> SURE");
  h.remote_toggle("THEATRE", t + 910);
  check(h.device("THEATRE").sure == Sure::NOT_SURE, "remote toggle from unknown -> NOT_SURE");
  check(!h.can_toggle("THEATRE", true, already), "never toggle THEATRE when NOT_SURE");

  // Source 3: Mac Bluetooth
  h.mac_bt_connected(t + 1000);
  check(h.device("THEATRE").on && h.device("THEATRE").sure == Sure::SURE && h.device("THEATRE").source == Source::MAC_BT, "Mac BT connected -> SURE ON");
  check(!h.can_toggle("THEATRE", true, already) && already, "already ON -> do not toggle");
  check(h.can_toggle("THEATRE", false, already) && !already, "SURE ON -> safe to toggle OFF");
  h.mac_bt_lost(t + 1200);
  check(!h.device("THEATRE").on && h.device("THEATRE").sure == Sure::PROBABLY && h.device("THEATRE").source == Source::MAC_BT, "Mac BT lost -> PROBABLY OFF");
  check(h.can_toggle("THEATRE", true, already) && !already, "PROBABLY OFF -> can toggle ON");
  check(!h.can_toggle("THEATRE", false, already) && already, "PROBABLY OFF -> already OFF");
  h.remote_toggle("THEATRE", t + 1250);
  check(h.device("THEATRE").on && h.device("THEATRE").sure == Sure::PROBABLY, "remote toggle from PROBABLY OFF -> PROBABLY ON");

  // Source 4: AC beep without IR
  h.ac_unknown_beep(t + 1300);
  check(h.device("AC").sure == Sure::NOT_SURE && h.device("AC").source == Source::AC_BEEP_UNKNOWN, "unknown AC beep -> NOT_SURE");

  // Source 5: Sound learner (never audio, only 16 band dB numbers)
  SoundLearner sl;
  int8_t ac_on_quiet[SoundLearner::BANDS], ac_off_quiet[SoundLearner::BANDS];
  int8_t ac_on_fan[SoundLearner::BANDS], ac_off_fan[SoundLearner::BANDS];
  for (int b = 0; b < SoundLearner::BANDS; b++) {
    ac_off_quiet[b] = -70;
    ac_on_quiet[b] = (b >= 5 && b <= 10) ? -54 : -68;
    // Fan is loud everywhere and masks the AC completely!
    ac_off_fan[b] = -40;
    ac_on_fan[b] = -39;
  }
  for (int i = 0; i < 8; i++) {
    int8_t s1[16], s0[16], f1[16], f0[16];
    for (int b = 0; b < 16; b++) {
      s1[b] = ac_on_quiet[b] + (i % 3 - 1);
      s0[b] = ac_off_quiet[b] + (i % 3 - 1);
      f1[b] = ac_on_fan[b] + (i % 3 - 1);
      f0[b] = ac_off_fan[b] + (i % 3 - 1);
    }
    sl.add(t + i * 300, s1, true, true, false);
    sl.add(t + i * 300 + 150, s0, true, false, false);
    sl.add(t + 3000 + i * 300, f1, true, true, true);
    sl.add(t + 3000 + i * 300 + 150, f0, true, false, true);
  }
  // When AC is SURE, room sound MUST NOT override SURE.
  h.remote_ac_ir(false, 24, 0, 5, t + 6000);
  check(!h.apply_room_sound(sl, ac_on_quiet, false, t + 6000, false), "sound must not override SURE");
  // When AC is NOT_SURE and room is quiet (no fan), room sound promotes NOT_SURE -> PROBABLY.
  h.ac_unknown_beep(t + 6100);
  check(h.apply_room_sound(sl, ac_on_quiet, false, t + 6100, false), "quiet room sound promotes NOT_SURE");
  check(h.device("AC").on && h.device("AC").sure == Sure::PROBABLY && h.device("AC").source == Source::SOUND_ROOM, "promoted to PROBABLY ON from room sound");
  // When ceiling fan is louder than AC, learner MUST honestly refuse.
  h.ac_unknown_beep(t + 6200);
  check(!h.apply_room_sound(sl, ac_on_fan, true, t + 6200, false), "loud fan must honestly refuse prediction");
  check(h.device("AC").sure == Sure::NOT_SURE, "stays NOT_SURE when masked by fan");
  check(sl.status(true) == "masked by fan", "honest status message when masked by fan");

  // Source 6: Person says it
  h.person_says("AC", false, t + 6300);
  check(!h.device("AC").on && h.device("AC").sure == Sure::SURE && h.device("AC").source == Source::PERSON, "person says -> SURE");

  // Persistence round-trip caps SURE -> PROBABLY after power cut
  const std::string packed = h.pack();
  Home h2;
  h2.unpack(packed);
  check(!h2.device("AC").on && h2.device("AC").sure == Sure::PROBABLY, "unpack caps SURE at PROBABLY");
  check(h2.device("THEATRE").sure == Sure::PROBABLY, "unpack restores THEATRE");

  // Describe output
  const std::string desc = h.describe("AC", t + 6600);
  check(desc.find("off") != std::string::npos && desc.find("sure") != std::string::npos, "describe includes state and sure");
  printf("home.h tests: ALL PASSED (%s | fan=%s)\n", desc.c_str(), sl.status(true).c_str());
  return 0;
}
