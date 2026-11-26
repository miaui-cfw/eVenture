#!/usr/bin/env python3
"""
@file split_pdf.py
@brief Stage 1 of the converter: split a double-page scanned PDF into single pages. A
       calibration window (tkinter) shows the sheets with two lines on the fold: the end of
       the left page and the start of the right one; blank sheets are skipped. gui.py runs it.
"""
import argparse
import os
import sys
from pathlib import Path

# Run again with ./cyoa_env/bin/python when it is there
SCRIPT_DIR = Path(__file__).resolve().parent
VENV_PYTHON = SCRIPT_DIR / "cyoa_env" / "bin" / "python"
if VENV_PYTHON.exists() and Path(sys.executable).resolve() != VENV_PYTHON.resolve():
    os.execv(str(VENV_PYTHON), [str(VENV_PYTHON), str(Path(__file__).resolve()), *sys.argv[1:]])

import pypdfium2 as pdfium
from PIL import Image, ImageStat
import tool_i18n  # noqa: E402  (interface language: English, or Spanish)

_ES: dict[str, str] = {
    "Processing {name} ({n} sheets) at {dpi} DPI...": "Procesando {name} ({n} hojas) a {dpi} DPI...",
    "Cuts -> left page ends at: {left} | right page starts at: {right}": "Cortes aplicados -> Fin Pág. Izquierda: {left} | Inicio Pág. Derecha: {right}",
    "No valid page was made.": "No se generó ninguna página válida.",
    "OK: saved '{out}' with {n} single pages ({blank} blank ones skipped).": "OK: Guardado '{out}' con {n} páginas sueltas ({blank} en blanco omitidas).",
    "Cut Calibrator — {name}": "Calibrador de Corte — {name}",
    "◀ Previous": "◀ Anterior",
    "Next ▶": "Siguiente ▶",
    "Center 50/50": "Centrar 50/50",
    "Drag the vertical lines over the central fold:\n• BLUE line: right edge of the left page (don't cut the last letters).\n• GREEN line: left edge of the right page (don't cut the first letters).": "Arrastra las líneas verticales sobre el pliegue central:\n• Línea AZUL: límite derecho de la Página Izquierda (que no corte letras finales).\n• Línea VERDE: límite izquierdo de la Página Derecha (que no corte letras iniciales).",
    "Cancel": "Cancelar",
    "Apply the Cut and Split the PDF": "Aplicar Corte y Dividir PDF",
    "Left page ends at: {left}%  |  Right page starts at: {right}%": "Fin Pág. Izquierda: {left}%  |  Inicio Pág. Derecha: {right}%",
    "Split cancelled by the user.": "División cancelada por el usuario.",
    "Splits a double-page scanned PDF into single pages, with a visual calibrator.": "Divide un PDF escaneado a doble página en páginas sueltas con calibrador visual.",
    "Original scanned PDF": "PDF original escaneado",
    "Output PDF with single pages": "PDF de salida con páginas sueltas",
    "Resolution in DPI (default: 200)": "Resolución DPI (por defecto: 200)",
    "Where the left page ends (0.0-1.0)": "Proporción fin página izquierda (0.0-1.0)",
    "Where the right page starts (0.0-1.0)": "Proporción inicio página derecha (0.0-1.0)",
    "Keep blank sheets": "Conservar hojas en blanco",
    "Run straight away, without the calibration window": "Ejecutar directamente sin abrir ventana visual",
}
tr = tool_i18n.translator(_ES)

BG_MAIN = "#222222"
BG_CARD = "#2B2B2B"
BG_INPUT = "#1A1A1A"
FG_TEXT = "#E2DFD7"
FG_MUTED = "#9A968E"
ACCENT = "#4A7C59"


def is_blank_page(img: Image.Image, std_threshold: float = 8.0) -> bool:
    """@brief Is a scanned half a blank (endpaper) sheet: almost no contrast inside its margins."""
    gray = img.convert("L")
    w, h = gray.size
    inner = gray.crop((int(w * 0.12), int(h * 0.10), int(w * 0.88), int(h * 0.90)))
    return ImageStat.Stat(inner).stddev[0] < std_threshold


def process_split_pdf(
    input_pdf: Path,
    output_pdf: Path,
    left_end_ratio: float = 0.515,
    right_start_ratio: float = 0.495,
    dpi: int = 200,
    skip_blanks: bool = True,
) -> int:
    doc = pdfium.PdfDocument(str(input_pdf))
    scale = dpi / 72.0
    single_pages: list[Image.Image] = []
    skipped = 0

    print(tr("Processing {name} ({n} sheets) at {dpi} DPI...", name=input_pdf.name, n=len(doc), dpi=dpi))
    print(tr("Cuts -> left page ends at: {left} | right page starts at: {right}", left=f"{left_end_ratio:.3f}",
             right=f"{right_start_ratio:.3f}"))

    for idx in range(len(doc)):
        img = doc[idx].render(scale=scale).to_pil().convert("RGB")
        w, h = img.size

        if w > h * 0.92:
            x_left_end = max(1, min(w, int(w * left_end_ratio)))
            x_right_start = max(0, min(w - 1, int(w * right_start_ratio)))

            left = img.crop((0, 0, x_left_end, h))
            right = img.crop((x_right_start, 0, w, h))

            for half in (left, right):
                if skip_blanks and is_blank_page(half):
                    skipped += 1
                else:
                    single_pages.append(half)
        else:
            if skip_blanks and is_blank_page(img):
                skipped += 1
            else:
                single_pages.append(img)

    if not single_pages:
        raise RuntimeError(tr("No valid page was made."))

    output_pdf.parent.mkdir(parents=True, exist_ok=True)
    single_pages[0].save(
        str(output_pdf),
        format="PDF",
        resolution=float(dpi),
        save_all=True,
        append_images=single_pages[1:],
    )
    print(tr("OK: saved '{out}' with {n} single pages ({blank} blank ones skipped).", out=output_pdf, n=len(single_pages),
             blank=skipped))
    return len(single_pages)


class VisualSplitCalibrator:
    """@brief Window to set the two cut lines on the PDF's sheets by eye (tkinter)."""

    def __init__(
        self,
        input_pdf: Path,
        output_pdf: Path,
        dpi: int = 200,
        skip_blanks: bool = True,
        left_end_ratio: float = 0.515,
        right_start_ratio: float = 0.495,
    ):
        import tkinter as tk
        from tkinter import messagebox
        from PIL import ImageTk

        self.tk = tk
        self.messagebox = messagebox
        self.ImageTk = ImageTk

        self.input_pdf = input_pdf
        self.output_pdf = output_pdf
        self.dpi = dpi
        self.skip_blanks = skip_blanks
        self.doc = pdfium.PdfDocument(str(input_pdf))
        self.total_sheets = len(self.doc)

        # Buscar una hoja doble cerca de la mitad del PDF
        self.current_idx = self.total_sheets // 2
        self.left_end_ratio = left_end_ratio
        self.right_start_ratio = right_start_ratio
        self.dragging: str | None = None
        self.confirmed = False

        self.root = tk.Tk()
        self.root.title(tr("Cut Calibrator — {name}", name=input_pdf.name))
        self.root.configure(bg=BG_MAIN)

        self.disp_w = 860
        self.disp_h = 620
        self.photo_ref = None

        self._build_ui()
        self._load_preview_sheet(self.current_idx)

    def _build_ui(self):
        tk = self.tk

        # Top bar: sheet navigation
        top = tk.Frame(self.root, bg=BG_CARD)
        top.pack(fill="x", padx=10, pady=(10, 6))

        tk.Button(top, text=tr("◀ Previous"), command=lambda: self._step_sheet(-1), bg=BG_MAIN, fg=FG_TEXT, relief="flat", padx=8).pack(side="left", padx=6, pady=6)
        self.sheet_lbl = tk.Label(top, text="", bg=BG_CARD, fg=FG_TEXT, font=("DejaVu Sans", 10, "bold"))
        self.sheet_lbl.pack(side="left", padx=8)
        tk.Button(top, text=tr("Next ▶"), command=lambda: self._step_sheet(1), bg=BG_MAIN, fg=FG_TEXT, relief="flat", padx=8).pack(side="left", padx=6, pady=6)

        tk.Button(top, text=tr("Center 50/50"), command=self._reset_center, bg=BG_MAIN, fg=FG_MUTED, relief="flat", padx=8).pack(side="right", padx=8)

        # Instrucciones
        info = tk.Label(
            self.root,
            text=(
                tr("Drag the vertical lines over the central fold:\n"
                   "• BLUE line: right edge of the left page (don't cut the last letters).\n"
                   "• GREEN line: left edge of the right page (don't cut the first letters).")
            ),
            bg=BG_MAIN,
            fg=FG_TEXT,
            justify="left",
            font=("DejaVu Sans", 9),
        )
        info.pack(fill="x", padx=12, pady=(0, 6))

        # Canvas interactivo
        self.canvas = tk.Canvas(self.root, bg="#111111", highlightthickness=1, highlightbackground="#444444", cursor="sb_h_double_arrow")
        self.canvas.pack(padx=12, pady=4)
        self.canvas.bind("<ButtonPress-1>", self._on_press)
        self.canvas.bind("<B1-Motion>", self._on_drag)
        self.canvas.bind("<ButtonRelease-1>", self._on_release)

        # Bottom bar: status and the confirm button
        bottom = tk.Frame(self.root, bg=BG_MAIN)
        bottom.pack(fill="x", padx=12, pady=(6, 12))

        self.coords_lbl = tk.Label(bottom, text="", bg=BG_MAIN, fg=FG_MUTED, font=("DejaVu Sans Mono", 9))
        self.coords_lbl.pack(side="left")

        tk.Button(
            bottom,
            text=tr("Cancel"),
            command=self.root.destroy,
            bg="#8C3B3B",
            fg="white",
            relief="flat",
            padx=12,
            pady=6,
        ).pack(side="right", padx=(8, 0))

        tk.Button(
            bottom,
            text=tr("Apply the Cut and Split the PDF"),
            command=self._confirm_and_run,
            bg=ACCENT,
            fg="white",
            font=("DejaVu Sans", 10, "bold"),
            relief="flat",
            padx=16,
            pady=6,
        ).pack(side="right")

    def _step_sheet(self, delta: int):
        new_idx = max(0, min(self.total_sheets - 1, self.current_idx + delta))
        if new_idx != self.current_idx:
            self.current_idx = new_idx
            self._load_preview_sheet(self.current_idx)

    def _reset_center(self):
        self.left_end_ratio = 0.500
        self.right_start_ratio = 0.500
        self._redraw_guides()

    def _load_preview_sheet(self, idx: int):
        pil_img = self.doc[idx].render(scale=1.5).to_pil().convert("RGB")
        orig_w, orig_h = pil_img.size

        max_w, max_h = 880, 620
        ratio = min(max_w / orig_w, max_h / orig_h)
        self.disp_w = int(orig_w * ratio)
        self.disp_h = int(orig_h * ratio)

        resized = pil_img.resize((self.disp_w, self.disp_h), Image.Resampling.LANCZOS)
        self.photo_ref = self.ImageTk.PhotoImage(resized)

        self.canvas.config(width=self.disp_w, height=self.disp_h)
        self.sheet_lbl.config(text=f"Hoja {idx + 1} de {self.total_sheets} ({orig_w}×{orig_h} px)")
        self._redraw_guides()

    def _redraw_guides(self):
        self.canvas.delete("all")
        self.canvas.create_image(0, 0, anchor="nw", image=self.photo_ref)

        x_left = int(self.disp_w * self.left_end_ratio)
        x_right = int(self.disp_w * self.right_start_ratio)

        # Soft shading of each resulting page (a Tk stipple stands in for transparency)
        self.canvas.create_rectangle(0, 0, x_left, self.disp_h, fill="#3B82F6", stipple="gray12", outline="")
        self.canvas.create_rectangle(x_right, 0, self.disp_w, self.disp_h, fill="#22C55E", stipple="gray12", outline="")

        # The main cut lines
        self.canvas.create_line(x_left, 0, x_left, self.disp_h, fill="#60A5FA", width=2)
        self.canvas.create_line(x_right, 0, x_right, self.disp_h, fill="#4ADE80", width=2, dash=(6, 4))

        # Handles at the top and bottom, easy to drag
        self.canvas.create_rectangle(x_left - 14, 6, x_left + 14, 26, fill="#2563EB", outline="white")
        self.canvas.create_text(x_left, 16, text="IZQ", fill="white", font=("DejaVu Sans", 8, "bold"))

        self.canvas.create_rectangle(x_right - 14, self.disp_h - 26, x_right + 14, self.disp_h - 6, fill="#16A34A", outline="white")
        self.canvas.create_text(x_right, self.disp_h - 16, text="DER", fill="white", font=("DejaVu Sans", 8, "bold"))

        self.coords_lbl.config(
            text=tr("Left page ends at: {left}%  |  Right page starts at: {right}%", left=f"{self.left_end_ratio * 100:.1f}",
                    right=f"{self.right_start_ratio * 100:.1f}")
        )

    def _on_press(self, event):
        x_left = int(self.disp_w * self.left_end_ratio)
        x_right = int(self.disp_w * self.right_start_ratio)
        dist_left = abs(event.x - x_left)
        dist_right = abs(event.x - x_right)

        if dist_left <= 24 or dist_right <= 24:
            self.dragging = "left" if dist_left <= dist_right else "right"

    def _on_drag(self, event):
        if not self.dragging:
            return
        clamped_x = max(20, min(self.disp_w - 20, event.x))
        ratio = clamped_x / self.disp_w
        if self.dragging == "left":
            self.left_end_ratio = ratio
        else:
            self.right_start_ratio = ratio
        self._redraw_guides()

    def _on_release(self, _event):
        self.dragging = None

    def _confirm_and_run(self):
        self.confirmed = True
        self.root.destroy()

    def run(self) -> bool:
        self.root.mainloop()
        if not self.confirmed:
            print(tr("Split cancelled by the user."))
            return False
        process_split_pdf(
            input_pdf=self.input_pdf,
            output_pdf=self.output_pdf,
            left_end_ratio=self.left_end_ratio,
            right_start_ratio=self.right_start_ratio,
            dpi=self.dpi,
            skip_blanks=self.skip_blanks,
        )
        return True


def main():
    parser = argparse.ArgumentParser(
        description=tr("Splits a double-page scanned PDF into single pages, with a visual calibrator.")
    )
    parser.add_argument("-i", "--input", required=True, type=Path, help=tr("Original scanned PDF"))
    parser.add_argument("-o", "--output", required=True, type=Path, help=tr("Output PDF with single pages"))
    parser.add_argument("--dpi", type=int, default=200, help=tr("Resolution in DPI (default: 200)"))
    parser.add_argument("--left-end", type=float, default=0.515, help=tr("Where the left page ends (0.0-1.0)"))
    parser.add_argument("--right-start", type=float, default=0.495, help=tr("Where the right page starts (0.0-1.0)"))
    parser.add_argument("--keep-blanks", action="store_true", help=tr("Keep blank sheets"))
    parser.add_argument("--no-gui", action="store_true", help=tr("Run straight away, without the calibration window"))

    args = parser.parse_args()
    skip_blanks = not args.keep_blanks

    if args.no_gui:
        process_split_pdf(
            input_pdf=args.input,
            output_pdf=args.output,
            left_end_ratio=args.left_end,
            right_start_ratio=args.right_start,
            dpi=args.dpi,
            skip_blanks=skip_blanks,
        )
    else:
        calibrator = VisualSplitCalibrator(
            input_pdf=args.input,
            output_pdf=args.output,
            dpi=args.dpi,
            skip_blanks=skip_blanks,
            left_end_ratio=args.left_end,
            right_start_ratio=args.right_start,
        )
        ok = calibrator.run()
        sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
