#!/bin/sh
# studio/tracer.c (Art Studio's tracer) against art_convert.py (OpenCV), on the same grey levels:
# each case must give the same command string. Needs the converter's environment (cyoa_env, with
# OpenCV) and a build of tests/trace_cli.c (cmake -DEVENTURE_TESTS=ON).
# The pictures are read by OpenCV and written as a PGM for both, because OpenCV's PNG reader turns
# colour into grey through libpng's gamma-aware conversion, which Studio doesn't reproduce.
# Usage: tests/trace_cmp.sh BUILD_DIR
set -e
build=$(cd "$1" && pwd)
here=$(cd "$(dirname "$0")/.." && pwd)
py="$here/cyoa_env/bin/python"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
status=0
check() { # PICTURE W H X0 Y0 X1 Y1 GAMMA BLUR BUDGET
    pic=$1; shift
    "$py" "$here/tests/trace_ref.py" "$pic" "$@" "$tmp/g.pgm" > "$tmp/py"
    "$build/trace_cli" "$tmp/g.pgm" "$@" | head -1 > "$tmp/c"
    if cmp -s "$tmp/py" "$tmp/c"; then echo "same  $(basename "$pic") $*"; else echo "DIFF  $(basename "$pic") $*"; status=1; fi
}
for pic in "$here"/assets/*.png; do
    check "$pic" 240 160 0 0 1 1 1.0 0.7 14000           # an event, whole picture
    check "$pic" 272 204 0.1 0.05 0.9 0.65 1.3 0.5 12000  # a page, cropped, darker
    check "$pic" 272 204 0.2 0.1 0.7 0.6 0.6 1.6 6000     # soft blur, small budget
    check "$pic" 272 204 0.45 0.45 0.55 0.53 1.0 0.7 14000 # a crop smaller than the canvas
    check "$pic" 240 160 0.4 0.1 0.5 0.9 1.0 0.0 14000    # enlarged one way, reduced the other
done
exit $status
