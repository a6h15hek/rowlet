#pragma once
// Part 3 of docs/15-updates.md: safe firmware updates over the internet.
//
// Guarantees:
//  - Never installs by itself: requires explicit owner command (`update VERSION`) or voice confirmation.
//  - Refuses while busy/talking, ringing, waiting for a task's 2-second grace window (`next_`),
//    when any timer ends within 2 minutes, with < 80 kB free RAM, or without internet.
//  - Checks Ed25519 signature over the canonical manifest FIRST (before downloading any piece),
//    downloads all 64 kB base64 pieces into PSRAM, verifies SHA-256 + Ed25519 over the WHOLE binary,
//    writes to the inactive OTA slot, reads back the written flash slot to verify SHA-256 a SECOND time,
//    and only then switches the boot slot.
//  - On the next boot, requires Wi-Fi + microphone + display + Google within 3 minutes (180 s),
//    otherwise rolls back automatically to the previous working program.
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "ed25519.h"
#include "json.h"
#include "sign.h"
#include "update_key.h"

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace rowlet {

struct UpdateMeta {
  uint32_t version = 0;
  uint32_t size = 0;
  uint32_t pieces = 0;
  uint32_t piece_size = 65536;
  uint32_t at = 0;
  std::string sha256;    // 64 lowercase hex
  std::string sig;       // 128 lowercase hex (Ed25519 over canonical manifest)
  std::string note;      // <= 200 chars, shown in phone app
};

struct UpdateHealth {
  bool wifi = false;
  bool mic = false;
  bool display = false;
  bool google = false;
  bool all_ok() const { return wifi && mic && display && google; }
};

/// Abstract flash slot interface so host tests can simulate power cuts at any byte/step and rollbacks.
struct FlashOps {
  std::function<size_t()> free_mem;
  std::function<bool(uint32_t total_size, std::string &why)> begin;
  std::function<bool(uint32_t offset, const uint8_t *data, size_t n, std::string &why)> write;
  std::function<bool(std::string &why)> finish_write;
  std::function<bool(uint32_t offset, uint8_t *out, size_t n, std::string &why)> read_back;
  std::function<bool(uint32_t version, std::string &why)> set_boot;
  std::function<bool()> is_pending_verify;
  std::function<bool()> mark_valid;
  std::function<void()> rollback_and_reboot;
  /// Does something on a stack in the fast memory and waits for it. The task of the phone has its stack in the big memory,
  /// and the big memory cannot be reached while the flash is written: without this the chip would stop. Empty: do it right here
  std::function<bool(const std::function<void()> &)> run;
};

inline bool hex_to_bytes(const std::string &hex, uint8_t *out, size_t n) {
  if (hex.size() != n * 2) return false;
  auto val = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
  };
  for (size_t i = 0; i < n; i++) {
    const int hi = val(hex[2 * i]), lo = val(hex[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = (uint8_t) ((hi << 4) | lo);
  }
  return true;
}

inline std::string bytes_to_hex(const uint8_t *in, size_t n) {
  static const char *H = "0123456789abcdef";
  std::string o;
  o.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    o += H[in[i] >> 4];
    o += H[in[i] & 15];
  }
  return o;
}

inline std::string sha256_hex(const uint8_t *data, size_t n) {
  Sha256 s;
  s.add(data, n);
  uint8_t d[32];
  s.end(d);
  return bytes_to_hex(d, 32);
}

inline std::string update_manifest_text(uint32_t version, uint32_t size, const std::string &sha256_low) {
  return "rowlet-fw-v1\nversion=" + std::to_string(version) +
         "\nsize=" + std::to_string(size) +
         "\nsha256=" + sha256_low + "\n";
}

inline int b64_decode_val_(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return 26 + (c - 'a');
  if (c >= '0' && c <= '9') return 52 + (c - '0');
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

/// Strict base64 decoder. Ignores surrounding JSON quotes/whitespace. Returns false on invalid chars/padding/overflow.
inline bool b64_decode_strict(const char *in, size_t n, uint8_t *out, size_t out_cap, size_t &out_len) {
  out_len = 0;
  size_t i = 0, e = n;
  while (i < e && (unsigned char) in[i] <= ' ') i++;
  while (e > i && (unsigned char) in[e - 1] <= ' ') e--;
  if (i < e && in[i] == '"' && in[e - 1] == '"' && e - i >= 2) { i++; e--; }
  uint32_t buf = 0;
  int bits = 0, pad = 0;
  for (; i < e; i++) {
    const unsigned char c = (unsigned char) in[i];
    if (c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
    if (c == '=') { pad++; if (pad > 2) return false; continue; }
    if (pad > 0) return false;   // no data allowed after '='
    const int v = b64_decode_val_(c);
    if (v < 0) return false;
    buf = (buf << 6) | (uint32_t) v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (out_len >= out_cap) return false;
      out[out_len++] = (uint8_t) ((buf >> bits) & 0xff);
    }
  }
  return ((i == e) && ((pad == 0 && bits == 0) || (pad == 1 && bits == 2) || (pad == 2 && bits == 4)) &&
          (out_len > 0 || (pad == 0 && bits == 0)));
}

inline std::string update_low_(std::string s) {
  for (auto &c : s) c = (char) tolower((unsigned char) c);
  return s;
}

class Updater {
 public:
  static constexpr uint32_t PIECE_SIZE_MAX = 65536;
  static constexpr uint32_t FW_SIZE_MAX = 4 * 1024 * 1024;   // 4 MB safety bound
  static constexpr size_t MIN_FREE_RAM = 80 * 1024;          // 80 kB of the fast memory before it starts
  static constexpr size_t MIN_WRITE_RAM = 24 * 1024;         // and while it writes: its own stack and the lines to the internet are taken from it by then
  static constexpr uint32_t CONFIRM_MS = 180000;             // 3 minutes after boot
  static constexpr uint32_t ASK_EXPIRE_MS = 90000;           // 90 s voice confirmation window

  uint32_t running_version = ROWLET_VERSION;
  uint8_t pubkey[32];

  Updater() { memcpy(pubkey, UPDATE_PUBKEY, 32); }

  void set_pubkey(const uint8_t k[32]) { memcpy(pubkey, k, 32); }

  /// Parse & validate update/meta JSON (including Ed25519 signature FIRST, before any download).
  bool parse_meta(const char *p, const char *e, uint32_t blocked_ver, UpdateMeta &out, std::string &why) const {
    if (!p || e <= p) { why = "empty update metadata"; return false; }
    const Json j(p, e);
    if (!j.is_object()) { why = "invalid update metadata"; return false; }
    const double vd = j["version"].number(0);
    const double sd = j["size"].number(0);
    const double pd = j["pieces"].number(0);
    const double psd = j["piece_size"].number(65536);
    if (vd < 1 || vd > 1000000000.0 || vd != (double) (uint32_t) vd) { why = "bad version"; return false; }
    out.version = (uint32_t) vd;
    if (out.version <= running_version) { why = "old or same version (have v" + std::to_string(running_version) + ")"; return false; }
    if (blocked_ver && out.version == blocked_ver) { why = "v" + std::to_string(out.version) + " rolled back before"; return false; }
    if (sd < 1 || sd > (double) FW_SIZE_MAX || sd != (double) (uint32_t) sd) { why = "bad firmware size"; return false; }
    if (psd < 1024 || psd > (double) PIECE_SIZE_MAX || psd != (double) (uint32_t) psd) { why = "bad piece size"; return false; }
    out.size = (uint32_t) sd;
    out.piece_size = (uint32_t) psd;
    const uint32_t expected_pieces = (out.size + out.piece_size - 1) / out.piece_size;
    if (pd != (double) expected_pieces) { why = "piece count mismatch"; return false; }
    out.pieces = expected_pieces;
    out.at = (uint32_t) j["at"].number(0);
    out.sha256 = update_low_(j["sha256"].text());
    out.sig = update_low_(j["sig"].text());
    out.note = j["note"].text();
    if (out.note.size() > 200) out.note.resize(200);
    uint8_t sha_b[32], sig_b[64];
    if (!hex_to_bytes(out.sha256, sha_b, 32)) { why = "bad sha256"; return false; }
    if (!hex_to_bytes(out.sig, sig_b, 64)) { why = "bad signature format"; return false; }
    uint8_t any = 0;
    for (uint8_t b : pubkey) any |= b;
    if (!any) { why = "no update public key configured"; return false; }
    const std::string manifest = update_manifest_text(out.version, out.size, out.sha256);
    if (!ed25519_verify(sig_b, manifest.data(), manifest.size(), pubkey)) {
      why = "wrong signature";
      return false;
    }
    return true;
  }

  /// Verify a completely assembled binary buffer against meta (SHA-256 + Ed25519 over the whole program).
  bool verify_whole_binary(const UpdateMeta &meta, const uint8_t *data, size_t n, std::string &why) const {
    if (n != meta.size) { why = "size mismatch"; return false; }
    const std::string got = sha256_hex(data, n);
    if (!same_sign(got, meta.sha256)) { why = "broken piece (sha256 mismatch)"; return false; }
    uint8_t sig_b[64];
    if (!hex_to_bytes(meta.sig, sig_b, 64)) { why = "bad signature format"; return false; }
    const std::string manifest = update_manifest_text(meta.version, meta.size, got);
    if (!ed25519_verify(sig_b, manifest.data(), manifest.size(), pubkey)) {
      why = "wrong signature";
      return false;
    }
    return true;
  }

  /// Write verified binary into inactive flash slot, then READ BACK the entire written slot to verify SHA-256 a second time.
  /// Only after the second check succeeds does it switch the boot partition.
  bool write_and_verify_slot(const UpdateMeta &meta, const uint8_t *data, size_t n, FlashOps &flash,
                             std::function<void(int)> on_progress, std::string &why) const {
    if (flash.free_mem && flash.free_mem() < MIN_WRITE_RAM) {
      why = "not enough free memory to write";
      return false;
    }
    if (!verify_whole_binary(meta, data, n, why)) return false;
    if (!flash.begin || !flash.write || !flash.finish_write || !flash.read_back || !flash.set_boot) {
      why = "no flash backend";
      return false;
    }
    if (!flash.begin(meta.size, why)) { if (why.empty()) why = "flash begin failed"; return false; }
    const size_t chunk = 4096;
    for (size_t off = 0; off < n; off += chunk) {
      if (flash.free_mem && flash.free_mem() < MIN_WRITE_RAM) {
        why = "not enough free memory while writing";
        return false;
      }
      const size_t k = std::min(chunk, n - off);
      if (!flash.write((uint32_t) off, data + off, k, why)) {
        if (why.empty()) why = "flash write failed";
        return false;
      }
      if (on_progress && ((off / chunk) % 8 == 0)) on_progress(50 + (int) ((off + k) * 30 / n));
    }
    if (!flash.finish_write(why)) { if (why.empty()) why = "flash finish failed"; return false; }

    // Second check: read back every byte from flash and verify SHA-256 + Ed25519 again!
    Sha256 rb_sha;
    uint8_t buf[4096];
    for (size_t off = 0; off < n; off += sizeof(buf)) {
      const size_t k = std::min(sizeof(buf), n - off);
      if (!flash.read_back((uint32_t) off, buf, k, why)) {
        if (why.empty()) why = "flash readback failed";
        return false;
      }
      rb_sha.add(buf, k);
      if (on_progress && ((off / sizeof(buf)) % 8 == 0)) on_progress(80 + (int) ((off + k) * 19 / n));
    }
    uint8_t d[32];
    rb_sha.end(d);
    const std::string rb_hex = bytes_to_hex(d, 32);
    if (!same_sign(rb_hex, meta.sha256)) {
      why = "flash readback mismatch (second check failed)";
      return false;
    }
    uint8_t sig_b[64];
    if (!hex_to_bytes(meta.sig, sig_b, 64) ||
        !ed25519_verify(sig_b, update_manifest_text(meta.version, meta.size, rb_hex).data(),
                        update_manifest_text(meta.version, meta.size, rb_hex).size(), pubkey)) {
      why = "flash signature re-check failed";
      return false;
    }
    if (!flash.set_boot(meta.version, why)) {
      if (why.empty()) why = "cannot select new boot slot";
      return false;
    }
    if (on_progress) on_progress(100);
    return true;
  }

  /// Check whether the current moment is safe to start an update installation.
  static bool safe_to_start(bool busy, bool ringing, bool task_waiting, bool timer_within_2m,
                            size_t free_ram, bool online, std::string &why) {
    if (busy) { why = "busy talking right now"; return false; }
    if (ringing) { why = "a timer is ringing"; return false; }
    if (task_waiting) { why = "a timer task is about to run"; return false; }
    if (timer_within_2m) { why = "a timer ends within two minutes"; return false; }
    if (!online) { why = "no internet"; return false; }
    if (free_ram < MIN_FREE_RAM) { why = "less than 80 kB free memory"; return false; }
    return true;
  }

  // ---- NVS metadata: "blocked_ver\tpending_ver\tlast_error"
  uint32_t blocked_ver = 0;
  uint32_t pending_ver = 0;
  bool rollback_pending = false;
  bool confirmed_this_boot = false;
  uint32_t boot_ms = 0;
  uint32_t asked_at_ms = 0;
  uint32_t asked_ver = 0;
  std::string last_error;
  bool from_internet = false;                                // this program came over the internet, and this is its first start

  std::string pack_meta() const {
    return std::to_string(blocked_ver) + "\t" + std::to_string(pending_ver) + "\t" + last_error;
  }

  /// Called once on boot. Returns non-empty error string if the previous update attempt rolled back.
  std::string load_meta(const std::string &s, bool ota_pending_verify, uint32_t now_ms_val) {
    boot_ms = now_ms_val;
    blocked_ver = 0; pending_ver = 0; last_error.clear();
    if (!s.empty()) {
      const size_t t1 = s.find('\t');
      const size_t t2 = t1 == std::string::npos ? std::string::npos : s.find('\t', t1 + 1);
      blocked_ver = (uint32_t) strtoul(s.substr(0, t1).c_str(), nullptr, 10);
      if (t1 != std::string::npos) {
        pending_ver = (uint32_t) strtoul(s.substr(t1 + 1, t2 == std::string::npos ? t2 : t2 - t1 - 1).c_str(), nullptr, 10);
      }
      if (t2 != std::string::npos) last_error = s.substr(t2 + 1);
    }
    from_internet = pending_ver && pending_ver == running_version;
    // A program that somebody loads by hand (web page, cable) is not judged here: there ESPHome's safe mode takes the old one back if it stops in its first minute
    (void) ota_pending_verify; rollback_pending = from_internet;
    if (pending_ver && pending_ver != running_version) {
      // Booted back into the old version after attempting pending_ver -> rollback happened!
      blocked_ver = pending_ver;
      const std::string msg = "update v" + std::to_string(pending_ver) + " rolled back (" + (last_error.empty() ? "it stopped by itself" : last_error) + ")";
      pending_ver = 0;
      last_error = msg;
      return msg;
    }
    return "";
  }

  void mark_pending(uint32_t new_ver) {
    pending_ver = new_ver;
    last_error.clear();
  }

  /// Called periodically from loop(). Returns: 0 = nothing, 1 = confirmed healthy (save meta & delete pieces),
  /// -1 = timed out -> caller must rollback and reboot.
  int check_boot_health(uint32_t now_ms_val, const UpdateHealth &h, FlashOps *flash) {
    if (!rollback_pending) return 0;
    if (h.all_ok()) {
      if (flash && flash->mark_valid) flash->mark_valid();
      rollback_pending = false;
      confirmed_this_boot = true;
      pending_ver = 0;
      return 1;
    }
    if ((uint32_t) (now_ms_val - boot_ms) >= CONFIRM_MS) {   // the caller writes down why, then roll_back()
      last_error = std::string("after 3 minutes without") + (h.wifi ? "" : " internet") + (h.mic ? "" : " microphones") + (h.display ? "" : " display") + (h.google ? "" : " Google");
      rollback_pending = false;
      return -1;
    }
    return 0;
  }

  // ---- Voice two-step consent window
  void mark_asked(uint32_t ver, uint32_t now_ms_val) { asked_ver = ver; asked_at_ms = now_ms_val | 1; }
  void clear_asked() { asked_ver = 0; asked_at_ms = 0; }
  uint32_t consume_asked(uint32_t now_ms_val) {
    if (!asked_at_ms || !asked_ver) return 0;
    if ((uint32_t) (now_ms_val - asked_at_ms) > ASK_EXPIRE_MS) { clear_asked(); return 0; }
    const uint32_t v = asked_ver;
    clear_asked();
    return v;
  }
};

#ifdef ESP_PLATFORM
inline FlashOps esp_flash_ops() {
  struct State {
    const esp_partition_t *part = nullptr;
    esp_ota_handle_t handle = 0;
  };
  static State st;
  FlashOps f;
  f.free_mem = []() -> size_t { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); };
  f.run = [](const std::function<void()> &what) -> bool {
    struct Job { const std::function<void()> *what; std::atomic<bool> done{false}; } job; job.what = &what;
    if (xTaskCreatePinnedToCore([](void *x) { auto *j = static_cast<Job *>(x); (*j->what)(); j->done = true; vTaskDelete(nullptr); }, "update", 12288, &job, 2, nullptr, 0) != pdPASS) return false;
    while (!job.done) vTaskDelay(pdMS_TO_TICKS(50));
    vTaskDelay(pdMS_TO_TICKS(50));
    return true;
  };
  f.begin = [](uint32_t size, std::string &why) -> bool {
    st.part = esp_ota_get_next_update_partition(nullptr);
    if (!st.part) { why = "no free flash slot"; return false; }
    if (size > st.part->size) { why = "firmware bigger than flash slot"; return false; }
    const esp_err_t e = esp_ota_begin(st.part, size, &st.handle);
    if (e != ESP_OK) { why = "ota begin error " + std::to_string(e); return false; }
    return true;
  };
  f.write = [](uint32_t, const uint8_t *data, size_t n, std::string &why) -> bool {
    const esp_err_t e = esp_ota_write(st.handle, data, n);
    if (e != ESP_OK) { why = "ota write error " + std::to_string(e); esp_ota_abort(st.handle); st.handle = 0; return false; }
    return true;
  };
  f.finish_write = [](std::string &why) -> bool {
    const esp_err_t e = esp_ota_end(st.handle);
    st.handle = 0;
    if (e != ESP_OK) { why = "ota end error " + std::to_string(e); return false; }
    return true;
  };
  f.read_back = [](uint32_t off, uint8_t *out, size_t n, std::string &why) -> bool {
    if (!st.part) { why = "no partition"; return false; }
    const esp_err_t e = esp_partition_read(st.part, off, out, n);
    if (e != ESP_OK) { why = "flash read error " + std::to_string(e); return false; }
    return true;
  };
  f.set_boot = [](uint32_t, std::string &why) -> bool {
    if (!st.part) { why = "no partition"; return false; }
    const esp_err_t e = esp_ota_set_boot_partition(st.part);
    if (e != ESP_OK) { why = "set boot partition error " + std::to_string(e); return false; }
    return true;
  };
  f.is_pending_verify = []() -> bool {
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t s = ESP_OTA_IMG_UNDEFINED;
    return run && esp_ota_get_state_partition(run, &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY;
  };
  f.mark_valid = []() -> bool {
    return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
  };
  f.rollback_and_reboot = []() {
    esp_ota_mark_app_invalid_rollback_and_reboot();
  };
  return f;
}
#endif

}  // namespace rowlet
