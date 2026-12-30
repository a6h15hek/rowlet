// A small real web server that behaves like the one on the chip, so that the Mac's helper can be tried out here
#include "base.h"
#include <arpa/inet.h>
#include <condition_variable>
#include <mutex>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
struct httpd_conn { int fd; std::mutex m; std::condition_variable c; bool held = false; };
static std::vector<httpd_uri_t> U; static std::vector<std::string> N;
static void serve(int fd) {
  auto *k = new httpd_conn{fd}; std::string b; char x[4096];
  for (;;) {
    size_t h; while ((h = b.find("\r\n\r\n")) == std::string::npos) { const int n = read(fd, x, sizeof(x)); if (n <= 0) { close(fd); return; } b.append(x, n); }
    std::string head = b.substr(0, h); b.erase(0, h + 4); const size_t a = head.find(' '), e = head.find(' ', a + 1); std::string m = head.substr(0, a), u = head.substr(a + 1, e - a - 1), low = head; for (auto &c : low) c = tolower(c); size_t len = 0; const size_t l = low.find("content-length: "); if (l != std::string::npos) len = atoi(low.c_str() + l + 16);
    while (b.size() < len) { const int n = read(fd, x, sizeof(x)); if (n <= 0) { close(fd); return; } b.append(x, n); }
    httpd_req_t q{}; q.conn = k; q.status = "200 OK"; q.body = b.substr(0, len); b.erase(0, len); q.content_len = len; const size_t p = u.find('?'); if (p != std::string::npos) { q.query = u.substr(p + 1); u = u.substr(0, p); } bool hit = false;
    for (size_t i = 0; i < U.size() && !hit; i++) if (N[i] == u && (U[i].method == HTTP_GET) == (m == "GET")) { hit = true; q.user_ctx = U[i].user_ctx; if (U[i].handler(&q) != 0) { close(fd); return; } }
    if (!hit) { q.status = "404 Not Found"; httpd_resp_send(&q, "", 0); } std::unique_lock<std::mutex> w(k->m); k->c.wait(w, [&] { return !k->held; });
  }
}
esp_err_t httpd_start(httpd_handle_t *h, const httpd_config_t *c) {
  const int s = socket(AF_INET, SOCK_STREAM, 0); int one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(c->server_port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(s, (sockaddr *) &a, sizeof(a)) || listen(s, 8)) return -1;
  *h = (void *) 1; std::thread([s] { for (;;) { const int f = accept(s, nullptr, nullptr); if (f >= 0) std::thread(serve, f).detach(); } }).detach(); return 0;
}
esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t *u) { N.push_back(u->uri); U.push_back(*u); return 0; }
int httpd_req_recv(httpd_req_t *q, char *p, size_t n) { n = std::min(n, q->body.size() - q->at); memcpy(p, q->body.data() + q->at, n); q->at += n; return n; }
esp_err_t httpd_resp_set_status(httpd_req_t *q, const char *s) { q->status = s; return 0; }
esp_err_t httpd_resp_send(httpd_req_t *q, const char *p, size_t n) { std::string s = "HTTP/1.1 " + q->status + "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(n) + "\r\n\r\n" + std::string(p, n); return write(q->conn->fd, s.data(), s.size()) == (ssize_t) s.size() ? 0 : -1; }
esp_err_t httpd_resp_sendstr(httpd_req_t *q, const char *p) { return httpd_resp_send(q, p, strlen(p)); }
esp_err_t httpd_req_get_url_query_str(httpd_req_t *q, char *p, size_t n) { if (q->query.empty() || q->query.size() >= n) return -1; strcpy(p, q->query.c_str()); return 0; }
esp_err_t httpd_req_async_handler_begin(httpd_req_t *q, httpd_req_t **o) { { std::lock_guard<std::mutex> l(q->conn->m); q->conn->held = true; } *o = new httpd_req_t(*q); return 0; }
esp_err_t httpd_req_async_handler_complete(httpd_req_t *q) { { std::lock_guard<std::mutex> l(q->conn->m); q->conn->held = false; } q->conn->c.notify_all(); delete q; return 0; }
