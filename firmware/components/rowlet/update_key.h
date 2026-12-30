#pragma once
// Compiled-in Ed25519 public key for verifying firmware updates over the internet.
// All zeros = updates are refused until the owner runs `node tools/update.mjs keygen`
// and replaces this array with the printed public key (the secret key stays ONLY in secret/update.key).
#include <cstdint>

namespace rowlet {

#ifndef ROWLET_VERSION
#define ROWLET_VERSION 52      // grows with every program. An update must have a higher number than the one that runs
#endif

static constexpr uint8_t UPDATE_PUBKEY[32] = {};      // your own public key: see docs/15-updates.md

}  // namespace rowlet
