#pragma once
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
// An encrypted line to a server on the internet: for a talk that stays open (websocket) and for single questions (https).
// Everything here is used by one task only, so nothing has to be locked.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include "json.h"
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_tls.h>
#include <lwip/sockets.h>

namespace rowlet {

inline uint32_t now_ms() { return (uint32_t) (esp_timer_get_time() / 1000); }

struct Block {                                                                 // a piece of the big memory that grows when needed. Always has a zero behind the end
  char *p = nullptr; size_t n = 0, room = 0;
  ~Block() { heap_caps_free(p); }
  Block() = default; Block(const Block &) = delete; Block &operator=(const Block &) = delete;
  bool need(size_t k) { if (k + 1 <= room) return true; const size_t r = std::max<size_t>(k + 1, room + room / 2 + 4096); auto *q = (char *) heap_caps_realloc(p, r, MALLOC_CAP_SPIRAM); if (!q) return false; p = q; room = r; return true; }
  bool add(const void *x, size_t k) { if (!need(n + k)) return false; memcpy(p + n, x, k); n += k; p[n] = 0; return true; }
  bool add(const std::string &s) { return add(s.data(), s.size()); }
  void clear() { n = 0; if (p) p[0] = 0; }
};

class Line {
 public:
  std::string why; int code = 0;                                               // why it was closed
  uint32_t used = 0;                                                           // when something was sent last
  int calm = 0;                                                                // ms of rest before the next 8 kB are read: a long answer does not have to come faster than this
  ~Line() { close(); }

  bool open(const char *host, int wait_ms = 8000) {
    close(); why.clear(); code = 0; tls_ = esp_tls_init(); if (!tls_) return fail("no memory");
    esp_tls_cfg_t c = {}; c.crt_bundle_attach = esp_crt_bundle_attach; c.timeout_ms = wait_ms;
#ifdef CONFIG_ESP_TLS_CLIENT_SESSION_TICKETS
    if (ticket_ && ticket_host_ == host) c.client_session = ticket_;           // both sides still know each other: the greeting is much shorter
#endif
    if (esp_tls_conn_new_sync(host, strlen(host), 443, &c, tls_) != 1) { int e = 0, f = 0; esp_tls_error_handle_t h; if (esp_tls_get_error_handle(tls_, &h) == ESP_OK) esp_tls_get_and_clear_last_error(h, &e, &f); return fail("no connection to " + std::string(host) + " (" + std::to_string(e) + ")"); }
#ifdef CONFIG_ESP_TLS_CLIENT_SESSION_TICKETS
    if (auto *n = esp_tls_get_client_session(tls_)) { if (ticket_) esp_tls_free_client_session(ticket_); ticket_ = n; ticket_host_ = host; }
#endif
    int s = -1; if (esp_tls_get_conn_sockfd(tls_, &s) == ESP_OK) { int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)); } host_ = host; in_.clear(); at_ = 0; out_bytes_ = in_bytes_ = 0; used = now_ms(); return true;
  }
  bool is_open() const { return tls_ != nullptr; }
  void close() {                                                               // says goodbye. Without it Google believes for some seconds that Rowlet is still there, and refuses the next call
    if (tls_) { if (talking_) { uint8_t h[8] = {0x88, 0x82}; esp_fill_random(h + 2, 4); h[6] = 3 ^ h[2]; h[7] = 0xE8 ^ h[3]; esp_tls_conn_write(tls_, h, 8); } esp_tls_conn_destroy(tls_); tls_ = nullptr; } talking_ = false; in_.clear(); at_ = 0;
  }

  bool send(const void *x, size_t n) {
    const auto *p = (const uint8_t *) x; const uint32_t t = now_ms();
    while (n) { if (!tls_) return false; const int k = esp_tls_conn_write(tls_, p, std::min<size_t>(n, 4096)); if (k > 0) { p += k; n -= k; out_bytes_ += k; continue; } if ((k == ESP_TLS_ERR_SSL_WANT_READ || k == ESP_TLS_ERR_SSL_WANT_WRITE) && now_ms() - t < 8000) { vTaskDelay(1); continue; } return fail("sending failed"); }
    used = now_ms(); return true;
  }
  /// waits at most so long for something new. 1: there is something, 0: nothing yet, -1: closed
  int more(int wait_ms) {
    if (!tls_) return -1; if (calm) vTaskDelay(pdMS_TO_TICKS(calm)); else if (now_ms() - rest_ > 50) { vTaskDelay(pdMS_TO_TICKS(2)); rest_ = now_ms(); }      // a long answer arrives within seconds. Others need the chip too
    if (esp_tls_get_bytes_avail(tls_) <= 0) { int s = -1; if (esp_tls_get_conn_sockfd(tls_, &s) != ESP_OK || s < 0) { fail("closed"); return -1; } fd_set r; FD_ZERO(&r); FD_SET(s, &r); timeval t = {wait_ms / 1000, (wait_ms % 1000) * 1000}; const int q = select(s + 1, &r, nullptr, nullptr, &t); if (q == 0) return 0; if (q < 0) { fail("closed"); return -1; } }
    if (at_ && at_ == in_.n) { in_.clear(); at_ = 0; } if (at_ > 65536) { memmove(in_.p, in_.p + at_, in_.n - at_); in_.n -= at_; at_ = 0; }
    if (!in_.need(in_.n + 8192)) { fail("no memory"); return -1; }
    const int k = esp_tls_conn_read(tls_, in_.p + in_.n, 8192); if (k > 0) { in_.n += k; in_bytes_ += k; in_.p[in_.n] = 0; return 1; }
    if (k == ESP_TLS_ERR_SSL_WANT_READ || k == ESP_TLS_ERR_SSL_WANT_WRITE) return 0; fail("closed"); return -1;
  }

  // ---------------------------------------------------------------- a talk that stays open (websocket)
  bool talk(const char *path, const std::string &headers) {
    uint8_t k[16]; esp_fill_random(k, 16); char b[32]; b[to_base64(k, 16, b)] = 0; msg_.clear();
    std::string q = std::string("GET ") + path + " HTTP/1.1\r\nHost: " + host_ + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + b + "\r\nSec-WebSocket-Version: 13\r\n" + headers + "\r\n"; const bool ok = send(q.data(), q.size()); std::fill(q.begin(), q.end(), 0); if (!ok) return false;
    const uint32_t t = now_ms(); const char *z = nullptr;
    while (!(in_.n > at_ && (z = strstr(in_.p + at_, "\r\n\r\n")))) { if (now_ms() - t > 8000) return fail("no answer"); if (more(200) < 0) return false; }
    if (!strstr(in_.p + at_, " 101 ")) { code = atoi(in_.p + at_ + 9); return fail("refused: " + std::string(in_.p + at_, std::min<size_t>(in_.n - at_, 200))); } at_ = z + 4 - in_.p; talking_ = true; return true;
  }
  bool say(const char *x, size_t n, int op = 1) {                              // sends one message
    uint8_t h[14]; int k = 2; h[0] = 0x80 | op; if (n < 126) h[1] = 0x80 | n; else if (n < 65536) { h[1] = 0x80 | 126; h[2] = n >> 8; h[3] = n; k = 4; } else { h[1] = 0x80 | 127; memset(h + 2, 0, 4); h[6] = n >> 24; h[7] = n >> 16; h[8] = n >> 8; h[9] = n; k = 10; }
    uint8_t m[4]; esp_fill_random(m, 4); memcpy(h + k, m, 4); k += 4; if (!out_.need(k + n)) return fail("no memory"); memcpy(out_.p, h, k); for (size_t i = 0; i < n; i++) out_.p[k + i] = x[i] ^ m[i & 3]; return send(out_.p, k + n);
  }
  bool say(const std::string &s) { return say(s.data(), s.size()); }
  /// 1: a whole message is in message(), 0: nothing yet, -1: closed (see code and why)
  int hear(int wait_ms) {
    for (;;) {
      const int r = piece(); if (r) return r; const int m = more(wait_ms); if (m <= 0) return m; wait_ms = 0;
    }
  }
  const Block &message() const { return msg_; }
  /// for tests: what lies in the receiver, not read yet
  std::string left() const { char b[120]; const auto *q = (const uint8_t *) in_.p + at_; const size_t k = in_.p ? in_.n - at_ : 0; int p = snprintf(b, sizeof(b), "sent %u bytes, got %u, not read %u, in the box %d:", (unsigned) out_bytes_, (unsigned) in_bytes_, (unsigned) k, tls_ ? (int) esp_tls_get_bytes_avail(tls_) : -1); for (size_t i = 0; i < k && i < 6; i++) p += snprintf(b + p, sizeof(b) - p, " %02x", q[i]); return b; }

  // ---------------------------------------------------------------- one question, one answer (https). Returns the number of the answer (200 = good), or 0
  int ask(const char *host, const std::string &path, const std::string &headers, const std::string *body, Block &answer, size_t most = 200000, int wait_ms = 25000, bool (*stop)(void *) = nullptr, void *who = nullptr) {
    answer.clear(); if (!open(host)) return 0; std::string q = std::string(body ? "POST " : "GET ") + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: rowlet\r\nAccept: */*\r\nConnection: close\r\n" + headers; if (body) q += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body->size()) + "\r\n"; q += "\r\n";
    bool ok = send(q.data(), q.size()); std::fill(q.begin(), q.end(), 0); if (ok && body) ok = send(body->data(), body->size()); if (!ok) { close(); return 0; }
    const uint32_t t = now_ms(); size_t head = 0; int got = 0; bool parts = false; size_t len = SIZE_MAX;
    for (;;) {
      if (now_ms() - t > (uint32_t) wait_ms || (stop && stop(who))) { why = "took too long"; close(); return 0; } const int r = more(100);
      if (!head && in_.n) { const char *z = strstr(in_.p, "\r\n\r\n"); if (z) { head = z + 4 - in_.p; got = atoi(in_.p + 9); for (char *c = in_.p; c < z; c++) *c = tolower(*c); std::string h(in_.p, head); parts = h.find("transfer-encoding: chunked") != std::string::npos; const size_t l = h.find("content-length: "); if (l != std::string::npos) len = strtoul(h.c_str() + l + 16, nullptr, 10); } }
      if (head && (in_.n - head >= len || in_.n - head > most || (parts && in_.n > head + 4 && !memcmp(in_.p + in_.n - 5, "0\r\n\r\n", 5)))) break; if (r < 0) break;
      if (at_) at_ = 0;                                                        // everything stays in the memory until it is read below
    }
    if (head) { if (!parts) answer.add(in_.p + head, std::min(in_.n - head, len)); else for (size_t i = head; i < in_.n;) { char *z; const size_t k = strtoul(in_.p + i, &z, 16); while (z < in_.p + in_.n && *z != '\n') z++; i = z + 1 - in_.p; if (!k || i >= in_.n) break; answer.add(in_.p + i, std::min(k, in_.n - i)); i += k + 2; } }
    close(); return got;
  }

 protected:
  bool talking_ = false;
  bool fail(const std::string &s) { why = s; talking_ = false; if (tls_) { esp_tls_conn_destroy(tls_); tls_ = nullptr; } return false; }
  int piece() {                                                                // the next part of a message, if it is complete
    for (;;) {
      const auto *b = (const uint8_t *) in_.p + at_; const size_t have = in_.n - at_; if (have < 2) return 0; size_t n = b[1] & 127, k = 2; if (n == 126) { if (have < 4) return 0; n = b[2] << 8 | b[3]; k = 4; } else if (n == 127) { if (have < 10) return 0; n = (size_t) b[6] << 24 | b[7] << 16 | b[8] << 8 | b[9]; k = 10; }
      if (n > 1500000) { fail("message too big"); return -1; } if (have < k + n) return 0; const int op = b[0] & 15; const bool last = b[0] & 128; const char *x = in_.p + at_ + k;
      if (op == 8) { code = n >= 2 ? (uint8_t) x[0] << 8 | (uint8_t) x[1] : 1005; const std::string w = n > 2 ? std::string(x + 2, n - 2) : std::string("closed"); fail(w); return -1; }
      if (op == 9) { std::string q(x, n); at_ += k + n; if (!say(q.data(), q.size(), 10)) return -1; continue; }
      if (op == 10) { at_ += k + n; continue; }
      if (op) msg_.clear(); if (!msg_.add(x, n)) { fail("no memory"); return -1; } at_ += k + n; if (last) return 1;
    }
  }
#ifdef CONFIG_ESP_TLS_CLIENT_SESSION_TICKETS
  esp_tls_client_session_t *ticket_ = nullptr; std::string ticket_host_;
#endif
  esp_tls_t *tls_ = nullptr; std::string host_; Block in_, out_, msg_; size_t at_ = 0; uint32_t out_bytes_ = 0, in_bytes_ = 0, rest_ = 0;
};

}  // namespace rowlet
