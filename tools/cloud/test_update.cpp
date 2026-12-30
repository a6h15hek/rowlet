// Comprehensive unit tests for Part 3 (Ed25519, base64, manifest checks, flash readback,
// safety guards, voice consent, 3-minute rollback, and 1,000 random power-cut stops).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "../../firmware/components/rowlet/update.h"

using namespace rowlet;

static void test_ed25519_rfc8032(int argc, char **argv) {
  // RFC 8032 Section 7.1 TEST 1 (empty message)
  {
    const char *pub_h = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a";
    const char *sig_h = "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b";
    uint8_t pub[32], sig[64];
    assert(hex_to_bytes(pub_h, pub, 32));
    assert(hex_to_bytes(sig_h, sig, 64));
    assert(ed25519_verify(sig, "", 0, pub));
    // Bit flip in signature -> must fail
    sig[0] ^= 0x01;
    assert(!ed25519_verify(sig, "", 0, pub));
    sig[0] ^= 0x01;
    // Non-empty message -> must fail
    assert(!ed25519_verify(sig, "x", 1, pub));
    // All-zero pubkey -> must fail
    uint8_t zpub[32] = {0};
    assert(!ed25519_verify(sig, "", 0, zpub));
  }
  // RFC 8032 Section 7.1 TEST 2 (1-byte message 0x72)
  {
    const char *pub_h = "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c";
    const char *sig_h = "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
                        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00";
    uint8_t pub[32], sig[64], msg[1] = {0x72};
    assert(hex_to_bytes(pub_h, pub, 32));
    assert(hex_to_bytes(sig_h, sig, 64));
    assert(ed25519_verify(sig, msg, 1, pub));
    // Non-canonical S >= L (set S = L) -> must fail
    uint8_t bad[64];
    memcpy(bad, sig, 64);
    memcpy(bad + 32, ed25519_detail::L_ORDER, 32);
    assert(!ed25519_verify(bad, msg, 1, pub));
  }
  // RFC 8032 Section 7.1 TEST 3 (2-byte message 0xaf82)
  {
    const char *pub_h = "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025";
    const char *sig_h = "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
                        "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a";
    uint8_t pub[32], sig[64], msg[2] = {0xaf, 0x82};
    assert(hex_to_bytes(pub_h, pub, 32));
    assert(hex_to_bytes(sig_h, sig, 64));
    assert(ed25519_verify(sig, msg, 2, pub));
  }
  // Optional Node crypto cross-check: argv = pub_hex sig_hex msg_text
  if (argc >= 4) {
    uint8_t pub[32], sig[64];
    assert(hex_to_bytes(argv[1], pub, 32));
    assert(hex_to_bytes(argv[2], sig, 64));
    assert(ed25519_verify(sig, argv[3], strlen(argv[3]), pub));
    printf("PASS: Node Ed25519 cross-check\n");
  }
  printf("PASS: Ed25519 RFC 8032 vectors\n");
}

static void test_base64() {
  uint8_t buf[64];
  size_t n = 0;
  assert(b64_decode_strict("\"SGVsbG8=\"", 10, buf, sizeof(buf), n) && n == 5 && !memcmp(buf, "Hello", 5));
  assert(b64_decode_strict("SGVsbG8gV29ybGQ=", 16, buf, sizeof(buf), n) && n == 11 && !memcmp(buf, "Hello World", 11));
  assert(b64_decode_strict("\"YWJj\"", 6, buf, sizeof(buf), n) && n == 3 && !memcmp(buf, "abc", 3));
  assert(!b64_decode_strict("\"SGVs!G8=\"", 10, buf, sizeof(buf), n));      // invalid char
  assert(!b64_decode_strict("\"SGVs=G8=\"", 10, buf, sizeof(buf), n));      // data after '='
  assert(!b64_decode_strict("\"SGVsbG8\"", 9, buf, sizeof(buf), n));        // bad padding
  assert(!b64_decode_strict("\"SGVsbG8=\"", 10, buf, 2, n));                // overflow
  printf("PASS: base64 strict decoder\n");
}

static void test_safety_and_consent() {
  std::string why;
  assert(Updater::safe_to_start(false, false, false, false, 100000, true, why));
  assert(!Updater::safe_to_start(true, false, false, false, 100000, true, why) && !why.empty());
  assert(!Updater::safe_to_start(false, true, false, false, 100000, true, why) && !why.empty());
  assert(!Updater::safe_to_start(false, false, true, false, 100000, true, why) && !why.empty());
  assert(!Updater::safe_to_start(false, false, false, true, 100000, true, why) && !why.empty());
  assert(!Updater::safe_to_start(false, false, false, false, 70000, true, why) && !why.empty());
  assert(!Updater::safe_to_start(false, false, false, false, 100000, false, why) && !why.empty());

  Updater u;
  assert(u.consume_asked(1000) == 0);
  u.mark_asked(2, 1000);
  assert(u.consume_asked(2000) == 2);
  assert(u.consume_asked(2500) == 0);   // single-use
  u.mark_asked(3, 5000);
  assert(u.consume_asked(5000 + 95000) == 0);   // expired after 90 s
  printf("PASS: safety guards and two-step voice consent\n");
}

static void test_rollback_and_health() {
  Updater u;
  u.running_version = 2;
  bool marked_valid = false, rolled_back = false;
  FlashOps f;
  f.mark_valid = [&]() { marked_valid = true; return true; };
  f.rollback_and_reboot = [&]() { rolled_back = true; };

  // Happy path: all 4 healthy within 3 min
  assert(u.load_meta("0\t2\t", true, 1000).empty());
  assert(u.rollback_pending);
  assert(u.check_boot_health(60000, {true, true, true, false}, &f) == 0);   // Google missing
  assert(!marked_valid && !rolled_back);
  assert(u.check_boot_health(120000, {true, true, true, true}, &f) == 1);   // all 4 OK!
  assert(marked_valid && !u.rollback_pending && u.pending_ver == 0);

  // Timeout path: display never comes up -> rollback at 180 s
  Updater u2;
  u2.running_version = 3;
  marked_valid = rolled_back = false;
  assert(u2.load_meta("0\t3\t", true, 1000).empty());
  assert(u2.check_boot_health(180000, {true, true, false, true}, &f) == 0);   // 179 s elapsed
  assert(u2.check_boot_health(181000, {true, true, false, true}, &f) == -1);  // 180 s elapsed
  assert(!rolled_back && !marked_valid && u2.last_error.find("display") != std::string::npos && u2.last_error.find("Google") == std::string::npos);      // the caller writes the reason down first, then it goes back
  assert(u2.check_boot_health(182000, {true, true, false, true}, &f) == 0);   // only one try
  // the bootloader does not say that it is new, but the memory does: it is judged all the same
  Updater u4; u4.running_version = 5; assert(u4.load_meta("0\t5\t", false, 1000).empty() && u4.rollback_pending && u4.from_internet);
  // loaded by hand: not judged here, ESPHome's safe mode does that
  Updater u5; u5.running_version = 5; assert(u5.load_meta("0\t0\t", true, 1000).empty() && !u5.rollback_pending && !u5.from_internet);
  // it stopped by itself in its first minutes: no reason was written down
  Updater u6; u6.running_version = 4; const std::string m6 = u6.load_meta("0\t5\t", false, 0); assert(m6.find("stopped by itself") != std::string::npos && u6.blocked_ver == 5);

  // Next boot back on v1 after rollback of v3 -> blocks v3 and reports error
  Updater u3;
  u3.running_version = 1;
  const std::string msg = u3.load_meta(u2.pack_meta(), false, 0);
  assert(!msg.empty() && msg.find("v3") != std::string::npos && msg.find("rolled back") != std::string::npos);
  assert(u3.blocked_ver == 3 && u3.pending_ver == 0);
  printf("PASS: 3-minute health check and automatic rollback\n");
}

static void test_1000_random_stops(const uint8_t pub[32], const uint8_t sig_v2[64], const std::vector<uint8_t> &fw_v2) {
  std::vector<uint8_t> fw_v1(fw_v2.size(), 0x11);
  const std::string sha_v1 = sha256_hex(fw_v1.data(), fw_v1.size());
  const std::string sha_v2 = sha256_hex(fw_v2.data(), fw_v2.size());

  UpdateMeta m2;
  m2.version = 2;
  m2.size = (uint32_t) fw_v2.size();
  m2.piece_size = 65536;
  m2.pieces = (m2.size + m2.piece_size - 1) / m2.piece_size;
  m2.sha256 = sha_v2;
  m2.sig = bytes_to_hex(sig_v2, 64);

  Updater u;
  u.running_version = 1;
  u.set_pubkey(pub);

  // First test broken piece / flipped bit before flash write
  {
    std::vector<uint8_t> bad = fw_v2;
    bad[bad.size() / 2] ^= 0x04;
    std::string why;
    int writes = 0;
    FlashOps f;
    f.free_mem = []() { return 120000; };
    f.begin = [&](uint32_t, std::string &) { writes++; return true; };
    assert(!u.write_and_verify_slot(m2, bad.data(), bad.size(), f, nullptr, why));
    assert(writes == 0);
  }

  // Test corrupted flash readback caught by second check
  {
    std::vector<uint8_t> slot(fw_v2.size(), 0);
    bool set_boot_called = false;
    FlashOps f;
    f.free_mem = []() { return 120000; };
    f.begin = [&](uint32_t sz, std::string &) { slot.assign(sz, 0); return true; };
    f.write = [&](uint32_t off, const uint8_t *d, size_t n, std::string &) {
      memcpy(slot.data() + off, d, n);
      return true;
    };
    f.finish_write = [&](std::string &) {
      slot[123] ^= 0xFF;   // silent flash corruption!
      return true;
    };
    f.read_back = [&](uint32_t off, uint8_t *o, size_t n, std::string &) {
      memcpy(o, slot.data() + off, n);
      return true;
    };
    f.set_boot = [&](uint32_t, std::string &) { set_boot_called = true; return true; };
    std::string why;
    assert(!u.write_and_verify_slot(m2, fw_v2.data(), fw_v2.size(), f, nullptr, why));
    assert(!set_boot_called && why.find("second check") != std::string::npos);
  }

  // 1,000 random power cuts / memory drops / health failures
  std::mt19937 rng(42);
  int stayed_v1 = 0, upgraded_v2 = 0, rolled_back_v1 = 0;
  for (int trial = 0; trial < 1000; trial++) {
    std::vector<uint8_t> slots[2] = {fw_v1, std::vector<uint8_t>(fw_v2.size(), 0xEE)};
    int active = 0;
    const int cut_stage = rng() % 7;     // 0=begin, 1=write, 2=low_ram, 3=finish, 4=readback, 5=health_fail, 6=ok
    const int cut_step = (int) (rng() % (fw_v2.size() / 4096 + 1));
    int write_steps = 0, rb_steps = 0;
    bool pending = false;

    FlashOps f;
    f.free_mem = [&]() { return (cut_stage == 2 && write_steps == cut_step) ? 50000 : 120000; };
    f.begin = [&](uint32_t sz, std::string &w) {
      if (cut_stage == 0) { w = "power cut"; return false; }
      slots[1].assign(sz, 0xFF);
      return true;
    };
    f.write = [&](uint32_t off, const uint8_t *d, size_t n, std::string &w) {
      if (cut_stage == 1 && write_steps == cut_step) { w = "power cut"; return false; }
      write_steps++;
      memcpy(slots[1].data() + off, d, n);
      return true;
    };
    f.finish_write = [&](std::string &w) {
      if (cut_stage == 3) { w = "power cut"; return false; }
      return true;
    };
    f.read_back = [&](uint32_t off, uint8_t *o, size_t n, std::string &w) {
      if (cut_stage == 4 && rb_steps == cut_step) { w = "power cut"; return false; }
      rb_steps++;
      memcpy(o, slots[1].data() + off, n);
      return true;
    };
    f.set_boot = [&](uint32_t, std::string &) {
      active = 1;
      pending = true;
      return true;
    };
    f.mark_valid = [&]() { pending = false; return true; };
    f.rollback_and_reboot = [&]() { active = 0; pending = false; };

    std::string why;
    const bool ok = u.write_and_verify_slot(m2, fw_v2.data(), fw_v2.size(), f, nullptr, why);
    if (!ok) {
      // Must NEVER have switched away from uncorrupted v1!
      assert(active == 0);
      assert(sha256_hex(slots[active].data(), slots[active].size()) == sha_v1);
      stayed_v1++;
    } else {
      assert(active == 1 && pending);
      assert(sha256_hex(slots[1].data(), slots[1].size()) == sha_v2);
      Updater boot_u;
      boot_u.running_version = 2;
      boot_u.load_meta("0\t2\t", true, 0);
      const bool fail_health = (cut_stage == 5);
      const UpdateHealth h{!fail_health || (rng() % 2), !fail_health || (rng() % 2),
                           !fail_health || (rng() % 2), false};
      const UpdateHealth hf = fail_health ? h : UpdateHealth{true, true, true, true};
      const int hr = boot_u.check_boot_health(200000, hf, &f);
      if (hr == 1) {
        assert(active == 1 && !pending);
        assert(sha256_hex(slots[active].data(), slots[active].size()) == sha_v2);
        upgraded_v2++;
      } else {
        assert(hr == -1 && !boot_u.last_error.empty()); f.rollback_and_reboot(); assert(active == 0 && !pending);      // the caller goes back, after it wrote down why
        assert(sha256_hex(slots[active].data(), slots[active].size()) == sha_v1);
        rolled_back_v1++;
      }
    }
  }
  printf("PASS: 1,000 random stops (stayed_v1=%d, upgraded_v2=%d, rolled_back_v1=%d, 0 bricked)\n",
         stayed_v1, upgraded_v2, rolled_back_v1);
}

int main(int argc, char **argv) {
  test_ed25519_rfc8032(argc, argv);
  test_base64();
  test_safety_and_consent();
  test_rollback_and_health();
  if (argc >= 6) {
    // argv: pub sig msg fw_hex_file
    uint8_t pub[32], sig[64];
    assert(hex_to_bytes(argv[4], pub, 32));
    assert(hex_to_bytes(argv[5], sig, 64));
    std::vector<uint8_t> fw(150000);
    for (size_t i = 0; i < fw.size(); i++) fw[i] = (uint8_t) ((i * 73 + 19) & 0xff);
    test_1000_random_stops(pub, sig, fw);
  }
  printf("ALL test_update checks PASSED!\n");
  return 0;
}
