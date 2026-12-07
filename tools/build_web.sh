#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The browser emulator: technobox.wasm (emcc, the core unchanged), the constants from the headers, the page and the
# kits into build/web-dist (static files, relative paths: works under any sub-path).
set -eu
cd "$(dirname "$0")/.."
[ -f "$HOME/emsdk/emsdk_env.sh" ] && ! command -v emcc >/dev/null 2>&1 && . "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1
OUT=build/web-dist
rm -rf "$OUT" && mkdir -p "$OUT/src" "$OUT/kits"
cc -std=c99 -o build/gen_constants tools/gen_constants.c core/*.c -lm
./build/gen_constants > build/constants.js.tmp && mv build/constants.js.tmp web/src/constants.js
emcc -std=c99 -O2 -ffp-contract=off -Wall -Wno-unused-parameter -Wno-unused-function --no-entry -sSTANDALONE_WASM \
  -sINITIAL_MEMORY=4194304 -sSTACK_SIZE=65536 -sALLOW_MEMORY_GROWTH=0 -sERROR_ON_UNDEFINED_SYMBOLS=1 \
  -o "$OUT/technobox.wasm" web/wasm/tb_wasm.c core/*.c
cp web/index.html "$OUT/"
cp web/src/*.js web/src/*.css "$OUT/src/"
cp kits/*.tbx kits/index.json "$OUT/kits/"
( cd "$OUT" && find . -type f ! -name SHA256SUMS | sort | xargs shasum -a 256 > SHA256SUMS )
echo "web: $OUT ($(wc -c < "$OUT/technobox.wasm") B wasm)"
