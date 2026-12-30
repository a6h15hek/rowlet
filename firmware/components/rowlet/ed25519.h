#pragma once
// Compact, dependency-free Ed25519 signature verification (RFC 8032) using TweetNaCl-style
// radix-2^16 field arithmetic and SHA-512. Zero heap allocations; safe on ESP32-S3 and host.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rowlet {

class Sha512 {
 public:
  Sha512() {
    static const uint64_t H[8] = {
      0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
      0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL
    };
    memcpy(h_, H, sizeof(H));
  }
  void add(const void *x, size_t n) {
    const auto *p = (const uint8_t *) x;
    all_ += n;
    while (n--) {
      b_[k_++] = *p++;
      if (k_ == 128) block_();
    }
  }
  void end(uint8_t out[64]) {
    const uint64_t bits_lo = all_ * 8;
    const uint64_t bits_hi = all_ >> 61;
    uint8_t c = 0x80;
    add(&c, 1);
    c = 0;
    while (k_ != 112) add(&c, 1);
    for (int i = 7; i >= 0; i--) { c = (uint8_t) (bits_hi >> (8 * i)); add(&c, 1); }
    for (int i = 7; i >= 0; i--) { c = (uint8_t) (bits_lo >> (8 * i)); add(&c, 1); }
    for (int i = 0; i < 8; i++) {
      for (int j = 0; j < 8; j++) out[i * 8 + j] = (uint8_t) (h_[i] >> (56 - 8 * j));
    }
  }

 private:
  static inline uint64_t ror_(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
  void block_() {
    static const uint64_t K[80] = {
      0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
      0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
      0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
      0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
      0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
      0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
      0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
      0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
      0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
      0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
      0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
      0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
      0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
      0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
      0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
      0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
      0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
      0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
      0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
      0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
    };
    uint64_t w[80];
    for (int i = 0; i < 16; i++) {
      w[i] = 0;
      for (int j = 0; j < 8; j++) w[i] = (w[i] << 8) | b_[i * 8 + j];
    }
    for (int i = 16; i < 80; i++) {
      const uint64_t s0 = ror_(w[i - 15], 1) ^ ror_(w[i - 15], 8) ^ (w[i - 15] >> 7);
      const uint64_t s1 = ror_(w[i - 2], 19) ^ ror_(w[i - 2], 61) ^ (w[i - 2] >> 6);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint64_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 80; i++) {
      const uint64_t S1 = ror_(e, 14) ^ ror_(e, 18) ^ ror_(e, 41);
      const uint64_t ch = (e & f) ^ ((~e) & g);
      const uint64_t t1 = h + S1 + ch + K[i] + w[i];
      const uint64_t S0 = ror_(a, 28) ^ ror_(a, 34) ^ ror_(a, 39);
      const uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint64_t t2 = S0 + maj;
      h = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
    h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    k_ = 0;
  }
  uint64_t h_[8];
  uint8_t b_[128];
  int k_ = 0;
  uint64_t all_ = 0;
};

namespace ed25519_detail {

using Gf = int64_t[16];

static const Gf GF0 = {0};
static const Gf GF1 = {1};
static const Gf D = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
static const Gf D2 = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
static const Gf X = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
static const Gf Y = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
static const Gf I = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

static const uint8_t L_ORDER[32] = {
  0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10
};

inline void set25519(Gf r, const Gf a) { for (int i = 0; i < 16; i++) r[i] = a[i]; }
inline void car25519(Gf o) {
  for (int i = 0; i < 16; i++) {
    o[i] += (1LL << 16);
    const int64_t c = o[i] >> 16;
    o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
    o[i] -= (uint64_t) c << 16;
  }
}
inline void sel25519(Gf p, Gf q, int b) {
  const int64_t c = ~(b - 1);
  for (int i = 0; i < 16; i++) {
    const int64_t t = c & (p[i] ^ q[i]);
    p[i] ^= t;
    q[i] ^= t;
  }
}
inline void pack25519(uint8_t o[32], const Gf n) {
  Gf m, t;
  set25519(t, n);
  car25519(t);
  car25519(t);
  car25519(t);
  for (int j = 0; j < 2; j++) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; i++) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    const int b = (int) ((m[15] >> 16) & 1);
    m[14] &= 0xffff;
    sel25519(t, m, 1 - b);
  }
  for (int i = 0; i < 16; i++) {
    o[2 * i] = (uint8_t) (t[i] & 0xff);
    o[2 * i + 1] = (uint8_t) (t[i] >> 8);
  }
}
inline int neq25519(const Gf a, const Gf b) {
  uint8_t c[32], d[32];
  pack25519(c, a);
  pack25519(d, b);
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= (uint8_t) (c[i] ^ d[i]);
  return diff != 0;
}
inline uint8_t par25519(const Gf a) {
  uint8_t d[32];
  pack25519(d, a);
  return d[0] & 1;
}
inline void unpack25519(Gf o, const uint8_t n[32]) {
  for (int i = 0; i < 16; i++) o[i] = (int64_t) n[2 * i] + ((int64_t) n[2 * i + 1] << 8);
  o[15] &= 0x7fff;
}
inline void A(Gf o, const Gf a, const Gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
inline void Z(Gf o, const Gf a, const Gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
inline void M(Gf o, const Gf a, const Gf b) {
  int64_t t[31] = {0};
  for (int i = 0; i < 16; i++)
    for (int j = 0; j < 16; j++)
      t[i + j] += a[i] * b[j];
  for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
  for (int i = 0; i < 16; i++) o[i] = t[i];
  car25519(o);
  car25519(o);
}
inline void S(Gf o, const Gf a) { M(o, a, a); }
inline void inv25519(Gf o, const Gf i) {
  Gf c;
  set25519(c, i);
  for (int a = 253; a >= 0; a--) {
    S(c, c);
    if (a != 2 && a != 4) M(c, c, i);
  }
  set25519(o, c);
}
inline void pow2523(Gf o, const Gf i) {
  Gf c;
  set25519(c, i);
  for (int a = 250; a >= 0; a--) {
    S(c, c);
    if (a != 1) M(c, c, i);
  }
  set25519(o, c);
}
inline void add_pt(Gf p[4], Gf q[4]) {
  Gf a, b, c, d, t, e, f, g, h;
  Z(a, p[1], p[0]); Z(t, q[1], q[0]); M(a, a, t);
  A(b, p[0], p[1]); A(t, q[0], q[1]); M(b, b, t);
  M(c, p[3], q[3]); M(c, c, D2);
  M(d, p[2], q[2]); A(d, d, d);
  Z(e, b, a); Z(f, d, c); A(g, d, c); A(h, b, a);
  M(p[0], e, f); M(p[1], h, g); M(p[2], g, f); M(p[3], e, h);
}
inline void cswap_pt(Gf p[4], Gf q[4], uint8_t b) {
  for (int i = 0; i < 4; i++) sel25519(p[i], q[i], b);
}
inline void pack_pt(uint8_t r[32], Gf p[4]) {
  Gf tx, ty, zi;
  inv25519(zi, p[2]);
  M(tx, p[0], zi);
  M(ty, p[1], zi);
  pack25519(r, ty);
  r[31] ^= (uint8_t) (par25519(tx) << 7);
}
inline void scalarmult(Gf p[4], Gf q[4], const uint8_t s[32]) {
  set25519(p[0], GF0); set25519(p[1], GF1); set25519(p[2], GF1); set25519(p[3], GF0);
  for (int i = 255; i >= 0; i--) {
    const uint8_t b = (s[i / 8] >> (i & 7)) & 1;
    cswap_pt(p, q, b);
    add_pt(q, p);
    add_pt(p, p);
    cswap_pt(p, q, b);
  }
}
inline void scalarbase(Gf p[4], const uint8_t s[32]) {
  Gf q[4];
  set25519(q[0], X); set25519(q[1], Y); set25519(q[2], GF1); M(q[3], X, Y);
  scalarmult(p, q, s);
}
inline bool is_canonical_field(const uint8_t s[32]) {
  // Strictly less than p = 2^255 - 19 (ignoring sign bit 255)
  uint8_t y[32];
  memcpy(y, s, 32);
  y[31] &= 0x7f;
  static const uint8_t P[32] = {
    0xed, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f
  };
  for (int i = 31; i >= 0; i--) {
    if (y[i] < P[i]) return true;
    if (y[i] > P[i]) return false;
  }
  return false;
}
inline bool is_canonical_scalar(const uint8_t s[32]) {
  for (int i = 31; i >= 0; i--) {
    if (s[i] < L_ORDER[i]) return true;
    if (s[i] > L_ORDER[i]) return false;
  }
  return false;
}
inline bool unpackneg(Gf r[4], const uint8_t p[32]) {
  if (!is_canonical_field(p)) return false;
  Gf t, chk, num, den, den2, den4, den6;
  set25519(r[2], GF1);
  unpack25519(r[1], p);
  S(num, r[1]);
  M(den, num, D);
  Z(num, num, r[2]);
  A(den, r[2], den);
  S(den2, den);
  S(den4, den2);
  M(den6, den4, den2);
  M(t, den6, num);
  M(t, t, den);
  pow2523(t, t);
  M(t, t, num);
  M(t, t, den);
  M(t, t, den);
  M(r[0], t, den);
  S(chk, r[0]);
  M(chk, chk, den);
  if (neq25519(chk, num)) M(r[0], r[0], I);
  S(chk, r[0]);
  M(chk, chk, den);
  if (neq25519(chk, num)) return false;
  if (par25519(r[0]) == (p[31] >> 7)) Z(r[0], GF0, r[0]);
  M(r[3], r[0], r[1]);
  return true;
}
inline void modL(uint8_t r[32], int64_t x[64]) {
  for (int i = 63; i >= 32; i--) {
    int64_t carry = 0;
    for (int j = i - 32; j < i - 12; j++) {
      x[j] += carry - 16 * x[i] * L_ORDER[j - (i - 32)];
      carry = (x[j] + 128) >> 8;
      x[j] -= carry * 256;
    }
    x[i - 12] += carry;
    x[i] = 0;
  }
  int64_t carry = 0;
  for (int j = 0; j < 32; j++) {
    x[j] += carry - (x[31] >> 4) * L_ORDER[j];
    carry = x[j] >> 8;
    x[j] &= 255;
  }
  for (int j = 0; j < 32; j++) x[j] -= carry * L_ORDER[j];
  for (int i = 0; i < 32; i++) {
    x[i + 1] += x[i] >> 8;
    r[i] = (uint8_t) (x[i] & 255);
  }
}
inline void reduce(uint8_t r[64]) {
  int64_t x[64];
  for (int i = 0; i < 64; i++) x[i] = r[i];
  for (int i = 0; i < 64; i++) r[i] = 0;
  modL(r, x);
}

}  // namespace ed25519_detail

/// Returns true iff `sig` (64 bytes) is a valid Ed25519 signature over `msg[0..len-1]` under `pub` (32 bytes).
/// Rejects all-zero public keys, non-canonical S >= L, and non-canonical R/A encodings.
inline bool ed25519_verify(const uint8_t sig[64], const void *msg, size_t len, const uint8_t pub[32]) {
  using namespace ed25519_detail;
  uint8_t any = 0;
  for (int i = 0; i < 32; i++) any |= pub[i];
  if (!any) return false;
  if (!is_canonical_scalar(sig + 32)) return false;
  if (!is_canonical_field(sig)) return false;
  Gf p[4], q[4];
  if (!unpackneg(q, pub)) return false;
  uint8_t h[64];
  Sha512 sh;
  sh.add(sig, 32);
  sh.add(pub, 32);
  sh.add(msg, len);
  sh.end(h);
  reduce(h);
  scalarmult(p, q, h);
  scalarbase(q, sig + 32);
  add_pt(p, q);
  uint8_t t[32];
  pack_pt(t, p);
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= (uint8_t) (t[i] ^ sig[i]);
  return diff == 0;
}

}  // namespace rowlet
