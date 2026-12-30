#pragma once
// Rowlet's face, for the phone. It is the same program that draws the face on the device (face.h, play.h), so both look and behave the same.
// Rowlet sends a copy of everything its face is doing ("snapshot", GET /face or "face" in the state). In between the phone runs the same program on its own.
// Plain C++17 without anything from Android. Use one object, and only from one thread.
#include <cstdint>
#include "face.h"

namespace rowlet {

constexpr int FACE_WIDE = Canvas::WIDE, FACE_HIGH = Canvas::HIGH;              // size of the picture: 128 x 64 times ROWLET_SCALE
constexpr int FACE_LAYOUT = 1;                                                 // goes up when the parts of Face change. Must be the same in Rowlet's program

struct FaceHead { uint8_t mark[2] = {'R', 'F'}; uint8_t layout = FACE_LAYOUT, spare = 0; uint32_t size = sizeof(Face), now = 0; };        // now: Rowlet's own clock, in ms

class PhoneFace {
 public:
  /// a new snapshot from Rowlet (12 bytes FaceHead, then the face). my_ms: the clock of the phone, any clock in ms that only goes forward. false: it does not fit
  bool take(const uint8_t *x, int n, uint32_t my_ms) {
    FaceHead h; if (n != (int) (sizeof(FaceHead) + sizeof(Face))) return false; memcpy(&h, x, sizeof(h)); if (h.mark[0] != 'R' || h.mark[1] != 'F' || h.layout != FACE_LAYOUT || h.size != sizeof(Face)) return false;
    Face f; memcpy((void *) &f, x + sizeof(h), sizeof(f)); face_ = f; at_ = my_ms; rowlet_at_ = h.now; beat_ = f.senses.beat; level_ = f.level; alone_ = false; return true;
  }
  /// no snapshot for a while, or none yet: the face lives alone. mood: "idle", "asleep", "offline", "listen", "think", "speak", ... (see MOOD_NAME in face.h)
  void mood(const char *name, uint32_t my_ms) { const int m = mood_by_name(name); if (m >= 0) { alone_ = true; face_.set((Mood) m, clock_(my_ms)); } }
  /// a feeling for a moment: "happy", "proud", "sad", "curious", "love", "surprised", ...
  void feel(const char *name, uint32_t my_ms, uint32_t ms = 2600) { const int m = mood_by_name(name); if (m >= 0) face_.feel((Mood) m, clock_(my_ms), ms); }
  /// how loud the voice is right now, 0 to 1: while Rowlet speaks or listens through the phone itself. Below 0: not known, then the mouth moves by itself
  void voice(float v) { voice_ = v; }
  /// moves the face on and draws it. pixels: FACE_WIDE x FACE_HIGH bytes, 0 dark, 255 light, stride bytes from line to line
  void draw(uint32_t my_ms, uint8_t *pixels, int stride = FACE_WIDE) {
    const uint32_t t = clock_(my_ms); const float s = (my_ms - at_) / 1000.0f; Senses &e = face_.senses; const Mood m = face_.shown(t); if (e.music && e.step > 0.1f) e.beat = beat_ + s / e.step;      // the beat goes on until the next snapshot
    if (voice_ >= 0) face_.level = voice_; else if (m == SPEAK) face_.level = std::max(0.0f, 0.42f + 0.34f * sinf(s * 21) + 0.22f * sinf(s * 13.3f + 1) + 0.16f * sinf(s * 5.1f)); else if (m == LISTEN) face_.level = 0.25f + 0.2f * sinf(s * 6);
    face_.tick(t); Canvas c; c.pixels = pixels; c.stride = stride; c.clear(); face_.draw(c);
  }
  const char *doing(uint32_t my_ms) const { return face_.doing(clock_(my_ms)); }

 protected:
  uint32_t clock_(uint32_t my_ms) const { return rowlet_at_ + (my_ms - at_); }
  Face face_; uint32_t at_ = 0, rowlet_at_ = 1000; float beat_ = 0, level_ = 0, voice_ = -1; bool alone_ = true;
};

}  // namespace rowlet
