#!/bin/bash
# The tests of the timers and of "what is on". Needs only a C++ compiler
cd "$(dirname "$0")" || exit 1; mkdir -p build
for t in timers home situations random; do g++ -std=c++20 -O1 -g -fsanitize=address,undefined,float-cast-overflow -w -o build/$t test_$t.cpp && ./build/$t || { echo "$t: something is wrong"; exit 1; }; done
