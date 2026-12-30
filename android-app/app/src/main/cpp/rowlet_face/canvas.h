#pragma once
// The same picture as on Rowlet's display, but larger: every dot of the display is SCALE x SCALE dots here, and round things are really round.
// It offers exactly what the small canvas of Rowlet offers, so face.h and play.h run unchanged on the phone. Plain C++, no Android in it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#ifndef ROWLET_SCALE
#define ROWLET_SCALE 8
#endif

namespace rowlet {

struct Glyph { uint8_t w, h; int8_t x, y; uint8_t step; uint16_t at; };
struct PixelFont { const Glyph *glyph; const uint8_t *bits; uint8_t first, last, height; };

class Canvas {
 public:
  static constexpr int W = 128, H = 64, SCALE = ROWLET_SCALE, WIDE = W * SCALE, HIGH = H * SCALE;
  uint8_t *pixels = nullptr; int stride = WIDE;                                // one byte for every dot: 0 dark, 255 light. Comes from outside, WIDE x HIGH
  int ox = 0, oy = 0, y0 = 0, y1 = H;

  static int near(float v) { return v > -400 ? v < 400 ? (int) v : 400 : -400; }
  static int whole(float v) { return near(floorf(v + 0.5f)); }

  void clear() { for (int y = 0; y < HIGH; y++) memset(pixels + y * stride, 0, WIDE); }
  bool get(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H && pixels[(y * SCALE + SCALE / 2) * stride + x * SCALE + SCALE / 2] > 127; }
  void dot(int x, int y, bool on = true) { spot_(x, y, 0.60f, on); }
  void row(int x0, int x1, int y, bool on = true) { if (x1 >= x0) area_(x0 - 0.5f, y - 0.5f, x1 + 0.5f, y + 0.5f, on); }
  void box(int x, int y, int w, int h, bool on = true) { if (w > 0 && h > 0) area_(x - 0.5f, y - 0.5f, x + w - 0.5f, y + h - 0.5f, on); }
  void frame(int x, int y, int w, int h, bool on = true) { row(x, x + w - 1, y, on); row(x, x + w - 1, y + h - 1, on); if (h > 2) { box(x, y + 1, 1, h - 2, on); box(x + w - 1, y + 1, 1, h - 2, on); } }
  void line(int x0, int y0, int x1, int y1, bool on = true) { stroke_(x0, y0, x1, y1, 0.55f, on); }
  void oval(float cx, float cy, float rx, float ry, bool on = true, float n = 2.0f) {
    if (!(rx >= 0.5f) || !(ry >= 0.5f)) return; rx += 0.5f; ry += 0.5f;
    rows_(cy - ry, cy + ry, [&](float y, float &a, float &b) { const float t = 1 - powf(fabsf((y - cy) / ry), n); if (t <= 0) return false; const float w = rx * powf(t, 1 / n); a = cx - w; b = cx + w; return true; }, on);
  }
  void arc(float cx, float cy, float half, float bend, float thick, bool on = true) {
    if (!(thick < 60) || !(half < 200)) return; const int n = std::max(8, near(half * 2.5f)); float px = 0, py = 0;
    for (int i = -n; i <= n; i++) { const float u = (float) i / n, x = cx + u * half, y = cy + bend * (1 - u * u) - bend * 0.5f; if (i > -n) stroke_(px, py, x, y, std::max(0.5f, thick / 2), on); px = x; py = y; }
  }
  void disc(float cx, float cy, float r, bool on = true) { if (r >= 0) spot_(cx, cy, r + 0.5f, on); }
  void rbox(float cx, float cy, float w, float h, float r, bool on = true) {
    if (!(w > 0) || !(h > 0)) return; w = std::max(1.0f, w); h = std::max(1.0f, h); cx -= 0.5f; cy -= 0.5f; r = std::max(0.0f, std::min(r, std::min(w, h) / 2)); const float top = cy - h / 2, end = cy + h / 2;
    rows_(top, end, [&](float y, float &a, float &b) { const float d = std::min(y - top, end - y), q = d < r ? r - sqrtf(std::max(0.0f, r * r - (r - d) * (r - d))) : 0; a = cx - w / 2 + q; b = cx + w / 2 - q; return b > a; }, on);
  }
  void bow(float cx, float cy, float rx, float ry, float a0, float a1, float thick, bool on = true) {
    const int n = std::max(6, std::min(400, near(fabsf(a1 - a0) * 10 * std::max(rx, ry)))); float px = 0, py = 0;
    for (int i = 0; i <= n; i++) { const float a = (a0 + (a1 - a0) * i / n) * 6.2831853f, x = cx + rx * cosf(a), y = cy + ry * sinf(a); if (i) stroke_(px, py, x, y, std::max(0.5f, thick / 2), on); px = x; py = y; }
  }
  /// line by line from top to end: f gets the place from 0 (top) to 1 (end) and says from where to where the line goes
  template<typename F> void rows(float top, float end, F f, bool on = true) { rows_(top, end, [&](float y, float &a, float &b) { a = b = 0; f(std::max(0.0f, std::min(1.0f, (y - top) / (end - top))), a, b); return b > a; }, on); }
  /// column by column from x0 to x1: f gets the place from -1 (left) to 1 (right) and says from where to where the column goes
  template<typename F> void columns(float x0, float x1, F f, bool on = true) {
    if (!(x1 > x0) || !(fabsf(x0) < 900) || !(fabsf(x1) < 900)) return; const float l = (x0 + ox + 0.5f) * SCALE, r = (x1 + ox + 0.5f) * SCALE;
    for (int i = std::max(0, (int) floorf(l)); i < std::min(WIDE, (int) ceilf(r)); i++) {
      const float part = std::min(r, i + 1.0f) - std::max(l, (float) i), x = (std::max(l, (float) i) + std::min(r, i + 1.0f)) / 2; float a = 0, b = 0; f((x - l) / (r - l) * 2 - 1, a, b); a = std::max(0.0f, (a + oy + 0.5f) * SCALE); b = std::min((float) HIGH, (b + oy + 0.5f) * SCALE); if (!(b > a)) continue;
      auto mix = [&](int j, float q) { if (j >= HIGH) return; uint8_t &p = pixels[j * stride + i]; const int v = (int) (q * part * 255 + 0.5f); p = on ? std::max<int>(p, v) : std::min<int>(p, 255 - v); };
      const int j0 = (int) a, j1 = (int) b; if (j0 == j1) { mix(j0, b - a); continue; } mix(j0, j0 + 1 - a); for (int j = j0 + 1; j < j1; j++) mix(j, 1); if (b > j1) mix(j1, b - j1);
    }
  }
  void heart(float cx, float cy, float s, bool on = true) {
    if (!(s > 0.3f) || s > 80) return;
    pixels_(cx - s * 1.35f, cy - s * 1.3f, cx + s * 1.35f, cy + s * 1.3f, [&](float x, float y) { const float u = (x - cx) / s, v = -(y - cy) / s + 0.1f, q = u * u + v * v - 0.9f; return q * q * q - 1.15f * u * u * v * v * v <= 0; }, on);
  }
  int width(const PixelFont &f, const char *s) const { int w = 0; for (; *s; s++) { const uint8_t c = *s; if (c >= f.first && c <= f.last) w += f.glyph[c - f.first].step; } return w > 0 ? w - 1 : 0; }
  int text(const PixelFont &f, int x, int y, const char *s, int align = -1, bool on = true) {
    const int w = width(f, s); if (align == 0) x -= w / 2; else if (align > 0) x -= w - 1;
    for (; *s; s++) { const uint8_t c = *s; if (c < f.first || c > f.last) continue; const Glyph &g = f.glyph[c - f.first]; const int by = (g.w + 7) / 8; for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++) if (f.bits[g.at + j * by + i / 8] >> (7 - i % 8) & 1) box(x + g.x + i, y + g.y + j, 1, 1, on); x += g.step; }
    return w;
  }

 protected:
  // Numbers from outside are places on the display: the middle of its first dot is 0, 0. Here the middle of dot (i, j) lies at ((i + 0.5) / SCALE - 0.5, ...)
  static int up_(float v) { return (int) std::max(-100000.0f, std::min(100000.0f, ceilf((v + 0.5f) * SCALE - 0.5f))); }
  // the display keeps its first and last lines free for words (y0, y1). The phone has room, so here the whole picture is used
  int first_(float y) const { return std::max(0, up_(y + oy)); }
  int last_(float y) const { return std::min(HIGH - 1, up_(y + oy) - 1); }
  /// one line from a to b, with soft ends
  void span_(int j, float a, float b, bool on) {
    a = (a + ox + 0.5f) * SCALE; b = (b + ox + 0.5f) * SCALE; if (!(b > a) || b <= 0 || a >= WIDE) return; a = std::max(a, 0.0f); b = std::min(b, (float) WIDE); uint8_t *p = pixels + j * stride; const int i = (int) a, k = (int) b;
    auto mix = [&](int x, float part) { if (x >= WIDE) return; const int v = (int) (part * 255 + 0.5f); p[x] = on ? std::max<int>(p[x], v) : std::min<int>(p[x], 255 - v); };
    if (i == k) { mix(i, b - a); return; } mix(i, i + 1 - a); if (k > i + 1) memset(p + i + 1, on ? 255 : 0, k - i - 1); if (b > k) mix(k, b - k);
  }
  template<typename F> void rows_(float top, float end, F f, bool on) { const int e = last_(end); for (int j = first_(top); j <= e; j++) { float a, b; if (f((j + 0.5f) / SCALE - 0.5f - oy, a, b)) span_(j, a, b, on); } }
  void area_(float a, float top, float b, float end, bool on) { rows_(top, end, [&](float, float &x, float &z) { x = a; z = b; return true; }, on); }
  void spot_(float cx, float cy, float r, bool on) { if (!(r < 400)) return; rows_(cy - r, cy + r, [&](float y, float &a, float &b) { const float q = r * r - (y - cy) * (y - cy); if (q <= 0) return false; const float w = sqrtf(q); a = cx - w; b = cx + w; return true; }, on); }
  /// a thick line with round ends
  void stroke_(float xa, float ya, float xb, float yb, float r, bool on) {
    if (!(fabsf(xa) < 900) || !(fabsf(ya) < 900) || !(fabsf(xb) < 900) || !(fabsf(yb) < 900)) return; const float dx = xb - xa, dy = yb - ya, len = sqrtf(dx * dx + dy * dy); if (len < 0.01f) { spot_(xa, ya, r, on); return; } const float nx = -dy / len * r, ny = dx / len * r;
    spot_(xa, ya, r, on); spot_(xb, yb, r, on); const float X[4] = {xa + nx, xb + nx, xb - nx, xa - nx}, Y[4] = {ya + ny, yb + ny, yb - ny, ya - ny};
    rows_(*std::min_element(Y, Y + 4), *std::max_element(Y, Y + 4), [&](float y, float &a, float &b) { a = 1e9f; b = -1e9f; for (int i = 0; i < 4; i++) { const int k = (i + 1) & 3; if ((Y[i] <= y) != (Y[k] <= y)) { const float x = X[i] + (y - Y[i]) * (X[k] - X[i]) / (Y[k] - Y[i]); a = std::min(a, x); b = std::max(b, x); } } return b > a; }, on);
  }
  template<typename F> void pixels_(float a, float top, float b, float end, F f, bool on) {
    const int e = last_(end), i0 = std::max(0, up_(a + ox)), i1 = std::min(WIDE - 1, up_(b + ox)); for (int j = first_(top); j <= e; j++) { uint8_t *p = pixels + j * stride; const float y = (j + 0.5f) / SCALE - 0.5f - oy; for (int i = i0; i <= i1; i++) if (f((i + 0.5f) / SCALE - 0.5f - ox, y)) p[i] = on ? 255 : 0; }
  }
};

}  // namespace rowlet
