#pragma once
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
// Reads JSON without copying it: every value is only a piece of the text. Also base64 and the right way to write texts into JSON.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace rowlet {

struct Json {
  const char *p = nullptr, *e = nullptr;                                       // from the first letter of the value to behind the last one
  Json() = default;
  Json(const char *a, const char *b) : p(a), e(b) { skip(); }
  explicit operator bool() const { return p != nullptr && p < e; }
  bool is_text() const { return *this && *p == '"'; }
  bool is_object() const { return *this && *p == '{'; }
  bool is_list() const { return *this && *p == '['; }

  /// the value with this name (of an object), or nothing
  Json operator[](const char *name) const {
    if (!is_object()) return {}; const char *q = p + 1; const size_t n = strlen(name);
    for (;;) {
      q = space(q); if (q >= e || *q != '"') return {}; const char *k = q + 1; q = text_end(q); if (q > e) return {}; const bool hit = (size_t) (q - 1 - k) == n && !memcmp(k, name, n);
      q = space(q); if (q >= e || *q != ':') return {}; q = space(q + 1); const char *z = value_end(q); if (z > e || z == q) return {}; if (hit) return cut(q, z);
      q = space(z); if (q >= e || *q != ',') return {}; q++;
    }
  }
  /// goes through a list: for (Json i = list.first(); i; i = list.next(i))
  Json first() const { if (!is_list()) return {}; const char *q = space(p + 1); if (q >= e || *q == ']') return {}; const char *z = value_end(q); return z > e ? Json() : cut(q, z); }
  Json next(const Json &i) const { const char *q = space(i.e); if (q >= e || *q != ',') return {}; q = space(q + 1); const char *z = value_end(q); return z > e || z == q ? Json() : cut(q, z); }

  double number(double other = 0) const { if (!*this) return other; const char *q = is_text() ? p + 1 : p; if (!(*q == '-' || (*q >= '0' && *q <= '9'))) return other; return strtod(q, nullptr); }
  bool yes() const { return *this && e - p >= 4 && !memcmp(p, "true", 4); }
  std::string raw() const { return *this ? std::string(p, e) : std::string(); }
  /// the text, with all its special signs
  std::string text() const {
    std::string o; if (!is_text()) return *this ? raw() : o; o.reserve(e - p);
    for (const char *q = p + 1; q < e - 1; q++) {
      if (*q != '\\') { o += *q; continue; } if (++q >= e - 1) break;
      switch (*q) {
        case 'n': o += '\n'; break; case 't': o += ' '; break; case 'r': case 'b': case 'f': break;
        case 'u': { if (e - q < 6) return o; uint32_t c = hex(q + 1); q += 4; if (c >= 0xD800 && c < 0xDC00 && e - q > 7 && q[1] == '\\' && q[2] == 'u') { c = 0x10000 + ((c - 0xD800) << 10) + (hex(q + 3) - 0xDC00); q += 6; }
          if (c < 0x80) o += (char) c; else if (c < 0x800) { o += (char) (0xC0 | c >> 6); o += (char) (0x80 | (c & 63)); } else if (c < 0x10000) { o += (char) (0xE0 | c >> 12); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); } else { o += (char) (0xF0 | c >> 18); o += (char) (0x80 | (c >> 12 & 63)); o += (char) (0x80 | (c >> 6 & 63)); o += (char) (0x80 | (c & 63)); } break; }
        default: o += *q;
      }
    }
    return o;
  }

  /// a text the way JSON wants it, with the quotation marks
  static std::string quote(const std::string &s) { std::string o = "\""; for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += (char) c; } else if (c == '\n') o += "\\n"; else if (c < 32) o += ' '; else o += (char) c; } return o + "\""; }

 protected:
  static Json cut(const char *a, const char *b) { Json j; j.p = a; j.e = b; return j; }
  void skip() { while (p && p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
  const char *space(const char *q) const { while (q < e && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) q++; return q; }
  const char *text_end(const char *q) const { for (q++; q < e;) { const char *z = (const char *) memchr(q, '"', e - q); if (!z) return e + 1; int n = 0; for (const char *k = z - 1; k >= q && *k == '\\'; k--) n++; q = z + 1; if (!(n & 1)) return q; } return e + 1; }
  const char *value_end(const char *q) const {
    if (q >= e) return e + 1; if (*q == '"') return text_end(q);
    if (*q == '{' || *q == '[') { int d = 0; while (q < e) { if (*q == '"') { q = text_end(q); if (q > e) return q; continue; } if (*q == '{' || *q == '[') d++; else if (*q == '}' || *q == ']') if (--d == 0) return q + 1; q++; } return e + 1; }
    while (q < e && *q != ',' && *q != '}' && *q != ']' && *q != ' ' && *q != '\n' && *q != '\r') q++; return q;
  }
  static uint32_t hex(const char *q) { uint32_t v = 0; for (int i = 0; i < 4; i++) { const char c = q[i]; v = v << 4 | (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); } return v; }
};

/// writes n bytes as base64, returns how many letters
inline size_t to_base64(const uint8_t *x, size_t n, char *o) {
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; char *q = o; size_t i = 0;
  for (; i + 2 < n; i += 3) { const uint32_t v = x[i] << 16 | x[i + 1] << 8 | x[i + 2]; *q++ = T[v >> 18]; *q++ = T[v >> 12 & 63]; *q++ = T[v >> 6 & 63]; *q++ = T[v & 63]; }
  if (i < n) { const uint32_t v = x[i] << 16 | (i + 1 < n ? x[i + 1] << 8 : 0); *q++ = T[v >> 18]; *q++ = T[v >> 12 & 63]; *q++ = i + 1 < n ? T[v >> 6 & 63] : '='; *q++ = '='; }
  return q - o;
}
/// reads base64 bit by bit: give it the text, it calls f(byte)
template<typename F> inline void from_base64(const char *p, const char *e, F &&f) {
  uint32_t v = 0; int b = 0;
  for (; p < e; p++) { const char c = *p; int d; if (c >= 'A' && c <= 'Z') d = c - 'A'; else if (c >= 'a' && c <= 'z') d = c - 'a' + 26; else if (c >= '0' && c <= '9') d = c - '0' + 52; else if (c == '+' || c == '-') d = 62; else if (c == '/' || c == '_') d = 63; else continue; v = v << 6 | d; b += 6; if (b >= 8) { b -= 8; f((uint8_t) (v >> b)); } }
}

}  // namespace rowlet
