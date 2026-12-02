#!/usr/bin/env python3
"""
@file art_convert.py
@brief Turn a book illustration into an eVenture vector picture ("art", NekoReader vecart.h).

A 4:3 crop of the scan (chosen by hand) is reduced to the 272x204 canvas, flattened into
four tones (paper, 25 % dots, 50 % checker, ink) and traced along exact pixel edges into
three even-odd polygons, simplified until the command string fits a byte budget. The
result is drawn with NekoReader's own vecart_draw (libmiaview) to report how close it is.

Example:
  art_convert.py "books_raw/es/Retorno a Brookmere.cyoa" --node 13 \\
      --pdf "books_raw/es/04 - Retorno a Brookmere_sueltas.pdf" --offset 5 \\
      --crop 0.18,0.24,0.90 --out "books_raw/es/Retorno a Brookmere (vector).json"
"""
from __future__ import annotations

import argparse
import ctypes
import json
import subprocess
import zipfile
from pathlib import Path

import cv2
import numpy as np
import pypdfium2 as pdfium
import tool_i18n  # noqa: E402  (interface language: English, or Spanish)

_ES: dict[str, str] = {
    "Book illustration -> eVenture vector picture (art)": "Ilustración -> imagen vectorial eVenture (art)",
    "Book .cyoa / .json (to read the node)": "Libro .cyoa / .json (para leer el nodo)",
    "Node (page) of the illustration": "Nodo (página) de la ilustración",
    "Single-page PDF": "PDF de páginas sueltas",
    "PDF page = node + offset": "Página PDF = nodo + offset",
    "Or a picture instead of the PDF": "O una imagen en lugar del PDF",
    "x0,y0,x1[,y1] (0..1): 4:3 crop (the height follows); with y1, squeezed into the canvas": "x0,y0,x1[,y1] (0..1): recorte 4:3 (la altura se deduce); con y1, deformado al lienzo",
    "Smoothing of the shading (canvas px)": "Suavizado del rayado (px del lienzo)",
    "Largest drawing size in bytes": "Tamaño máximo del dibujo en bytes",
    "Smaller specks are removed (px)": "Manchas menores se eliminan (px)",
    "Plain-JSON book to save the drawing into (created if missing)": "Libro JSON plano donde guardar el dibujo (se crea si no existe)",
    "Comparison PNG": "PNG comparativo",
}
tr = tool_i18n.translator(_ES)

SCRIPT_DIR = Path(__file__).resolve().parent
NEKOREADER_DIR = SCRIPT_DIR.parent / "NekoReader"
CANVAS_W, CANVAS_H = 272, 204   # vecart.h VECART_W / VECART_H
# (tone threshold on 0 = black .. 1 = paper, pattern) from the lightest layer up; ink last
LAYERS = ((0.72, 2), (0.50, 1), (0.28, 0))


def load_book(path: Path) -> dict:
    """
    @brief Read a book (.cyoa ZIP or plain JSON).
    @param path Book file.
    @return The book.
    """
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as zf:
            return json.loads(zf.read("book.json").decode("utf-8"))
    return json.loads(path.read_text(encoding="utf-8"))


def source_gray(args: argparse.Namespace) -> np.ndarray:
    """
    @brief The illustration as grey levels 0..255: the scan's PDF page, or an image file.
    @param args Command line.
    @return 2-D uint8 array.
    """
    if args.image:
        return cv2.imread(str(args.image), cv2.IMREAD_GRAYSCALE)
    doc = pdfium.PdfDocument(str(args.pdf))
    page = doc[int(args.node) + args.offset]
    return np.array(page.render(scale=3.0).to_pil().convert("L"))


def crop_43(gray: np.ndarray, x0: float, y0: float, x1: float, y1: float | None = None) -> np.ndarray:
    """
    @brief A crop in the canvas' proportions (4:3 by default): left, top and right edges
           given (0..1 of the page), height follows. With a bottom edge too, the crop takes
           any proportions and is squeezed / stretched into the canvas (a flattening effect).
    @return The cropped grey image.
    """
    h, w = gray.shape
    px0, px1, py0 = int(x0 * w), int(x1 * w), int(y0 * h)
    py1 = min(h, int(y1 * h)) if y1 is not None else min(h, py0 + (px1 - px0) * CANVAS_H // CANVAS_W)
    return gray[py0:py1, px0:px1]


def tone_map(crop: np.ndarray, blur: float) -> np.ndarray:
    """
    @brief Reduce to the canvas and normalise to 0 (ink) .. 1 (paper); the blur melts
           the engraving's hatching into masses.
    """
    small = cv2.resize(crop, (CANVAS_W, CANVAS_H), interpolation=cv2.INTER_AREA).astype(np.float32)
    if blur > 0:
        small = cv2.GaussianBlur(small, (0, 0), blur)
    lo, hi = np.percentile(small, 2), np.percentile(small, 98)
    return np.clip((small - lo) / max(1.0, hi - lo), 0, 1)


def clean(mask: np.ndarray, min_area: int) -> np.ndarray:
    """@brief Drop specks and fill pinholes smaller than min_area pixels."""
    out = mask.copy()
    for target in (1, 0):  # specks of the layer, then holes in it
        n, labels, stats, _ = cv2.connectedComponentsWithStats((out == target).astype(np.uint8), connectivity=4)
        for i in range(1, n):
            if stats[i, cv2.CC_STAT_AREA] < min_area:
                out[labels == i] = 1 - target
    return out


def trace_rings(mask: np.ndarray) -> list[np.ndarray]:
    """
    @brief Closed loops along the pixel edges of a mask (corner coordinates), so an
           even-odd fill of all of them paints exactly the mask's pixels.
    @return Rings as (N, 2) int arrays.
    """
    m = np.pad(mask.astype(bool), 1)
    inside = m[1:-1, 1:-1]
    ys, xs = np.nonzero(inside & ~m[:-2, 1:-1])          # top edges: left to right
    edges = [((x, y), (x + 1, y)) for y, x in zip(ys, xs)]
    ys, xs = np.nonzero(inside & ~m[1:-1, 2:])            # right edges: downwards
    edges += [((x + 1, y), (x + 1, y + 1)) for y, x in zip(ys, xs)]
    ys, xs = np.nonzero(inside & ~m[2:, 1:-1])            # bottom edges: right to left
    edges += [((x + 1, y + 1), (x, y + 1)) for y, x in zip(ys, xs)]
    ys, xs = np.nonzero(inside & ~m[1:-1, :-2])           # left edges: upwards
    edges += [((x, y + 1), (x, y)) for y, x in zip(ys, xs)]
    out_of: dict[tuple, list[tuple]] = {}
    for a, b in edges:
        out_of.setdefault(a, []).append(b)
    rings = []
    while out_of:
        start = next(iter(out_of))
        ring, cur = [start], start
        while True:
            nxt = out_of[cur].pop()
            if not out_of[cur]:
                del out_of[cur]
            if nxt == start:
                break
            ring.append(nxt)
            cur = nxt
            if cur not in out_of:  # cannot happen for a closed boundary; stay safe
                break
        rings.append(np.array([[int(x), int(y)] for x, y in ring], dtype=np.int32))
    return rings


def encode(mask_layers: list[tuple[np.ndarray, int]], eps: float, min_ring: float) -> str:
    """
    @brief Commands for the layers: one even-odd polygon each, lightest first, ink last.
    @param eps Douglas-Peucker tolerance in canvas pixels.
    @param min_ring Rings with a smaller area are dropped.
    """
    parts = ["C1"]
    for mask, pattern in mask_layers:
        rings = []
        for r in trace_rings(mask):
            simple = cv2.approxPolyDP(r.reshape(-1, 1, 2), eps, True).reshape(-1, 2)
            if len(simple) >= 3 and abs(cv2.contourArea(simple)) >= min_ring:
                rings.append(",".join(f"{x},{y}" for x, y in simple))
        if rings:
            parts.append(f"T{pattern} P" + "/".join(rings))
    return " ".join(parts)


def vecart(lib: ctypes.CDLL, cmd: str) -> np.ndarray:
    """@brief Draw a command string with NekoReader's vecart_draw. @return Colour indices."""
    out = (ctypes.c_uint8 * (CANVAS_W * CANVAS_H))()
    lib.vecart_draw(cmd.encode(), CANVAS_W, CANVAS_H, out)
    return np.frombuffer(out, dtype=np.uint8).reshape(CANVAS_H, CANVAS_W).copy()


def target_indices(lib: ctypes.CDLL, layers: list[tuple[np.ndarray, int]]) -> np.ndarray:
    """@brief What an exact trace would draw (no simplification): the reference for the score."""
    return vecart(lib, encode(layers, 0.0, 0.0))


def preview(crop: np.ndarray, target: np.ndarray, drawn: np.ndarray, path: Path) -> None:
    """
    @brief Side by side: the crop, the exact four-tone target, the vector picture, at 2x in Sepia's
           colours: as the reader shows it (dark ink on paper; dark themes show the same, inverted).
    """
    pal = np.array([[0xD8, 0xEC, 0xF4], [0x2A, 0x2F, 0x3B], [0x3C, 0x5E, 0x8B], [0x81, 0x8E, 0x98]], np.uint8)  # BGR
    a = cv2.cvtColor(cv2.resize(crop, (CANVAS_W * 2, CANVAS_H * 2), interpolation=cv2.INTER_AREA), cv2.COLOR_GRAY2BGR)
    b = cv2.resize(pal[target], (CANVAS_W * 2, CANVAS_H * 2), interpolation=cv2.INTER_NEAREST)
    c = cv2.resize(pal[drawn], (CANVAS_W * 2, CANVAS_H * 2), interpolation=cv2.INTER_NEAREST)
    gap = np.full((CANVAS_H * 2, 8, 3), 255, np.uint8)
    cv2.imwrite(str(path), np.hstack([a, gap, b, gap, c]))


def main() -> None:
    """@brief Entry point."""
    ap = argparse.ArgumentParser(description=tr("Book illustration -> eVenture vector picture (art)"))
    ap.add_argument("book", type=Path, help=tr("Book .cyoa / .json (to read the node)"))
    ap.add_argument("--node", required=True, help=tr("Node (page) of the illustration"))
    ap.add_argument("--pdf", type=Path, help=tr("Single-page PDF"))
    ap.add_argument("--offset", type=int, default=5, help=tr("PDF page = node + offset"))
    ap.add_argument("--image", type=Path, help=tr("Or a picture instead of the PDF"))
    ap.add_argument("--crop", required=True,
                    help=tr("x0,y0,x1[,y1] (0..1): 4:3 crop (the height follows); with y1, squeezed into the canvas"))
    ap.add_argument("--blur", type=float, default=1.0, help=tr("Smoothing of the shading (canvas px)"))
    ap.add_argument("--budget", type=int, default=4000, help=tr("Largest drawing size in bytes"))
    ap.add_argument("--min-area", type=int, default=6, help=tr("Smaller specks are removed (px)"))
    ap.add_argument("--out", type=Path, help=tr("Plain-JSON book to save the drawing into (created if missing)"))
    ap.add_argument("--preview", type=Path, help=tr("Comparison PNG"))
    args = ap.parse_args()

    subprocess.run(["make", "-s", "-C", str(NEKOREADER_DIR), "build/libmiaview.so"], check=True)
    lib = ctypes.CDLL(str(NEKOREADER_DIR / "build" / "libmiaview.so"))
    lib.vecart_draw.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.c_void_p]

    crop = crop_43(source_gray(args), *(float(v) for v in args.crop.split(",")))
    tone = tone_map(crop, args.blur)
    layers = [(clean((tone < th).astype(np.uint8), args.min_area), pat) for th, pat in LAYERS]
    target = target_indices(lib, layers)

    eps, cmd = 0.6, ""
    while True:  # coarser until it fits the budget
        cmd = encode(layers, eps, eps * eps * 2)
        if len(cmd) <= args.budget or eps > 6:
            break
        eps *= 1.15
    drawn = vecart(lib, cmd)
    match = float((drawn == target).mean())
    print(f"§{args.node}: {len(cmd)} bytes, tolerance {eps:.2f} px, {match:.1%} of pixels as the exact trace")

    if args.preview:
        preview(crop, target, drawn, args.preview)
    if args.out:
        book = json.loads(args.out.read_text(encoding="utf-8")) if args.out.exists() else load_book(args.book)
        # a tonal picture (dark ink on paper): NekoReader shows it as a positive on dark themes
        book["nodes"][str(args.node)]["art"] = {"w": CANVAS_W, "h": CANVAS_H, "invert": True, "cmd": cmd}
        args.out.write_text(json.dumps(book, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"  -> {args.out}")


if __name__ == "__main__":
    main()
