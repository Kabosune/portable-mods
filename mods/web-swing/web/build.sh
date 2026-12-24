#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds the standalone test page into a folder: sh mods/web-swing/web/build.sh <output folder> [commit]
# Needs emcc (Emscripten) on PATH. Links nothing of the sandbox.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?output folder}
commit=${2:-$(git -C "$here" rev-parse HEAD)}
mkdir -p "$out"
emcc -std=c11 -O2 -Wall -Wextra -Werror "$here/page.c" "$here/../core/web_swing.c" \
  --no-entry -sSTANDALONE_WASM -o "$out/web_swing.wasm"
short=$(printf %.7s "$commit")
sed -e "s/@COMMIT@/$commit/g" -e "s/@SHORT@/$short/g" "$here/index.html" > "$out/index.html"
cp "$here/main.js" "$here/../LICENSE" "$out/"
