#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The release VERSION and the GitHub Pages site (release/site, deployed by .github/workflows/pages.yml):
#   release/technobox-VERSION.fwsc, release/SHA256SUMS
#   release/site/            fm1-base tools/make_site.py: front page (firmware/technobox/site/landing.md), the FM-1
#                            emulator (emu/), the web installer (install/), the package (firmware/)
#   release/site/manual/     docs/manual.md (fm1-base tools/manual_html.py), its images
#   release/site/studio/     the browser emulator with every control (tools/build_web.sh)
#   tools/make_site.sh VERSION   (needs the device toolchain, Docker and Emscripten: docs/build.md)
set -e
V="${1:?usage: tools/make_site.sh VERSION (X.Y[.Z][-suffix])}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
# the toolchain, the SDK, libfribidi (fm1-base's font generator) and Emscripten; sourced here: macOS drops DYLD_* across sh
ENV_SH="${FM1_ENV:-$ROOT/../jungle_os/tools/env.sh}"
[ -f "$ENV_SH" ] && . "$ENV_SH"
[ -f "$HOME/emsdk/emsdk_env.sh" ] && ! command -v emcc >/dev/null 2>&1 && . "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1
command -v emcc >/dev/null || { echo "make_site: no emcc (Emscripten) for the browser emulator" >&2; exit 1; }
APP="$ROOT/firmware/technobox"
OUT=release/site
PKG="$APP/build/technobox-$V.fwsc"
rm -f "$PKG" # (a package left by an earlier build never passes as this one)
LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT
python3 base/tools/build.py "$APP" --release "$V" > "$LOG" 2>&1 || { cat "$LOG" >&2; echo "make_site: device build failed" >&2; exit 1; }
grep -E '^  (ok|FAIL)|^package|rror' "$LOG" || true
python3 base/tools/build.py "$APP" --web --release "$V" > "$LOG" 2>&1 || { cat "$LOG" >&2; echo "make_site: emulator build failed" >&2; exit 1; }
grep -E '^emu|rror' "$LOG" || true
[ -f "$PKG" ] || { echo "make_site: no $PKG" >&2; exit 1; }
mkdir -p release
cp "$PKG" release/
python3 base/tools/make_site.py "$APP" "$PKG" "$V" "$ROOT/$OUT"
for old in release/technobox-*.fwsc; do [ -f "$OUT/firmware/$(basename "$old")" ] || cp "$old" "$OUT/firmware/"; done
# the manual (German, docs/manual.md) with its images
mkdir -p "$OUT/manual"
python3 base/tools/manual_html.py docs/manual.md "$OUT/manual/index.html" --name TECHNOBOX \
    --repo https://github.com/RahelPuest/technobox-fm1 --tagline "Bedienungsanleitung"
cp -R docs/img "$OUT/manual/img"
# the studio view: the engine as WebAssembly with every control
tools/build_web.sh
rm -rf "$OUT/emu/o2" "$OUT/studio" && cp -R build/web-dist "$OUT/studio"
# the pages show the shown name, not the file stem (identifiers, storage keys and file names left as they are)
find "$OUT" \( -name '*.html' -o -name 'app.js' \) ! -path "$OUT/studio/*" -exec \
    perl -pi -e 's/(?<!id: ")technobox(?![-\w.\/]|\.fwsc)/TECHNOBOX/g' {} +
# the emulator's files under their content's hash: a browser holding an older app.wasm (GitHub Pages: 10 minutes, a
# browser's own cache longer) loads the new one at once
H="$(shasum -a 256 "$OUT/emu/app.wasm" | cut -c1-12)"
perl -pi -e "s/fetch\(\"app\.wasm\"\)/fetch(\"app.wasm?v=$H\")/; s/addModule\(\"(app_worklet|worklet)\.js\"\)/addModule(\"\$1.js?v=$H\")/g; s/import\(\"\.\/app\.js\"\)/import(\".\/app.js?v=$H\")/" "$OUT/emu/index.html"
grep -q "app.wasm?v=$H" "$OUT/emu/index.html" || { echo "make_site: the emulator's cache key not set" >&2; exit 1; }
touch "$OUT/.nojekyll"
(cd release && shasum -a 256 *.fwsc > SHA256SUMS)
echo "make_site: release/site ready for $V"
