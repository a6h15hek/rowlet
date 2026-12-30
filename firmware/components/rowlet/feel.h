#pragma once
// What the room feels like, for the eyes: is there music and where is its beat, does somebody laugh, does somebody talk.
// It only looks at the loudness of 24 tone ranges, 62 times a second, which the whistle finder has worked out anyway. Nothing is kept, nothing is sent.
// Plain C++, so it also runs on a computer with recorded sound.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rowlet {

/// the loudness of 24 tone ranges, from low to high, in dB
struct Bands {
  static constexpr int N = 24, BINS = 256; static constexpr float LOOKS = 62.5f;              // looks a second
  uint8_t from[N + 1]; float db[N] = {}, floor[N], over[N] = {}; int first = 0;                 // floor: the steady noise in each range. over: how far above it
  Bands() { const float a = mel(90), b = mel(7700); int last = 2; for (int i = 0; i <= N; i++) { int k = (int) lroundf(hz(a + (b - a) * i / N) / 31.25f); if (k <= last) k = last + 1; from[i] = last = k; } for (float &f : floor) f = 200; }
  void look(const float *p) {
    for (int i = 0; i < N; i++) {
      float e = 1; for (int k = from[i]; k < from[i + 1]; k++) e += p[k]; db[i] = 10 * log10f(e / (from[i + 1] - from[i]));
      // the steady noise goes down at once and up slowly: 3 dB a second
      if (first < 20) floor[i] = std::min(floor[i], db[i]); else floor[i] = db[i] < floor[i] ? floor[i] + (db[i] - floor[i]) * 0.3f : floor[i] + 0.048f; over[i] = db[i] - floor[i];
    } if (first < 1000) first++;
  }
 protected:
  static float mel(float f) { return 1127 * logf(1 + f / 700); } static float hz(float m) { return 700 * (expf(m / 1127) - 1); }
};

/// finds the beat of music. The trick is old: where do the starts of tones repeat? That gives the speed. Then: at which moment do they fall? That gives the beat, and the next one is known before it comes
class Beat {
 public:
  static constexpr int LAG = 240, KEEP = 512;                                  // 3.8 s back for the speed, 8 s are kept
  float sure = 0;                                                              // how clear the beat is, 0 to 1
  float step = 31;                                                             // looks from beat to beat
  float punch = 0;                                                             // how strong the starts of the tones are, in dB, in the ranges where something is to be heard
  float hit = 0, thump = 0;                                                    // how strong this moment is, against the usual. 0 to about 4. thump: only the drum and the bass
  float phase = 0; uint32_t count = 0;                                         // where we are between two beats, 0 to 1, and how many there were

  void look(const Bands &b) {
    float f = 0, g = 0, h = 0; int heard = 0; for (int i = 0; i < Bands::N; i++) { const float d = std::max(0.0f, std::min(12.0f, b.db[i] - std::max(before_[1][i], before_[0][i] - 1.5f)) - 0.8f); f += (i < 5 ? 1.7f : 1) * d; if (i < 4) g += d; if (b.over[i] > 7) { h += d; heard++; } before_[1][i] = before_[0][i]; before_[0][i] = b.db[i]; } f /= Bands::N; g /= 4;
    const float x = usual_(f, mean_, var_, hit), y = usual_(g, mean2_, var2_, thump);
    n_++; past_[n_ & (KEEP - 1)] = x; both_[n_ & (KEEP - 1)] = x + 0.9f * y; peak_ = std::max(peak_ * 0.965f, h / std::max(6, heard)); punch += (peak_ - punch) * 0.01f;
    for (int k = 0; k < LAG; k++) again_[k] += (x * past_[(n_ - k) & (KEEP - 1)] - again_[k]) * 0.0032f;                       // about five seconds of memory
    phase += 1 / step; if (phase >= 1) { phase -= 1; count++; }
    if (n_ % 8 == 0) speed_(); if (n_ % 4 == 0) moment_();
  }
  float bpm() const { return 60 * Bands::LOOKS / step; }

 protected:
  float before_[2][Bands::N] = {}, past_[KEEP] = {}, both_[KEEP] = {}, again_[LAG] = {}, mean_ = 0, var_ = 1, mean2_ = 0, var2_ = 1, peak_ = 0, off_ = 0; uint32_t n_ = 0; int other_ = 0, wrong_ = 0; float other_step_ = 0;

  /// how much stronger than usual, in steps of the usual ups and downs
  static float usual_(float f, float &mean, float &var, float &hit) { mean += (f - mean) * 0.02f; const float o = f - mean; var += (o * o - var) * 0.006f; const float s = sqrtf(var) + 0.08f; hit = std::max(0.0f, o / s); return std::max(-1.0f, std::min(3.5f, o / s)); }
  float at_(float lag) const { const int k = (int) lag; const float u = lag - k; return k + 1 < LAG ? again_[k] * (1 - u) + again_[k + 1] * u : 0; }
  /// how well a step fits: the tones have to start again after one, two, three and four steps
  float fits_(float p) const { float v = 0, w = 0; static const float W[4] = {1, 0.9f, 0.6f, 0.8f}; for (int m = 1; m <= 4 && p * m < LAG - 1; m++) { v += W[m - 1] * at_(p * m); w += W[m - 1]; } const float q = log2f(p / 34); return v / w * expf(-0.55f * q * q); }
  void speed_() {
    float best = -1, where = step; for (float p = 24; p <= 53; p += 0.25f) { const float v = fits_(p); if (v > best) { best = v; where = p; } }
    float near = -1, stay = step; for (float d = -1.5f; d <= 1.51f; d += 0.25f) { const float v = fits_(step + d); if (v > near) { near = v; stay = step + d; } }
    const float all = again_[0] + 0.05f; sure += (std::max(0.0f, std::min(1.0f, near / all * 1.6f)) - sure) * 0.06f;
    // it stays with its speed. Another one has to be clearly better for 1.5 seconds
    if (best > near * 1.18f + 0.01f && fabsf(where - step) > 1.6f) { if (other_ && fabsf(where - other_step_) < 1.6f) other_++; else other_ = 1; other_step_ = where; if (other_ > 12) { step = where; other_ = 0; wrong_ = 99; return; } } else other_ = 0;
    step += (stay - step) * 0.25f; step = std::max(24.0f, std::min(53.0f, step));
  }
  /// where the beat is now: adds up what was one, two, three ... steps ago, for every possible moment
  void moment_() {
    const int P = (int) lroundf(step); float best = -1e9f, here = -1e9f; int d0 = 0; const float mine = phase * step;
    for (int d = 0; d < P; d++) {
      float v = 0, w = 1; for (int m = 0; m < 9; m++, w *= 0.84f) { const float q = d + m * step; const int k = (int) q; const float u = q - k; if (k + 2 >= KEEP) break; const auto x = [&](int i) { return both_[(n_ - i) & (KEEP - 1)]; }; v += w * (x(k) * (1 - u) + x(k + 1) * u + 0.5f * x(k + 2) * u + 0.5f * (k ? x(k - 1) * (1 - u) : 0)); }
      if (v > best) { best = v; d0 = d; } float e = fabsf(d - mine); e = std::min(e, step - e); if (e <= 2.5f && v > here) { here = v; off_ = d; }
    }
    // small mistakes are corrected softly. Only when another moment is clearly better for a while, it jumps there
    const bool far = best > here * 1.25f + 0.5f; wrong_ = far ? wrong_ + 1 : std::max(0, wrong_ - 2); const float want = (wrong_ > 24 ? d0 : off_) / step; float e = want - phase; e -= roundf(e); if (wrong_ > 24) { wrong_ = 0; phase += e; } else phase += 0.10f * e;
    if (phase < 0) { phase += 1; count--; } else if (phase >= 1) { phase -= 1; count++; }
  }
};

/// all of it together, as the eyes need it. look() is called by the sound task, the rest by the face task
class Feel {
 public:
  Bands bands; Beat beat; float alive = 0, loud = 0;                           // alive: how much the loudness goes up and down, in dB. A fan or an empty room is steady. loud: how loud it is over a few seconds
  void look(const float *power) {
    bands.look(power); beat.look(bands); float m = 0, v = 0; for (int i = 4; i < 18; i++) m += bands.db[i]; m /= 14; for (int i = 5; i < 13; i++) v += bands.db[i]; v /= 8;
    if (!n_++) { fine_ = mean_ = now_ = long_ = room_ = loud = m; quick_ = voice_mean_ = v; } fine_ += (m - fine_) * 0.25f; mean_ += (fine_ - mean_) * 0.012f; const float d = fine_ - mean_; var_ += (d * d - var_) * 0.008f; alive = sqrtf(var_); loud += (m - loud) * 0.006f;
    quick_ += (v - quick_) * 0.4f; voice_mean_ += (quick_ - voice_mean_) * 0.008f; const float e = quick_ - voice_mean_; voice_var_ += (e * e - voice_var_) * 0.008f; voice_ = std::max(0.0f, std::min(1.0f, 0.30f + 0.36f * e / std::max(1.2f, sqrtf(voice_var_))));
    now_ += (m - now_) * 0.02f; long_ += (m - long_) * 0.0018f; most_ = std::max(most_ * 0.999993f, drive()); if (beat.sure > 0.30f) sure_for_ = std::min(sure_for_ + 1, 400); else sure_for_ = std::max(0, sure_for_ - 2);
  }
  /// plays: the Mac says that music plays. Then it only has to be heard at all. Without the Mac the ears have to be sure of the beat for five seconds
  bool music(bool plays) {
    if (!plays && !on_ && n_ - asked_ >= 6) { asked_ = n_; room_ += (loud < room_ ? 0.05f : 0.004f) * (loud - room_); } if (alive > 1.25f || beat.sure > 0.22f || (plays && loud > room_ + 3)) seen_ = n_; const bool quiet = n_ - seen_ > 280;      // room_: how loud it is here without music
    if (plays) on_ = !quiet || (on_ && noisy()); else if (sure_for_ > 310) on_ = true; else if (sure_for_ == 0 || (quiet && !noisy())) on_ = false; return on_;
  }
  bool noisy() const { float f = 0; for (int i = 4; i < 18; i++) f += bands.floor[i]; return f / 14 > 63; }                          // a fan is on: then a soft song cannot be heard any more
  float drive() const { return std::max(0.0f, std::min(1.0f, (beat.punch - 2.4f) / 5.0f)) * std::max(0.0f, std::min(1.0f, beat.sure * 2.6f)); }
  float strong() const { return std::min(1.0f, drive() / std::max(0.35f, most_)); }              // against the strongest music of the last hours
  float voice() const { return voice_; }
  bool wow() const { return now_ - long_ > 5.5f && n_ > 900; }                 // much louder than in the last ten seconds
  uint32_t looks() const { return n_; }

 protected:
  uint32_t n_ = 0, seen_ = 0, asked_ = 0; float fine_ = 0, mean_ = 0, var_ = 0, quick_ = 0, voice_mean_ = 0, voice_var_ = 9, voice_ = 0, now_ = 0, long_ = 0, room_ = 0, most_ = 0; int sure_for_ = 0; bool on_ = false;
};

}  // namespace rowlet
