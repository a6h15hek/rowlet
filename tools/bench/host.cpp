// Runs Rowlet's program on this computer. The microphone hears quiet noise and the given sound files, the speaker writes into out.pcm
#include "../../firmware/components/rowlet/mind.h"
#include "stub/base.h"
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <iomanip>
#define protected public
#define private public
#include "../../firmware/components/rowlet/rowlet.h"
#undef protected
#undef private
#include <openssl/ssl.h>
#include <arpa/inet.h>
#include <csignal>
#include <fstream>
#include <iostream>
#include <random>
static auto T0 = std::chrono::steady_clock::now();
int64_t esp_timer_get_time() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count(); }
void vTaskDelay(uint32_t ms) { usleep(ms * 1000); } TickType_t xTaskGetTickCount() { return esp_timer_get_time() / 1000; }
void vTaskDelayUntil(TickType_t *t, uint32_t ms) { *t += ms; const int32_t d = *t - xTaskGetTickCount(); if (d > 0) vTaskDelay(d); }
BaseType_t xTaskCreatePinnedToCore(void (*f)(void *), const char *, int, void *a, int, TaskHandle_t *, int) { std::thread(f, a).detach(); return 1; }
QueueHandle_t xQueueCreate(size_t n, size_t size) { auto *q = new Q; q->n = n; q->size = size; return q; }
int xQueueSend(QueueHandle_t q, const void *x, uint32_t) { std::lock_guard<std::mutex> l(q->m); if (q->d.size() >= q->n) return 0; q->d.emplace_back((const char *) x, q->size); q->c.notify_one(); return 1; }
int xQueuePeek(QueueHandle_t q, void *x, uint32_t) { std::lock_guard<std::mutex> l(q->m); if (q->d.empty()) return 0; memcpy(x, q->d.front().data(), q->size); return 1; }
int xQueueReceive(QueueHandle_t q, void *x, uint32_t ms) { std::unique_lock<std::mutex> l(q->m); if (!q->c.wait_for(l, std::chrono::milliseconds(ms), [&] { return !q->d.empty(); })) return 0; memcpy(x, q->d.front().data(), q->size); q->d.pop_front(); return 1; }
struct esp_tls { SSL *s = nullptr; int fd = -1; }; static SSL_CTX *CTX;
esp_tls_t *esp_tls_init() { return new esp_tls; }
int esp_tls_conn_new_sync(const char *, int, int, const esp_tls_cfg_t *, esp_tls_t *t) { t->fd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9443); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); usleep(700000); if (connect(t->fd, (sockaddr *) &a, sizeof(a))) return -1; t->s = SSL_new(CTX); SSL_set_fd(t->s, t->fd); return SSL_connect(t->s) == 1 ? 1 : -1; }
esp_err_t esp_tls_get_conn_sockfd(esp_tls_t *t, int *s) { *s = t->fd; return 0; } int esp_tls_conn_write(esp_tls_t *t, const void *p, size_t n) { return SSL_write(t->s, p, n); } int esp_tls_conn_read(esp_tls_t *t, void *p, size_t n) { const int r = SSL_read(t->s, p, n); return r > 0 ? r : 0; } int esp_tls_get_bytes_avail(esp_tls_t *t) { return SSL_pending(t->s); }
int esp_tls_conn_destroy(esp_tls_t *t) { if (t->s) SSL_free(t->s); if (t->fd >= 0) close(t->fd); delete t; return 0; }
static std::map<std::string, std::string> NV; esp_err_t nvs_open(const char *, int, nvs_handle_t *h) { *h = 1; return 0; } esp_err_t nvs_get_blob(nvs_handle_t, const char *k, void *p, size_t *n) { auto i = NV.find(k); if (i == NV.end()) return -1; if (p) memcpy(p, i->second.data(), i->second.size()); *n = i->second.size(); return 0; } esp_err_t nvs_set_blob(nvs_handle_t, const char *k, const void *p, size_t n) { if (strlen(k) > 15) abort(); NV[k] = std::string((const char *) p, n); return 0; } esp_err_t nvs_erase_key(nvs_handle_t, const char *k) { NV.erase(k); return 0; }
static FILE *OUT; static int64_t next_ = 0; static std::mt19937 rnd(1); static std::normal_distribution<float> noise(0, 270000);
static std::deque<std::vector<float>> hist; static float z1 = 0, z2 = 0;
esp_err_t i2s_new_channel(const i2s_chan_config_t *, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx) { if (tx) *tx = (void *) 1; if (rx) *rx = (void *) 2; return 0; }
static std::atomic<bool> mac_on{false}; static double beep_ph; int beep_every = 0; int64_t beep_at = 0;
esp_err_t i2s_channel_read(i2s_chan_handle_t, void *p, size_t n, size_t *got, uint32_t) { if (!next_) next_ = esp_timer_get_time(); next_ += 10000; const int64_t d = next_ - esp_timer_get_time(); if (d > 0) usleep(d); auto *x = (int32_t *) p; for (size_t i = 0; i < n / 4; i++) x[i] = noise(rnd); if (beep_at) { const int64_t q = esp_timer_get_time() - beep_at; if (q > 180000) beep_at = 0; else if (q > 0) for (int i = 0; i < 160; i++) { beep_ph += 2 * M_PI * 2050 / 16000; const int32_t w = (int32_t) (sin(beep_ph) * 9e6); x[2 * i] += w; x[2 * i + 1] += w; } } if (hist.size() > 9) { auto &o = hist[hist.size() - 9]; for (int i = 0; i < 160; i++) { const float q = i * 1.5f; const int a = q; float v = o[a] * (1 - (q - a)) + o[std::min(a + 1, 239)] * (q - a); z1 = 0.6f * z1 + 0.4f * v; z2 = 0.9f * z2 + 0.1f * v; const int32_t w = (int32_t) ((z1 - 0.5f * z2) * 65536.0f * 0.6f); x[2 * i] += w; x[2 * i + 1] += w; } hist.pop_front(); } *got = n; return 0; }
esp_err_t i2s_channel_write(i2s_chan_handle_t, const void *p, size_t n, size_t *got, uint32_t) { auto *x = (const int16_t *) p; std::vector<float> h; for (size_t i = 0; i < n / 4; i++) { fwrite(x + 2 * i, 2, 1, OUT); h.push_back(x[2 * i]); } hist.push_back(h); *got = n; return 0; }
namespace esphome { void delay(uint32_t ms) { vTaskDelay(ms); } namespace i2c { uint8_t glass[8][132]; static int page = 0, col = 0; ErrorCode I2CDevice::write(const uint8_t *d, size_t n) { if (d[0] == 0) { for (size_t i = 1; i < n; i++) { if ((d[i] & 0xF8) == 0xB0 && n == 4) page = d[i] & 7; else if (n == 4 && i == 2) col = (col & 0xF0) | (d[i] & 15); else if (n == 4 && i == 3) col = (col & 15) | (d[i] & 15) << 4; } } else for (size_t i = 1; i < n; i++) if (col < 132) glass[page][col++] = d[i]; return ERROR_OK; } } namespace network { bool on = true; } namespace wifi { static W w; W *global_wifi_component = &w; } }
int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN); setvbuf(stdout, nullptr, _IOLBF, 0); CTX = SSL_CTX_new(TLS_client_method()); OUT = fopen("out.pcm", "wb"); NV["key"] = "TEST-KEY-0123456789-0123456789"; if (getenv("MACKEY")) NV["mac"] = getenv("MACKEY"); static rowlet::Rowlet r; static rowlet::CleanMic mic; static esphome::remote_base::RemoteTransmitterBase tx; static esphome::output::FloatOutput a, b, c; static esphome::time::RealTimeClock clk;
  r.set_mic(&mic); r.set_sender(&tx); r.set_lights(&a, &b, &c); r.set_clock(&clk); r.set_pins(4, 5, 6, 15, 16, 17, true); r.set_home("New Delhi, India", 28.61, 77.21, "The person who lives here is called Asha.", "boss"); r.set_tests(true); r.setup(); std::atomic<bool> stop{false}; std::thread loop([&] { while (!stop) { r.loop(); usleep(16000); } });
  std::string l; std::vector<std::vector<int16_t>> keep; FILE *shots = fopen("screens.bin", "wb"); std::thread film([&] { while (!stop) { if (mac_on) r.mac_.seen_ = rowlet::now_ms(); for (int p = 0; p < 8; p++) fwrite(esphome::i2c::glass[p] + 2, 1, 128, shots); usleep(100000); } });
  while (std::getline(std::cin, l)) {
    const size_t k = l.find(' '); const std::string w = l.substr(0, k), v = k == std::string::npos ? "" : l.substr(k + 1); if (w.empty() || w[0] == '#') { if (!w.empty()) printf("---------------- %s\n", l.c_str()); continue; }
    if (w == "wait") usleep(atof(v.c_str()) * 1e6); else if (w == "hear") { std::ifstream f(v, std::ios::binary); std::string s((std::istreambuf_iterator<char>(f)), {}); keep.emplace_back((const int16_t *) s.data(), (const int16_t *) (s.data() + s.size() / 2 * 2)); r.sound_.feed(keep.back().data(), keep.back().size()); } else if (w == "call") r.called(v == "last"); else if (w == "press") r.button(false); else if (w == "long") r.button(true); else if (w == "say") { r.test_text_ = v; rowlet::Rowlet::Event e{rowlet::Rowlet::TEXT, r.sound_.heard}; xQueueSend(r.events_, &e, 0); }
    else if (w == "remote") { std::vector<int32_t> x; srand(atoi(v.c_str())); x.push_back(9000); x.push_back(-4500); for (int i = 0; i < 32; i++) { x.push_back(560); x.push_back(rand() % 2 ? -1690 : -560); } x.push_back(560); r.infrared(x); } else if (w == "state") printf("%s\n", r.status_().c_str()); else if (w == "idle") { const double t = atof(v.c_str()); const int64_t e = esp_timer_get_time() + t * 1e6; usleep(300000); while (r.phase_ != rowlet::Rowlet::REST && esp_timer_get_time() < e) usleep(50000); if (r.phase_ != rowlet::Rowlet::REST) printf("!!!!! still busy after %.0f s\n", t); usleep(400000); } else if (w == "teach") { r.teach_names_.clear(); for (size_t i = 0, e; i <= v.size(); i = e + 1) { e = v.find('|', i); if (e == std::string::npos) e = v.size(); if (!i) r.teach_device_ = v.substr(0, e); else if (e > i) r.teach_names_.push_back(v.substr(i, e - i)); } rowlet::Rowlet::Event e{rowlet::Rowlet::TEACH, r.sound_.heard}; xQueueSend(r.events_, &e, 0); }
    else if (w == "changed") r.changed_(v.substr(0, v.find('|')), v.substr(v.find('|') + 1)); else if (w == "codes") printf("%s", r.codes_().c_str()); else if (w == "lg") r.infrared(rowlet::LgAc::light(strtol(v.c_str(), nullptr, 16), 1)); else if (w == "held") { std::vector<int32_t> x{9000, -2250, 560}; r.infrared(x); } else if (w == "beep") beep_every = atoi(v.c_str()); else if (w == "talk") { size_t i = v.find('|'), j = v.find('|', i + 1); std::lock_guard<std::mutex> l(r.m_); r.memory_.talk(r.now_s_(), v.substr(0, i), v.substr(i + 1, j - i - 1), v.substr(j + 1)); }
    else if (w == "what") r.happened_("x" + std::to_string(rand()), v); else if (w == "used") { std::lock_guard<std::mutex> l(r.m_); r.memory_.touch(r.now_s_(), v); } else if (w == "loudlast") { r.loud_last_ = v; r.loud_at_ = r.now_s_(); } else if (w == "device") { const size_t i = v.find('|'); std::lock_guard<std::mutex> l(r.m_); r.device_(v.substr(0, i)).shows = v.substr(i + 1); }
    else if (w == "macis") { r.mac_.key = std::string(64, 'a'); const bool on = v[0] == '1'; r.mac_.plays = v[1] == '1'; r.mac_.theatre = v[2] == '1'; r.mac_.vol = r.mac_.theatre ? 25 : 60; r.mac_.title_ = v.size() > 4 ? v.substr(4) : ""; r.mac_.seen_ = on ? rowlet::now_ms() : 0; mac_on = on; }
    else if (w == "phoneon") { r.phone_.load(std::string("AIzaTestApiKey012345\ttest-db.firebasedatabase.app\tPASS-000000000000000000000000\tUID-ROWLET-000000\t") + std::string(64, 'a') + "\tUID-PHONE-0000000\tmain"); }
    else if (w == "updkey") { uint8_t k[32]; if (rowlet::hex_to_bytes(v, k, 32)) r.phone_.set_update_pubkey(k); }
    else if (w == "updver") { r.phone_.set_running_version((uint32_t) strtoul(v.c_str(), nullptr, 10)); }
    else if (w == "updcmd") { std::string rep; const bool ok = r.wish_soon_("update", v, 5000, rep); printf("update %s: ok=%d %s\n", v.c_str(), ok, rep.c_str()); }
    else if (w == "updram") { size_t ram = (size_t) strtoul(v.c_str(), nullptr, 10); static uint32_t dip; dip = rowlet::now_ms() + (ram > 1000000 ? 2000 : 0); r.phone_.free_ram = [ram]() { return ram > 1000000 ? (int32_t) (dip - rowlet::now_ms()) > 0 ? (size_t) 60000 : (size_t) 98000 : ram; }; }      // over a million: low for two seconds, then enough
    else if (w == "updslot") {
      static std::vector<uint8_t> slot;
      static uint32_t boot_ver = 0;
      rowlet::FlashOps fl;
      fl.free_mem = []() { return r.phone_.free_ram ? r.phone_.free_ram() : 100000; };
      fl.run = [](const std::function<void()> &what) { std::thread t(what); t.join(); return true; };      // like on the chip: another task
      fl.begin = [](uint32_t sz, std::string &) { slot.assign(sz, 0); return true; };
      fl.write = [](uint32_t off, const uint8_t *d, size_t n, std::string &) { if (off + n > slot.size()) return false; memcpy(slot.data() + off, d, n); return true; };
      fl.finish_write = [](std::string &) { return true; };
      fl.read_back = [](uint32_t off, uint8_t *o, size_t n, std::string &) { if (off + n > slot.size()) return false; memcpy(o, slot.data() + off, n); return true; };
      fl.set_boot = [](uint32_t ver, std::string &) { boot_ver = ver; printf("updslot boot_ver=%u size=%zu\n", boot_ver, slot.size()); return true; };
      fl.mark_valid = []() { printf("updslot marked valid\n"); return true; }; fl.rollback_and_reboot = []() { printf("updslot goes back to the old program\n"); };
      r.phone_.set_flash_ops(std::move(fl));
      r.phone_.on_update_restart = [](uint32_t ver) { printf("updslot restart_for=%u\n", ver); r.upd_meta_dirty_ = true; };
    }
    else if (w == "updfirst") { r.google_ok_ = false; r.warm_until_ = 0; r.stale_ = true; r.changed_at_ = rowlet::now_ms() - 5000;      // like after a start: no line is open
      const std::string m = r.phone_.init_updater("0\t" + std::to_string(ROWLET_VERSION) + "\t", false, rowlet::now_ms() - 1000 * atoi(v.c_str())); printf("updfirst '%s'\n", m.c_str()); }
    else if (w == "updold") { const std::string m = r.phone_.init_updater(v == "why" ? "0\t99\tafter 3 minutes without Google" : "0\t99\t", false, rowlet::now_ms()); printf("updold '%s'\n", m.c_str()); }
    else if (w == "updsave") { printf("updsave '%s'\n", r.phone_.pack_update_meta().c_str()); }
    else if (w == "updstatus") printf("updstatus %s\n", r.phone_.update_status_json().c_str());
    else if (w == "configcmd") { std::string rep; const bool ok = r.wish_soon_("config", v, 5000, rep); printf("config %s: ok=%d %s\n", v.c_str(), ok, rep.c_str()); }
    else if (w == "addnote") { const size_t i = v.find('|'); r.phone_.add_note(v.substr(0, i).c_str(), i == std::string::npos ? "" : v.substr(i + 1)); }
    else if (w == "notescount") printf("notes_queued=%zu\n", r.phone_.notes_queued());
    else if (w == "talkfail") { r.record_config_talk_(false); }
    else if (w == "talkok") { r.record_config_talk_(true); }
    else if (w == "wish") { size_t i = v.find(' '), j = v.find(' ', i + 1); auto x = std::make_shared<rowlet::Wish>(); x->hush = v.substr(0, i) == "hush"; x->cmd = v.substr(i + 1, j - i - 1); x->arg = j == std::string::npos ? "" : v.substr(j + 1); r.give_(x); for (int k = 0; k < 400 && !x->done; k++) usleep(50000); printf("wish %s: %d %s\n", v.c_str(), (int) x->ok, x->reply.c_str()); }
    else if (w == "rings") printf("rings %d notes %d loud %.3f\n", (int) r.ringing_, (int) r.sound_.ringing(), (float) r.sound_.top);
    else if (w == "person") r.person_at_ = rowlet::now_ms() - 1000 * atoi(v.c_str());
    else if (w == "trial") r.trial_ = atoi(v.c_str()) > 0 ? (rowlet::now_ms() + 1000 * std::min(900, atoi(v.c_str()))) | 1 : 0;
    else if (w == "forget") { std::lock_guard<std::mutex> l(r.m_); r.memory_.clear(); r.devices_.clear(); r.loud_last_.clear(); }
    else if (w == "dump") { if (r.mac_.seen_) r.mac_.seen_ = rowlet::now_ms(); std::ofstream(v + ".txt") << rowlet::RULES << r.now_text_(); std::ofstream("actions.json") << rowlet::ACTIONS; } else if (w == "wifi") esphome::network::on = v == "on"; else printf("? %s\n", w.c_str());
  }
  printf("sent infrared %d times\n", tx.count); stop = true; loop.join(); film.join(); fclose(shots); fflush(OUT); _exit(0);
}
