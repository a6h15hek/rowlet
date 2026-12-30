#!/bin/bash
# The tests of the updates: the signature (against RFC 8032 and Node), a stop at 1,000 random places, the way back. Needs a C++ compiler and Node.js
cd "$(dirname "$0")" && mkdir -p build && g++ -std=gnu++20 -O1 -w -fsanitize=address,undefined -o build/test_update test_update.cpp && node test-update.mjs
