#pragma once
// The inner life of the pet: what it does when nobody needs it.
// It gets bored, tired and happy. When it is bored it plays: with a ball, with bubble gum, ping-pong with its own eyes. It makes faces, drinks tea at tea time, looks at the stars at night,
// dances when there is music (on the real beat), laughs when somebody laughs, and lifts its head when people talk.
// Every act is a few lines: where the eyes are at which second, and what is drawn around them. Chance decides what comes next and how it ends, so it is never twice the same.
#include "canvas.h"
#include "fonts.h"
#include <cstdio>

namespace rowlet {

enum Look : uint8_t { OPEN, ARCH, SHUT, HEART, SPIN, STAR, SQUEEZE, DIZZY };     // an open eye, a laughing one, a sleeping one, a heart, a turning ring (it is busy), a star, squeezed like > <, a spiral

struct Pose {                                                                  // only float numbers, so that all of them can glide
  float x = 0, y = 0, w = 25, h = 35, gx = 0, gy = 0, lean = 0, gap = 20, z = 1, px = 0, py = 0, ex[2] = {0, 0}, ey[2] = {0, 0};          // place, size, where it looks, head to the side, between the eyes, how near it is, where it stands, each eye on its own. These swing a little when they arrive
  float r = 8.0f, top[2] = {0, 0}, tilt = 0, low = 0, big = 0, beat = 1;        // round corners, lids from above and below, one eye bigger
  float ms = 0, mx = 0, my = 22, mw = 8, curve = 4, open = 0, zig = 0, round = 0, tongue = 0, cheeks = 0;        // mouth: shown, place, half width, smile, open, shivering, round (oh!), tongue out, puffed cheeks
  float bars = 0, dots = 0, waves = 0, bell = 0, zzz = 0, hearts = 0, notes = 0, ask = 0, tear = 0, blush = 0, sweat = 0, flakes = 0, phones = 0;      // small things around the face
  static constexpr int SPRINGS = 15;                                           // so many of them swing
};

/// what it feels of the room
struct Senses {
  bool music = false, talk = false, laugh = false, fan = false, night = false; int hour = -1, minute = 0, month = 0, day = 0;
  float beat = 0, step = 0.5f, sure = 0, drive = 0, voice = 0, hit = 0; bool wow = false;                 // beat: counts on with the music, 12.5 is in the middle between two beats. step: seconds from beat to beat. drive: how strong the music is. voice: how much somebody sings right now. wow: it has just become much stronger
};

class Life {
 public:
  enum Kind : uint8_t { FACE, PLAY, CALM, ONLY };                              // a face for a moment, a game, something quiet, and what only happens for a reason
  enum Id : uint8_t { NONE, FLY, YAWNS, CLOCK, SIGNS, TILT, SMILE, SHAKE, AROUND, HMM, HOP, TONGUE, CROSS, PUFF, FISHFACE, WHIRL, STARE, SPARK, KISS, BROWS, STARRY, SNEEZE, HICCUP, SWAP, PRETEND, TUNE, STRETCH, SHADES, SELFIE, MAGNIFY, SIGH,
                      BALL, PONG, GUM, SOAP, YOYO, TOWER, PLANE, FISHING, BOOK, GAME, PEEK, WALK, LIFT, ROPE, JUGGLE, FOG, MOUSE, DRUM, TEA, SNACK, STARS, FAN, GREET, WHO, FIREWORK, ACTS };
  struct Act { const char *name; Kind kind; float s, chance, late; };           // how long, how often, how often at night
  static const Act &act(int i) {
    static const Act A[ACTS] = {{"", ONLY, 0, 0, 0}, {"fly", PLAY, 5.2f, 1, 0}, {"yawn", FACE, 2.4f, .5f, 3}, {"clock", CALM, 2, .7f, 1}, {"signs", CALM, 2, .5f, 0}, {"tilt", FACE, 2.2f, .8f, .5f}, {"smile", FACE, 2.2f, .9f, .6f}, {"shake", FACE, 1.5f, .5f, .2f}, {"around", CALM, 3.2f, 1, 1}, {"hmm", FACE, 3.2f, .8f, .3f}, {"hop", FACE, 1.9f, .7f, 0},
      {"tongue", FACE, 3, 1, .1f}, {"cross-eyed", FACE, 3.4f, 1, .1f}, {"cheeks", FACE, 4, 1, .1f}, {"fish face", FACE, 3.4f, .9f, .1f}, {"dizzy", FACE, 5.4f, .8f, 0}, {"stare", FACE, 4.8f, .8f, .2f}, {"wink", FACE, 2.2f, 1, .2f}, {"kiss", FACE, 3, .7f, .2f}, {"brows", FACE, 3, .9f, 0}, {"starry", FACE, 3, .7f, .1f}, {"sneeze", FACE, 4.6f, .7f, .2f}, {"hiccup", FACE, 6.6f, .5f, .1f}, {"swap", FACE, 4, .8f, 0}, {"pretend", FACE, 7, .7f, .3f}, {"tune", FACE, 4.4f, .9f, .1f}, {"stretch", FACE, 3.2f, .8f, .8f}, {"shades", FACE, 6, .8f, 0}, {"selfie", FACE, 5.4f, .7f, 0}, {"magnify", PLAY, 7, .8f, 0}, {"sigh", FACE, 3.6f, .7f, .5f},
      {"ball", PLAY, 14, 1.3f, 0}, {"pong", PLAY, 22, 1.2f, 0}, {"gum", PLAY, 6.6f, 1.2f, 0}, {"soap", PLAY, 8, 1, 0}, {"yoyo", PLAY, 9, 1, 0}, {"tower", PLAY, 13, 1, 0}, {"plane", PLAY, 6.4f, 1, 0}, {"fishing", PLAY, 14, 1, .1f}, {"book", PLAY, 17, 1, .6f}, {"game", PLAY, 12, 1, .1f}, {"peek", PLAY, 7.4f, 1.1f, 0}, {"walk", PLAY, 7, 1, 0}, {"lift", PLAY, 10.4f, .8f, 0}, {"rope", PLAY, 9, 1, 0}, {"juggle", PLAY, 9.4f, 1, 0}, {"fog", PLAY, 10.4f, 1, .2f}, {"mouse", PLAY, 6, .9f, .3f}, {"drum", PLAY, 5, .8f, 0},
      {"tea", CALM, 12, 0, 0}, {"snack", CALM, 8.6f, 0, 0}, {"stars", CALM, 10, 0, 3}, {"fan", CALM, 7.4f, 0, 0}, {"greet", ONLY, 3.4f, 0, 0}, {"who", ONLY, 3.6f, 0, 0}, {"firework", ONLY, 20, 0, 0}};
    return A[i];
  }
  static int by_name(const char *n) { for (int i = 1; i < ACTS; i++) if (!strcmp(n, act(i).name)) return i; return 0; }

  int id = NONE; float s = 0;                                                  // what it does right now, and since how many seconds
  float bored = 0;                                                             // 0: just talked with you, 1: alone for some minutes
  Senses in; int style = 0; float amp = 0;                                       // style: how it dances

  void seed(uint32_t x) { seed_ ^= x * 2654435761u; if (!seed_) seed_ = 1; }
  void start(int i) { id = i; s = 0; for (float &x : r_) x = rnd(); memset(v_, 0, sizeof(v_)); v_[0] = -1; last_[at_++ % 9] = i; }
  void stop() { if (id) { id = NONE; wait_ = 2 + 3 * rnd(); } }
  const char *name() const { return dancing_ > 0.5f ? style_name(style) : act(id).name; }
  bool busy() const { return id != NONE; }

  /// one step further. Fills in the pose that it wants
  void live(float dt, uint32_t now, Pose &p, Look *want) {
    s += dt; if (id && s >= act(id).s) { id = NONE; const float q = rnd(); wait_ = in.night ? 8 + 14 * q : 1.6f + 4.5f * q + (1 - bored) * 5 * rnd(); }
    if (!id && (wait_ -= dt) <= 0) start(next_());
    p.y = 0.6f * sinf(now * 0.0021f); p.h = 35 + 0.7f * sinf(now * 0.0021f + 1); glance_(dt, p, 1); if (id) step_(dt, p, want);
  }
  void dance(float dt, uint32_t now, Pose &p, Look *want);                      // while there is music
  void listen_in(float dt, Pose &p, Look *want);                               // while people talk with each other
  void forget_talk() { ear_ = 0; }
  static const char *style_name(int i) { static const char *const N[15] = {"sway", "dream", "hum", "nod", "side to side", "eyes closed", "look", "bounce", "pop", "bang", "wink wink", "love it", "sing", "twist", "jump"}; return N[i]; }

  void props(Canvas &c, bool front, const float *ex, const float *ey, float mx, float my, float z, uint32_t now) const;      // what lies around. ex, ey: where the eyes are, mx, my: the mouth
  void music_props(Canvas &c, const float *ex, const float *ey, const float *ew, float z, float phones, uint32_t now) const; void talk_props(Canvas &c, uint32_t now) const;
  struct Swing { float x = 0, y = 0, w = 0, h = 0, lean = 0, big = 0, gx = 0, ey[2] = {0, 0}; } add;          // moves that go with the beat are added without any delay
  float dancing_ = 0;
  float rnd() { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return (seed_ & 0xFFFFFF) / 16777216.0f; }
  float shake() const { return shake_; }

 protected:
  uint32_t seed_ = 12345; float wait_ = 5, r_[8] = {}, v_[16] = {}, gx_ = 0, gy_ = 0, look_ = 0, shake_ = 0; uint8_t last_[9] = {}; uint32_t at_ = 0; int phrase_ = -1, turns_ = 0; float ear_ = 0, side_ = 1, turn_ = 0, nod_ = 0;

  static float mix(float a, float b, float u) { return a + (b - a) * u; }
  static float unit(float u) { return u < 0 ? 0 : u > 1 ? 1 : u; }
  static float soft(float u) { u = unit(u); return u * u * (3 - 2 * u); }       // from 0 to 1, without a jerk
  static float arc(float u) { u = unit(u); return 4 * u * (1 - u); }            // up and down again
  float part(float a, float b) const { return unit((s - a) / (b - a)); }        // how much of the time from a to b is over
  bool in_(float a, float b) const { return s >= a && s < b; }
  float w_(float hz) const { return sinf(s * 6.2831853f * hz); }

  void glance_(float dt, Pose &p, float much) { if ((look_ -= dt) <= 0) { const float r = rnd(); gx_ = r < 0.45f ? 0 : rnd() * 28 - 14; gy_ = r < 0.45f ? 0 : rnd() * 12 - 6; look_ = 0.5f + 2.6f * rnd(); } p.gx = gx_ * much; p.gy = gy_ * much; }
  int next_() {
    const int h = in.hour; float w[ACTS], all = 0;
    for (int i = 1; i < ACTS; i++) {
      const Act &a = act(i); float q = in.night ? a.late : a.chance; if (a.kind == PLAY) q *= 0.12f + 1.5f * bored; if (a.kind == ONLY) q = 0;
      if (i == TEA) q = h < 0 || in.night ? 0 : h < 11 ? 2.5f : h >= 16 && h < 19 ? 3 : 0.15f; if (i == SNACK) q = h < 0 || in.night ? 0 : h == 13 || h == 20 || h == 21 ? 2.5f : 0.3f; if (i == STARS && h >= 19 && !in.night) q = 1.2f; if (i == FAN) q = in.fan ? 2 : 0;
      for (uint8_t l : last_) if (l == i) q = 0; w[i] = q; all += q;
    }
    float r = rnd() * all; for (int i = 1; i < ACTS; i++) if ((r -= w[i]) < 0) return i; return AROUND;
  }
  void mouth_(Pose &p, float w, float curve, float y = 22) { p.ms = 1; p.mw = w; p.curve = curve; p.my = y; }
  void oh_(Pose &p, float w, float open, float y = 23) { p.ms = 1; p.round = 1; p.mw = w; p.open = open; p.my = y; }

  void step_(float dt, Pose &p, Look *want) {
    const float t = s; Look both = OPEN; shake_ = 0;
    switch (id) {
      // ---- faces
      case FLY: { v_[1] = 46 * sinf(t * 1.9f) + 9 * sinf(t * 7.3f); v_[2] = 17 * sinf(t * 2.7f + 1) - 3 + 3 * sinf(t * 9); if (t < 4.2f) { p.gx = v_[1] * 0.28f; p.gy = v_[2] * 0.34f; p.h = 32; } else { p.gx = p.gy = 0; p.ms = 1; p.open = t < 4.5f ? 0.7f : 0.15f + 0.35f * fabsf(w_(3)); p.low = 0.3f; p.y = -5; } break; }      // follows a fly, and eats it
      case YAWNS: { const float o = sinf(unit(t / 2.2f) * 3.1416f); if (o > 0.4f) both = SHUT; p.y = -7 * o; if (o > 0.12f) oh_(p, 6 + 2 * o, o * 1.2f, 22); p.gx = p.gy = 0; break; }
      case CLOCK: p.gx = -14; p.gy = -7; p.lean = -2; if (t > 1.3f) { p.gx = 0; p.gy = 0; p.top[0] = p.top[1] = 0.2f; } break;
      case SIGNS: p.gx = -9; p.gy = 7; break;
      case TILT: p.lean = r_[0] < 0.5f ? 5 : -5; p.big = r_[0] < 0.5f ? 0.12f : -0.12f; p.gx = p.gy = 0; p.h = 36; if (t > 0.7f) mouth_(p, 5, 2.5f); break;
      case SMILE: both = ARCH; p.gx = p.gy = 0; p.y = -5; mouth_(p, 9, 5, 21); p.blush = r_[0] < 0.4f; break;
      case SHAKE: p.gx = 0; p.gy = 2; p.x = 3 * sinf(t * 38) * (1 - t / 1.5f); p.top[0] = p.top[1] = 0.45f; break;
      case AROUND: p.gx = t < 1 ? -14 : t < 2 ? 14 : 0; p.gy = t < 2 ? 1 : 0; break;
      case HMM: p.top[0] = 0.12f; p.top[1] = 0.55f; p.big = -0.16f; p.gx = 12 * sinf(t * 1.9f); p.gy = 0; mouth_(p, 5, -1.6f, 24); break;
      case HOP: p.gx = p.gy = 0; p.y = -9 * fabsf(sinf(t * 6.6f)) * std::max(0.0f, 1 - t / 1.8f); p.h = 35 - 6 * std::max(0.0f, 1 - fabsf(sinf(t * 6.6f)) * 4) * std::max(0.0f, 1 - t / 1.8f); break;
      case TONGUE: p.gx = p.gy = 0; p.y = -6; p.lean = 3 * w_(0.9f); p.tongue = in_(0.35f, 2.6f); mouth_(p, 9, 4, 20); if (in_(0.7f, 2.2f)) want[r_[0] < 0.5f] = ARCH, want[r_[0] >= 0.5f] = SQUEEZE; return;
      case CROSS: p.gx = 0; p.gy = 4; p.gap = mix(20, 13.5f, soft(t / 0.5f)) + 6.5f * soft((t - 2.7f) / 0.4f); p.w = 21; p.h = 29; p.y = -5; p.lean = 2 * w_(0.8f); p.tongue = in_(1, 2.6f); mouth_(p, 7, 3, 21); break;
      case PUFF: { const float q = in_(0.2f, 2.7f) ? soft((t - 0.2f) / 1.6f) : 0; p.gx = p.gy = 0; p.cheeks = q; p.h = 35 - 8 * q; p.top[0] = p.top[1] = 0.16f * q; p.y = -6; p.x = q > 0.9f ? 0.9f * sinf(t * 60) : 0; if (t < 2.7f) mouth_(p, 3, 0, 23); else if (t < 3.2f) { oh_(p, 4, 0.5f, 22); p.y = -3; } else { both = ARCH; mouth_(p, 8, 4.5f, 21); } break; }
      case FISHFACE: p.gx = p.gy = 0; p.gap = 26; p.w = 24; p.h = 25; p.r = 12; p.y = -6 + w_(0.5f); oh_(p, 3.6f, 0.25f + 0.35f * (0.5f + 0.5f * w_(1.7f)), 19); break;
      case WHIRL: { const float a = 2.6f * t * t; if (t < 2.4f) { p.gx = 11 * sinf(a); p.gy = -7 * cosf(a); } else if (t < 4.5f) { both = DIZZY; p.lean = 5 * w_(0.7f); p.x = 4 * w_(0.45f); oh_(p, 6, 0.2f, 23); p.round = 0; p.zig = 1; } else { p.x = 2 * sinf(t * 40) * (5.4f - t); p.gx = p.gy = 0; } break; }      // turns its eyes until it is dizzy
      case STARE: { const float q = soft(t / 0.7f) * (1 - soft((t - 4.2f) / 0.5f)); p.gx = p.gy = 0; p.w = mix(25, 37, q); p.h = mix(35, 45, q); p.gap = mix(20, 27, q); p.r = mix(8, 12, q); if (in_(1.5f, 2.3f)) p.y = 2.4f * fabsf(w_(2)); if (in_(3, 3.5f)) want[1] = ARCH; else want[1] = OPEN; want[0] = OPEN; return; }              // comes very close to the glass
      case SPARK: p.gx = p.gy = 0; if (in_(0.3f, 1.6f)) want[1] = ARCH; p.lean = -3; p.y = -5; mouth_(p, 8, 4.5f); p.mx = 2; return;
      case KISS: p.gx = p.gy = 0; p.y = -4; if (in_(0.7f, 1.5f)) both = SHUT; else if (t > 1.5f) both = ARCH; if (t > 1.6f) mouth_(p, 7, 4); else oh_(p, 2.6f, in_(0.7f, 1.3f) ? 0.12f : 0.05f, 22); break;
      case BROWS: { const float q = w_(1.4f); p.gx = p.gy = 0; p.top[0] = q > 0 ? 0.42f : 0; p.top[1] = q > 0 ? 0 : 0.42f; p.ey[0] = q > 0 ? 1.5f : -2; p.ey[1] = q > 0 ? -2 : 1.5f; p.y = -5; mouth_(p, 7, 3.5f); p.mx = 2 * q; break; }
      case STARRY: both = STAR; p.gx = p.gy = 0; p.beat = 1 + 0.14f * w_(1.6f); p.y = -5; p.ms = 1; p.open = 0.45f + 0.1f * w_(1.6f); p.mw = 8; p.my = 21; break;
      case SNEEZE: p.gx = p.gy = 0; if (t < 2.5f) { const float k = t < 0.9f ? 0.3f : t < 1.7f ? 0.6f : 1, q = arc(fmodf(t + 0.1f, 0.85f) / 0.85f); p.y = -3 - 6 * k * (t > 1.7f ? 1 : q); p.top[0] = p.top[1] = 0.25f + 0.3f * k; if (t > 1.7f) both = SHUT; oh_(p, 5 + 2 * k, 0.2f + 0.7f * k * (t > 1.7f ? 1 : q), 22); p.lean = -2 * k; } else if (t < 2.95f) { both = SQUEEZE; p.y = 8; p.ms = 1; p.open = 1; p.mw = 9; p.my = 19; shake_ = t < 2.8f ? 2 : 0; } else if (t < 3.7f) { p.top[0] = p.top[1] = 0.4f; p.y = 1; p.x = 2.4f * sinf(t * 36) * (3.7f - t); } else { p.y = -4; p.blush = 1; mouth_(p, 5, 2.5f); p.gx = 5; } break;
      case HICCUP: { float q = 0; for (float a : {0.5f, 1.7f, 2.7f, 4.3f}) if (in_(a, a + 0.35f)) q = arc((t - a) / 0.35f); p.y = -10 * q; p.gx = in_(3.3f, 4.2f) ? 10 * w_(0.6f) : 0; p.gy = 0; if (q > 0.05f) { p.h = 40; p.w = 27; oh_(p, 3.5f, 0.35f, 26); } else if (t > 5.1f) { both = SHUT; mouth_(p, 6, 3); p.y = 1; } else mouth_(p, 5, t > 3.2f ? -2.2f : 0, 23); break; }
      case SWAP: { const float a = soft((t - 0.3f) / 0.9f) - soft((t - 2.4f) / 0.9f), q = in_(0.3f, 1.2f) ? arc((t - 0.3f) / 0.9f) : in_(2.4f, 3.3f) ? arc((t - 2.4f) / 0.9f) : 0; p.gx = p.gy = 0; p.w = 20; p.h = 23; p.r = 7; p.ex[0] = 40 * a; p.ex[1] = -40 * a; p.ey[0] = -13 * q; p.ey[1] = 13 * q; if (in_(1.4f, 2.3f) || t > 3.4f) { both = ARCH; mouth_(p, 8, 4.5f, 19); } break; }      // the eyes change places
      case PRETEND: p.gx = p.gy = 0; p.zzz = t < 4.6f; if (t < 4.8f) { want[0] = want[1] = SHUT; if (in_(2, 3.1f) || in_(4, 4.8f)) { want[0] = OPEN; p.top[0] = 0.42f; } mouth_(p, 5, in_(2, 3.1f) || t > 4 ? 3 : 1.5f, 21); return; } both = ARCH; p.y = -5 - 2 * fabsf(w_(2.6f)); p.ms = 1; p.open = 0.5f + 0.4f * fabsf(w_(2.6f)); p.mw = 10; p.my = 21; break;      // only pretends to sleep
      case TUNE: p.gx = 9 + 2 * w_(0.4f); p.gy = -6; p.top[0] = p.top[1] = 0.22f; p.lean = 2 * w_(0.6f); oh_(p, 3, 0.10f + 0.12f * (0.5f + 0.5f * w_(1.3f)), 21); p.notes = 1; break;
      case STRETCH: p.gx = p.gy = 0; if (t < 1.4f) { p.w = 16; p.h = 43; p.y = -2; p.gap = 16; both = OPEN; p.top[0] = p.top[1] = 0; } else if (t < 2.4f) { p.w = 32; p.h = 19; p.y = 6; p.gap = 23; } else { p.y = -2; mouth_(p, 7, 3.5f); } break;
      case SHADES: p.gx = 0; p.gy = 0; p.h = 31; p.y = -4 + (in_(1.2f, 4.6f) ? 2.5f * fabsf(w_(0.9f)) : 0); p.lean = in_(1.2f, 4.6f) ? 2.5f * w_(0.45f) : 0; if (t > 0.6f) { mouth_(p, 7, 3); p.mx = 3; } break;
      case SELFIE: p.gx = 0; p.gy = 0; p.y = -4; p.lean = t < 3.2f ? 3 * soft(t) : 0; if (in_(1.6f, 3.6f)) { want[0] = OPEN; want[1] = ARCH; p.tongue = 1; mouth_(p, 9, 4.5f, 20); return; } if (t > 3.9f) { both = ARCH; mouth_(p, 8, 4.5f); } break;
      case MAGNIFY: { const float q = soft(t / 0.6f) * (1 - soft((t - 6.2f) / 0.5f)); p.gx = 12 * sinf(t * 0.95f) * q; p.gy = 3 * sinf(t * 1.6f) * q; p.big = 0.26f * q; p.top[0] = 0.5f * q; p.y = -2; p.lean = -1; break; }
      case SIGH: p.gx = p.gy = 0; p.top[0] = p.top[1] = 0.42f; if (t < 1.1f) { p.h = 35 + 5 * soft(t); p.y = -3; } else if (t < 2) { p.h = 28; p.y = 5; oh_(p, 3.5f, 0.2f, 21); } else { p.y = 3; p.gx = 8 * w_(0.35f); mouth_(p, 6, -1.6f); } break;
      // ---- games
      case BALL: {                                                             // the ball jumps on its head, until it does not. v: which jump, from, to, where it is
        const float T = 0.76f, N = 4 + (int) (r_[0] * 5); const int k = (int) (t / T); const float u = t / T - k, end = N * T; const bool back = r_[1] < 0.55f; p.z = 0.62f; p.py = 14;
        if (k != (int) v_[0]) { v_[0] = k; v_[1] = v_[2]; if (k < N) v_[2] = rnd() * 60 - 30; if (k == N) v_[3] = v_[1] > 0 ? 1 : -1; }
        if (k < N) { v_[4] = mix(v_[1], v_[2], u); v_[5] = 30 - 19 * arc(u); p.px = mix(v_[1], v_[2], soft(u * 1.15f)); p.gx = (v_[4] - p.px) * 0.4f; p.gy = -7 + 3 * arc(u); if (u < 0.16f || u > 0.93f) { p.h = 28; p.w = 28; p.y = 3; } else p.y = -3 * arc(u); if (k == N - 1) { p.px = mix(v_[1], v_[2] - (v_[2] > 0 ? 34 : -34), soft(u)); } }
        else { const float q = t - end; if (q < 0.05f) v_[6] = p.px = v_[2] - (v_[2] > 0 ? 34 : -34), v_[7] = v_[2]; p.px = v_[6]; const float d = v_[7] > v_[6] ? 1 : -1; v_[4] = v_[7] + d * 34 * q; v_[5] = 53 - 23 * expf(-1.3f * q) * fabsf(cosf(q * 4.2f)); p.py = 7; if (q < 1.5f) { p.gx = d * 10; p.gy = 3; oh_(p, 4, 0.4f); } else if (q < 2.7f || !back) { p.gx = 0; p.top[0] = p.top[1] = 0.25f; p.tilt = -0.6f; mouth_(p, 6, -3); v_[4] = 200; } else { v_[4] = v_[7] + d * 60 * std::max(0.0f, 1 - (q - 2.7f) / 1.1f) + d * -8; v_[5] = 53; p.gx = d * 8 * (q < 3.6f); p.px = v_[6]; if (q > 3.5f) { both = ARCH; p.y = -8 * fabsf(w_(1.6f)); mouth_(p, 8, 4.5f); } } if (q > 5) s = 99; }
        break; }
      case PONG: {                                                             // ping-pong: the eyes are the bats. v: ball x, y, how fast, points of both, who waits
        p.gx = p.gy = 0; if (t < 0.8f || t > 20.6f) break; const float q = soft((t - 0.8f) / 0.5f); p.w = 8; p.h = 19; p.r = 4; p.ex[0] = -34 * q; p.ex[1] = 34 * q; p.y = 0;
        if (v_[0] < 0) { v_[0] = 1.5f; v_[1] = 64; v_[2] = 31; v_[3] = r_[0] < 0.5f ? 84 : -84; v_[4] = r_[1] * 60 - 30; v_[8] = v_[9] = 31; }
        if (v_[0] > 0) { v_[0] = std::max(0.0f, v_[0] - dt); if (v_[7]) { const int g = v_[7] > 0; p.ey[g] = -6 * fabsf(w_(2)) ; } } else {
          v_[1] += v_[3] * dt; v_[2] += v_[4] * dt; if (v_[2] < 11) { v_[2] = 22 - v_[2]; v_[4] = fabsf(v_[4]); } if (v_[2] > 53) { v_[2] = 106 - v_[2]; v_[4] = -fabsf(v_[4]); }
          const int g = v_[3] > 0; if ((g && v_[1] > 111) || (!g && v_[1] < 17)) { if (fabsf(v_[2] - v_[8 + g]) < 12) { v_[1] = g ? 111 : 17; v_[3] = -v_[3] * 1.05f; v_[4] = v_[4] * 0.6f + (v_[2] - v_[8 + g]) * 3 + rnd() * 24 - 12; v_[12] = 0.14f; v_[13] = g; } else if (v_[1] > 128 || v_[1] < 0) { v_[5 + !g]++; v_[7] = g ? -1 : 1; v_[0] = 1.2f; v_[1] = 64; v_[2] = 31; v_[3] = g ? -84 : 84; v_[4] = rnd() * 60 - 30; v_[10] = v_[11] = 0; if (v_[5] >= 3 || v_[6] >= 3) { s = 20.2f; v_[0] = 9; } } }
        }
        for (int g = 0; g < 2; g++) { const bool mine = g ? v_[3] > 0 : v_[3] < 0; if (mine && fabsf(v_[1] - 64) < 6) v_[10 + g] = (rnd() - 0.5f) * (rnd() < 0.34f ? 42 : 14); const float to = mine ? v_[2] + v_[10 + g] : 31, d = to - v_[8 + g]; v_[8 + g] += std::max(-88 * dt, std::min(88 * dt, d)); v_[8 + g] = std::max(17.0f, std::min(48.0f, v_[8 + g])); p.ey[g] += v_[8 + g] - 31; } if (v_[12] > 0) { v_[12] -= dt; p.ex[(int) v_[13]] += v_[13] ? -3 : 3; }
        break; }
      case GUM: { p.px = -17 * soft(t / 0.5f) * (1 - soft((t - 5.8f) / 0.5f)); p.gx = 2; const float q = soft((t - 0.9f) / 2.5f); v_[1] = in_(0.9f, 3.5f) ? 2 + 13 * q + 0.6f * w_(3) : 0; if (t < 0.9f) { p.gx = p.gy = 0; p.ms = 1; p.open = 0.18f + 0.15f * fabsf(w_(2.6f)); p.mw = 5; } else if (t < 3.5f) { p.gap = 20 - 4 * q; p.gx = 4; p.gy = 5 * q; p.h = 33; oh_(p, 3, 0.1f, 22); p.y = -5; } else if (t < 4.5f) { p.w = 28; p.h = 40; p.r = 14; p.gx = 0; p.gy = 0; p.y = -4; oh_(p, 4, 0.4f, 24); } else { both = ARCH; p.gx = 0; p.gy = 0; p.y = -5 - 2 * fabsf(w_(2.6f)); p.ms = 1; p.open = 0.5f + 0.4f * fabsf(w_(2.6f)); p.mw = 9; p.my = 21; } break; }
      case SOAP: { p.px = -20 * soft(t / 0.5f) * (1 - soft((t - 7.2f) / 0.5f)); p.z = 0.86f; const float a = fmodf(t, 0.8f); p.gx = 9; p.gy = t < 4.6f ? 1 : -5; if (t > 0.5f && t < 4.6f) { oh_(p, 2.8f, a < 0.4f ? 0.2f : 0.08f, 21); p.y = a < 0.4f ? -4 : -2; } else if (t > 6.2f) { both = ARCH; mouth_(p, 8, 4.5f); p.gx = 0; p.gy = 0; } else mouth_(p, 5, 3); break; }
      case YOYO: { p.z = 0.72f; p.px = -24; p.py = 3; float y; if (t < 6.2f) { const float u = fmodf(t, 1.24f) / 1.24f; y = 14 + 36 * powf(std::max(0.0f, sinf(u * 3.1416f)), 0.7f); v_[1] = 98; v_[2] = y; } else { const float a = (t - 6.2f) * 6.2831853f / 0.95f; v_[1] = 98 - 21 * sinf(a); v_[2] = 31 - 19 * cosf(a); if (t > 8.1f) { v_[1] = 98; v_[2] = 14; both = ARCH; mouth_(p, 8, 4.5f); } } p.gx = 8 + (v_[1] - 98) * 0.14f; p.gy = (v_[2] - 31) * 0.36f; if (t <= 8.1f) mouth_(p, 5, t > 6.2f ? 0 : 3); break; }
      case TOWER: {                                                            // builds a tower. v: how many blocks, then how far each one is to the side
        p.z = 0.56f; p.px = -35; p.py = 9; const int k = std::min(6, (int) (t / 1.15f)); const float q = t - 6.9f; if (k != (int) v_[0]) { v_[0] = k; if (k < 6) v_[1 + k] = rnd() * 7 - 3.5f; }
        if (q < 0) { const float u = fmodf(t, 1.15f) / 0.55f; p.gx = 10; p.gy = u < 1 ? -8 + (14 - k * 2) * u : 0; p.y = u > 1 && u < 1.25f ? -3 : 0; mouth_(p, 5, 2.5f); } else if (q < 1.7f) { p.gx = 10 + 2.5f * w_(1.1f); p.gy = -2; p.h = 40; p.w = 28; oh_(p, 3, 0.2f); } else if (q < 2.7f) { p.gx = 9; p.gy = 4; p.h = 40; p.w = 28; p.y = -4; oh_(p, 6, 0.8f); } else if (r_[0] < 0.6f) { both = ARCH; p.y = -4 * fabsf(w_(2.4f)); p.ms = 1; p.open = 0.6f; p.mw = 9; p.my = 21; } else { p.tilt = -0.9f; p.top[0] = p.top[1] = 0.25f; mouth_(p, 7, -4); } break; }
      case PLANE: { const float u = t / 6.0f, d = r_[0] < 0.5f ? 1 : -1; float x, y; const float a = unit((u - 0.4f) / 0.24f) * 6.2831853f, run = u < 0.4f ? u / 0.4f * 0.5f : u < 0.64f ? 0.5f : 0.5f + (u - 0.64f) / 0.36f * 0.5f; x = -14 + 156 * run + 13 * sinf(a); y = 30 + 9 * sinf(run * 9) - 13 * (1 - cosf(a)) * 0.9f; if (d < 0) x = 128 - x; v_[3] = v_[1]; v_[4] = v_[2]; v_[1] = x; v_[2] = y; p.gx = (x - 64) * 0.2f; p.gy = (y - 30) * 0.3f; p.lean = p.gx * 0.2f; if (u > 0.4f && u < 0.7f) oh_(p, 4, 0.35f); else if (u > 0.95f) both = ARCH; break; }
      case FISHING: { p.z = 0.56f; p.px = -38; p.py = 5; const float b = 3.5f + 3 * r_[0], q = t - b; p.gx = 9; p.gy = 5; if (q < 0) { p.top[0] = p.top[1] = 0.2f + 0.25f * soft((t - 2) / 3); p.y = w_(0.3f); mouth_(p, 5, 0); } else if (q < 0.9f) { p.h = 41; p.w = 28; oh_(p, 3, 0.2f); } else if (q < 2) { p.gy = -6 * arc(q - 0.9f) + 2; p.gx = 9 - 6 * unit(q - 1); p.lean = -4; p.ms = 1; p.open = 0.5f; } else if (r_[1] < 0.6f) { both = r_[1] < 0.2f ? STAR : ARCH; p.gx = p.gy = 0; p.y = -6 * fabsf(w_(1.5f)) * (q < 4.5f); mouth_(p, 9, 5, 21); } else { p.gx = 8; p.gy = 0; p.top[0] = p.top[1] = 0.4f; mouth_(p, 7, -2.5f); } if (q > 5.2f) s = 99; break; }
      case BOOK: { p.z = 0.8f; p.py = -11; const float u = fmodf(t, 5.2f); const int k = (int) (t / 5.2f); if (t > 15.8f) { p.gx = p.gy = 0; both = ARCH; mouth_(p, 7, 4); break; } p.gy = 7; p.top[0] = p.top[1] = 0.30f + 0.05f * k; if (u < 4.4f) p.gx = -9 + 18 * fmodf(u, 1.1f) / 1.1f; else { p.gx = 0; p.gy = 5; const float r = r_[2 + k]; if (r < 0.3f) both = ARCH; else if (r < 0.55f) { p.top[0] = p.top[1] = 0; p.h = 41; oh_(p, 3, 0.2f, 21); } else if (r < 0.75f) p.top[0] = 0; } break; }
      case GAME: { p.z = 0.86f; p.py = -8; p.gy = 7; p.gx = 3 * sinf(t * 1.7f); if (t < 9.4f) { p.top[0] = p.top[1] = 0.28f; p.lean = 3 * sinf(t * 1.3f) * soft(t / 3); p.x = t > 5 ? 0.8f * sinf(t * 45) : 0; mouth_(p, 5, t > 5 ? 0 : 2, 21); p.tongue = in_(3, 5); } else { p.gx = p.gy = 0; if (r_[0] < 0.55f) { both = STAR; p.y = -7 * fabsf(w_(1.8f)); p.ms = 1; p.open = 0.6f; p.mw = 9; p.my = 21; } else { p.tilt = 1; p.top[0] = p.top[1] = 0.2f; p.x = 1.2f * sinf(t * 55); mouth_(p, 7, -3); } } break; }
      case PEEK: p.gx = p.gy = 0; if (t < 1.7f) { p.py = 46 * soft(t / 0.5f); } else if (t < 3.6f) { p.py = 33; p.gx = t < 2.5f ? -12 : 12; } else if (t < 4.7f) p.py = 46; else { p.py = -1; if (t < 5.3f) { p.h = 41; p.w = 28; oh_(p, 7, 0.8f, 23); } else { both = ARCH; p.y = -5 - 2 * fabsf(w_(2.6f)); p.ms = 1; p.open = 0.5f + 0.4f * fabsf(w_(2.6f)); p.mw = 9; p.my = 21; } } break;                                             // peekaboo
      case WALK: { const float d = r_[0] < 0.5f ? 1 : -1, j = -6 * fabsf(w_(1.7f)); p.gy = 0; if (t < 1.6f) { p.px = d * 100 * soft(t / 1.6f); p.gx = d * 9; p.y = j; } else if (t < 3) { p.px = d < 0 ? 104 : -104; p.gx = 0; } else if (t < 4.6f) { p.px = -d * 74; p.gx = d * 10; } else { p.px = -d * 74 * (1 - soft((t - 4.6f) / 1.5f)); p.gx = t < 6 ? d * 9 : 0; p.y = t < 6.1f ? j : 0; } break; }          // goes out on one side and comes back on the other
      case LIFT: { p.z = 0.64f; p.py = 13; p.gx = p.gy = 0; const float u = fmodf(t, 2.7f); if (t > 8.1f) { p.top[0] = p.top[1] = 0.28f; p.low = 0.2f; p.y = -4; mouth_(p, 9, 4.5f); p.lean = 2 * w_(0.6f); v_[1] = 53; break; } v_[1] = u < 0.5f ? 53 : u < 1.5f ? mix(53, 12, soft((u - 0.5f))) : u < 1.95f ? 12 : mix(12, 53, unit((u - 1.95f) / 0.18f)); if (u > 0.4f && u < 1.95f) { both = SQUEEZE; p.x = 1.2f * sinf(t * 50); p.sweat = 1; p.ms = 1; p.zig = 1; p.mw = 7; } else if (u >= 1.95f) { p.y = u < 2.3f ? 3 : 0; oh_(p, 4, 0.3f + 0.2f * w_(2)); shake_ = u > 2.12f && u < 2.3f ? 2 : 0; p.top[0] = p.top[1] = 0.2f; } break; }
      case ROPE: { p.z = 0.6f; p.gx = p.gy = 0; const float b = in.music ? in.beat : t * 1.55f + 0.12f * t * t; v_[1] = b * 6.2831853f; const float q = std::max(0.0f, cosf(v_[1])); if (t < 7.6f) { p.py = 11 - 11 * q * q; p.h = q < 0.1f ? 30 : 36; if (t > 1.5f) both = q > 0.5f ? ARCH : OPEN; mouth_(p, 7, 4); } else { v_[1] = 0; p.py = 12; both = r_[0] < 0.5f ? DIZZY : ARCH; p.lean = 3 * w_(0.9f); mouth_(p, 7, 3); } break; }
      case JUGGLE: { p.z = 0.6f; p.py = 14; v_[1] = (in.music ? in.beat : t * 1.5f) * 0.5f; if (t < 7.2f) { p.gx = 6 * sinf(v_[1] * 6.2831853f * 1.5f); p.gy = -6; mouth_(p, 5, 2); p.tongue = t > 2; } else { p.gx = 0; p.gy = t < 8 ? 5 : 0; if (t < 8.2f) oh_(p, 4, 0.4f); else { p.blush = 1; mouth_(p, 6, 3); } } break; }
      case FOG: { p.z = 0.56f; p.px = -36; p.py = 3; p.gx = 10; p.gy = 0; if (t < 2) { oh_(p, 5, 0.35f + 0.25f * soft(t), 22); p.top[0] = p.top[1] = 0.2f; } else if (t < 6.2f) { const float a = (t - 2) * 2.4f; p.gx = 10 + 3 * cosf(a); p.gy = 5 * sinf(a); mouth_(p, 5, 2); p.tongue = 1; } else if (t < 8.4f) { both = ARCH; p.gx = 6; p.lean = 2 * w_(0.7f); mouth_(p, 8, 4.5f); } else { p.gx = 10; p.gy = -4 + 8 * unit((t - 8.4f) / 1.2f); mouth_(p, 5, 2); } break; }
      case MOUSE: { const float d = r_[0] < 0.5f ? 1 : -1; float x = t < 1.6f ? -10 + 50 * soft(t / 1.6f) : t < 3 ? 40 : t < 4.6f ? 40 + 100 * (t - 3) / 1.6f : 150; if (d < 0) x = 128 - x; v_[1] = x; v_[2] = t < 1.6f || t > 3; p.gx = std::max(-13.0f, std::min(13.0f, (x - 64) * 0.24f)); p.gy = 8; p.z = 0.82f; p.py = -7; if (in_(3, 4.4f)) { const float q = arc((t - 3) / 0.8f); p.y = -12 * q; p.h = 40; oh_(p, 4, 0.35f); } else if (t > 4.8f) { p.gx = d * 13; p.gy = 2; p.ask = 1; } else p.h = 33; break; }
      case DRUM: { p.gx = p.gy = 0; const float b = in.music ? in.beat * 2 : t * 5; const bool a = (int) b & 1; const float q = 1 - fmodf(b, 1); if (t < 4.2f) { p.ey[a] = -9 * q; p.ey[!a] = 2; p.h = 31; mouth_(p, 7, 3.5f, 21); p.notes = 1; } else { both = STAR; p.y = -5; mouth_(p, 9, 5, 21); } break; }
      // ---- quiet things, at their time
      case TEA: { p.z = 0.8f; p.px = -18; const float u = t < 6 ? t : t - 5; const bool sip = u > 1.8f && u < 3.6f && t < 10.6f; v_[1] = t > 11 ? 0 : soft((u - 1.2f) / 0.6f) * (1 - soft((u - 3.6f) / 0.6f)); p.gx = u < 1.2f ? 9 : 3; p.gy = u < 1.2f ? 5 : 2; if (sip) { both = SHUT; p.gx = 0; p.y = -3; } else if (u > 3.6f && u < 5.4f) { both = ARCH; p.gx = 0; p.gy = 0; mouth_(p, 8, 4.5f); p.blush = 1; } break; }
      case SNACK: { p.z = 0.8f; p.px = -18; const float u = t - 1.2f; const int k = u < 0 ? 0 : std::min(4, (int) (u / 1.55f) + 1); const float a = u < 0 ? 0 : fmodf(u, 1.55f); v_[1] = k; v_[2] = u > 0 && u < 6.2f && a < 0.25f; p.gx = 7; p.gy = 3; if (u < 0) { p.h = 38; p.tongue = 1; mouth_(p, 7, 3.5f); } else if (u < 6.2f) { if (a < 0.25f) { p.x = 6; p.ms = 1; p.open = 0.9f; p.mw = 9; } else { both = SHUT; p.ms = 1; p.open = 0.15f + 0.15f * fabsf(w_(3)); p.mw = 6; p.cheeks = 0.45f; } } else { both = ARCH; p.gx = 0; p.gy = 0; p.tongue = 1; mouth_(p, 8, 4); } break; }
      case STARS: { p.z = 0.78f; p.py = 11; p.gx = 6 * sinf(t * 0.8f); p.gy = -7; const float q = t - 4 - 1.5f * r_[0]; v_[1] = q; if (q > 0 && q < 0.8f) { p.gx = 12 - 26 * q; p.h = 39; oh_(p, 3.5f, 0.3f); } else if (q > 1.2f && q < 3.4f) { both = SHUT; p.gx = p.gy = 0; mouth_(p, 7, 4); p.hearts = q > 1.8f; } else mouth_(p, 5, 2.5f); break; }
      case FAN: { const float a = t * (2.2f + 0.7f * t); p.py = 7; p.z = 0.84f; if (t < 4.6f) { p.gx = 11 * sinf(a); p.gy = -6 - 4 * cosf(a); } else if (t < 6.4f) { both = DIZZY; p.lean = 5 * w_(0.7f); p.ms = 1; p.zig = 1; p.mw = 7; } else { p.gx = p.gy = 0; p.x = 2 * sinf(t * 40) * (7.4f - t); } break; }
      // ---- for a reason
      case GREET: p.gx = p.gy = 0; if (t < 0.6f) { p.h = 41; p.w = 28; p.y = -5; oh_(p, 5, 0.5f, 24); } else { both = ARCH; p.y = -4 - 7 * fabsf(w_(1.5f)); p.ms = 1; p.open = 0.65f; p.mw = 10; p.my = 21; p.hearts = 1; } break;
      case WHO: p.h = 38; p.gy = 0; p.gx = t < 1.2f ? -13 : t < 2.3f ? 13 : 0; p.ask = t > 0.5f; if (t > 2.3f) p.lean = 4; break;
      case FIREWORK: p.z = 0.6f; p.py = 15; p.gx = 8 * sinf(t * 1.4f); p.gy = -7; if ((int) (t / 2.5f) % 2) both = STAR; else both = OPEN; p.y = -3 * fabsf(w_(0.9f)); p.ms = 1; p.open = 0.5f; p.mw = 8; p.my = 21; break;
      default: break;
    }
    want[0] = want[1] = both;
  }

  // ---- small helpers for drawing
  static void ring(Canvas &c, float x, float y, float r, float thick = 1, bool on = true) {
#ifdef ROWLET_SCALE                                                              // on the phone with smooth edges
    c.bow(x, y, r - (thick - 1) / 2, r - (thick - 1) / 2, 0, 1, thick + 0.2f, on); return;
#endif
    const int n = std::max(8, (int) (r * 8)); for (int i = 0; i < n; i++) { const float a = i * 6.2831853f / n, C = cosf(a), S = sinf(a); for (float q = 0; q < thick; q += 0.7f) c.dot((int) lroundf(x + (r - q) * C), (int) lroundf(y + (r - q) * S), on); } }
  static void rays(Canvas &c, float x, float y, float a, float b, int n = 8, float turn = 0) { for (int i = 0; i < n; i++) { const float q = (i + turn) * 6.2831853f / n; c.line((int) lroundf(x + a * cosf(q)), (int) lroundf(y + a * sinf(q)), (int) lroundf(x + b * cosf(q)), (int) lroundf(y + b * sinf(q))); } }
  static void star(Canvas &c, float x, float y, float r, bool on = true) {
#ifdef ROWLET_SCALE
    c.rows(y - r - 0.5f, y + r + 0.5f, [&](float v, float &a, float &b) { const float k = 1 - fabsf(v * 2 - 1), w = (r + 0.5f) * k * k; a = x - w; b = x + w; }, on); return;
#endif
    for (int j = (int) -r; j <= (int) r; j++) { const float k = 1 - fabsf(j) / (r + 0.01f); const int w = (int) lroundf(r * k * k); c.row((int) lroundf(x) - w, (int) lroundf(x) + w, (int) lroundf(y) + j, on); } }      // four points, like a sparkle
  static void note(Canvas &c, int x, int y, bool two = false) { c.oval(x, y, 2.4f, 1.8f); c.box(x + 2, y - 8, 1, 8); if (two) { c.oval(x + 7, y - 1, 2.4f, 1.8f); c.box(x + 9, y - 9, 1, 8); c.line(x + 2, y - 8, x + 9, y - 9); c.line(x + 2, y - 7, x + 9, y - 8); } else { c.line(x + 2, y - 8, x + 5, y - 6); c.line(x + 2, y - 7, x + 5, y - 5); } }
  friend class Face;
};

inline void Life::props(Canvas &c, bool front, const float *ex, const float *ey, float mx, float my, float z, uint32_t now) const {
  const float t = s; auto L = [&](float a, float b, float x, float y) { c.line((int) lroundf(a), (int) lroundf(b), (int) lroundf(x), (int) lroundf(y)); };
  if (!front) {                                                                // behind the eyes
    if (id == STARS) { for (int i = 0; i < 15; i++) { const int x = 4 + (i * 53 + 17) % 121, y = 8 + (i * 29) % 26; const float q = sinf(t * 2.3f + i * 1.9f); if (q > -0.5f) c.dot(x, y); if (q > 0.75f) { c.row(x - 1, x + 1, y); c.dot(x, y - 1); c.dot(x, y + 1); } } const float q = v_[1]; if (q > 0 && q < 0.7f) { const float x = 118 - 105 * q, y = 9 + 24 * q; L(x, y, x + 16 * unit(q * 5), y - 4 * unit(q * 5)); L(x, y + 1, x + 9 * unit(q * 5), y - 1); c.disc(x, y, 1.6f); } }
    if (id == ROPE && cosf(v_[1]) < 0.05f && t < 7.6f) { const float a = 33 * -cosf(v_[1]); for (int i = -30; i <= 30; i++) { const float u = i / 30.0f; c.disc(64 + i, 43 - a * (1 - u * u), 0.7f); } }
    if (id == FIREWORK) for (int i = 0; i < 4; i++) { const float u = fmodf(t * 0.62f + i * 0.27f, 1); const int k = (int) (t * 0.62f + i * 0.27f) * 7 + i * 3, x = 12 + (k * 37) % 105, y = 14 + (k * 23) % 17; if (u < 0.3f) L(x, 56 - (56 - y) * u / 0.3f, x, 60 - (56 - y) * u / 0.3f); else { const float q = (u - 0.3f) / 0.7f, r = 15 * sqrtf(q); for (int j = 0; j < 12; j++) { const float a = j * 0.5236f + k; if (q < 0.5f) L(x + r * 0.6f * cosf(a), y + r * 0.6f * sinf(a) + 4 * q * q, x + r * cosf(a), y + r * sinf(a) + 5 * q * q); else if ((j + (int) (now / 60)) % 2) c.dot((int) (x + r * cosf(a)), (int) (y + r * sinf(a) + 9 * q * q)); } } }
    if (id == FAN && t < 6.4f) { const float a = t * (2.2f + 0.7f * t); c.box(63, 6, 2, 4); for (int i = 0; i < 3; i++) { const float q = a + i * 2.0944f, x = 25 * sinf(q), y = 4.5f * cosf(q); for (float k = 0.15f; k <= 1; k += 0.04f) c.disc(64 + x * k, 12 + y * k, 0.8f + 0.9f * k); } c.disc(64, 12, 2.6f); }
    if (id == FOG && t < 9.8f) {                                               // breath on the glass, a picture drawn with the finger, and wiped away
      const float r = 24 * soft((t - 0.4f) / 1.7f), wipe = t < 8.4f ? 0 : 62 * (t - 8.4f) / 1.2f; for (int y = 7; y < 57; y++) for (int x = 60; x < 128; x++) { const float d = sqrtf((x - 95) * (x - 95) * 0.72f + (y - 32) * (y - 32)); if (d < r && x > 64 + wipe && ((x + y) & 1) && (d < r - 4 || (x * 7 + y * 5) % 3)) c.dot(x, y); }
      if (t > 2.2f && t < 8.4f) { const float q = (t - 2.2f) / 3.6f; auto rub = [&](float x, float y) { c.disc(x, y, 1.7f, false); }; if (r_[0] < 0.5f) { for (int i = 0; i < 40; i++) if (i / 40.0f < q * 1.6f) rub(95 + 15 * cosf(i * 0.157f - 1.57f), 32 + 15 * sinf(i * 0.157f - 1.57f)); if (q > 0.65f) for (int i = 0; i < 4; i++) rub(90, 26 + i); if (q > 0.72f) for (int i = 0; i < 4; i++) rub(100, 26 + i); if (q > 0.8f) for (int i = 0; i < 14; i++) if (i / 14.0f < (q - 0.8f) * 6) rub(95 - 8 * cosf(i * 0.2417f), 35 + 6 * sinf(i * 0.2417f)); } else for (int i = 0; i < 60; i++) if (i / 60.0f < q) { const float a = i * 0.10472f, w = sinf(a); rub(95 + 15 * w * w * w, 31 - (12 * cosf(a) - 5 * cosf(2 * a) - 2 * cosf(3 * a) - cosf(4 * a))); } }
      if (wipe) c.box((int) (62 + wipe), 9, 3, 46); }
    return;
  }
  switch (id) {
    case FLY: if (t < 4.2f) { const int x = 64 + (int) v_[1], y = 31 + (int) v_[2], w = (now / 60) % 2; c.disc(x, y, 3.4f, false); c.row(x - 1, x + 1, y); c.dot(x - 1, y - 1 - w); c.dot(x + 2, y - 1 - w); } break;
    case PUFF: if (in_(2.7f, 3.3f)) { const float q = (t - 2.7f) / 0.6f; for (int i = -1; i <= 1; i++) L(mx + 8 + 16 * q, my + i * (3 + 5 * q), mx + 13 + 20 * q, my + i * (4 + 7 * q)); for (int i = -1; i <= 1; i++) L(mx - 8 - 16 * q, my + i * (3 + 5 * q), mx - 13 - 20 * q, my + i * (4 + 7 * q)); } break;
    case FISHFACE: for (int i = 0; i < 3; i++) { const float u = fmodf(t * 0.5f + i * 0.33f, 1); ring(c, mx + 9 + 4 * sinf(u * 9 + i), my - 3 - u * 32, 1.5f + 1.6f * u, 1); } break;
    case STARE: if (in_(1.5f, 2.3f) && fabsf(w_(2)) > 0.6f) { rays(c, 64, 50, 3, 7, 7); } break;
    case SPARK: if (in_(0.4f, 1.5f)) { const float q = arc((t - 0.4f) / 1.1f); star(c, ex[1] + 17 * z, ey[1] - 15 * z, 7 * q); } break;
    case KISS: if (in_(1.2f, 3)) { const float q = (t - 1.2f) / 1.8f; const float x = mx + 8 + 34 * q + 3 * sinf(q * 9), y = my - 2 - 24 * q, r = 2.4f + 4 * q; c.heart(x, y, r + 1.8f, false); c.heart(x, y, r); } break;
    case SNEEZE: if (in_(2.5f, 3)) { const float q = (t - 2.5f) / 0.5f; for (int i = 0; i < 13; i++) { const float a = (i - 6) * 0.17f, r = 6 + (20 + (i * 7) % 12) * q; c.box((int) (mx + r * sinf(a) * 2), (int) (my + 3 + r * cosf(a) * 0.4f), 2 - (q > 0.6f), 2 - (q > 0.6f)); } } break;
    case SHADES: { const float y = -44 * (1 - soft((t - 0.4f) / 0.7f)) - 44 * soft((t - 4.9f) / 0.6f); if (t < 0.4f) break; if (y > -16) for (int i = 0; i < 2; i++) c.rbox(ex[i], ey[i] + std::max(0.0f, y), 30, 40, 6, false); for (int i = 0; i < 2; i++) { const float x = ex[i];
#ifdef ROWLET_SCALE
      { const float Y = ey[i] + y, g = fmodf(t * 0.8f, 2) * 40 - 20; auto glass = [&](float more, bool on) { c.rows(Y - 10.5f - more, Y + 10.5f + more, [&](float v, float &a, float &b) { const float h = 10.5f + more, j = v * 2 * h - h, w = 15.5f + more - (j > 0 ? j * j * 0.055f : 0), d = std::min(j + h, h - j), r = j < 0 ? 2.5f : 5.0f, q = d < r ? r - sqrtf(std::max(0.0f, r * r - (r - d) * (r - d))) : 0; a = x - w + q; b = x + w - q; }, on); }; glass(1.6f, false); glass(0, true);
        for (int m = 0; m < 2; m++) { const float k = x + g + (m ? 4.5f : 1); c.rows(Y - 8, Y + 7.5f, [&](float v, float &a, float &b) { const float q = k - (v * 15.5f - 8) * 0.8f, w = m ? 0.8f : 1.5f; a = std::max(x - 13.0f, q - w); b = std::min(x + 13.0f, q + w); }, false); } }
      if (false)
#endif
      { for (int j = -12; j <= 12; j++) { const float w = 17 - (j > 0 ? j * j * 0.05f : 0); c.row((int) (x - w - 1), (int) (x + w + 1), (int) (ey[i] + y) + j, false); } for (int j = -10; j <= 10; j++) { const float w = 15.5f - (j > 0 ? j * j * 0.055f : 0) - (j < -8 ? 1 : 0); c.row((int) (x - w), (int) (x + w), (int) (ey[i] + y) + j); } const float g = fmodf(t * 0.8f, 2) * 40 - 20; for (int j = -8; j <= 7; j++) { const int k = (int) (x + g - j * 0.8f); for (int m = 0; m < 6; m++) if (m != 3 && k + m > x - 14 && k + m < x + 14) c.dot(k + m, (int) (ey[i] + y) + j, false); } } } c.box((int) ex[0], (int) ((ey[0] + ey[1]) / 2 + y) - 10, (int) (ex[1] - ex[0]), 4); break; }
    case SELFIE: { if (t < 3.3f) { const int o = (int) (3 * (1 - soft(t))); for (int k = 0; k < 4; k++) { const int x = k & 1 ? 118 + o : 9 - o, y = k & 2 ? 55 + o : 9 - o, d = k & 1 ? -1 : 1, e = k & 2 ? -1 : 1; c.line(x, y, x + 9 * d, y); c.line(x, y, x, y + 7 * e); c.line(x, y + e, x + 9 * d, y + e); c.line(x + d, y, x + d, y + 7 * e); } if ((int) (t * 2.5f) % 2) c.disc(115, 13, 1.8f); } else if (t < 3.42f && !in.night) c.box(0, 6, 128, 52); else if (t < 3.7f) for (int y = 6; y < 58; y++) for (int x = (y & 1); x < 128; x += 2 + 2 * (t > 3.56f)) c.dot(x, y); break; }
    case MAGNIFY: { const float q = soft(t / 0.6f) * (1 - soft((t - 6.2f) / 0.5f)); if (q < 0.3f) break; const float x = ex[1], y = ey[1] + 60 * (1 - q); ring(c, x, y, 24.5f, 2.6f); for (int i = 0; i < 5; i++) L(x + 17 + i * 0.7f, y + 18 - i * 0.7f, x + 29 + i * 0.7f, y + 31 - i * 0.7f); break; }
    case BALL: if (v_[4] < 140) { const float x = 64 + v_[4]; c.disc(x, v_[5], 5.2f, false); c.disc(x, v_[5], 4.3f); const float a = t * 5; c.disc(x + 1.6f * cosf(a), v_[5] + 1.6f * sinf(a), 0.9f, false); } break;
    case PONG: if (t > 1 && t < 20.4f) { for (int y = 14; y < 56; y += 6) c.box(63, y, 2, 3); char a[8]; snprintf(a, 8, "%d:%d", (int) v_[5], (int) v_[6]); c.text(TINY, 64, 7, a, 0); if (v_[0] <= 0 || (now / 140) % 2) c.box((int) v_[1] - 2, (int) v_[2] - 2, 4, 4); } break;
    case GUM: { const float r = v_[1]; if (r > 0.5f) { const float x = mx + 2 + r, y = my + 1; c.disc(x, y, r + 1, false); ring(c, x, y, r, 1.4f); c.bow(x, y, r * 0.62f, r * 0.62f, 0.56f, 0.7f, 2); } else if (in_(3.5f, 3.75f)) rays(c, mx + 17, my, 6 + 40 * (t - 3.5f), 13 + 50 * (t - 3.5f), 10); if (in_(3.6f, 4.9f)) { for (int i = 0; i < 4; i++) c.disc(mx - 7 + i * 6, my - 7 + (i * 5) % 7, 1.4f + (i & 1), false); for (int i = 0; i < 6; i++) c.dot((int) (mx - 9 + i * 3.6f), (int) (my + 8 - fabsf(i - 2.5f))); } break; }
    case SOAP: for (int i = 0; i < 6; i++) { const float a = t - 0.6f - i * 0.8f, life = 2.5f + (i * 13 % 7) * 0.22f; if (a < 0) continue; const float r = std::min(1 + a * 6, 3.0f + (i * 5 % 4)), x = mx + 6 + a * (9 + i * 7 % 6), y = my - 3 - a * (8 + i * 3 % 4) + 2 * sinf(a * 3 + i); if (a < life) { ring(c, x, y, r, 1); c.dot((int) (x - r * 0.4f), (int) (y - r * 0.4f)); } else if (a < life + 0.18f) rays(c, x, y, r, r + 3, 6); } break;
    case YOYO: { const float x = v_[1], y = v_[2]; L(98, t > 6.2f && t < 8.1f ? 31 : 8, x, y); c.disc(x, y, 6.4f, false); c.disc(x, y, 5.5f); c.disc(x + 2.6f * cosf(t * 14), y + 2.6f * sinf(t * 14), 1, false); c.disc(x, y, 0.9f, false); break; }
    case TOWER: { const float q = t - 6.9f; const int k = (int) v_[0]; c.row(78, 114, 57); for (int i = 0; i <= std::min(5, k); i++) { const float u = unit((t - i * 1.15f) / 0.55f), w = 17 - i % 2 * 2; float x = 96 + v_[1 + i], y = mix(4, 53.5f - i * 7, u * u); if (q > 0 && q < 1.7f) x += (i + 1) * 0.55f * q * sinf(q * 7); if (q >= 1.7f) { const float e = q - 1.7f, d = r_[1] < 0.5f ? 1 : -1; x += d * (i * 9 - 4 * (i & 1)) * std::min(1.0f, e * 1.8f) * 0.8f; y = std::min(53.5f - (i * 11 % 3) * 2, y + 70 * e * e - 8 * e * i * 0.3f); } c.rbox(x, y, w, 6, 1.5f); if (i & 1) c.rbox(x, y, w - 4, 2, 0, false); } break; }
    case PLANE: { const float x = v_[1], y = v_[2], a = atan2f(y - v_[4], x - v_[3]), C = cosf(a), S = sinf(a); if (!v_[3] && !v_[4]) break; auto P = [&](float u, float v, float &X, float &Y) { X = x + u * C - v * S; Y = y + u * S + v * C; }; float ax, ay, bx, by, dx, dy, fx, fy; P(8, 0, ax, ay); P(-7, -5, bx, by); P(-4, 1, dx, dy); P(-6, 5, fx, fy); c.disc(x, y, 6, false); L(ax, ay, bx, by); L(bx, by, dx, dy); L(dx, dy, ax, ay); L(dx, dy, fx, fy); L(fx, fy, ax, ay); for (int i = 1; i < 5; i++) { P(-7 + i * 0.6f, -5 + i, bx, by); L(ax, ay, bx, by); } break; }
    case FISHING: {
      const float b = 3.5f + 3 * r_[0], q = t - b; c.box(0, 51, 46, 2); c.box(8, 53, 2, 5); c.box(36, 53, 2, 5); for (int x = 47; x < 128; x++) c.dot(x, 53 + (int) lroundf(1.2f * sinf(x * 0.35f + t * 2.4f))); const float tip = q > 0.9f ? 12 : q > 0 ? 24 + 2 * sinf(t * 30) : 18, up = q > 0.9f ? unit(q - 0.9f) : 0, X = mix(84, 62, up), Y = q > 0 && q < 0.9f ? 53 + 2 * sinf(t * 22) : mix(51, 26, soft(up)); L(38, 42, 80, tip); L(38, 43, 80, tip + 1); L(80, tip, X, Y);
      if (q < 0.9f) { c.disc(X, Y, 2.2f); if (q > 0) for (int s = -1; s <= 1; s += 2) c.bow(X, 53, 6 + 4 * fmodf(q * 3, 1), 2, s > 0 ? 0 : 0.5f, s > 0 ? 0.08f : 0.58f, 1); } else if (r_[1] < 0.2f) { star(c, X, Y + 6, 8 + 1.5f * sinf(t * 7)); } else if (r_[1] < 0.6f) { const float w = 1.5f * sinf(t * 16); c.oval(X, Y + 5, 4, 7); L(X - 4 + w, Y + 15, X, Y + 11); L(X + 4 + w, Y + 15, X, Y + 11); L(X - 4 + w, Y + 15, X + 4 + w, Y + 15); c.box((int) X - 3 + (int) w, (int) Y + 13, 6, 2); c.disc(X + 1, Y + 1, 0.8f, false); } else { c.box((int) X - 3, (int) Y + 1, 6, 11); c.rbox(X + 2, Y + 13, 12, 5, 2); }      // a star, a fish, or an old boot
      break; }
    case BOOK: if (t < 15.9f) { const float d = 22 * (1 - soft(t / 0.5f)) + 22 * soft((t - 15.3f) / 0.5f); for (int k = -1; k <= 1; k += 2) { L(64, 43 + d, 64 + k * 31, 40 + d); L(64 + k * 31, 40 + d, 64 + k * 31, 54 + d); L(64, 57 + d, 64 + k * 31, 54 + d); L(64, 58 + d, 64 + k * 31, 55 + d); for (int i = 0; i < 4; i++) L(64 + k * 5, 45.5f + i * 3 + d, 64 + k * (27 - (i * 7 % 3) * 4), 43.5f + i * 3 + d); } c.box(64, 43 + (int) d, 1, 15); const float u = fmodf(t, 5.2f); if (u > 4.4f) { const float q = (u - 4.4f) / 0.8f, x = 31 * cosf(q * 3.1416f), h = 9 * sinf(q * 3.1416f); L(64, 43 + d, 64 + x, 40 - h + d); L(64 + x, 40 - h + d, 64 + x, 54 - h + d); L(64, 57 + d, 64 + x, 54 - h + d); } } break;
    case GAME: { const float d = 24 * (1 - soft(t / 0.5f)) + 24 * soft((t - 9.2f) / 0.4f); const int y = 49 + (int) d; if (d > 23) break; c.rbox(64, y, 48, 15, 6); c.rbox(64, y, 20, 11, 1, false); c.box(46, y - 3, 2, 7, false); c.box(44, y - 1, 7, 2, false); const int k = (int) (t * 7); if (k % 3) c.disc(79, y + 2, 1.6f, false); if (k % 4) c.disc(84, y - 2, 1.6f, false); const int bx = 56 + (int) (t * 9) % 16; c.box(bx, y + 3, 2, 1); c.box(56 + (int) (8 + 7 * sinf(t * 1.7f)), y - 4 + k % 5, 1, 2); c.box(56 + (k * 5) % 15, y - 4, 2, 1); c.box(56 + (k * 3) % 14, y - 1, 1, 1); break; }
    case LIFT: { const float y = v_[1] ? v_[1] : 53; c.box(38, (int) y - 2, 52, 5, false); c.box(36, (int) y - 1, 56, 2); for (int k = -1; k <= 1; k += 2) { c.rbox(64 + k * 28, y - 0.5f, 7, 13, 2, false); c.rbox(64 + k * 28, y - 0.5f, 5, 12, 2); c.rbox(64 + k * 34, y - 0.5f, 4, 8, 1.5f); } if (t < 8.1f) { const float u = fmodf(t, 2.7f); if (u > 2.12f && u < 2.4f) for (int k = -1; k <= 1; k += 2) for (int i = 0; i < 3; i++) L(64 + k * (39 + i * 3), 55 - i * 2, 64 + k * (43 + i * 4), 53 - i * 3); } break; }
    case ROPE: { const float C = cosf(v_[1]); if (C >= 0.05f || t >= 7.6f) for (int i = -30; i <= 30; i++) { const float u = i / 30.0f; c.disc(64 + i, 43 + 13.5f * C * (1 - u * u), 0.7f); } for (int k = -1; k <= 1; k += 2) c.box(64 + k * 31 - 1, 39, 3, 7); break; }
    case JUGGLE: for (int i = 0; i < 3; i++) { float q = fmodf(v_[1] + i * 2 / 3.0f, 2), x, y; if (q < 1) { x = -21 + 42 * q; y = 33 - 24 * arc(q); } else { x = 21 - 42 * (q - 1); y = 33 - 24 * arc(q - 1); } if (t > 7.2f) { const float e = t - 7.2f; x = (i - 1) * (22 + 20 * e); y = std::min(53.0f, 14 + 90 * e * e); if (e > 0.66f) y = 53 - 9 * std::max(0.0f, sinf((e - 0.66f) * 8)) * expf(-2 * (e - 0.66f)); } c.disc(64 + x, y, 4, false); c.disc(64 + x, y, 3.2f); } break;
    case MOUSE: { const float x = v_[1]; if (x < -12 || x > 140) break; const int d = r_[0] < 0.5f ? 1 : -1, y = 54 - (v_[2] > 0 ? (int) (t * 12) % 2 : 0); c.oval(x + d, y - 1, 8, 5, false); c.oval(x, y, 5, 3); c.disc(x + d * 3, y - 3, 1.8f); c.dot((int) x + d * 6, y); c.dot((int) x + d * 4, y - 1, false); for (int i = 0; i < 8; i++) c.dot((int) x - d * (5 + i), y + 1 + (int) lroundf(1.4f * sinf(i * 0.9f + t * 9))); if (v_[2] > 0) { c.dot((int) x - 2 + (int) (t * 14) % 3, 57); c.dot((int) x + 3 - (int) (t * 14) % 3, 57); } break; }
    case TEA: { const float q = v_[1], x = mix(98, mx + 10, q), y = mix(46, my - 1, q); if (t > 11.2f) break; c.rbox(x, y, 18, 15, 3, false); c.rbox(x, y, 15, 13, 3); ring(c, x + 9, y - 1, 3.6f, 1.8f); c.box((int) x - 5, (int) y - 5, 11, 2, false); c.dot((int) x - 4, (int) y + 1, false); c.dot((int) x - 3, (int) y + 2, false); c.dot((int) x - 4, (int) y + 3, false); for (int i = -1; i <= 1; i++) for (int j = 0; j < 9; j++) if ((j + (int) (t * 9) + i * 2) % 7 < 5) c.dot((int) (x + i * 4 + 1.4f * sinf(j * 0.7f + t * 3 + i)), (int) y - 10 - j); break; }
    case SNACK: { const int k = (int) v_[1]; const float x = v_[2] > 0 ? 88 : 97, y = 38; if (k >= 4) { for (int i = 0; i < 5; i++) c.dot(86 + i * 4, 55 - (i & 1)); break; } c.disc(x, y, 12.5f, false); c.disc(x, y, 11); static const int8_t H[5][2] = {{3, -5}, {6, 2}, {0, 1}, {3, 7}, {-3, -4}}; for (auto &h : H) c.disc(x + h[0], y + h[1], 1.3f, false); for (int i = 0; i < k; i++) { c.disc(x - 11 + i * 6, y - 5, 5.4f, false); c.disc(x - 12 + i * 6, y + 2, 5.6f, false); c.disc(x - 11 + i * 6, y + 8, 5.4f, false); } if (v_[2] > 0) for (int i = 0; i < 4; i++) c.dot((int) x - 9 + i * 3 - k, 47 + (i * 5) % 6); break; }
    case FIREWORK: if (in.month == 1) { c.text(SMALL, 64, 7, (int) (t / 1.6f) % 2 ? "HAPPY NEW YEAR" : "2027", 0); } break;
    default: break;
  }
}

/// Every eight beats it takes another way to dance: quiet ones for calm music, wild ones for strong music
inline void Life::dance(float dt, uint32_t now, Pose &p, Look *want) {
  add = Swing(); const bool clear = in.sure > 0.13f; const float b = clear ? in.beat : now * 0.0011f, u = b - floorf(b), a = amp, pi = 3.1415927f; const int k = (int) floorf(b);
  amp += ((clear ? 0.5f + 0.75f * in.drive : 0.45f) - amp) * unit(dt / 0.8f);
  if (id) { s += dt; if (s >= act(id).s || (act(id).kind == PLAY && !in.music)) id = NONE; else { step_(dt, p, want); return; } }
  const int ph = clear ? k / 8 : (int) (now / 6000); if (ph != phrase_ || (in.wow && style != 14)) {
    phrase_ = ph; turns_++; static const uint8_t Q[3][9] = {{0, 1, 2, 0, 1, 12, 2, 0, 1}, {3, 4, 5, 6, 12, 2, 3, 13, 5}, {7, 8, 9, 10, 11, 12, 13, 14, 4}}; const int l = in.wow ? 2 : in.drive > 0.55f ? 2 : in.drive > 0.16f && clear ? 1 : 0;
    int n = style; for (int i = 0; i < 6 && n == style; i++) n = Q[l][(int) (rnd() * 9)]; style = in.wow ? 14 : n; side_ = rnd() < 0.5f ? 1 : -1;
    if (!in.wow && l && turns_ % 5 == 0) { static const uint8_t G[4] = {ROPE, JUGGLE, DRUM, SHADES}; const int g = G[(int) (rnd() * 4)]; for (uint8_t x : last_) if (x == g) return; start(g); return; }      // now and then it plays to the music
  }
  const float n = powf(0.5f + 0.5f * cosf(2 * pi * u), 1.6f), w = cosf(pi * b), up = fabsf(sinf(pi * u)), slow = sinf(pi * b / 2 * (in.step < 0.5f ? 0.5f : 1)), land = expf(-u / 0.10f) + expf(-(1 - u) / 0.05f); Look both = OPEN;      // n: 1 on the beat. w: left, right. up: a jump from beat to beat
  p.phones = 1; p.z = 0.86f; p.py = 3; p.gx = p.gy = 0;
  switch (style) {
    case 0: both = SHUT; p.x = 9 * slow; p.lean = 4 * slow; p.y = -2 + 1.5f * w; mouth_(p, 6, 3.2f, 20); break;
    case 1: p.top[0] = p.top[1] = 0.44f; p.gy = -2; p.gx = 6 * slow; p.x = 6 * slow; p.lean = 3 * slow; mouth_(p, 6, 2.6f, 21); break;
    case 2: both = ARCH; p.x = 7 * slow; p.lean = 3 * slow; p.y = -3 + 1.2f * w; mouth_(p, 8, 4.2f, 20); break;
    case 3: glance_(dt, p, 0.6f); add.y = 7 * a * n; add.h = -4 * a * n; add.w = 2.5f * a * n; p.y = -5; mouth_(p, 7, 3.6f, 21); break;
    case 4: add.x = 10 * a * w; add.lean = 3.5f * a * w; add.y = -4 * a * up; if ((k / 4) % 2) both = ARCH; p.y = -1; mouth_(p, 8, 4.4f, 20); break;
    case 5: both = SHUT; add.y = 7 * a * n; add.lean = 2.5f * a * w; p.y = -5; mouth_(p, 9, 4.5f, 20); break;
    case 6: add.gx = 12 * std::max(-1.0f, std::min(1.0f, 2.4f * w)); add.y = 3 * a * n; p.y = -3; mouth_(p, 7, 3.6f, 21); break;
    case 7: both = ARCH; add.y = -10 * a * up; p.ms = 1; p.open = 0.35f + 0.55f * in.voice; p.mw = 9; p.my = 20; break;
    case 8: add.big = 0.24f * a * w; add.y = 4 * a * n; p.h = 33; p.y = -4; mouth_(p, 7, 3.6f, 21); break;
    case 9: p.top[0] = p.top[1] = 0.30f; p.low = 0.08f; p.tilt = 0.35f; add.y = 9 * a * n; add.h = -4 * a * n; add.lean = 2 * a * w; p.y = -9; mouth_(p, 8, -1.8f, 21); break;
    case 10: want[k & 1] = ARCH; want[!(k & 1)] = OPEN; add.y = -7 * a * up; add.lean = 3 * a * w; p.y = -1; mouth_(p, 8, 4.4f, 20); return;
    case 11: both = HEART; p.beat = 1 + 0.2f * a * n; add.y = -3 * a * n; p.y = -3; p.hearts = 1; mouth_(p, 7, 4, 22); break;
    case 12: both = (phrase_ & 1) ? SHUT : OPEN; p.y = -7; p.top[0] = p.top[1] = 0.12f; add.lean = 3 * a * w; add.x = 3 * a * w; p.ms = 1; p.open = 0.12f + 0.95f * in.voice; p.mw = 7.5f - 1.5f * in.voice; p.my = 21; break;
    case 13: add.ey[0] = 6 * a * w; add.ey[1] = -6 * a * w; add.x = 5 * a * slow; p.h = 30; p.y = -2; mouth_(p, 8, 4.2f, 21); break;
    default: both = (k / 2) % 2 ? STAR : OPEN; p.h = 33; add.y = -13 * a * up; add.h = 4 * up - 7 * land; add.w = -2 * up + 4 * land; p.y = 3; p.ms = 1; p.open = 0.75f; p.mw = 9; p.my = 20; p.beat = 1 + 0.15f * n; break;
  }
  want[0] = want[1] = both;
}

/// People talk, but not with it. It lifts its head, turns an ear to them, nods now and then. It understands nothing and tells nobody
inline void Life::listen_in(float dt, Pose &p, Look *want) {
  id = NONE; ear_ += dt; const float t = ear_; if ((turn_ -= dt) <= 0) { side_ = -side_; turn_ = 2.2f + 3.5f * rnd(); } if ((nod_ -= dt) < -0.9f) nod_ = 2.5f + 3 * rnd(); want[0] = want[1] = OPEN;
  if (t < 0.5f) { p.w = 28; p.h = 41; p.y = -4; p.gx = 0; return; }
  const bool tired = t > 40; p.lean = 3.5f * side_; p.big = 0.09f * side_; p.gx = 10 * side_; p.gy = -1; p.h = 37; p.y = -2 + (nod_ < 0 ? 3 * (0.5f - 0.5f * cosf(nod_ * 14)) : 0); if (tired) { p.top[0] = p.top[1] = 0.3f; p.h = 34; } mouth_(p, 4, nod_ < 0 ? 2.6f : 0.4f, 23); p.waves = 0;
}

/// small waves on the side where the talk comes in
inline void Life::talk_props(Canvas &c, uint32_t now) const { if (ear_ < 0.6f) return; for (int i = 0; i < 3; i++) if ((now / 170 + i) % 4 < 2) c.bow(64 + side_ * 66, 33, 9 + i * 6, 9 + i * 6, side_ > 0 ? 0.41f : -0.09f, side_ > 0 ? 0.59f : 0.09f, 2); }

inline void Life::music_props(Canvas &c, const float *ex, const float *ey, const float *ew, float z, float phones, uint32_t now) const {
  const bool clear = in.sure > 0.13f; const float b = clear ? in.beat : now * 0.0011f; const int k = (int) floorf(b), every = in.drive > 0.16f ? 1 : 2;
  for (int i = 0; i < 5; i++) { const int n = k - i; if (n % every) continue; const float a = (b - n) / 3.4f; if (a >= 1 || (a > 0.8f && (now / 60) % 2)) continue; const int side = (n / every) & 1 ? 1 : -1; note(c, 64 + side * (50 + (n * 7 & 7)) - 3 + (int) lroundf(3 * sinf(a * 9 + n)), 50 - (int) (34 * a), n % 3 == 0 && side < 0); }
  if (phones < 0.08f) return;
  const float xl = ex[0] - ew[0] / 2 - 6.5f * z, xr = ex[1] + ew[1] / 2 + 6.5f * z, lift = 46 * (1 - phones), top = std::min(ey[0], ey[1]) - 22 * z - lift, yl = ey[0] + 3 - lift, yr = ey[1] + 3 - lift, mid = (xl + xr) / 2, base = (yl + yr) / 2 - 5;
  for (int i = 0; i <= 90; i++) { const float a = 3.1415927f * i / 90, x = mid - (xr - xl) / 2 * cosf(a), y = base - (base - top) * powf(std::max(0.0f, sinf(a)), 0.8f) + (yl - yr) * 0.5f * cosf(a); c.disc(x, y, 1.0f); }      // the band over the head
  const float thick = 9 * z + (in.hit > 1.5f ? 1 : 0); for (int o = 1; o >= 0; o--) { c.rbox(xl, yl, thick + 3 * o, 20 * z + 3 * o, 3.6f + o, !o); c.rbox(xr, yr, thick + 3 * o, 20 * z + 3 * o, 3.6f + o, !o); }
}

}  // namespace rowlet
