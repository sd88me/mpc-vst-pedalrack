#!/usr/bin/env bash
# Render the whole-page pedals (DST-1, TS808) and their bare boards (the SETUP pages) in Analog Spice's Blender image, into build/bl_<p>/.
#   tools/blender/render_pages.sh [dst1 ts808]       SAMPLES=64
#   Needs the analogspice-blender image (docker build -t analogspice-blender tools/blender) and the fonts the panels print with
#   (FONTS: TitilliumWeb, FONTS2: LiberationSans).
set -euo pipefail
cd "$(dirname "$0")/../.."
S=${SAMPLES:-64}
F1=${FONTS:-$HOME/mpc-vst-mono101/tools/fonts}; F2=${FONTS2:-$HOME/mpc-vst-profit5/skin/fonts}
B=(docker run --rm -u "$(id -u)" -e SCALE=2 -e PH=628 -v "$PWD":/w -v "$F1":/fonts:ro -v "$F2":/fonts2:ro)
P=("$@"); [ ${#P[@]} -eq 0 ] && P=(dst1 ts808)
for p in "${P[@]}"; do
  out=build/bl_$p; mkdir -p "$out"; rm -f "$out"/*.png
  for m in bg parts; do "${B[@]}" analogspice-blender blender -b -P tools/blender/${p}_page.py -- /w/$out $m "$S" 2>&1 | grep -E "done|Error|Trace" | tail -2; done
  mkdir -p "$out/board"; "${B[@]}" -e BOARD_ONLY=1 analogspice-blender blender -b -P tools/blender/${p}_page.py -- /w/$out/board bg "$S" 2>&1 | grep -E "done|Error|Trace" | tail -2
done
