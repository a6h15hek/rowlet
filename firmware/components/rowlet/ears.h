#pragma once
// The ears. Cleans the sound of the front microphone, takes out Rowlet's own voice, measures how loud it is,
// and knows when somebody speaks and when the sentence is over. Plain C++, so it also runs on a computer with recorded sound.
#include "echo_speex.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rowlet {

struct Biquad {                                                                // a small filter: the usual second-order one
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
  inline float run(float x) { const float y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
  void set(float B0, float B1, float B2, float A0, float A1, float A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
  void highpass(float f, float fs, float q = 0.7071f) { const float w = 2 * (float) M_PI * f / fs, c = cosf(w), al = sinf(w) / (2 * q); set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
  void lowpass(float f, float fs, float q = 0.7071f) { const float w = 2 * (float) M_PI * f / fs, c = cosf(w), al = sinf(w) / (2 * q); set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
  void peak(float f, float fs, float q, float db) { const float A = powf(10, db / 40), w = 2 * (float) M_PI * f / fs, c = cosf(w), al = sinf(w) / (2 * q); set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
  void highshelf(float f, float fs, float db) { const float A = powf(10, db / 40), w = 2 * (float) M_PI * f / fs, c = cosf(w), al = sinf(w) * 0.7071f, r = 2 * sqrtf(A) * al; set(A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r), (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r); }
};

class Ears {
 public:
  static constexpr int N = 160, RATE = 16000, TAIL = 1280;                     // works in pieces of 10 ms; the echo may last 80 ms
  static constexpr float GAIN = 4.0f, FULL = 123.0f;                           // measured on 29 December: with four times, a loud call from one metre stays 6 dB below the limit. FULL: how loud a full signal is, on Rowlet's own dB scale

  float level = 0;                                                             // of the last 10 ms, between 300 and 4 000 Hz, in dB
  float quiet = 50;                                                            // the steady noise of the room, in dB
  bool loud = false;                                                           // somebody may be speaking right now
  float own = 0;                                                               // how loud its own voice arrives before it is taken out
  float rest = 90; bool interrupts = false, still = false;                     // how loud its own voice may still be after it was taken out, somebody speaks while Rowlet speaks, microphones are off
  float own_top = 0;                                                           // the loudest of it lately
  float leak = 0;                                                              // how much of its own voice stays: dB below what the speaker plays. 0: nothing is taken out yet
  uint32_t own_ms = 0;                                                         // for how long the echo remover could learn

  void setup() { cut_.highpass(100, RATE); low_.highpass(300, RATE); high_.lowpass(4000, RATE); echo_ = speex_echo_state_init(N, TAIL); int r = RATE; if (echo_) speex_echo_ctl(echo_, 24, &r); for (auto &v : past_) v = 50; }

  /// mic: the front microphone (every step-th number belongs to it, 32 bit), ref: what the speaker played (or nullptr if it was silent for a while), extra: recorded sound for a test
  void run(const int32_t *mic, int step, const int16_t *ref, int16_t *out, const int16_t *extra = nullptr) {
    // while Rowlet speaks, its own voice is up to 25 dB louder than yours: then the microphone gets four times more room at the top. Without it the voice was cut off there, and what is cut off cannot be taken out
    const bool own_voice = ref && echo_; const float g = own_voice ? 1 : GAIN, up = GAIN / g;
    int16_t in[N]; for (int i = 0; i < N; i++) { float v = cut_.run(mic[i * step] * (1 / 65536.0f)) * g; if (extra) v += extra[i] / up; in[i] = (int16_t) std::max(-32767.0f, std::min(32767.0f, v)); }
    if (own_voice) { float e = 0; for (int i = 0; i < N; i++) e += (float) in[i] * in[i]; own = db(e / N) + 12.04f; own_top = std::max(own_top - 0.01f, own); speex_echo_cancellation(echo_, in, ref, out); for (int i = 0; i < N; i++) out[i] = (int16_t) std::max(-32767.0f, std::min(32767.0f, out[i] * up)); } else { memcpy(out, in, sizeof(in)); own = 0; }
    float e = 0; for (int i = 0; i < N; i++) { const float v = high_.run(low_.run(out[i])); e += v * v; }
    level = db(e / N + 0.05f); fine_ = fine_ * 0.7f + 0.3f * level; if (still) { loud = false; talk_ += 10; return; }
    // while Rowlet speaks: how loud can its own voice still be right now? It is measured against what the speaker plays, with the sound that hangs in the room for a moment.
    // Only what is louder than that is somebody else
    if (ref) {
      float p = 0; for (int i = 0; i < N; i++) p += (float) ref[i] * ref[i]; const float d = db(p / N + 0.05f); plays_ = std::max(d, plays_ - 1.6f); rest = std::max(plays_ + leak, quiet);
      if (d > 80 && plays_ - d < 12) { leak = std::max(-60.0f, std::min(12.0f, leak + (level > plays_ + leak ? 0.12f : -0.05f))); own_ms = std::min<uint32_t>(own_ms + 10, 60000); }      // about 7 of 10 pieces are quieter than this
      over_ = over_ << 1 | (level > std::max(rest + 4.0f, 79.0f) ? 1 : 0);
    } else { over_ = 0; plays_ = 0; }
    interrupts = ref && own_ms > 2500 && __builtin_popcount(over_) >= 16;      // half of the last 0.32 seconds. Tried with 480 answers at every loudness: it never took itself for somebody else, and noticed 8 of 10 people
    // the steady noise: the quietest moment of the last 6 seconds
    if (fine_ < now_) now_ = fine_;
    if (++count_ >= 50) { count_ = 0; past_[at_] = now_; at_ = (at_ + 1) % 12; now_ = 200; float m = 200; for (float v : past_) m = std::min(m, v); quiet += (m + 2 - quiet) * (m + 2 < quiet ? 0.7f : 0.3f); }
    loud = level > std::max(quiet + 8.0f, 55.0f); marks_ = marks_ << 1 | (loud ? 1 : 0);
    talk_ = __builtin_popcount(marks_ & 0x3FF) >= 5 ? 0 : talk_ + 10;            // half of the last 100 ms was loud: somebody speaks
  }
  uint32_t silent_ms() const { return talk_; }                                 // how long nobody has spoken
  bool speaking() const { return talk_ == 0; }
  void forget_echo() { if (echo_) speex_echo_state_reset(echo_); }
  /// after how many samples the own voice arrives, seen from the learned echo; -1: not learned yet. For setting up only
  int echo_delay() { if (!echo_) return -1; int32_t n = 0; speex_echo_ctl(echo_, 27, &n); if (n <= 0 || n > TAIL + N) return -1; auto *h = (int32_t *) malloc(n * 4); if (!h) return -1; speex_echo_ctl(echo_, 29, h); int m = 0; for (int i = 1; i < n; i++) if (abs(h[i]) > abs(h[m])) m = i; const int v = abs(h[m]); free(h); return v < 40 ? -1 : m; }

  static float db(float mean) { return FULL - 12.04f + 10 * log10f(mean / 1073741824.0f + 1e-12f); }                     // GAIN is taken out again

 protected:
  Biquad cut_, low_, high_; SpeexEchoState *echo_ = nullptr; float fine_ = 50, now_ = 200, past_[12]; int count_ = 0, at_ = 0; uint32_t marks_ = 0, over_ = 0, talk_ = 100000; float plays_ = 0;
};

/// What was said right before the name: "play some music, Lexa". Here is only written down when somebody spoke, for the last 20 seconds. The sound itself lies in the ring of sound.h, in Rowlet's own memory,
/// and leaves it only together with the name
class Before {
 public:
  static constexpr uint32_t N = 2048;                                          // pieces of 10 ms
  struct Found { uint32_t from = 0, gap = 0, spoken = 0; };                    // in ms, seen from now: where the running sentence starts (0: nobody spoke), the pause between it and the name, how much of it was speech
  void add(bool speaks) { a_[n_ & (N - 1)] = speaks; n_ = n_ + 1; }
  /// name: so long ago the name began. join: the longest pause between the sentence and the name. split: a pause that is longer divides two sentences. most: never further back
  Found look(uint32_t name, uint32_t join, uint32_t split, uint32_t most) const {
    Found f; const uint32_t n = n_; uint32_t silent = 0; bool any = false;
    for (uint32_t i = name / 10; i < most / 10 && i < n && i < N - 100; i++) {
      if (a_[(n - 1 - i) & (N - 1)]) { if (!any) f.gap = silent * 10; any = true; silent = 0; f.spoken += 10; f.from = i * 10 + 10; } else if (++silent * 10 > (any ? split : join)) break;
    } return f;
  }
 protected:
  uint8_t a_[N] = {}; volatile uint32_t n_ = 0;
};

/// decides when a sentence is over. Start it when the name was heard, then give it every 10 ms
class Sentence {
 public:
  enum What : uint8_t { WAITING, TALKING, DONE, NOTHING };                     // nothing said yet, in the middle of it, over, nobody said anything
  uint32_t pause = 650, first = 1700, longest = 25000;                         // ms: silence that ends it, how long it waits for the first word, and the longest sentence
  void start(uint32_t said_before = 0) { ms_ = 0; spoken_ = said_before; what_ = WAITING; }
  What add(const Ears &e) {
    ms_ += 10; if (e.speaking()) spoken_ += 10;
    if (what_ == WAITING && ms_ > 150 && e.speaking() && spoken_ >= 150) what_ = TALKING;
    if (what_ == WAITING && ms_ >= first) what_ = NOTHING;
    if (what_ == TALKING && (e.silent_ms() >= (spoken_ < 500 ? pause + 250 : pause) || ms_ >= longest)) what_ = DONE;
    return what_;
  }
  void goes_on() { if (what_ == DONE) what_ = TALKING; }                        // somebody speaks again before the time that it has to listen anyway is over
  uint32_t ms() const { return ms_; }
  uint32_t spoken() const { return spoken_; }
 protected:
  uint32_t ms_ = 0, spoken_ = 0; What what_ = NOTHING;
};

}  // namespace rowlet
