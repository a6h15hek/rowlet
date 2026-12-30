#pragma once
// Just enough of the chip's and ESPHome's functions to run Rowlet's program on this computer
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
typedef int esp_err_t; typedef int BaseType_t; typedef unsigned UBaseType_t; typedef uint32_t TickType_t; typedef void *TaskHandle_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define pdTRUE 1
#define pdPASS 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
#define portMAX_DELAY 0xffffffffu
int64_t esp_timer_get_time();
void vTaskDelay(uint32_t ms); void vTaskDelayUntil(TickType_t *t, uint32_t ms); TickType_t xTaskGetTickCount();
BaseType_t xTaskCreatePinnedToCore(void (*f)(void *), const char *, int, void *a, int, TaskHandle_t *, int);
inline BaseType_t xTaskCreatePinnedToCoreWithCaps(void (*f)(void *), const char *n, int s, void *a, int p, TaskHandle_t *t, int c, int) { return xTaskCreatePinnedToCore(f, n, s, a, p, t, c); }
struct Q { std::mutex m; std::condition_variable c; std::deque<std::string> d; size_t n, size; }; typedef Q *QueueHandle_t;
QueueHandle_t xQueueCreate(size_t n, size_t size); int xQueueSend(QueueHandle_t q, const void *x, uint32_t ms); int xQueueReceive(QueueHandle_t q, void *x, uint32_t ms); int xQueuePeek(QueueHandle_t q, void *x, uint32_t ms); inline unsigned uxQueueMessagesWaiting(QueueHandle_t q) { std::lock_guard<std::mutex> l(q->m); return q->d.size(); }
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
inline void *heap_caps_malloc_prefer(size_t n, int, ...) { return malloc(n); }
inline void *heap_caps_malloc(size_t n, int) { return malloc(n); } inline void *heap_caps_calloc(size_t a, size_t b, int) { return calloc(a, b); } inline void *heap_caps_realloc(void *p, size_t n, int) { return realloc(p, n); } inline void heap_caps_free(void *p) { free(p); } inline size_t heap_caps_get_free_size(int) { return 100000; } inline size_t heap_caps_get_minimum_free_size(int) { return 90000; } inline size_t heap_caps_get_largest_free_block(int) { return 60000; }
inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t) { return 1000; }
inline uint32_t esp_random() { return rand(); } inline void esp_fill_random(void *p, size_t n) { for (size_t i = 0; i < n; i++) ((uint8_t *) p)[i] = rand(); }
// ---- encrypted line
struct esp_tls; typedef struct esp_tls esp_tls_t; typedef void *esp_tls_error_handle_t; struct esp_tls_cfg_t { esp_err_t (*crt_bundle_attach)(void *); int timeout_ms; }; inline esp_err_t esp_crt_bundle_attach(void *) { return 0; }
#define ESP_TLS_ERR_SSL_WANT_READ -0x6900
#define ESP_TLS_ERR_SSL_WANT_WRITE -0x6880
esp_tls_t *esp_tls_init(); int esp_tls_conn_new_sync(const char *, int, int, const esp_tls_cfg_t *, esp_tls_t *); esp_err_t esp_tls_get_conn_sockfd(esp_tls_t *, int *); int esp_tls_conn_write(esp_tls_t *, const void *, size_t); int esp_tls_conn_read(esp_tls_t *, void *, size_t); int esp_tls_get_bytes_avail(esp_tls_t *); int esp_tls_conn_destroy(esp_tls_t *); inline esp_err_t esp_tls_get_error_handle(esp_tls_t *, esp_tls_error_handle_t *) { return -1; } inline esp_err_t esp_tls_get_and_clear_last_error(esp_tls_error_handle_t, int *, int *) { return 0; }
// ---- memory that stays
typedef int nvs_handle_t; 
#define NVS_READONLY 0
#define NVS_READWRITE 1
esp_err_t nvs_open(const char *, int, nvs_handle_t *); esp_err_t nvs_get_blob(nvs_handle_t, const char *, void *, size_t *); esp_err_t nvs_set_blob(nvs_handle_t, const char *, const void *, size_t); inline esp_err_t nvs_commit(nvs_handle_t) { return 0; } inline void nvs_close(nvs_handle_t) {} esp_err_t nvs_erase_key(nvs_handle_t, const char *);
// ---- sound
typedef void *i2s_chan_handle_t; enum gpio_num_t : int {}; enum { I2S_NUM_0, I2S_NUM_1, I2S_ROLE_MASTER, I2S_DATA_BIT_WIDTH_32BIT, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO }; 
#define I2S_GPIO_UNUSED ((gpio_num_t) -1)
struct i2s_chan_config_t { int id, role, dma_desc_num, dma_frame_num; bool auto_clear; }; 
#define I2S_CHANNEL_DEFAULT_CONFIG(a, b) i2s_chan_config_t{a, b, 6, 240, false}
#define I2S_STD_CLK_DEFAULT_CONFIG(r) (r)
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a, b) (a)
struct i2s_std_gpio_config_t { gpio_num_t mclk, bclk, ws, dout, din; struct { int a; } invert_flags; }; struct i2s_std_config_t { int clk_cfg, slot_cfg; i2s_std_gpio_config_t gpio_cfg; };
#define IRAM_ATTR
struct i2s_event_data_t {}; struct i2s_event_callbacks_t { bool (*on_recv)(i2s_chan_handle_t, i2s_event_data_t *, void *), (*on_recv_q_ovf)(i2s_chan_handle_t, i2s_event_data_t *, void *), (*on_sent)(i2s_chan_handle_t, i2s_event_data_t *, void *), (*on_send_q_ovf)(i2s_chan_handle_t, i2s_event_data_t *, void *); }; inline esp_err_t i2s_channel_register_event_callback(i2s_chan_handle_t, const i2s_event_callbacks_t *, void *) { return 0; }
esp_err_t i2s_new_channel(const i2s_chan_config_t *, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx); inline esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t *) { return 0; } inline esp_err_t i2s_channel_enable(i2s_chan_handle_t) { return 0; } esp_err_t i2s_channel_read(i2s_chan_handle_t, void *, size_t, size_t *, uint32_t); esp_err_t i2s_channel_write(i2s_chan_handle_t, const void *, size_t, size_t *, uint32_t); inline void gpio_pulldown_en(gpio_num_t) {}
// ---- the test page: not used here
typedef void *httpd_handle_t; enum httpd_method_t { HTTP_GET, HTTP_POST }; struct httpd_conn; struct httpd_req_t { void *user_ctx; size_t content_len; httpd_conn *conn; std::string query, body, status; size_t at; bool async; }; struct httpd_uri_t { const char *uri; httpd_method_t method; esp_err_t (*handler)(httpd_req_t *); void *user_ctx; }; struct httpd_config_t { int server_port, ctrl_port, stack_size, max_open_sockets, max_uri_handlers; bool lru_purge_enable; };
#define HTTPD_DEFAULT_CONFIG() httpd_config_t{}
#define HTTPD_SOCK_ERR_TIMEOUT -3
esp_err_t httpd_start(httpd_handle_t *, const httpd_config_t *); esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t *); int httpd_req_recv(httpd_req_t *, char *, size_t); inline esp_err_t httpd_resp_set_type(httpd_req_t *, const char *) { return 0; } esp_err_t httpd_resp_set_status(httpd_req_t *, const char *); esp_err_t httpd_resp_send(httpd_req_t *, const char *, size_t); esp_err_t httpd_resp_sendstr(httpd_req_t *, const char *); esp_err_t httpd_req_get_url_query_str(httpd_req_t *, char *, size_t); esp_err_t httpd_req_async_handler_begin(httpd_req_t *, httpd_req_t **); esp_err_t httpd_req_async_handler_complete(httpd_req_t *);
extern int beep_every; extern int64_t beep_at;
namespace esphome {
namespace setup_priority { constexpr float DATA = 600; }
class Component { public: virtual ~Component() = default; virtual void setup() {} virtual void loop() {} virtual float get_setup_priority() const { return 0; } void mark_failed() { printf("FAILED\n"); abort(); } };
void delay(uint32_t ms);
namespace i2c { enum ErrorCode { ERROR_OK }; extern uint8_t glass[8][132]; class I2CDevice { public: ErrorCode write(const uint8_t *d, size_t n); }; }
namespace audio { struct AudioStreamInfo { AudioStreamInfo(int = 0, int = 0, int = 0) {} }; }
namespace microphone { enum State { STATE_STOPPED, STATE_STARTING, STATE_RUNNING }; class Microphone { public: virtual void start() = 0; virtual void stop() = 0; protected: void publish_audio_(std::span<uint8_t>, const audio::AudioStreamInfo &, int64_t) {} int state_ = 0; audio::AudioStreamInfo audio_stream_info_; }; }
namespace output { class FloatOutput { public: void set_level(float) {} }; }
namespace remote_base { struct RemoteTransmitData { void set_carrier_frequency(int) {} void set_data(const std::vector<int32_t> &d) { sent = d; } std::vector<int32_t> sent; }; class RemoteTransmitterBase { public: struct Call { RemoteTransmitterBase *p; RemoteTransmitData *get_data() { return &p->data; } void perform() { p->count++; ::usleep(60000); if (beep_every && p->count % beep_every == 0) beep_at = esp_timer_get_time() + 150000; } }; Call transmit() { return {this}; } RemoteTransmitData data; int count = 0; }; }
struct ESPTime { uint8_t second, minute, hour, day_of_week, day_of_month, month; uint16_t year; time_t timestamp; static ESPTime from_epoch_local(time_t at) { ESPTime e{}; e.timestamp = at; e.year = 2026; return e; } bool is_valid() const { return year > 2019; } std::string strftime(const char *f) { char b[100]; struct tm t; time_t k = timestamp + 19800; gmtime_r(&k, &t); ::strftime(b, sizeof(b), f, &t); return b; } };
namespace time { class RealTimeClock { public: ESPTime now() { ESPTime e{}; e.timestamp = ::time(nullptr); time_t k = e.timestamp + 19800; struct tm t; gmtime_r(&k, &t); e.month = t.tm_mon + 1; e.second = t.tm_sec; e.minute = t.tm_min; e.hour = 12; e.year = 2026; return e; } }; }
namespace network { extern bool on; inline bool is_connected() { return on; } }
namespace wifi { struct W { int wifi_rssi() { return -55; } }; extern W *global_wifi_component; }
}
#define ESP_LOGI(t, f, ...) printf("%8.2f " f "\n", esp_timer_get_time() / 1e6, ##__VA_ARGS__)
