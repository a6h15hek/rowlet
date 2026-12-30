#pragma once
// Makes a voice loud and clear on the small speaker: less of the lowest tones, more of those the ear hears best, quiet parts louder, and never over the top.
#include "ears.h"

namespace rowlet {

class Tone {
 public:
  static constexpr int RATE = 24000;
  float push = 1;                                                              // more than 1: quiet parts even louder, for a loud room
  void setup() {
    cut1_.highpass(125, RATE, 0.54f); cut2_.highpass(125, RATE, 1.31f);        // below, the small speaker only shakes
    f_[0].peak(210, RATE, 1.0f, -3.0f);                                        // its strongest tone, measured at 177 to 210 Hz
    f_[1].peak(700, RATE, 0.9f, 4.0f);                                         // its weakest part, 530 to 950 Hz
    f_[2].peak(1900, RATE, 0.7f, 8.0f);                                        // words are understood here
    f_[3].highshelf(3000, RATE, 9.0f);
  }
  /// v: sound between -1 and 1, changed in place. top: the loudest it may get (1 = full power). Returns how loud this piece was (0 to 1), for the mouth
  float run(float *v, int n, float top) {
    float m = 0;
    for (int i = 0; i < n; i++) {
      float x = cut2_.run(cut1_.run(v[i])); m += x * x; for (auto &f : f_) x = f.run(x);
      const float a = fabsf(x); env_ += (a - env_) * (a > env_ ? 0.010f : 0.00045f);                                          // 4 ms up, 90 ms down
      if ((i & 7) == 0) { const float e = std::max(env_, 0.02f); goal_ = e > LOW ? powf(LOW / e, 1 - 1 / 4.0f) : 1; }           // over LOW, four times louder in becomes only 1.4 times louder out
      gain_ += (goal_ - gain_) * 0.05f; x *= gain_ * MAKEUP * push; v[i] = top * (fabsf(x) < 0.5f ? x : copysignf(0.5f + 0.5f * tanhf((fabsf(x) - 0.5f) * 2), x));
    }
    return std::min(1.0f, sqrtf(m / n) * 4.2f);
  }
 protected:
  static constexpr float LOW = 0.10f, MAKEUP = 5.0f;
  Biquad cut1_, cut2_, f_[4]; float env_ = 0, gain_ = 1, goal_ = 1;
};

}  // namespace rowlet
