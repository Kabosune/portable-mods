#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds the standalone test page into a folder: sh mods/web-swing/web/build.sh <output folder> [commit]
# Needs emcc (Emscripten) on PATH. Links nothing of the sandbox.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?output folder}
commit=${2:-$(git -C "$here" rev-parse HEAD)}
mkdir -p "$out"
emcc -std=c11 -O2 -Wall -Wextra -Werror "$here/page.c" "$here/courier.c" "$here/pad.c" "$here/../core/web_swing.c" \
  "$here/../anim/web_swing_anim.c" "$here/../anim/wsa_clips_data.c" "$here/../anim/wsa_motion.c" "$here/../anim/wsa_moves_data.c" \
  "$here/../fx/web_swing_fx.c" "$here/../fx/web_swing_sound.c" \
  --no-entry -sSTANDALONE_WASM -o "$out/web_swing.wasm"
short=$(printf %.7s "$commit")
sed -e "s/@COMMIT@/$commit/g" -e "s/@SHORT@/$short/g" "$here/index.html" > "$out/index.html"
cp "$here/main.js" "$here/pads.js" "$here/audio.js" "$here/mit/webhid_controller.js" "$here/../LICENSE" "$out/"
cp "$here/mit/LICENSE" "$out/LICENSE-MIT.txt"
