#pragma once
// The remote control of an LG air conditioner. One press sends 28 bits: 0x88, a command of 16 bits, and the sum of its four digits.
// An ordinary command holds everything at once (mode, temperature, fan). So Rowlet can make every combination by itself, and it understands every press of the real remote.
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace rowlet {

struct LgAc {
  enum Mode : uint8_t { COOL, DRY, WIND, AUTO, HEAT };
  uint8_t kind = 0;                                                            // which start the remote uses: 0 not seen yet, 1: 3.2 and 9.9 ms, 2: 8.5 and 4.2 ms
  bool on = false; uint8_t mode = COOL, temperature = 24, fan = 5; int8_t up_down = -1, sideways = -1;                     // swings: -1 not known, 0 off, 1 on

  static uint32_t whole(uint16_t c) { return 0x8800000u | (uint32_t) c << 4 | (((c >> 12) + (c >> 8 & 15) + (c >> 4 & 15) + (c & 15)) & 15); }
  /// reads light and dark (in microseconds). Returns the kind of start, or 0 if it is no command for this AC
  static uint8_t read(const std::vector<int32_t> &x, uint16_t &c) {
    if (x.size() < 59 || x.size() > 62) return 0; const uint8_t k = x[0] > 2600 && x[0] < 3900 && x[1] < -8500 ? 1 : x[0] > 7500 && x[0] < 9800 && x[1] < -3400 && x[1] > -5200 ? 2 : 0; if (!k) return 0;
    uint32_t v = 0; for (int i = 0; i < 28; i++) { const int light = x[2 + 2 * i], dark = -x[3 + 2 * i]; if (light < 250 || light > 900 || dark < 250 || dark > 2300) return 0; v = v << 1 | (dark > 1050); }
    c = v >> 4; return whole(c) == v ? k : 0;
  }
  static std::vector<int32_t> light(uint16_t c, uint8_t kind) {
    std::vector<int32_t> x; x.reserve(60); if (kind == 2) { x.push_back(8500); x.push_back(-4250); } else { x.push_back(3200); x.push_back(-9900); } const uint32_t v = whole(c); for (int i = 27; i >= 0; i--) { x.push_back(500); x.push_back(v >> i & 1 ? -1580 : -550); } x.push_back(500); return x;
  }
  uint16_t command(bool already = false) const { return on ? (uint16_t) ((already ? 0x0800 : 0) | mode << 8 | (temperature - 15) << 4 | fan) : 0xC005; }      // already: the AC is on. The remote control marks that
  static bool ordinary(uint16_t c) { return (c & 0xF000) == 0 && (c >> 8 & 7) <= HEAT && (c >> 4 & 15) != 0; }
  void take(uint16_t c) { on = true; mode = c >> 8 & 7; temperature = 15 + (c >> 4 & 15); fan = c & 15; }

  static const char *mode_name(uint8_t m) { static const char *const N[] = {"cool", "dry", "fan only", "auto", "heat"}; return m <= HEAT ? N[m] : "?"; }
  static int mode_by_name(const std::string &s) { if (s.find("cool") != std::string::npos) return COOL; if (s.find("dry") != std::string::npos) return DRY; if (s.find("fan") != std::string::npos || s.find("wind") != std::string::npos) return WIND; if (s.find("heat") != std::string::npos) return HEAT; if (s.find("auto") != std::string::npos || s.find("ai") != std::string::npos) return AUTO; return -1; }
  // the button "6-in-1": how much power the AC may use
  static int strength_by_name(const std::string &s) { if (s.find("40") != std::string::npos) return 0xC080; if (s.find("60") != std::string::npos) return 0xC07E; if (s.find("80") != std::string::npos) return 0xC07D; if (s.find("100") != std::string::npos || s.find("normal") != std::string::npos) return 0xC07F; if (s.find("vir") != std::string::npos || s.find("max") != std::string::npos) return 0x100D; if (s.find("ai") != std::string::npos || s.find("auto") != std::string::npos) return 0x1408; return -1; }
  static const char *strength_name(uint16_t c) { return c == 0xC080 ? "40%" : c == 0xC07E ? "60%" : c == 0xC07D ? "80%" : c == 0xC07F ? "100%" : c == 0x100D ? "VIRAAT" : c == 0x1408 ? "AI MODE" : nullptr; }
  // where the air goes when it does not swing
  static int flow_by_name(const std::string &s) { static const char *const N[] = {"lowest", "low", "middle", "upper", "high", "highest"}; int best = -1; for (int i = 0; i < 6; i++) if (s == N[i]) best = 0x1304 + i; return best; }
  static const char *flow_name(uint16_t c) { static const char *const N[] = {"LOWEST", "LOW", "MIDDLE", "UPPER", "HIGH", "HIGHEST"}; return c >= 0x1304 && c <= 0x1309 ? N[c - 0x1304] : nullptr; }
  static const char *side_name(uint16_t c) { static const char *const N[] = {"FAR LEFT", "LEFT", "MIDDLE", "RIGHT", "FAR RIGHT"}; return c >= 0x130B && c <= 0x130F ? N[c - 0x130B] : nullptr; }      // the vanes from side to side
  // fan: 0 is the lowest, then 9, 2, 10, and 4 is the highest; 5 is automatic
  static const char *fan_name(uint8_t f) { switch (f) { case 0: return "1"; case 1: case 9: return "2"; case 2: return "3"; case 3: case 10: return "4"; case 4: return "5"; case 5: return "auto"; default: return "?"; } }
  static int fan_by_name(const std::string &s) {
    if (s.find("auto") != std::string::npos) return 5; if (s.find("lowest") != std::string::npos || s == "1") return 0; if (s.find("highest") != std::string::npos || s.find("max") != std::string::npos || s.find("full") != std::string::npos || s.find("high") == 0 || s == "5") return 4;
    if (s.find("low") != std::string::npos || s == "2") return 9; if (s.find("med") != std::string::npos || s.find("mid") != std::string::npos || s == "3") return 2; if (s == "4") return 10; return -1;
  }
};

}  // namespace rowlet
