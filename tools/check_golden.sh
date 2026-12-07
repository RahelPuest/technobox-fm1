#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Audio regression: each kit rendered from the start at 48 kHz and at the FM-1's 44,117.6 Hz; the FNV-1a hash of the
# float samples must match tests/golden.txt (update it deliberately with UPDATE=1 after a sound change you listened to).
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/renders
out=$(mktemp)
trap 'rm -f "$out"' EXIT
for kit in kits/*.tbx; do
  name=$(basename "$kit" .tbx)
  for sr in 48000 44117.647; do
    tag=$(printf '%s' "$sr" | cut -d. -f1); [ "$tag" = 44117 ] && tag=44118
    line=$(./build/render "$kit" 8 "$sr" "build/renders/$name-$tag.wav" "build/renders/$name-$tag.f32")
    echo "$name $tag $(echo "$line" | sed 's/.*hash //')" >> "$out"
  done
done
if [ ! -f tests/golden.txt ] && [ -n "${CI:-}" ]; then echo "golden: tests/golden.txt missing" >&2; exit 1; fi
if [ "${UPDATE:-0}" = 1 ] || [ ! -f tests/golden.txt ]; then cp "$out" tests/golden.txt; echo "golden: written tests/golden.txt"; cat tests/golden.txt; exit 0; fi
if diff -u tests/golden.txt "$out"; then echo "golden: $(wc -l < tests/golden.txt | tr -d ' ') renders match"; else echo "golden: MISMATCH (listen to build/renders, then UPDATE=1 make test)"; exit 1; fi
