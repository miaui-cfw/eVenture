#!/bin/sh
# The native checks, on a CMake build made with -DEVENTURE_TESTS=ON (CI runs them on Linux):
#   1. every glyph of every built-in font at the body and title sizes: the SDL shim against the
#      real SDL_ttf (metrics, coverage, kerning) must be identical;
#   2. the reader core on the shim against the core on the real SDL2 / SDL_ttf: the same
#      screens, press after press, for each example book and a long button script;
#   3. studio/jdoc.c reads and writes every example book exactly as Python's json.dumps.
# Usage: tests/run_tests.sh BUILD_DIR [NEKOREADER_DIR]
set -e
build=$(cd "$1" && pwd)
here=$(cd "$(dirname "$0")/.." && pwd)
mr=${2:-$( [ -d "$here/../NekoReader/fonts" ] && echo "$here/../NekoReader" || echo "$here/third_party/NekoReader")}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
status=0

for font in "$mr"/fonts/*.ttf; do
    for size in 20 24 28 34 39; do
        "$build/glyph_real" "$font" $size > "$tmp/a"
        "$build/glyph_shim" "$font" $size > "$tmp/b"
        cmp -s "$tmp/a" "$tmp/b" || { echo "glyphs DIFF: $(basename "$font") $size"; status=1; }
    done
done
[ $status = 0 ] && echo "glyphs: same"

script=AADAXUAADDAYAABADAADDAAAAADADAAABUSAAADDAAAADAADAAAAAAADDDAAAAUUAAAAAAXXYYAAAAADDDAAAAAABSBA
for book in "$here"/examples/*.cyoa "$here"/example.cyoa; do
    "$build/play_real" "$book" "$mr/fonts" $script > "$tmp/a"
    "$build/play_shim" "$book" "$mr/fonts" $script > "$tmp/b"
    if cmp -s "$tmp/a" "$tmp/b"; then echo "screens: same  $(basename "$book")"; else echo "screens DIFF: $(basename "$book")"; status=1; fi
done

for book in "$here"/examples/*.cyoa "$here"/example.cyoa; do
    python3 -c 'import json,sys; sys.stdout.write(json.dumps(json.load(open(sys.argv[1], encoding="utf-8")), ensure_ascii=False, indent=2))' "$book" > "$tmp/a"
    "$build/jdoc_roundtrip" "$book" > "$tmp/b"
    if cmp -s "$tmp/a" "$tmp/b"; then echo "json: same  $(basename "$book")"; else echo "json DIFF: $(basename "$book")"; status=1; fi
done
exit $status
