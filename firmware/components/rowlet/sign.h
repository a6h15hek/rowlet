#pragma once
// Signs a message with a key that only two sides know (HMAC with SHA-256). So Rowlet and the app on the Mac know that a message really comes from the other one.
#include <cstdint>
#include <cstring>
#include <string>

namespace rowlet {

class Sha256 {
 public:
  Sha256() { static const uint32_t H[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; memcpy(h_, H, 32); }
  void add(const void *x, size_t n) { const auto *p = (const uint8_t *) x; all_ += n; while (n--) { b_[k_++] = *p++; if (k_ == 64) block(); } }
  void end(uint8_t *out) {
    const uint64_t bits = all_ * 8; uint8_t c = 0x80; add(&c, 1); c = 0; while (k_ != 56) add(&c, 1);
    for (int i = 7; i >= 0; i--) { c = bits >> (8 * i); add(&c, 1); } for (int i = 0; i < 32; i++) out[i] = h_[i / 4] >> (24 - 8 * (i % 4));
  }
 protected:
  static uint32_t r(uint32_t x, int n) { return x >> n | x << (32 - n); }
  void block() {
    static const uint32_t K[64] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) w[i] = (uint32_t) b_[4 * i] << 24 | (uint32_t) b_[4 * i + 1] << 16 | (uint32_t) b_[4 * i + 2] << 8 | b_[4 * i + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, h_, 32);
    for (int i = 0; i < 64; i++) {
      const uint32_t a = v[7] + (r(v[4], 6) ^ r(v[4], 11) ^ r(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (r(v[0], 2) ^ r(v[0], 13) ^ r(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h_[i] += v[i]; k_ = 0;
  }
  uint32_t h_[8]; uint8_t b_[64]; int k_ = 0; uint64_t all_ = 0;
};

/// the signature as 64 letters
inline std::string sign(const std::string &key, const std::string &text) {
  uint8_t k[64] = {}, a[64], b[64], d[32]; if (key.size() > 64) { Sha256 s; s.add(key.data(), key.size()); s.end(k); } else memcpy(k, key.data(), key.size()); for (int i = 0; i < 64; i++) { a[i] = k[i] ^ 0x36; b[i] = k[i] ^ 0x5c; }
  Sha256 in; in.add(a, 64); in.add(text.data(), text.size()); in.end(d); Sha256 out; out.add(b, 64); out.add(d, 32); out.end(d);
  std::string o; for (uint8_t v : d) { o += "0123456789abcdef"[v >> 4]; o += "0123456789abcdef"[v & 15]; } return o;
}
/// compares without giving away by its speed how much was right
inline bool same_sign(const std::string &a, const std::string &b) { if (a.size() != b.size()) return false; uint8_t d = 0; for (size_t i = 0; i < a.size(); i++) d |= a[i] ^ b[i]; return !d; }

}  // namespace rowlet
