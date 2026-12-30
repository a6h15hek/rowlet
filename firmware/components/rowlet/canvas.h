#pragma once
// A picture of 128 x 64 dots, and the few things that can be drawn into it. Plain C++, so it also runs on a computer for the test pictures.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rowlet {

struct Glyph { uint8_t w, h; int8_t x, y; uint8_t step; uint16_t at; };       // size, place against the start and the top of the line, step to the next letter, first byte
struct PixelFont { const Glyph *glyph; const uint8_t *bits; uint8_t first, last, height; };

class Canvas {
 public:
  static constexpr int W = 128, H = 64;
  uint8_t dots[W * H / 8];                                                     // one byte: eight dots, the lowest bit on top (as the display wants it)
  int ox = 0, oy = 0, y0 = 0, y1 = H;                                          // everything is moved by this, and nothing is drawn above y0 or below y1

  /// a whole number out of any number. What is far outside, or no number at all, stays near the picture: on the chip such a number becomes 2147483647, and a loop up to there never ends
  static int near(float v) { return v > -400 ? v < 400 ? (int) v : 400 : -400; }
  static int whole(float v) { return near(floorf(v + 0.5f)); }

  void clear() { memset(dots, 0, sizeof(dots)); }
  void dot(int x, int y, bool on = true) { x += ox; y += oy; if (x < 0 || y < y0 || x >= W || y >= y1) return; uint8_t &b = dots[x + (y >> 3) * W]; const uint8_t m = 1 << (y & 7); if (on) b |= m; else b &= ~m; }
  bool get(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H && (dots[x + (y >> 3) * W] >> (y & 7) & 1); }
  void row(int x0, int x1, int y, bool on = true) { x0 = std::max(x0, -400); x1 = std::min(x1, 400); for (int x = x0; x <= x1; x++) dot(x, y, on); }
  void box(int x, int y, int w, int h, bool on = true) { h = std::min(h, 400); w = std::min(w, 800); for (int i = 0; i < h; i++) row(x, x + w - 1, y + i, on); }
  void frame(int x, int y, int w, int h, bool on = true) { h = std::min(h, 400); w = std::min(w, 800); row(x, x + w - 1, y, on); row(x, x + w - 1, y + h - 1, on); for (int i = 1; i < h - 1; i++) { dot(x, y + i, on); dot(x + w - 1, y + i, on); } }
  void line(int x0, int y0, int x1, int y1, bool on = true) { for (int *v : {&x0, &y0, &x1, &y1}) *v = std::max(-400, std::min(400, *v)); const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1; int e = dx + dy; for (;;) { dot(x0, y0, on); if (x0 == x1 && y0 == y1) return; const int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } } }
  /// a filled oval that is a little square (n = 2 is a real oval, 3 has fuller corners)
  void oval(float cx, float cy, float rx, float ry, bool on = true, float n = 2.0f) {
    if (rx < 0.5f || ry < 0.5f) return;
    for (int y = near(ceilf(cy - ry)); y <= near(floorf(cy + ry)); y++) { const float t = 1 - powf(fabsf((y - cy) / ry), n); if (t <= 0) continue; const float w = std::min(rx * powf(t, 1 / n), rx - (rx > 6 ? 0.45f : 0)); if (rx > 6 && w < 2.5f) continue; row(whole(cx - w), whole(cx + w), y, on); }
  }
  /// a thick curve: a part of a circle that is pressed together. bend > 0: ends up (a smile), bend < 0: ends down
  void arc(float cx, float cy, float half, float bend, float thick, bool on = true) {
    const int n = std::max(8, near(half * 2.5f));
    for (int i = -n; i <= n; i++) { const float u = (float) i / n, x = cx + u * half, y = cy + bend * (1 - u * u) - bend * 0.5f; if (!(thick < 60)) return; for (float d = -thick / 2; d < thick / 2 - 0.01f; d += 0.5f) dot(whole(x), whole(y + d), on); }
  }
  /// a filled circle
  void disc(float cx, float cy, float r, bool on = true) { for (int y = near(ceilf(cy - r)); y <= near(floorf(cy + r)); y++) { const float q = r * r - (y - cy) * (y - cy); if (q < 0) continue; const float w = sqrtf(q); row(whole(cx - w), whole(cx + w), y, on); } }
  /// a filled box with round corners
  void rbox(float cx, float cy, float w, float h, float r, bool on = true) {
    const int W = std::max(1, whole(w)), H = std::max(1, whole(h)), x0 = whole(cx - W / 2.0f), y0 = whole(cy - H / 2.0f); r = std::min(r, std::min(W, H) / 2.0f);
    for (int j = 0; j < H; j++) { const float d = std::min(j + 0.5f, H - j - 0.5f); const int q = d < r ? whole(r - sqrtf(r * r - (r - d) * (r - d))) : 0; row(x0 + q, x0 + W - 1 - q, y0 + j, on); }
  }
  /// a thick line with round ends along a part of an oval. a0 and a1 in turns: 0 is right, 0.25 down, 0.5 left, 0.75 up
  void bow(float cx, float cy, float rx, float ry, float a0, float a1, float thick, bool on = true) {
    const int n = std::max(6, near(fabsf(a1 - a0) * 10 * std::max(rx, ry))); for (int i = 0; i <= n; i++) { const float a = (a0 + (a1 - a0) * i / n) * 6.2831853f; disc(cx + rx * cosf(a), cy + ry * sinf(a), (thick - 1) / 2, on); }
  }
  void heart(float cx, float cy, float s, bool on = true) {
    for (int y = near(cy - s * 1.2f); y <= near(cy + s * 1.2f); y++) for (int x = near(cx - s * 1.3f); x <= near(cx + s * 1.3f); x++) { const float u = (x - cx) / s, v = -(y - cy) / s + 0.1f, q = u * u + v * v - 0.9f; if (q * q * q - 1.15f * u * u * v * v * v <= 0) dot(x, y, on); }
  }

  int width(const PixelFont &f, const char *s) const { int w = 0; for (; *s; s++) { const uint8_t c = *s; if (c >= f.first && c <= f.last) w += f.glyph[c - f.first].step; } return w > 0 ? w - 1 : 0; }
  /// align: -1 left, 0 middle, 1 right. y is the top of the line. Returns the width
  int text(const PixelFont &f, int x, int y, const char *s, int align = -1, bool on = true) {
    const int w = width(f, s); if (align == 0) x -= w / 2; else if (align > 0) x -= w - 1;
    for (; *s; s++) { const uint8_t c = *s; if (c < f.first || c > f.last) continue; const Glyph &g = f.glyph[c - f.first]; const int by = (g.w + 7) / 8; for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++) if (f.bits[g.at + j * by + i / 8] >> (7 - i % 8) & 1) dot(x + g.x + i, y + g.y + j, on); x += g.step; }
    return w;
  }
};

}  // namespace rowlet
