#pragma once
// The pet that lives in the display: two big solid eyes, and a small mouth only when a feeling needs one. It looks around, blinks, listens, thinks, speaks and sleeps.
// Every feeling is only a set of numbers (a Pose). The face glides from one to the next, so nothing jumps.
// When a temperature or a loudness changes, the pet hops to the left and looks at the big number on the right.
#include "canvas.h"
#include "fonts.h"
#include "play.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace rowlet {

enum Mood : uint8_t { IDLE, NOTICE, LISTEN, THINK, DEEP, SPEAK, SEND, LEARN, RING, MUTED, OFFLINE, LIMIT, ASLEEP,      // what it is doing
                      HAPPY, LOVE, SAD, SURPRISED, ANGRY, CONFUSED, WINK, LAUGH, SLEEPY, YAWN, PROUD, DANCE, SHY, CURIOUS, FREEZING, SWEATING,      // what it feels, for a moment
                      MUSIC, OVERHEAR, MOODS };                                // music plays, or people talk and nobody has called it
static const char *const MOOD_NAME[MOODS] = {"idle", "notice", "listen", "think", "deep", "speak", "send", "learn", "ring", "muted", "offline", "limit", "asleep",
                                             "happy", "love", "sad", "surprised", "angry", "confused", "wink", "laugh", "sleepy", "yawn", "proud", "dance", "shy", "curious", "cold", "hot", "music", "listens in"};
inline int mood_by_name(const char *s) { for (int i = 0; i < MOODS; i++) if (!strcmp(s, MOOD_NAME[i])) return i; return -1; }

/// what is shown big for some seconds
struct Gauge {
  enum Kind : uint8_t { NONE, TEMPERATURE, LOUDNESS, WORD, PRESS };            // PRESS: which button of a remote control should be pressed now
  Kind kind = NONE; char label[20] = "", text[24] = ""; float part = -1;       // part: how far along the scale, 0 to 1. -1: not known
  int8_t way = 0; int low = 16, high = 30;                                     // way: up (1) or down (-1)
  void name(const char *l, const char *t) { size_t i = 0; for (; l[i] && i < sizeof(label) - 1; i++) label[i] = toupper((unsigned char) l[i]); label[i] = 0; for (i = 0; t[i] && i < sizeof(text) - 1; i++) text[i] = toupper((unsigned char) t[i]); text[i] = 0; }
};

class Face {
 public:
  float level = 0;                                                             // how loud: your voice while it listens, its own while it speaks. 0 to 1
  float progress = 0;                                                          // for learning a remote control: how much time is over, 0 to 1
  bool night = false;                                                          // it gets tired earlier
  Mood mood = IDLE;
  Senses senses;                                                               // what it feels of the room: music, talk, laughing, the time of day
  Life life;                                                                   // what it does when nobody needs it

  void set(Mood m, uint32_t now) { if (m == mood) return; if (mood == ASLEEP && m != ASLEEP) startle(now, 500); mood = m; since_ = now; touched_ = now; if (m == NOTICE || m == LISTEN) feel_until_ = 0; blink(now); }
  void feel(Mood m, uint32_t now, uint32_t ms = 2600) { feel_ = m; feel_since_ = now; feel_until_ = now + ms; touched_ = now; blink(now); }
  void startle(uint32_t now, uint32_t ms = 700) { feel_ = SURPRISED; feel_since_ = now; feel_until_ = now + ms; touched_ = now; }
  void touch(uint32_t now) { touched_ = now; }                                 // something happened: do not fall asleep
  Mood shown(uint32_t now) const { return (int32_t) (feel_until_ - now) > 0 ? feel_ : mood; }
  /// the same, with what it does by itself. For the test page
  const char *doing(uint32_t now) const { const Mood m = shown(now); return m != IDLE ? MOOD_NAME[m] : own_ == MUSIC || (own_ == IDLE && life.busy()) ? life.name() : MOOD_NAME[own_]; }
  /// a loud noise: it is frightened, then it looks where that came from
  void bang(uint32_t now) { if (mood == ASLEEP) set(IDLE, now); startle(now, 1000); after_ = Life::WHO; }
  void show(const Gauge &g, uint32_t now, uint32_t ms = 4000) { if (gauge_.kind != g.kind || strcmp(gauge_.label, g.label)) bar_ = g.part; gauge_ = g; gauge_since_ = now; gauge_until_ = now + ms; if (mood == ASLEEP) set(IDLE, now); touched_ = now; }
  void hide(uint32_t now) { gauge_until_ = now; }

  /// moves everything on by the time since the last call
  void tick(uint32_t now) {
    if (!last_) { last_ = touched_ = since_ = heard_ = now; next_look_ = now + 600; next_blink_ = now + 1500; pose_ = vel_ = Pose(); for (int i = 0; i < Pose::SPRINGS; i++) ((float *) &vel_)[i] = 0; }
    const float dt = std::min(200u, (unsigned) (now - last_)) / 1000.0f; last_ = now; Mood m = shown(now); const Senses &e = senses;
    // what it hears by itself. Somebody is back after a long quiet time: it is happy
    const bool voices = e.talk || e.laugh; if (voices && now - heard_ > 2700000u && m == IDLE) life.start(Life::GREET); if (voices) heard_ = now; if ((voices && !night) || (e.music && (!night || e.drive > 0.3f))) touched_ = now;
    if (m == ASLEEP && !night && (voices || e.music)) { set(IDLE, now); m = IDLE; } Mood own = m; if (m == IDLE && !(life.id && Life::act(life.id).kind == Life::ONLY)) { if (e.laugh) own = LAUGH; else if (e.music) own = MUSIC; else if (e.talk) own = OVERHEAR; }
    if (own != own_) { if (own == OVERHEAR || own == MUSIC) life.stop(); if (own == OVERHEAR) life.forget_talk(); if (own != IDLE && own != MUSIC) life.id = Life::NONE; if (m == IDLE) { blink(now); if (after_ && own == IDLE) life.start(after_); after_ = 0; } own_ = own; own_since_ = now; } const bool mine = m == IDLE && own != IDLE; m = own;
    const uint32_t t = now - (mine ? own_since_ : m == mood ? since_ : feel_since_); const float s = t / 1000.0f;
    // by day it is awake for half an hour, then it takes a nap, and wakes up by itself. At night it sleeps soon
    const uint32_t alone = now - touched_; if (mood == IDLE && m == IDLE && !life.busy() && alone > (night ? 90000u : 1800000u)) { mood = m = ASLEEP; since_ = now; own_ = ASLEEP; } if (mood == ASLEEP && !night && e.hour >= 0 && now - since_ > 600000u) { set(IDLE, now); feel_until_ = now; life.start(Life::STRETCH); return; }
    life.in = senses; life.in.night = night; life.bored = std::max(0.0f, std::min(1.0f, (alone - 15000.0f) / 100000.0f)); life.dancing_ += ((m == MUSIC ? 1.0f : 0.0f) - life.dancing_) * (1 - expf(-dt / 0.18f)); if (m != MUSIC && life.dancing_ < 0.02f) life.add = Life::Swing();
    Pose p; want_[0] = want_[1] = OPEN; float quick = 0.075f; const float w = 6.2831853f;
    switch (m) {
      case IDLE: life.live(dt, now, p, want_); if (!life.busy() && alone > (night ? 45000u : 1560000u)) { p.top[0] = p.top[1] = 0.45f + 0.06f * sinf(s * 1.4f); p.gy = 4; } quick = life.busy() ? 0.06f : 0.085f; break;
      case MUSIC: life.dance(dt, now, p, want_); quick = 0.075f; break;
      case OVERHEAR: life.listen_in(dt, p, want_); quick = 0.09f; break;
      case NOTICE: p.w = 28; p.h = 41; p.y = -1; quick = 0.035f; break;
      case LISTEN: p.w = 26; p.h = 35 + 5 * level; p.y = -4; p.gx = 2.5f * sinf(s * 1.1f); p.lean = 1.6f * sinf(s * 0.8f); p.bars = 1; quick = 0.05f; break;
      case THINK: { const float a = s * 1.8f, q = sinf(a); p.gx = 11 * q; p.gy = -5 + 1.5f * cosf(2 * a); p.h = 31; p.y = -3; p.top[0] = 0.22f + 0.18f * q; p.top[1] = 0.22f - 0.18f * q; p.dots = 1; break; }   // looks up, from side to side, one eye narrower
      case DEEP: want_[0] = want_[1] = SPIN; p.y = -4; p.dots = 1; p.x = 1.5f * sinf(s * 1.3f); break;
      case SPEAK: { const float o = std::min(1.0f, level * 1.15f); glance(now, p, 0.5f); p.y = -6 - 1.5f * o; p.h = 30 + 3 * o; p.low = 0.10f; p.ms = 1; p.open = o; p.mw = 9 - 1.5f * o; p.curve = 3.5f; p.my = 22; quick = 0.045f; break; }
      case SEND: p.gx = 5; p.x = -4; p.top[0] = p.top[1] = 0.14f; p.waves = 1; break;
      case LEARN: p.gx = 3 * sinf(s * 2.2f); p.gy = 4; p.h = 32; break;
      case RING: p.x = 2.4f * sinf(s * w * 7); p.h = 36; p.w = 26; p.y = -5; p.bell = 1; p.ms = 1; p.open = 0.45f + 0.4f * fabsf(sinf(s * w * 1.5f)); p.mw = 6; p.my = 24; quick = 0.03f; break;
      case MUTED: p.top[0] = p.top[1] = 0.50f; p.h = 32; p.gx = 6 * sinf(s * 0.5f); p.y = -5; p.ms = 1; p.mw = 6; p.curve = 0; quick = 0.15f; break;
      case OFFLINE: p.tilt = -0.7f; p.top[0] = p.top[1] = 0.20f; p.gx = 4 * sinf(s * 0.7f); p.gy = 2; p.y = -5; p.h = 31; p.ms = 1; p.curve = -3.5f; p.mw = 7; quick = 0.14f; break;
      case LIMIT: p.top[0] = p.top[1] = 0.56f; p.gy = 2; p.y = -4; p.ms = 1; p.mw = 6; p.curve = -1.5f; quick = 0.14f; break;
      case ASLEEP: want_[0] = want_[1] = SHUT; p.y = 1 + 1.2f * sinf(s * 1.6f); p.py = night ? 6 : 0; p.zzz = 1; quick = 0.25f; break;
      case HAPPY: want_[0] = want_[1] = ARCH; p.y = -5 - 3 * fabsf(sinf(s * w * 1.1f)) * std::max(0.0f, 1 - s / 1.6f); p.ms = 1; p.mw = 9; p.curve = 5; p.my = 21; break;
      case LOVE: want_[0] = want_[1] = HEART; p.beat = 1 + 0.12f * sinf(s * w * 1.4f); p.y = -5; p.ms = 1; p.mw = 7; p.curve = 4; p.my = 23; p.hearts = 1; break;
      case SAD: p.tilt = -0.95f; p.top[0] = p.top[1] = 0.26f; p.gy = 2; p.y = -5; p.h = 31; p.ms = 1; p.curve = -4; p.mw = 7; p.my = 24; p.tear = 1; quick = 0.13f; break;
      case SURPRISED: p.w = 27; p.h = 38; p.r = 13.5f; p.y = -4; p.ms = 1; p.open = 0.62f; p.round = 1; p.mw = 4.5f; p.my = 25; quick = 0.03f; break;
      case ANGRY: p.tilt = 1.0f; p.top[0] = p.top[1] = 0.20f; p.h = 31; p.y = -4; p.x = 0.9f * sinf(s * w * 9); p.ms = 1; p.curve = -3; p.mw = 7; p.my = 23; break;
      case CONFUSED: p.big = 0.20f; p.top[1] = 0.30f; p.gx = -5; p.y = -4; p.lean = 3; p.ask = 1; p.ms = 1; p.curve = -1.5f; p.mx = -2; p.mw = 5; p.my = 24; break;
      case WINK: if (t > 180 && t < 900) want_[1] = ARCH; p.y = -5; p.lean = -2; p.ms = 1; p.mw = 8; p.curve = 4.5f; break;
      case LAUGH: want_[0] = want_[1] = ARCH; p.y = -5 - 2 * fabsf(sinf(s * w * 2.6f)); p.ms = 1; p.open = 0.6f + 0.4f * fabsf(sinf(s * w * 2.6f)); p.mw = 10; p.my = 21; quick = 0.03f; break;
      case SLEEPY: p.top[0] = p.top[1] = 0.56f + 0.16f * sinf(s * 1.8f); p.gy = 4; p.h = 31; quick = 0.16f; break;
      case YAWN: { const float o = sinf(std::min(1.0f, s / 2.4f) * 3.1416f); if (o > 0.4f) want_[0] = want_[1] = SHUT; p.top[0] = p.top[1] = 0.4f; p.y = -7 * o; p.ms = o > 0.12f; p.open = o * 1.2f; p.round = 1; p.mw = 6 + 2 * o; p.my = 22; break; }
      case PROUD: p.top[0] = p.top[1] = 0.28f; p.low = 0.20f; p.y = -4; p.ms = 1; p.mw = 8; p.mx = 1.5f; p.curve = 4; p.lean = 1.6f * sinf(s * 3); break;
      case DANCE: if ((int) (s * 1.0f) % 2) want_[0] = want_[1] = ARCH; p.y = -3 - 4 * fabsf(sinf(s * w)); p.lean = 4 * sinf(s * w * 0.5f); p.x = 6 * sinf(s * w * 0.5f); p.low = 0.26f; p.ms = 1; p.curve = 4.5f; p.mw = 8; p.my = 21; p.notes = 1; quick = 0.045f; break;
      case SHY: p.gx = -9; p.gy = 4; p.y = -3; p.w = 22; p.h = 27; p.low = 0.16f; p.top[0] = p.top[1] = 0.16f; p.blush = 1; p.ms = 1; p.mw = 4; p.curve = 2.5f; p.mx = -4; p.my = 21; break;
      case CURIOUS: p.big = 0.14f * sinf(s * 1.7f); p.gx = 9 * sinf(s * 1.7f); p.gy = -1; p.h = 36; p.lean = 3 * sinf(s * 1.7f); break;
      case FREEZING: p.x = 1.1f * sinf(s * w * 11); p.h = 27; p.tilt = -0.35f; p.top[0] = p.top[1] = 0.12f; p.low = 0.14f; p.y = -5; p.ms = 1; p.zig = 1; p.mw = 8; p.my = 21; p.flakes = 1; break;
      case SWEATING: p.top[0] = p.top[1] = 0.42f; p.gy = 2; p.y = -5 + 1.2f * sinf(s * 5); p.ms = 1; p.open = 0.35f + 0.2f * sinf(s * 10); p.mw = 6; p.my = 22; p.sweat = 1; quick = 0.12f; break;
      default: break;
    }
    // the big number: the pet makes room and looks at it
    const bool g = gauge_.kind && (int32_t) (gauge_until_ - now) > 0; aside_ += ((g ? 1.0f : 0.0f) - aside_) * (1 - expf(-dt / 0.085f)); if (g && (m == IDLE || m == LEARN || m == THINK || m == SEND)) { p.gx = 6; p.gy = m == LEARN ? 3 : gauge_.way * -3; p.x = 0; p.dots = 0; }
    if (bar_ < 0) bar_ = gauge_.part; else bar_ += (gauge_.part - bar_) * (1 - expf(-dt / 0.16f)); if (!g && aside_ < 0.02f) gauge_.kind = Gauge::NONE;
    // blinking: more often while it speaks, hardly at all while it listens. An eye takes another shape only while it is closed
    if ((int32_t) (now - next_blink_) >= 0) { blink_at_ = now; next_blink_ = now + (rnd(5) == 0 ? 260 : m == LISTEN ? 3500 + rnd(4000) : 1800 + rnd(4200)); }
    if ((want_[0] != look_[0] || want_[1] != look_[1]) && now - blink_at_ > 190) blink(now);
    const uint32_t b = now - blink_at_; shut_ = b < 60 ? b / 60.0f : b < 100 ? 1 : b < 190 ? 1 - (b - 100) / 90.0f : 0; if (b >= 45) { look_[0] = want_[0]; look_[1] = want_[1]; }
    float *a = (float *) &pose_, *q = (float *) &p, *v = (float *) &vel_; const float k = 1 - expf(-dt / quick), k2 = 1 - expf(-dt / 0.03f), o = 1.75f / quick; const int steps = 1 + (int) (dt * o * 3.5f); const float h = dt / steps;
    if (fabsf(p.px - pose_.px) > 150) { pose_.px = p.px; vel_.px = 0; }        // it went out on one side and comes in on the other
    for (int n = 0; n < steps; n++) for (int i = 0; i < Pose::SPRINGS; i++) { v[i] += (o * o * (q[i] - a[i]) - 1.36f * o * v[i]) * h; a[i] += v[i] * h; }                 // place and size swing a little when they arrive
    for (size_t i = Pose::SPRINGS; i < sizeof(Pose) / 4; i++) a[i] += (q[i] - a[i]) * k;
    for (size_t i = 0; i < sizeof(Pose) / 4; i++) if (!(fabsf(a[i]) < 1000)) { a[i] = fabsf(q[i]) < 1000 ? q[i] : 0; v[i] = 0; }              // never lose the face because of one bad number
    pose_.open += (p.open - pose_.open) * k2; clock_ = now;
  }

  void draw(Canvas &c, int cx0 = 64, int cy = 31) const {
    const Pose &p = pose_; const Life::Swing &q = life.add; const float d = life.dancing_, wide = 1 - aside_, z = (1 - 0.47f * aside_) * (1 + (p.z - 1) * wide), gx = p.gx + q.gx * d, x = cx0 - 38 * aside_ + p.px * wide + (p.x + q.x * d + gx) * z, y = cy + p.py * wide + (p.y + q.y * d) * z + ((clock_ / 40) % 2 ? life.shake() : -life.shake()) * 0.5f;
    float ex[2], ey[2], ew[2]; const int y0 = c.y0, y1 = c.y1; c.y0 = 6; c.y1 = 58; const bool alone = aside_ < 0.3f && (own_ == IDLE || own_ == MUSIC);      // the lines above and below stay free
    for (int i = 0; i < 2; i++) { const float side = i ? 1 : -1; ex[i] = x + (side * p.gap + p.ex[i]) * z; ey[i] = y + (p.gy - side * (p.lean + q.lean * d) + p.ey[i] + q.ey[i] * d) * z; }
    const float mx = x + (p.mx - gx * 0.35f) * z, my = y + p.my * z; if (alone && life.busy()) life.props(c, false, ex, ey, mx, my, z, clock_);
    for (int i = 0; i < 2; i++) { const float side = i ? 1 : -1, grow = 1 - side * (p.big + q.big * d) + side * gx * 0.008f; ew[i] = std::max(2.0f, p.w + q.w * d) * z * (0.5f + 0.5f * grow); eye(c, i, ex[i], ey[i], ew[i], std::max(3.0f, p.h + q.h * d) * z * grow, side, z); }
    if (p.cheeks > 0.08f) for (int i = -1; i <= 1; i += 2) { const float r = (4 + 5.5f * p.cheeks) * z, X = mx + i * (9 + 13 * p.cheeks) * z; c.disc(X, my, r + 1.5f, false); c.disc(X, my, r); }
    if (p.ms > 0.45f) mouth(c, mx, my, z);
    if (p.tongue > 0.5f) { const float X = mx + 1.5f * z, Y = my + 5.5f * z, w = 9 * z, h = 9.5f * z * p.tongue; c.rbox(X, Y, w + 2, h + 2, w / 2, false); c.rbox(X, Y, w, h, w / 2); c.box((int) lroundf(X - 0.5f), (int) (Y - h / 2), 1, (int) (h * 0.6f), false); }
    if (alone && life.busy()) life.props(c, true, ex, ey, mx, my, z, clock_); if (d > 0.3f && aside_ < 0.3f && own_ == MUSIC && !(life.busy() && life.id != Life::SHADES)) life.music_props(c, ex, ey, ew, z, p.phones, clock_); if (own_ == OVERHEAR && aside_ < 0.3f) life.talk_props(c, clock_);
    if (own_ == ASLEEP && aside_ < 0.3f) sleeping(c, x, y);
    if (aside_ > 0.02f) gauge(c, (int) lroundf((1 - aside_) * 76)); c.y0 = y0; c.y1 = y1; if (aside_ > 0.3f) return;
    // small things around the face
    const int X = cx0;
    if (p.bars > 0.5f) for (int i = -6; i <= 6; i++) { const float v = 0.35f + 0.65f * fabsf(sinf(clock_ * 0.009f + i * 1.7f)); const int h = 1 + (int) (level * v * (9 - abs(i) * 0.9f)); c.box(X + i * 4 - 1, cy + 26 - h, 2, h); }
    if (p.dots > 0.5f) for (int i = -1; i <= 1; i++) { const float u = 0.5f + 0.5f * sinf(clock_ * 0.0075f - i * 1.1f); const float d = 2 + 4 * u; c.rbox(X + i * 11, cy + 22.5f - 1.5f * u, d, d, d / 2); }
    if (p.waves > 0.5f) for (int i = 0; i < 3; i++) if ((int) ((clock_ / 130) % 4) > i) c.bow(X + 36, cy, 7 + i * 7, 8 + i * 6, -0.11f, 0.11f, 2.4f);
    if (p.bell > 0.5f) for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 2; i++) if ((clock_ / 160 + i) % 2) c.bow(X + s * 34, cy - 4, 9 + i * 7, 10 + i * 6, s > 0 ? -0.1f : 0.4f, s > 0 ? 0.1f : 0.6f, 2.2f);
    if (p.zzz > 0.5f && !dreams_()) for (int i = 0; i < 3; i++) { const float u = fmodf(clock_ / 3000.0f + i / 3.0f, 1); const int zx = X + 40 + (int) (u * 15 + 3 * sinf(u * 9)), zy = cy - 4 - (int) (u * 19), n = 2 + (int) (u * 4); if (u < 0.95f) { c.row(zx, zx + n, zy); c.row(zx, zx + n, zy + n); c.line(zx + n, zy, zx, zy + n); } }
    if (p.hearts > 0.5f) for (int i = 0; i < 2; i++) { const float u = fmodf(clock_ / 1700.0f + i / 2.0f, 1); c.heart(X + (i ? 54 : -54) + 3 * sinf(u * 6 + i), cy + 18 - u * 36, 1.8f + 1.6f * u); }
    if (p.notes > 0.5f) for (int i = 0; i < 2; i++) { const float u = fmodf(clock_ / 1500.0f + i * 0.5f, 1); const int nx = X + (i ? 50 : -58) + (int) (3 * sinf(u * 8)), ny = cy + 12 - (int) (u * 28); c.oval(nx, ny, 2.4f, 1.8f); c.box(nx + 2, ny - 8, 1, 8); c.line(nx + 2, ny - 8, nx + 5, ny - 6); c.line(nx + 2, ny - 7, nx + 5, ny - 5); }
    if (p.ask > 0.5f) { const int qx = X + 50, qy = cy - 18 + (int) (1.5f * sinf(clock_ * 0.006f));
#ifdef ROWLET_SCALE
      const float sx = qx + 2.5f, sy = cy - 14 + 1.5f * sinf(clock_ * 0.006f); c.bow(sx, sy, 3.6f, 3.6f, 0.5f, 1.2f, 2.3f); c.bow(sx + 2.3f, sy + 5.2f, 2.3f, 2.4f, 0.5f, 0.72f, 2.3f); c.rbox(sx + 0.5f, sy + 6.2f, 2.3f, 2.6f, 1); c.disc(sx, sy + 9.6f, 1.0f); (void) qy;
#else
      c.box(qx, qy, 6, 2); c.box(qx - 1, qy + 1, 2, 2); c.box(qx + 5, qy + 2, 2, 4); c.box(qx + 3, qy + 6, 3, 2); c.box(qx + 2, qy + 7, 2, 3); c.box(qx + 2, qy + 12, 2, 2);
#endif
    }
    if (p.tear > 0.5f) { const float u = fmodf(clock_ / 1500.0f, 1); if (u < 0.85f) { const float ty = cy + 12 + u * 13; drop(c, X + 37, (int) ty); } }
    if (p.sweat > 0.5f) for (int i = 0; i < 2; i++) { const float u = fmodf(clock_ / 1900.0f + i * 0.5f, 1); const int sx = X + (i ? 47 : -47); const float sy = cy - 16 + u * 30; drop(c, sx, (int) sy); }
    if (p.blush > 0.5f) for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 3; i++) c.line(X - 9 + s * 38 + i * 4, cy + 17, X - 9 + s * 38 + i * 4 - 2, cy + 21);
    if (p.flakes > 0.5f) for (int i = 0; i < 6; i++) { const float u = fmodf(clock_ / 2600.0f + i * 0.37f, 1); const int fx = X + (i < 3 ? -60 + i * 6 : 48 + (i - 3) * 6) + (int) (2 * sinf(u * 7 + i)), fy = cy - 22 + (int) (u * 46); c.row(fx - 1, fx + 1, fy); c.dot(fx, fy - 1); c.dot(fx, fy + 1); }
  }

 protected:
  Pose pose_, vel_; Look look_[2] = {OPEN, OPEN}, want_[2] = {OPEN, OPEN}; Mood feel_ = IDLE, own_ = IDLE; uint32_t own_since_ = 0, heard_ = 0; uint8_t after_ = 0; uint32_t last_ = 0, since_ = 0, feel_since_ = 0, feel_until_ = 0, touched_ = 0, blink_at_ = 0, next_blink_ = 0, next_look_ = 0, clock_ = 0; float shut_ = 0, gx_ = 0, gy_ = 0; uint32_t seed_ = 12345;
  Gauge gauge_; uint32_t gauge_since_ = 0, gauge_until_ = 0; float aside_ = 0, bar_ = -1;

  uint32_t rnd(uint32_t n) { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return seed_ % n; }
  void blink(uint32_t now) { blink_at_ = now; next_blink_ = now + 2000 + rnd(3000); }
  void glance(uint32_t now, Pose &p, float much) { if ((int32_t) (now - next_look_) >= 0) { const int r = rnd(10); gx_ = r < 5 ? 0 : (int) rnd(29) - 14; gy_ = r < 5 ? 0 : (int) rnd(12) - 6; next_look_ = now + 500 + rnd(2600); } p.gx = gx_ * much; p.gy = gy_ * much; }
  /// sleeping: a nightcap, a bubble that grows and shrinks with its breath, and dreams
  int dreams_() const { const uint32_t t = clock_ - since_, k = t / 41000, u = t % 41000; return own_ == ASLEEP && t > 25000 && u > 21000 && u < 31000 ? 1 + (k * 7 + since_ / 1000) % 5 : 0; }
  void sleeping(Canvas &c, float x, float y) const {
    const float b = sinf(clock_ * 0.0016f); if (night) { const float t = 2 * sinf(clock_ * 0.0011f); for (int i = 0; i <= 26; i++) { const float u = i / 26.0f, X = x - 4 + 33 * u * u + t * u, Y = y - 13 - 18 * sinf(u * 1.9f) + 7 * u * u, w = 25 * (1 - u) * (1 - 0.3f * u) + 1.5f; c.row((int) (X - w), (int) (X + w), (int) lroundf(Y)); if (i > 14) c.disc(X, Y, w * 0.5f + 1); } c.rbox(x, y - 11, 58, 6, 3, false); c.rbox(x, y - 11, 56, 5, 2.5f); c.disc(x + 31 + t, y - 21, 4.6f, false); c.disc(x + 31 + t, y - 21, 3.6f); }
    const int k = dreams_(); if (!k) { if ((clock_ / 9000) % 3 != 1) { const float r = 3.2f + 2.8f * b; if (r > 0.8f) { Life::ring(c, x + 5 + r * 0.7f, y + 14, r); c.dot((int) (x + 4 + r * 0.4f), (int) (y + 13 - r * 0.4f)); } } return; }
    const float q = std::min(1.0f, ((clock_ - since_) % 41000 - 21000) / 900.0f), cx = 101, cy = 20 + b; c.disc(x + 26, y - 6, 1.6f * q); if (q > 0.4f) c.disc(x + 32, y - 10, 2.4f * q); if (q < 0.7f) return; for (int o = 1; o >= 0; o--) { c.disc(cx - 13, cy + 1, 8 + o, !o); c.disc(cx + 13, cy + 1, 8 + o, !o); c.disc(cx - 4, cy - 5, 9 + o, !o); c.disc(cx + 6, cy - 4, 8.5f + o, !o); c.disc(cx, cy + 4, 9 + o, !o); }
    const float s = 1.5f * sinf(clock_ * 0.004f);
    switch (k) { case 1: c.heart(cx, cy, 6 + 0.7f * s, false); break; case 2: { const float h = fabsf(sinf(clock_ * 0.0035f)); c.disc(cx, cy + 5 - 11 * h, 3.6f, false); c.row((int) cx - 7, (int) cx + 7, (int) cy + 10, false); break; } case 3: c.oval(cx - 2 + s, cy, 7, 4, false); c.line((int) (cx + 5 + s), (int) cy, (int) (cx + 9 + s), (int) cy - 4, false); c.line((int) (cx + 5 + s), (int) cy, (int) (cx + 9 + s), (int) cy + 4, false); c.box((int) (cx + 7 + s), (int) cy - 3, 2, 7, false); c.dot((int) (cx - 6 + s), (int) cy - 1); break; case 4: c.oval(cx - 5, cy + 5, 2.6f, 2, false); c.box((int) cx - 3, (int) cy - 6, 1, 11, false); c.oval(cx + 5, cy + 3, 2.6f, 2, false); c.box((int) cx + 7, (int) cy - 8, 1, 11, false); c.line((int) cx - 3, (int) cy - 6, (int) cx + 7, (int) cy - 8, false); c.line((int) cx - 3, (int) cy - 5, (int) cx + 7, (int) cy - 7, false); break; default: for (int i = 0; i < 5; i++) { const float a = i * 1.2566f - 1.57f + 0.1f * s; for (float r = 0; r < 8; r += 0.7f) c.disc(cx + r * cosf(a), cy + r * sinf(a), (8 - r) * 0.33f, false); } }
  }

  void eye(Canvas &c, int i, float cx, float cy, float w, float h, float side, float z) const {
    const Pose &p = pose_; const float open = 1 - shut_;
    if (look_[i] == HEART) { c.heart(cx, cy + 1, 13.5f * z * p.beat * (0.35f + 0.65f * open)); return; }
    if (look_[i] == ARCH) { const float t = (4 + 4 * open) * z; c.bow(cx, cy + (3 + 4 * open) * z, 11.5f * z, std::max(0.4f, 13 * z * open), 0.5f, 1.0f, t); return; }
    if (look_[i] == SHUT) { c.bow(cx, cy + 3 * z, 11 * z, 4.5f * z, 0.04f, 0.46f, 4.5f * z); return; }
    if (look_[i] == SPIN) { const float a = fmodf(clock_ * 0.0011f, 1) * (i ? -1 : 1), q = (0.35f + 0.65f * open); c.bow(cx, cy, 11 * z, 11 * z * q, a, a + 0.68f, 6 * z); return; }
    if (look_[i] == STAR) { const float R = 15 * z * p.beat * (0.35f + 0.65f * open), turn = 0.16f * sinf(clock_ * 0.004f); for (int k = 0; k < 5; k++) { const float a = k * 1.2566f - 1.5708f + turn; for (float r = 0; r < R; r += 0.8f) c.disc(cx + r * cosf(a), cy + 1 + r * sinf(a), (R - r) * 0.36f); } return; }
    if (look_[i] == SQUEEZE) { const float e = open * 8.5f * z; for (int k = 0; k <= 14; k++) { const float u = k / 14.0f; c.disc(cx + side * (9 - 17 * u) * z, cy - e * (1 - u), 1.9f * z); c.disc(cx + side * (9 - 17 * u) * z, cy + e * (1 - u), 1.9f * z); } return; }
    if (look_[i] == DIZZY) { const float turn = clock_ * 0.007f * -side; for (int k = 0; k < 60; k++) { const float u = k / 60.0f, r = 13 * z * u * (0.3f + 0.7f * open), a = u * 13.5f * -side + turn; c.disc(cx + r * cosf(a), cy + r * sinf(a), 0.9f * z + 0.2f); } return; }
    const float H = h * open; if (H < 5 * z) { c.rbox(cx, cy, w, 4 * z, 2 * z); return; }
    // an open eye, column by column: between the upper and the lower lid, with round corners
#ifdef ROWLET_SCALE                                                              // on the phone the same eye with smooth edges
    { const float a0 = cy - H / 2, b0 = cy + H / 2, tilt = p.tilt * 0.30f * H, r = std::max(1.5f, std::min(p.r * z, H * std::max(0.12f, 1 - p.top[i] - p.low - fabsf(p.tilt) * 0.15f) / 2));
      c.columns(cx - 0.5f - w / 2, cx - 0.5f + w / 2, [&](float u, float &a, float &b) { const float d = (1 - fabsf(u)) * w / 2, q = d < r ? r - sqrtf(std::max(0.0f, r * r - (r - d) * (r - d))) : 0; a = std::max(a0, a0 + p.top[i] * H - side * u * tilt) + q - 0.5f; b = b0 - p.low * H * (1 - 0.45f * u * u) - q - 0.5f; }); return; }
#endif
    const int W = std::max(2, (int) lroundf(w)), x0 = (int) lroundf(cx - W / 2.0f); const float y0 = cy - H / 2, y1 = cy + H / 2, tilt = p.tilt * 0.30f * H, r0 = std::max(1.5f, std::min(p.r * z, H * std::max(0.12f, 1 - p.top[i] - p.low - fabsf(p.tilt) * 0.15f) / 2));
    for (int k = 0; k < W; k++) {
      const float u = (k + 0.5f) / W * 2 - 1, d = std::min(k + 0.5f, W - k - 0.5f), q = d < r0 ? r0 - sqrtf(r0 * r0 - (r0 - d) * (r0 - d)) : 0;
      const float a = std::max(y0, y0 + p.top[i] * H - side * u * tilt) + q, b = y1 - p.low * H * (1 - 0.45f * u * u) - q; for (int y = (int) lroundf(a); y < (int) lroundf(b); y++) c.dot(x0 + k, y);
    }
  }
  void mouth(Canvas &c, float x, float y, float z) const {
    const Pose &p = pose_;
    if (p.zig > 0.5f) { for (int i = -3; i < 3; i++) for (int j = 0; j < 2; j++) c.line((int) lroundf(x + i * 3 * z), (int) lroundf(y + (i & 1 ? 2 : -1) * z) + j, (int) lroundf(x + (i + 1) * 3 * z), (int) lroundf(y + (i & 1 ? -1 : 2) * z) + j); return; }
    if (p.open > 0.13f) {                                                      // open: flat above, round below
      if (p.round > 0.5f) { c.rbox(x, y, std::max(4.0f, p.mw * 2 * z), (3 + 9 * p.open) * z, 6 * z); return; }
      const float rx = std::max(2.5f, p.mw * z), h = (2.5f + 8 * p.open) * z, y0 = y - h * 0.4f;
#ifdef ROWLET_SCALE
      c.rows(y0 - 0.5f, y0 - 0.5f + h, [&](float v, float &a, float &b) { const float e = v < 0.25f ? 1 - (0.25f - v) * (0.25f - v) * 3.0f : sqrtf(std::max(0.0f, 1 - (v - 0.25f) * (v - 0.25f) / 0.5625f)); a = x - rx * e - 0.5f; b = x + rx * e + 0.5f; }); return;
#endif
      for (int j = 0; j < (int) lroundf(h); j++) { const float v = (j + 0.5f) / h, e = v < 0.25f ? 1 - (0.25f - v) * (0.25f - v) * 3.0f : sqrtf(std::max(0.0f, 1 - (v - 0.25f) * (v - 0.25f) / 0.5625f)); c.row((int) lroundf(x - rx * e), (int) lroundf(x + rx * e), (int) lroundf(y0) + j); } return;
    }
    if (fabsf(p.curve) < 1) { c.rbox(x, y, p.mw * 2 * z, 3.4f * z, 1.7f * z); return; }
    if (p.curve > 0) c.bow(x, y - p.curve * 0.5f * z, (p.mw - 1.5f) * z, p.curve * z, 0.02f, 0.48f, 3.8f * z); else c.bow(x, y - p.curve * 0.5f * z, (p.mw - 1.5f) * z, -p.curve * z, 0.52f, 0.98f, 3.6f * z);
  }

  /// the big number, or the word, on the right half
  void gauge(Canvas &c, int off) const {
    const Gauge &g = gauge_; const int mid = 90 + off; if (!g.kind) return; const bool flash = clock_ - gauge_since_ < 900 && (clock_ / 150) % 2;
    if (g.kind != Gauge::PRESS) c.text(TINY, mid, 9, g.label, 0); else c.text(MID, mid, 8, g.label, 0);
    if (g.kind == Gauge::TEMPERATURE) {
      const int w = c.width(BIG, g.text), x = mid - w / 2 - 3; c.text(BIG, x, 17, g.text); c.disc(x + w + 6, 20, 3.4f); c.disc(x + w + 6, 20, 1.2f, false);
      if (g.way && !flash) arrow(c, x + w + 6, 36, g.way); char a[6]; snprintf(a, 6, "%d", g.low); c.text(TINY, 58 + off, 49, a); snprintf(a, 6, "%d", g.high); c.text(TINY, 122 + off, 49, a, 1);
      c.box(69 + off, 51, 42, 1); for (int i = 0; i <= 7; i++) c.dot(69 + off + i * 6, 50); const int k = 69 + off + (int) lroundf(std::max(0.0f, std::min(1.0f, bar_)) * 41); c.disc(k, 51, 3.2f); return;
    }
    if (g.kind == Gauge::LOUDNESS) {
      const int x = 60 + off, y = 28; const bool number = g.text[0]; c.box(x, y - 3, 4, 7); for (int i = 0; i < 6; i++) c.box(x + 4 + i, y - 4 - i, 1, 9 + 2 * i);                          // a small loudspeaker
      const int arcs = g.part == 0 ? 0 : g.part > 0 ? 1 + (int) (g.part * 2.99f) : 2; for (int i = 0; i < std::min(number && g.text[1] ? 2 : 3, arcs); i++) if (!(g.way > 0 && flash && i == arcs - 1)) c.bow(x + 9, y, 5 + i * 4.5f, 6 + i * 4.5f, -0.13f, 0.13f, 2.2f); if (!arcs) { c.line(x + 13, y - 3, x + 19, y + 3); c.line(x + 14, y - 3, x + 20, y + 3); c.line(x + 19, y - 3, x + 13, y + 3); c.line(x + 20, y - 3, x + 14, y + 3); }
      if (number) c.text(BIG, 127 + off - 2, 16, g.text, 1); else if (g.way) { arrow(c, 112 + off, 28 - g.way * 3, g.way); arrow(c, 112 + off, 28 + g.way * 4, g.way); }
      for (int i = 0; i < 12; i++) { const int h = 3 + i * 3 / 4, bx = 58 + off + i * 6; if (g.part >= 0 ? (i + 0.5f) / 12 <= bar_ + 0.02f : g.way && (int) ((clock_ / 90) % 14) >= (g.way > 0 ? i : 11 - i)) c.box(bx, 56 - h, 4, h); else c.box(bx, 55, 4, 1); } return;
    }
    const bool press = g.kind == Gauge::PRESS; const PixelFont &f = !press && c.width(MID, g.text) <= 70 ? MID : SMALL; char a[24], *second = nullptr; strcpy(a, g.text);
    if (c.width(f, a) > 72) for (char *q = a; *q; q++) if (*q == ' ') { *q = 0; const bool fits = c.width(f, a) <= 72; *q = ' '; if (fits) second = q; } if (second) *second++ = 0;
    const bool sw = !second && g.kind == Gauge::WORD && (!strcmp(a, "ON") || !strcmp(a, "OFF")); if (press && (clock_ / 260) % 5 == 0) { /* blinks a little */ } else if (second) { const int y = press ? 26 : 20, d = press ? 3 : 4; c.text(f, mid, y, a, 0); c.text(f, mid, y + f.height + d, second, 0); } else { const int w = c.width(f, a); c.text(f, w > 74 ? 127 + off - w : mid - w / 2, sw ? 40 : press ? 32 : 26, a); }
    if (sw) { const bool on = a[1] == 'N'; c.rbox(mid, 26, 34, 17, 8.5f); if (!on) c.rbox(mid, 26, 30, 13, 6.5f, false); c.disc(mid + (on ? 8.5f : -8.5f), 26, on ? 5.6f : 4.6f, !on); }
    if (press) { c.frame(58 + off, 52, 66, 4); c.box(58 + off, 52, (int) (66 * std::max(0.0f, std::min(1.0f, 1 - progress))), 4); }
  }
  static void drop(Canvas &c, int x, int y) {
#ifdef ROWLET_SCALE
    c.rows(y - 5.0f, y + 3.2f, [&](float v, float &a, float &b) { const float w = v < 0.62f ? 2.7f * powf(v / 0.62f, 1.25f) : 2.7f * sqrtf(std::max(0.0f, 1 - (v - 0.62f) * (v - 0.62f) / 0.1444f)); a = x - w; b = x + w; }); return;
#endif
    static const uint8_t R[7] = {0, 0, 1, 1, 2, 2, 1}; for (int i = 0; i < 7; i++) c.row(x - R[i], x + R[i], y - 4 + i); }
  static void arrow(Canvas &c, int x, int y, int way) { for (int i = 0; i < 4; i++) c.row(x - i, x + i, y + (way > 0 ? i - 2 : 2 - i)); }

};

/// A copy of everything the face is doing, for the app on the phone: it runs the same program, so with this copy both faces do the same at the same time. FACE_LAYOUT goes up when a part of Face changes
constexpr int FACE_LAYOUT = 1;
struct FaceHead { uint8_t mark[2] = {'R', 'F'}; uint8_t layout = FACE_LAYOUT, spare = 0; uint32_t size = sizeof(Face), now = 0; };        // now: Rowlet's clock, in ms
static_assert(sizeof(FaceHead) == 12 && sizeof(Face) == 848, "the face has other parts now: raise FACE_LAYOUT, and give the phone the new files");

/// the small signs around the pet: time, model, Wi-Fi, microphone, devices, timer
struct Signs { const char *time = "", *model = "", *left = "", *right = "", *note = ""; int wifi = 0; bool mic_off = false, link = false; };   // wifi: 0 none, 1 to 3
inline void draw_signs(Canvas &c, const Signs &s, uint32_t now) {
  c.text(TINY, 0, 0, s.time, -1); int x = 127; c.text(TINY, x, 0, s.model, 1); x -= c.width(TINY, s.model) + 3;
  if (s.link) { c.dot(x, 2); c.dot(x - 1, 2); c.dot(x, 1); c.dot(x - 1, 1); x -= 4; }                                                  // a small point: the line to Google is open
  for (int i = 0; i < 3; i++) { const int h = 1 + i * 2; if (s.wifi > i) c.box(x - 8 + i * 3, 5 - h, 2, h); else c.dot(x - 8 + i * 3, 4); } x -= 11;
  if (s.mic_off) { c.box(x - 3, 0, 2, 3); c.dot(x - 4, 2); c.dot(x - 1, 2); c.row(x - 3, x - 2, 4); c.line(x - 5, 4, x, 0); }
  if (s.note[0]) { c.box(0, 58, 128, 6, false); c.text(TINY, 64, 59, s.note, 0); return; }
  const int wl = c.width(TINY, s.left), wr = c.width(TINY, s.right), room = 128 - (wr ? wr + 4 : 0);
  if (wl <= room) c.text(TINY, 0, 59, s.left, -1); else { const int span = wl + 14, o = (int) (now / 45 % span); c.text(TINY, -o, 59, s.left, -1); c.text(TINY, span - o, 59, s.left, -1); c.box(room, 59, 128 - room, 5, false); }
  c.text(TINY, 127, 59, s.right, 1);
}

}  // namespace rowlet
