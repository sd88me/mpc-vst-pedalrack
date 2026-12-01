#!/usr/bin/env bash
# Offline x86 tests (no device): the circuit alone (tests/engine_test.cpp), then the front end + circuit driven by a fake
# VST2 host (tests/host_test.cpp) under ASan/UBSan, and its two-thread part under ThreadSanitizer. Each prints OK.
set -euo pipefail
cd "$(dirname "$0")/.."
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk}"
python3 -P tools/gen_params.py >/dev/null
T=build/test; mkdir -p "$T"
ENG=(src/lemus/dk.cpp src/lemus/oversampler.cpp)
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -Wall -Wextra -Isrc -o "$T/engine_test" tests/engine_test.cpp "${ENG[@]}"
"$T/engine_test"
# the faster engine against the one it replaced (tests/engine_ref.h): same sound, bypass identical
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -Wall -Wextra -Wno-dangling-reference -Isrc -Itests -o "$T/engine_compare" tests/engine_compare.cpp "${ENG[@]}"
"$T/engine_compare"
SRC=(src/Bbd104Plugin.cpp "${ENG[@]}" tests/host_test.cpp)
FLAGS=(-std=c++17 -g -pthread -Wall -Wextra -DBB_TEST -I"$SDK/framework" -Isrc)
# MPC_PLUGIN_FOLDER: the user presets file lands in $T.
g++ "${FLAGS[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$T/host_test" "${SRC[@]}" -lm
rm -f "$T/bbd104-presets.dat"
MPC_PLUGIN_FOLDER="$T" ASAN_OPTIONS=detect_leaks=1 "$T/host_test" all "$T"
g++ "${FLAGS[@]}" -O1 -fsanitize=thread -o "$T/host_test_tsan" "${SRC[@]}" -lm
MPC_PLUGIN_FOLDER="$T" TSAN_OPTIONS=halt_on_error=1 "$T/host_test_tsan" threads
rm -f "$T/bbd104-presets.dat"
