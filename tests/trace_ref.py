#!/usr/bin/env python3
"""
@file trace_ref.py
@brief art_convert.py (OpenCV) on a picture with Art Studio's settings, as its worker does: the
       reference tests/trace_cmp.sh compares studio/tracer.c with. Run with cyoa_env's Python.
Usage: trace_ref.py PICTURE W H X0 Y0 X1 Y1 GAMMA BLUR BUDGET [GRAY.pgm]
"""
import sys
from pathlib import Path

import cv2
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import art_convert as ac  # noqa: E402


def main() -> None:
    """@brief Print the command string (no match score: that needs libmiaview)."""
    a = sys.argv[1:]
    ac.CANVAS_W, ac.CANVAS_H = int(a[1]), int(a[2])
    gray = cv2.imread(a[0], cv2.IMREAD_GRAYSCALE)
    if len(a) > 10:  # also write the grey levels as a PGM: the C tracer's input for the same comparison
        cv2.imwrite(a[10], gray)
    tone = ac.tone_map(ac.crop_43(gray, *map(float, a[3:7])), float(a[8])) ** float(a[7])
    layers = [(ac.clean((tone < th).astype(np.uint8), 6), pat) for th, pat in ac.LAYERS]
    eps = 0.6
    while True:
        cmd = ac.encode(layers, eps, eps * eps * 2)
        if len(cmd) <= int(a[9]) or eps > 6:
            break
        eps *= 1.15
    print(cmd)


if __name__ == "__main__":
    main()
