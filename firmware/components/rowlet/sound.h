#pragma once
// Microphone and speaker in one task that runs every 10 ms: take 10 ms from the microphone, give 10 ms to the speaker.
// Both use the same clock, so Rowlet's own voice always arrives after the same time, and the echo remover can take it out.
#include "ears.h"
#include "tone.h"
#include <atomic>
#include <functional>
#include <driver/i2s_std.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace rowlet {

struct Note { uint16_t hz, ms; uint8_t loud; };                                // one tone of a signal. hz 0: pause. loud: 0 to 100

class Sound {
 public:
  struct Pins { int mic_ws, mic_sck, mic_sd, amp_bclk, amp_ws, amp_din; bool front_left; };
  static constexpr uint32_t REC = 1 << 19, PLAY = 1 << 21;                     // 32.8 s of clean microphone sound, 87 s of voice to play: long answers arrive at once
  static constexpr int OUT = 24000, OUT_N = 240, ECHO = 32, OUT_AHEAD = 6;     // ECHO: pieces of 10 ms that are kept for the echo remover. OUT_AHEAD: so many pieces lie ready for the speaker, if the chip is busy for a moment

  Ears ears;
  std::function<void(int16_t *, size_t)> on_sound;                             // clean sound, 160 numbers every 10 ms, for the name "Lexa" and the whistle
  std::atomic<uint32_t> heard{0};                                              // how many numbers of clean sound there were so far
  std::atomic<bool> muted{false};
  std::atomic<float> top{0.45f}, push{1}, mouth{0};                                     // the loudest it may get, and how loud it is right now
  std::atomic<uint32_t> late{0}, lost{0}, busy{0}, clipped{0}, longest{0}, t_ears{0}, t_name{0}, t_voice{0};                 // for tests: gaps while speaking, lost microphone pieces, time used of 10 ms (in us), overloaded pieces
  std::atomic<bool> ask_delay{false}; std::atomic<int> echo_delay{-1};         // for setting up: how many numbers later its own voice arrives
  std::atomic<int> echo_after{OUT_AHEAD};                                              // so many pieces of 10 ms lie between giving sound to the speaker and hearing it

  bool setup(const Pins &p) {
    rec_ = (int16_t *) heap_caps_calloc(REC, 2, MALLOC_CAP_SPIRAM); play_ = (int16_t *) heap_caps_malloc(PLAY * 2, MALLOC_CAP_SPIRAM); if (!rec_ || !play_) return false;
    front_ = p.front_left ? 0 : 1; ears.setup(); tone_.setup(); down_.lowpass(7000, OUT, 0.54f); down2_.lowpass(7000, OUT, 1.31f);
    i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER); c.dma_desc_num = 7; c.dma_frame_num = 160; if (i2s_new_channel(&c, nullptr, &rx_) != ESP_OK) return false;
    i2s_std_config_t m = {.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(Ears::RATE), .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO), .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = (gpio_num_t) p.mic_sck, .ws = (gpio_num_t) p.mic_ws, .dout = I2S_GPIO_UNUSED, .din = (gpio_num_t) p.mic_sd, .invert_flags = {}}};
    if (i2s_channel_init_std_mode(rx_, &m) != ESP_OK) return false;
    gpio_pulldown_en((gpio_num_t) p.mic_sd);                                   // the microphone's data sheet asks for it: the line rests at zero between two words
    c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER); c.dma_desc_num = OUT_AHEAD; c.dma_frame_num = OUT_N; c.auto_clear = true; if (i2s_new_channel(&c, &tx_, nullptr) != ESP_OK) return false;
    i2s_std_config_t s = {.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(OUT), .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO), .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = (gpio_num_t) p.amp_bclk, .ws = (gpio_num_t) p.amp_ws, .dout = (gpio_num_t) p.amp_din, .din = I2S_GPIO_UNUSED, .invert_flags = {}}};
    if (i2s_channel_init_std_mode(tx_, &s) != ESP_OK) return false;
    // when the chip was busy for too long, pieces get lost. Counting them keeps speaker and microphone in step
    i2s_event_callbacks_t e = {}; e.on_recv_q_ovf = [](i2s_chan_handle_t, i2s_event_data_t *, void *x) IRAM_ATTR -> bool { auto &n = static_cast<Sound *>(x)->mic_lost_; n = n + 1; return false; }; i2s_channel_register_event_callback(rx_, &e, this);
    i2s_event_callbacks_t f = {}; f.on_send_q_ovf = [](i2s_chan_handle_t, i2s_event_data_t *, void *x) IRAM_ATTR -> bool { auto &n = static_cast<Sound *>(x)->amp_lost_; n = n + 1; return false; }; i2s_channel_register_event_callback(tx_, &f, this);
    return xTaskCreatePinnedToCore([](void *x) { static_cast<Sound *>(x)->run(); }, "sound", 8192, this, 19, &task_, 1) == pdPASS;
  }

  // ---- what was heard. pos counts like "heard". Returns how many numbers it could give
  size_t get(uint32_t pos, int16_t *to, size_t n) const { const uint32_t h = heard; if ((int32_t) (h - pos) <= 0) return 0; n = std::min<size_t>(n, h - pos); if (h - pos > REC - 1600) return 0; for (size_t i = 0; i < n; i++) to[i] = rec_[(pos + i) & (REC - 1)]; return n; }

  // ---- speaking. begin() for a new answer, say() for each piece of it, end() when no more will come, hush() to stop at once
  void begin(uint32_t reserve_ms = 300) { hush(); while (hush_) vTaskDelay(1); open_ = true; hold_ = OUT / 1000 * reserve_ms; run_ = false; }      // reserve: so much is collected before it starts, because the pieces do not come evenly
  size_t say(const int16_t *x, size_t n) { const uint32_t w = put_; n = std::min<size_t>(n, PLAY - 1 - (w - got_)); for (size_t i = 0; i < n; i++) play_[(w + i) & (PLAY - 1)] = x[i]; put_ = w + n; return n; }
  void end() { open_ = false; }
  void hush() { if (put_ != got_ || open_) hush_ = true; }
  bool speaking() const { return open_ || put_ != got_ || tail_ > 0; }
  uint32_t waiting_ms() const { return (put_ - got_) / (OUT / 1000); }
  TaskHandle_t task() const { return task_; }
  bool making_sound() const { return since_sound_ < 50; }                      // in the last half second

  // ---- signals: a few tones one after the other
  void play(const Note *n, int count, int times = 1) { note_ = nullptr; notes_ = count; again_ = times; at_ = 0; left_ = 0; note_ = n; }
  void stop_notes() { note_ = nullptr; }
  bool ringing() const { return note_ != nullptr; }

  // ---- for tests: recorded sound that is heard as if somebody said it in the room (16 000 a second)
  void feed(int16_t *x, size_t n) { feed_n_ = 0; feed_ = x; feed_at_ = 0; feed_n_ = n; }
  bool feeding() const { return feed_at_ < feed_n_; }

 protected:
  void run() {
    static int32_t mic[Ears::N * 2]; static int16_t clean[Ears::N], extra[Ears::N], none[Ears::N] = {}; static float v[OUT_N]; static int16_t two[OUT_N * 2]; auto *ring = (int16_t (*)[Ears::N]) heap_caps_calloc(ECHO, sizeof(clean), MALLOC_CAP_SPIRAM); static uint32_t when[ECHO] = {}; uint32_t k = 0; size_t got;
    i2s_channel_enable(rx_); i2s_channel_enable(tx_);
    for (;; k++) {
      got = 0; if (i2s_channel_read(rx_, mic, sizeof(mic), &got, 100) != ESP_OK || got != sizeof(mic)) { memset((uint8_t *) mic + got, 0, sizeof(mic) - got); }
      const int64_t t = esp_timer_get_time(); if (k > 100 && t - before_ > longest) longest = t - before_; before_ = t; ears.still = muted; if (muted) memset(mic, 0, sizeof(mic));
      const int16_t *ex = nullptr; if (feed_at_ < feed_n_) { for (int i = 0; i < Ears::N; i++) extra[i] = feed_at_ + i < feed_n_ ? feed_[feed_at_ + i] : 0; feed_at_ = feed_at_ + Ears::N; ex = extra; }
      int peak = 0; for (int i = 0; i < Ears::N; i++) peak = std::max(peak, abs(mic[2 * i + front_] >> 8)); if (peak > 8000000) clipped = clipped + 1;
      const uint32_t from = k + mic_lost_ - echo_after; const int16_t *ref = since_sound_ < 60 ? when[from % ECHO] == from ? ring[from % ECHO] : none : nullptr; lost = mic_lost_ + amp_lost_; ears.run(mic + front_, 2, ref, clean, ex); const int64_t t1 = esp_timer_get_time();
      const uint32_t h = heard; for (int i = 0; i < Ears::N; i++) rec_[(h + i) & (REC - 1)] = clean[i]; heard = h + Ears::N; if (ask_delay) { ask_delay = false; echo_delay = ears.echo_delay(); } if (on_sound) on_sound(clean, Ears::N); const int64_t t2 = esp_timer_get_time();
      speak(v); const int64_t t3 = esp_timer_get_time(); auto part = [](std::atomic<uint32_t> &a, int64_t d) { a = (uint32_t) (a * 0.95f + 0.05f * d); }; part(t_ears, t1 - t); part(t_name, t2 - t1); part(t_voice, t3 - t2);
      const uint32_t to = k + amp_lost_; int16_t *r = ring[to % ECHO]; when[to % ECHO] = to;
      for (int i = 0; i < OUT_N; i++) { const int16_t s = (int16_t) (v[i] * 32000.0f); two[2 * i] = two[2 * i + 1] = s; v[i] = down2_.run(down_.run(v[i])); }
      for (int i = 0; i < Ears::N / 2; i++) { r[2 * i] = (int16_t) (v[3 * i] * 32000.0f); r[2 * i + 1] = (int16_t) ((v[3 * i + 1] + v[3 * i + 2]) * 16000.0f); }     // 24 000 to 16 000 a second
      busy = (uint32_t) (busy * 0.95f + 0.05f * (esp_timer_get_time() - t)); i2s_channel_write(tx_, two, sizeof(two), &got, 100);
    }
  }
  /// the next 10 ms for the speaker
  void speak(float *v) {
    const uint32_t w = put_, g = got_; uint32_t have = w - g; int n = 0; bool any = false;
    if (hush_) { n = std::min<uint32_t>(run_ ? have : 0, OUT_N); for (int i = 0; i < n; i++) v[i] = play_[(g + i) & (PLAY - 1)] / 32768.0f * (1 - (float) i / OUT_N); got_ = w; open_ = false; run_ = false; hush_ = false; }
    else {
      if (!run_ && have && (have >= hold_ || !open_)) run_ = true;
      if (run_) { n = std::min<uint32_t>(have, OUT_N); for (int i = 0; i < n; i++) v[i] = play_[(g + i) & (PLAY - 1)] / 32768.0f; got_ = g + n; if (n < OUT_N) { run_ = false; if (open_) { late = late + 1; hold_ = OUT * 35 / 100; } } }
    }
    for (int i = n; i < OUT_N; i++) v[i] = 0;
    if (n) tail_ = 12; else if (tail_ > 0) tail_ = tail_ - 1;
    const float t = top; tone_.push = push; if (n || tail_ > 0) { mouth = tone_.run(v, OUT_N, t); any = true; } else mouth = 0;
    const Note *q = note_; if (q) {                                            // signals
      for (int i = 0; i < OUT_N; i++) {
        if (left_ <= 0) { if (at_ >= notes_) { at_ = 0; if (--again_ <= 0) { note_ = nullptr; break; } } now_ = q[at_++]; left_ = len_ = now_.ms * (OUT / 1000); if (now_.hz) step_ = 2 * (float) M_PI * now_.hz / OUT; }
        if (now_.hz) { const float a = std::min(1.0f, std::min((len_ - left_) / 120.0f, left_ / 480.0f)) * expf(-2.2f * (len_ - left_) / len_) * now_.loud / 100.0f; ph_ += step_; if (ph_ > 6.2831853f) ph_ -= 6.2831853f; v[i] += t * a * (sinf(ph_) + 0.28f * sinf(2 * ph_)); } left_--;
      }
      any = true; for (int i = 0; i < OUT_N; i++) v[i] = std::max(-0.98f, std::min(0.98f, v[i]));
    }
    since_sound_ = any ? 0 : std::min(since_sound_ + 1, 100000);
  }

  i2s_chan_handle_t rx_ = nullptr, tx_ = nullptr; TaskHandle_t task_ = nullptr; int front_ = 0; int16_t *rec_ = nullptr, *play_ = nullptr; Tone tone_; Biquad down_, down2_;
  int64_t before_ = 0; volatile uint32_t mic_lost_ = 0, amp_lost_ = 0; std::atomic<uint32_t> put_{0}, got_{0}; std::atomic<bool> open_{false}, hush_{false}; std::atomic<int> tail_{0}; volatile uint32_t hold_ = 0; volatile bool run_ = false; volatile int since_sound_ = 100000;
  const Note *volatile note_ = nullptr; volatile int notes_ = 0, again_ = 0, at_ = 0; int left_ = 0, len_ = 1; Note now_{}; float ph_ = 0, step_ = 0;
  int16_t *volatile feed_ = nullptr; volatile size_t feed_n_ = 0, feed_at_ = 0;
};

}  // namespace rowlet
