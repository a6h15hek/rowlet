// Rowlet's real face, played from a small script. usage: story FPS SEED < script > raw frames (grey). lines: MS mood NAME | MS feel NAME FOR | MS gauge t|l|w LABEL TEXT PART WAY FOR | MS end
#ifndef ROWLET_SCALE
#define ROWLET_SCALE 6
#endif
#include "rowlet_face.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <vector>
#include <string>
using namespace rowlet;
int main(int n, char **a) {
  const int fps = atoi(a[1]); srand(atoi(a[2])); std::vector<std::pair<uint32_t, std::string>> S; std::string l; while (std::getline(std::cin, l)) { if (l.empty()) continue; std::istringstream i(l); uint32_t t; i >> t; std::string r; std::getline(i, r); S.push_back({t, r}); }
  Face f; Canvas c; std::vector<uint8_t> p(FACE_WIDE * FACE_HIGH); c.pixels = p.data(); c.stride = FACE_WIDE; const uint32_t T0 = 5000; size_t k = 0; uint32_t end = 1u << 30; for (uint32_t t = 1000; t < T0; t += 20) { f.tick(t); }
  for (int i = 0;; i++) { const uint32_t ms = (uint32_t) (i * 1000.0 / fps), t = T0 + ms;
    for (; k < S.size() && S[k].first <= ms; k++) { std::istringstream s(S[k].second); std::string w; s >> w;
      if (w == "mood") { s >> w; f.set((Mood) mood_by_name(w.c_str()), t); } else if (w == "feel") { uint32_t d; std::string m; s >> m >> d; for (auto &x : m) if (x == '_') x = ' '; f.feel((Mood) mood_by_name(m.c_str()), t, d); }
      else if (w == "gauge") { std::string kind, la, te; float part; int way; uint32_t d; s >> kind >> la >> te >> part >> way >> d; for (auto &x : la) if (x == '_') x = ' '; for (auto &x : te) if (x == '_') x = ' '; Gauge g; g.kind = kind == "t" ? Gauge::TEMPERATURE : kind == "l" ? Gauge::LOUDNESS : kind == "p" ? Gauge::PRESS : Gauge::WORD; g.name(la.c_str(), te.c_str()); g.part = part; g.way = way; f.show(g, t, d); }
      else if (w == "music") { int on; s >> on; f.senses.music = on; f.senses.drive = on ? 0.6f : 0; f.senses.step = on ? 0.5f : 0; } else if (w == "laugh") { int on; s >> on; f.senses.laugh = on; } else if (w == "talk") { int on; s >> on; f.senses.talk = on; } else if (w == "life") { std::string x; s >> x; for (auto &c : x) if (c == '_') c = ' '; for (int q = 0; q < Life::ACTS; q++) if (x == Life::act(q).name) { srand(7 + q); f.life.start(q); } } else if (w == "end") end = ms; }
    if (ms >= end) break; const float s = t / 1000.0f; const Mood m = f.shown(t); if (f.senses.music) f.senses.beat = s / 0.5f; f.level = m == SPEAK ? std::max(0.0f, 0.42f + 0.34f * sinf(s * 21) + 0.22f * sinf(s * 13.3f + 1) + 0.16f * sinf(s * 5.1f)) : m == LISTEN ? std::max(0.05f, 0.45f + 0.35f * sinf(s * 9) * sinf(s * 3.7f)) : 0;
    f.tick(t); c.clear(); f.draw(c); fwrite(p.data(), 1, p.size(), stdout); } }
