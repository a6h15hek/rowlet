#pragma once
// Finds a whistle in the sound of one microphone (16 000 samples a second).
// Every 16 ms it looks which tone is strongest between 900 and 3 300 Hz, and how much of the sound is in this one tone.
// A whistle is almost only one tone, for 0.2 to 1.2 seconds, and it glides without jumps. Speech, a fan or music are many tones at once.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <functional>

namespace rowlet {

class Whistle {
 public:
  static constexpr int N = 512, HOP = 256;
  float pure = 0.82f, over = 12.0f; int need = 11, top = 75, jump = 5, glide = 3;       // share of one tone, dB above the steady noise, looks (16 ms), tone steps (31 Hz) between two looks, and how far it has to glide: a beep stays on its tone
  // of the last whistle:
  int looks = 0; float low_hz = 0, high_hz = 0, db_over = 0;
  // of the last beep: a tone that stays where it is for 0.08 s or longer, like an air conditioner that got a command
  std::atomic<uint32_t> beeps{0}; float beep_hz = 0, beep_db = 0, beep_pure = 0; int beep_looks = 0;       // beep_pure: how much of all sound was in this one tone. A real beep has nearly all, a voice has not
  std::function<void(const float *)> seen;                                     // gets the strength of all 256 tones at every look. The eyes use it for music
  // state of the last look, for a display
  float purity = 0, hz = 0;

  Whistle() { for (int i = 0; i < N; i++) win_[i] = 0.5f - 0.5f * cosf(2 * M_PI * (i + 0.5f) / N); for (int i = 0; i < N / 2; i++) { cs_[i] = cosf(2 * M_PI * i / N); sn_[i] = -sinf(2 * M_PI * i / N); } }

  /// for tests: how loud the steady noise is at each tone (steps of 31.25 Hz), in dB of full scale
  float noise(int k) const { return 10 * log10f((k > 0 && k < N / 2 ? floor_[k] : 0) / (32768.0f * 32768.0f * N * N / 16) + 1e-14f); }

  /// gives it new sound; returns true when a whistle has just ended
  bool add(const int16_t *x, size_t n) {
    bool hit = false;
    while (n) { const size_t k = std::min(n, (size_t) (N - have_)); memcpy(buf_ + have_, x, k * 2); have_ += k; x += k; n -= k; if (have_ == N) { hit |= look(); memmove(buf_, buf_ + HOP, (N - HOP) * 2); have_ = N - HOP; } }
    return hit;
  }

 protected:
  int16_t buf_[N]; int have_ = 0, first_ = 0, run_ = 0, miss_ = 0, last_ = 0, kmin_ = 0, kmax_ = 0; float win_[N], cs_[N / 2], sn_[N / 2], re_[N], im_[N], floor_[N / 2] = {}, sum_ = 0;

  void fft() {
    for (int i = 1, j = 0; i < N; i++) { int b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(re_[i], re_[j]); }
    for (int len = 2; len <= N; len <<= 1) { const int h = len / 2, st = N / len; for (int i = 0; i < N; i += len) for (int k = 0; k < h; k++) { const float c = cs_[k * st], s = sn_[k * st], a = re_[i + k + h] * c - im_[i + k + h] * s, b = re_[i + k + h] * s + im_[i + k + h] * c; re_[i + k + h] = re_[i + k] - a; im_[i + k + h] = im_[i + k] - b; re_[i + k] += a; im_[i + k] += b; } }
  }
  int tone_ = 0, tone_k_ = 0, still_ = 0; float tone_db_ = 0, tone_p_ = 0;
  void steady(int m, float db, bool good) {
    if (good && (!tone_ || std::abs(m - tone_k_) <= 1)) { if (!tone_++) { tone_k_ = m; tone_db_ = tone_p_ = 0; } still_ = 0; tone_db_ = std::max(tone_db_, db); tone_p_ += purity; if (tone_ < 5) return; beep_looks = tone_; beep_hz = tone_k_ * 31.25f; beep_db = tone_db_; beep_pure = tone_p_ / tone_; if (tone_ == 5) beeps = beeps + 1; }
    else if (tone_ && ++still_ > 1) tone_ = 0;
  }
  bool look() {
    for (int i = 0; i < N; i++) { re_[i] = buf_[i] * win_[i]; im_[i] = 0; }
    fft(); float q[N / 2];
    for (int k = 1; k < N / 2; k++) {                                       // the steady noise of every tone: follows down fast, up slowly (4 % a look, twice as loud after 0.3 s only if it stays)
      const float p = re_[k] = re_[k] * re_[k] + im_[k] * im_[k]; if (first_ < 12) floor_[k] += p / 12; else floor_[k] = std::min(floor_[k] * 1.0093f, 0.8f * floor_[k] + 0.2f * p) + 1e-3f;
      q[k] = std::max(p - 3 * floor_[k], 0.0f);
    }
    re_[0] = 0; if (seen) seen(re_); if (first_ < 12) { first_++; return false; }
    int m = 29; float all = 1e-9f; for (int k = 10; k < 240; k++) { all += q[k]; if (k >= 29 && k < 106 && q[k] > q[m]) m = k; }
    float t = 0, f = 1e-9f; for (int k = m - 5; k <= m + 5; k++) { t += q[k]; f += floor_[k]; }
    purity = t / all; hz = m * 31.25f; const float db = 10 * log10f(t / f + 1e-9f); const bool good = purity > pure && db > over && t > 4e6f; steady(m, db, purity > 0.4f && db > 10 && t > 4e5f);
    if (good && (run_ == 0 || std::abs(m - last_) <= jump * (miss_ + 1))) { if (!run_) { kmin_ = kmax_ = m; sum_ = 0; } run_ += 1 + miss_; miss_ = 0; last_ = m; kmin_ = std::min(kmin_, m); kmax_ = std::max(kmax_, m); sum_ += db; return false; }
    if (!run_ || ++miss_ <= 2) return false;
    const bool hit = run_ >= need && run_ <= top && kmax_ - kmin_ >= glide; if (hit) { looks = run_; low_hz = kmin_ * 31.25f; high_hz = kmax_ * 31.25f; db_over = sum_ / run_; }
    run_ = miss_ = 0; return hit;
  }
};

}  // namespace rowlet
