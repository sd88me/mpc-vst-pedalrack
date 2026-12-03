#!/usr/bin/env bash
# RODENT-308's offline x86 tests (no device): the circuit alone (engine_test.cpp), then the front end + circuit driven by a fake
# VST2 host (host_test.cpp, common/tests/host_harness.h) under ASan/UBSan, and its two-thread part under ThreadSanitizer.
set -euo pipefail
P="$(cd "$(dirname "$0")/.." && pwd)"
cd "$P/../.."
export PEDAL_DIR="$P"
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk-main}"
python3 -P tools/gen_params.py >/dev/null
T=build/rodent308/test; mkdir -p "$T"
ENG=(common/src/lemus/dk.cpp common/src/lemus/oversampler.cpp "$P/src/rat/pedal.cpp" "$P/src/rat/unit.cpp")
INC=(-Icommon/src -Icommon/src/lemus -I"$P/src")
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -Wall -Wextra "${INC[@]}" -o "$T/engine_test" "$P/tests/engine_test.cpp" "${ENG[@]}"
"$T/engine_test"
SRC=("$P/src/Rodent308Plugin.cpp" "${ENG[@]}" "$P/tests/host_test.cpp")
FLAGS=(-std=c++17 -g -pthread -Wall -Wextra -Wno-format-truncation -DBB_TEST -I"$SDK/framework" "${INC[@]}" -Icommon/tests)
g++ "${FLAGS[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$T/host_test" "${SRC[@]}" -lm
rm -rf "$T/drive"; PF="$T/drive/VST2 Plugins/sd88me - VST - rodent308"; mkdir -p "$PF/Presets"   # a fake drive: the plugin folder, and the MPC's user-preset folder beside it
MPC_PLUGIN_FOLDER="$PF" ASAN_OPTIONS=detect_leaks=1 "$T/host_test" all
g++ "${FLAGS[@]}" -O1 -fsanitize=thread -o "$T/host_test_tsan" "${SRC[@]}" -lm
MPC_PLUGIN_FOLDER="$PF" TSAN_OPTIONS=halt_on_error=1 "$T/host_test_tsan" threads
rm -rf "$T/drive"; PF="$T/drive/VST2 Plugins/sd88me - VST - rodent308"; mkdir -p "$PF/Presets"   # a fake drive: the plugin folder, and the MPC's user-preset folder beside it
