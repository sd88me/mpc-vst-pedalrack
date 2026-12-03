#!/usr/bin/env bash
# Build one pedal of the series (pedals/<slug>/: its circuit, front end, parameter table, skin) into
# build/folder/"sd88me - VST - <name>"/: arm32 (Force, MPC Live / One / X; glibc 2.29 at most) and arm64 (Live III and the
# other Gen2 units). The shared parts are in common/ (the Lemus DK solver, the user presets, the skin library) and tools/.
#
# The plugin builder's framework, exports map, validator and host simulator with its zig compiler; its build.py is not
# called because it has no way to pass compiler flags, and the circuits are built -O3 -ffast-math (-fno-finite-math-only)
# like Lemus' own release builds.
#
#   ./build.sh <pedal>          the table, the skin, both targets, the folder (plugin.json, version.xml, Plugin Skins), validation
#   ./build.sh <pedal> beta     the same as "<name> Beta" (its beta uid): installs next to the release
#   ./build.sh <pedal> profile  a beta that times every process() call and logs it to /tmp/<slug>-profile.txt on the device (cpu %
#                               of a core, worst block, blocks over their length): the CPU of the plugin itself, not the host's
#   ./build.sh <pedal> test     the pedal's offline tests (pedals/<pedal>/tests/run.sh) and the host simulator on an x86 build
#   ./build.sh all [mode]       every pedal
# <pedal> = a folder name under pedals/ (bbd104, ...). MPC_SDK: the plugin builder checkout. ZIG: zig 0.14.
set -euo pipefail
cd "$(dirname "$0")"
REPO="$PWD"
SDK="${MPC_SDK:-$HOME/mpc-plugin-builder-sdk-main}"   # the SDK (1.2-dev, 2026-12-03: framework + host_sim; build host_sim into .sdk-tools/ once)
ZIG="${ZIG:-$(command -v zig || echo "$HOME/.local/zig/zig-x86_64-linux-0.14.1/zig")}"
[ -f "$SDK/framework/mpc_plugin.h" ] || { echo "need the plugin builder (MPC_SDK, now $SDK)" >&2; exit 1; }

PEDAL="${1:-}"; MODE="${2:-}"
if [ "$PEDAL" = all ]; then
  for d in pedals/*/; do "$0" "$(basename "$d")" $MODE; done
  exit
fi
[ -n "$PEDAL" ] && [ -f "pedals/$PEDAL/pedal.sh" ] || { echo "usage: ./build.sh <pedal>|all [beta|profile|test]; pedals: $(ls pedals | tr '\n' ' ')" >&2; exit 1; }
P="pedals/$PEDAL"
export PEDAL_DIR="$REPO/$P"
# shellcheck source=/dev/null
. "$P/pedal.sh"
uidc() { echo "'${1:0:1}','${1:1:1}','${1:2:1}','${1:3:1}'"; }
UIDS=$UID4
if [ "$MODE" = beta ] || [ "$MODE" = profile ]; then NAME="$NAME Beta"; UIDS=$BETA_UID4; SLUG="${SLUG}beta"; fi
EXTRA=(); if [ "$MODE" = profile ]; then EXTRA=(-DBB_PROFILE); fi
python3 -P tools/gen_params.py
FLAGS=(-std=c++17 -pthread -fPIC -shared -fvisibility=hidden -fvisibility-inlines-hidden -ffunction-sections -fdata-sections
       -Wall -Wextra -O3 -ffast-math -fno-finite-math-only -I"$SDK/framework" -Icommon/src -Icommon/src/lemus -I"$P/src"
       -Wl,--gc-sections -Wl,-s -Wl,--version-script="$SDK/tools/exports.map")
SRCS=("${SOURCES[@]/#/$P/}" common/src/lemus/dk.cpp common/src/lemus/oversampler.cpp)

native() {   # an x86 build for the host simulator
  mkdir -p "build/$PEDAL/native"
  "$ZIG" c++ "${FLAGS[@]}" -target x86_64-linux-gnu.2.31 -o "build/$PEDAL/native/$SLUG.so" "${SRCS[@]}"
  cp "$P/plugin.json" "build/$PEDAL/native/"
}

if [ "$MODE" = test ]; then
  "$P/tests/run.sh"
  native
  N="build/$PEDAL/native"
  # host_sim needs glibc >= 2.38: run it here if it can, else in an ubuntu:24.04 container
  if "$SDK/.sdk-tools/host_sim" "$N/$SLUG.so" dump > "$N/params.json" 2>/dev/null; then
    "$SDK/.sdk-tools/host_sim" "$N/$SLUG.so" test --wav "$N/test.wav"
  else
    docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/b -v "$SDK":/sdk:ro -w /b ubuntu:24.04 sh -c \
      "/sdk/.sdk-tools/host_sim $N/$SLUG.so dump > $N/params.json && /sdk/.sdk-tools/host_sim $N/$SLUG.so test --wav $N/test.wav"
  fi
  exit
fi

FOLDER="build/folder/sd88me - VST - $NAME"
rm -rf "build/folder/sd88me - VST - ${NAME:?}"; mkdir -p "$FOLDER/VST" "$FOLDER/Plugin Skins"
DEFS=(-DBB_NAME="\"$NAME\"" -DBB_UID="$(uidc "$UIDS")" "${EXTRA[@]}")
"$ZIG" c++ "${FLAGS[@]}" "${DEFS[@]}" -target arm-linux-gnueabihf.2.29 -mcpu=cortex_a17 -o "$FOLDER/VST/$SLUG-arm32.so" "${SRCS[@]}" &
p32=$!
"$ZIG" c++ "${FLAGS[@]}" "${DEFS[@]}" -target aarch64-linux-gnu.2.31 -mcpu=cortex_a55 -o "$FOLDER/VST/$SLUG-arm64.so" "${SRCS[@]}" &
p64=$!
wait "$p32"; wait "$p64"
for so in "$FOLDER"/VST/*.so; do   # the Force has glibc 2.29: refuse anything newer; only the entry point may be exported
  newest=$(readelf -V "$so" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
  exports=$(readelf --dyn-syms -W "$so" | awk '$5=="GLOBAL" && $7!="UND" {print $8}' | tr '\n' ' ')
  echo "$(basename "$so"): newest $newest, exports: $exports"
  case "$so" in *arm32.so) [ "$(printf '%s\n' "$newest" GLIBC_2.29 | sort -V | tail -1)" = GLIBC_2.29 ] || { echo "arm32 needs $newest (> 2.29)" >&2; exit 1; } ;; esac
done
python3 -P - "$NAME" "$SLUG" "$UIDS" "$FOLDER" "$P/plugin.json" <<'PY'
import json, sys
name, slug, uid, folder, src = sys.argv[1:]
m = json.load(open(src))
m.update(name=name, uid=uid, file32="VST/%s-arm32.so" % slug, file64="VST/%s-arm64.so" % slug)
json.dump(m, open(folder + "/plugin.json", "w"), indent=2)
open(folder + "/version.xml", "w").write('<?xml version="1.0" encoding="utf-8"?>\n<plugincontent version="1.0">\n    <version>%s.0</version>\n    <uiversion>0.1.0.0</uiversion>\n</plugincontent>\n' % m["version"])
PY
[ -f "$P/skins/TUI.json" ] || python3 -P tools/make_tui.py
cp -r "$P/skins/." "$FOLDER/Plugin Skins/"
cp LICENSE THIRD-PARTY-NOTICES.txt "$FOLDER/"
# The factory presets as MPC preset files (as Jupe-6): Presets/000-Init.xpl, NNN-Factory-<name>.xpl, made by the SDK's
# tools/presets.py from vst/presets.json, through a native build of this identity (it reads the plugin's real state and
# checks every file loads back). Their library path is the marker @LIBRARY@ until install fills it in (presets.py retarget).
XP="build/$PEDAL/xpl"; rm -rf "$XP"; mkdir -p "$XP/build/native" "$XP/presets"
cp "$FOLDER/plugin.json" "$XP/"
XSLUG=$(python3 -c 'import re,sys; print(re.sub(r"[^a-z0-9]", "-", sys.argv[1].lower()))' "$NAME")
"$ZIG" c++ "${FLAGS[@]}" "${DEFS[@]}" -target x86_64-linux-gnu.2.31 -o "$XP/build/native/$XSLUG.so" "${SRCS[@]}"
python3 -P - "$P/vst/presets.json" "$XP/presets/presets.json" <<'PY'
import json, sys
src = json.load(open(sys.argv[1]))["presets"]
out = [{"name": "Init", "number": 0}]
for p in src:
    if p["name"] == "Init":
        continue
    out.append({"folder": "Factory", "name": p["name"].replace("-", " "), "values": p.get("values", {})})
json.dump({"presets": out}, open(sys.argv[2], "w"), indent=1)
PY
rm -rf "$FOLDER/Presets"
python3 "$SDK/tools/presets.py" build "$XP" --out "$FOLDER" | tail -1
python3 "$SDK/tools/validate.py" "$FOLDER" || true
echo "built: $FOLDER"
