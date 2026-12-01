#!/usr/bin/env bash
# Build BBD-104 (src/Bbd104Plugin.cpp + the circuit, src/engine.h + src/lemus/) into build/folder/"sd88me - VST - <name>"/:
# arm32 (Force, MPC Live / One / X; glibc 2.29 at most) and arm64 (Live III and the other Gen2 units).
#
# The plugin builder's framework, exports map, validator and host simulator with its zig compiler; its build.py is not
# called because it has no way to pass compiler flags, and the circuit is built -O3 -ffast-math (-fno-finite-math-only)
# like Lemus' own release builds.
#
#   ./build.sh          the table, the skin, both targets, the folder (plugin.json, version.xml, Plugin Skins), validation
#   ./build.sh beta     the same as "BBD-104 Beta" (uid B10B): installs next to the release
#   ./build.sh profile  a beta that times every process() call and logs it to /tmp/bbd104-profile.txt on the device (cpu %
#                       of a core, worst block, blocks over their length): the CPU of the plugin itself, not the host's
#   ./build.sh test     the offline tests (tests/run.sh: engine, ASan/UBSan, TSan) and the host simulator on an x86 build
# MPC_SDK: the plugin builder checkout. ZIG: zig 0.14.
set -euo pipefail
cd "$(dirname "$0")"
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk}"
ZIG="${ZIG:-$(command -v zig || echo "$HOME/.local/zig/zig-x86_64-linux-0.14.1/zig")}"
[ -f "$SDK/framework/mpc_plugin.h" ] || { echo "need the plugin builder (MPC_SDK, now $SDK)" >&2; exit 1; }
NAME="BBD-104"; UID_="'B','1','0','4'"; UIDS=B104; SLUG=bbd104
if [ "${1:-}" = beta ] || [ "${1:-}" = profile ]; then NAME="BBD-104 Beta"; UID_="'B','1','0','B'"; UIDS=B10B; SLUG=bbd104beta; fi
EXTRA=(); if [ "${1:-}" = profile ]; then EXTRA=(-DBB_PROFILE); fi
python3 -P tools/gen_params.py
FLAGS=(-std=c++17 -pthread -fPIC -shared -fvisibility=hidden -fvisibility-inlines-hidden -ffunction-sections -fdata-sections
       -Wall -Wextra -O3 -ffast-math -fno-finite-math-only -I"$SDK/framework" -Isrc
       -Wl,--gc-sections -Wl,-s -Wl,--version-script="$SDK/tools/exports.map")
SOURCES=(src/Bbd104Plugin.cpp src/lemus/dk.cpp src/lemus/oversampler.cpp)

native() {   # an x86 build for the host simulator
  mkdir -p build/native
  "$ZIG" c++ "${FLAGS[@]}" -target x86_64-linux-gnu.2.31 -o build/native/bbd104.so "${SOURCES[@]}"
  cp plugin.json build/native/
}

if [ "${1:-}" = test ]; then
  tests/run.sh
  native
  # host_sim needs glibc >= 2.38: run it here if it can, else in an ubuntu:24.04 container
  if "$SDK/.sdk-tools/host_sim" build/native/bbd104.so dump > build/native/params.json 2>/dev/null; then
    "$SDK/.sdk-tools/host_sim" build/native/bbd104.so test --wav build/native/test.wav
  else
    docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/b -v "$SDK":/sdk:ro -w /b ubuntu:24.04 sh -c \
      '/sdk/.sdk-tools/host_sim build/native/bbd104.so dump > build/native/params.json && /sdk/.sdk-tools/host_sim build/native/bbd104.so test --wav build/native/test.wav'
  fi
  exit
fi

FOLDER="build/folder/sd88me - VST - $NAME"
rm -rf "build/folder/sd88me - VST - ${NAME:?}"; mkdir -p "$FOLDER/VST" "$FOLDER/Plugin Skins"
DEFS=(-DBB_NAME="\"$NAME\"" -DBB_UID="$UID_" "${EXTRA[@]}")
"$ZIG" c++ "${FLAGS[@]}" "${DEFS[@]}" -target arm-linux-gnueabihf.2.29 -mcpu=cortex_a17 -o "$FOLDER/VST/$SLUG-arm32.so" "${SOURCES[@]}" &
p32=$!
"$ZIG" c++ "${FLAGS[@]}" "${DEFS[@]}" -target aarch64-linux-gnu.2.31 -mcpu=cortex_a55 -o "$FOLDER/VST/$SLUG-arm64.so" "${SOURCES[@]}" &
p64=$!
wait "$p32"; wait "$p64"
for so in "$FOLDER"/VST/*.so; do   # the Force has glibc 2.29: refuse anything newer; only the entry point may be exported
  newest=$(readelf -V "$so" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
  exports=$(readelf --dyn-syms -W "$so" | awk '$5=="GLOBAL" && $7!="UND" {print $8}' | tr '\n' ' ')
  echo "$(basename "$so"): newest $newest, exports: $exports"
  case "$so" in *arm32.so) [ "$(printf '%s\n' "$newest" GLIBC_2.29 | sort -V | tail -1)" = GLIBC_2.29 ] || { echo "arm32 needs $newest (> 2.29)" >&2; exit 1; } ;; esac
done
python3 -P - "$NAME" "$SLUG" "$UIDS" "$FOLDER" <<'PY'
import json, sys
name, slug, uid, folder = sys.argv[1:]
m = json.load(open("plugin.json"))
m.update(name=name, uid=uid, file32="VST/%s-arm32.so" % slug, file64="VST/%s-arm64.so" % slug)
json.dump(m, open(folder + "/plugin.json", "w"), indent=2)
open(folder + "/version.xml", "w").write('<?xml version="1.0" encoding="utf-8"?>\n<plugincontent version="1.0">\n    <version>%s.0</version>\n    <uiversion>0.1.0.0</uiversion>\n</plugincontent>\n' % m["version"])
PY
[ -f skins/TUI.json ] || python3 -P tools/make_tui.py
cp -r skins/. "$FOLDER/Plugin Skins/"
cp LICENSE THIRD-PARTY-NOTICES.txt "$FOLDER/"
python3 "$SDK/tools/validate.py" "$FOLDER" || true
echo "built: $FOLDER"
