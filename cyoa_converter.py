#!/usr/bin/env python3
"""
@file gui.py
@brief eVenture converter: a scanned gamebook PDF -> single pages -> Marker OCR -> a .cyoa
       book for NekoReader (the same shape as the hand-repaired "Retorno a Brookmere":
       intro page, cleaned text, short choice labels, death / victory endings, picture
       pages with captions, plates placed with <img:N>, glossary).

PySide6 from the system (apt); every heavy step runs as a child process in ./cyoa_env
(split_pdf.py, marker_single, parse_book.py), so the window stays responsive, shows the
log and a progress bar, and Cancel really stops the step. The PDF and the Markdown are
shown side by side in the window (block {N} = PDF page N), to set the page numbers.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

from PySide6 import QtCore, QtGui, QtPdf, QtPdfWidgets, QtWidgets

SCRIPT_DIR = Path(__file__).resolve().parent
ENV_PYTHON = SCRIPT_DIR / "cyoa_env" / "bin" / "python"
PARSE_BOOK = SCRIPT_DIR / "parse_book.py"
BOOKS_DIR = SCRIPT_DIR / "books_raw"
OLLAMA_HOST = "http://localhost:11434"
STUDIO = "eventure-studio"  # eVenture Studio, the creator (C)
BLOCK = re.compile(r"^\{(\d+)\}-+\s*$", re.MULTILINE)

sys.path.insert(0, str(SCRIPT_DIR))
import tool_i18n  # noqa: E402  (interface language, shared by every eVenture tool)

# Interface strings: written in English, Spanish from this table (tool_i18n.language()).
_ES: dict[str, str] = {
    "eVenture · review pages": "eVenture · revisar páginas",
    "◀ Previous": "◀ Anterior",
    "Next ▶": "Siguiente ▶",
    "Block / PDF page:": "Bloque / página PDF:",
    "(no block in the .md)": "(sin bloque en el .md)",
    "(no .md)": "(sin .md)",
    "→ book page {book}": "→ página {book} del libro",
    "→ before the story": "→ antes de la historia",
    "eVenture — Gamebook converter": "eVenture — Conversor de librojuegos",
    "%v / %m pages": "%v / %m páginas",
    "Cancel": "Cancelar",
    "Tools": "Herramientas",
    "Review pages (PDF + .md)": "Revisar páginas (PDF + .md)",
    "Tree / Endings": "Árbol / Finales",
    "Open in the creator": "Abrir en el creador",
    "eVenture Studio isn't installed: build it (cmake -B build && cmake --build build) "
    "or download it from the project's Releases, or use its web page.":
        "eVenture Studio no está instalado: compílalo (cmake -B build && cmake --build build), "
        "descárgalo de las Releases del proyecto o usa su página web.",
    "Load settings…": "Cargar ajustes…",
    "Save settings…": "Guardar ajustes…",
    "Interface:": "Interfaz:",
    "Language of the eVenture tools (not of the book)": "Idioma de las herramientas eVenture (no del libro)",
    "Conversion environment: {env}": "Entorno de conversión: {env}",
    "cyoa_env is missing: the conversion can't run": "Falta cyoa_env: la conversión no podrá ejecutarse",
    "Files": "Archivos",
    "Scanned PDF:": "PDF escaneado:",
    "The original scan (double pages)": "El escaneo original (hojas dobles)",
    "Single-page PDF:": "PDF de páginas sueltas:",
    "Output of stage 1, input of Marker and of the illustrations": "Salida de la etapa 1, entrada de Marker y de las ilustraciones",
    "Marker's output: {N} blocks, one per page": "Salida de Marker: bloques {N} por página",
    "Book (.cyoa):": "Libro (.cyoa):",
    "The book that is generated (JSON). Its illustrations go to <name>_img/": "El libro que se genera (JSON). Sus ilustraciones van a <nombre>_img/",
    "Stage 1 · Split the scan into single pages": "Etapa 1 · Dividir el escaneo en páginas sueltas",
    " dpi": " ppp",
    "200 dpi: fast and enough for the OCR and the illustrations": "200 ppp: rápido y suficiente para el OCR y las ilustraciones",
    "Skip blank pages": "Omitir caras en blanco",
    "1. Split PDF": "1. Dividir PDF",
    "Resolution:": "Resolución:",
    "Stage 2 · Text with Marker (GPU)": "Etapa 2 · Texto con Marker (GPU)",
    "Then \"Review pages\" shows each {N} block next to its PDF page.": "Después, «Revisar páginas» muestra cada bloque {N} junto a su página del PDF.",
    "Use the PDF's text": "Usar el texto del PDF",
    "If the PDF already has a good text layer (OCR at the source), builds the .md from it in seconds, without Marker.\nIf the layer is no good, it says so and Marker is needed.": "Si el PDF ya trae una buena capa de texto (OCR de origen), crea el .md con ella en segundos, sin Marker.\nSi la capa no sirve, lo dice y hay que usar Marker.",
    "2. Run Marker": "2. Ejecutar Marker",
    "Stage 3 · Book (.cyoa) with Qwen": "Etapa 3 · Libro (.cyoa) con Qwen",
    "automatic": "automático",
    "\n\"automatic\" = detected by itself (the \"Graph test\" shows what was detected)": "\n«automático» = se detecta solo (el «Test del grafo» muestra lo detectado)",
    "{N} block where the introduction starts (¡ATENCIÓN!); it runs up to \"Start\" - 1": "Bloque {N} donde empieza la introducción (¡ATENCIÓN!); llega hasta «Inicio» - 1",
    "{N} block where the story starts": "Bloque {N} donde empieza la historia",
    "Page number printed on that block.\nSet by hand, every page follows on from it; automatic reads the number of each page from the scan": "Número de página impreso en ese bloque.\nSi lo pones a mano, todas las páginas siguen a partir de él; en automático se lee el número de cada página del escaneo",
    "Last block of the story (it stops by itself at the creatures index)": "Último bloque de la historia (se detiene solo en el índice de seres)",
    "The book's language: the instructions to Qwen, the jumps (\"pasa a la página\" / \"turn to page\"), the endings (\"FIN\" / \"THE END\") and \"Continuar...\" / \"Continue...\"": "Idioma del libro: las instrucciones a Qwen, los saltos («pasa a la página» / «turn to page»), los finales («FIN» / «THE END») y «Continuar...» / «Continue...»",
    "Ollama model: cleans the OCR, names the choices, classifies the endings and suggests the illustration captions": "Modelo de Ollama: limpia el OCR, nombra las opciones, clasifica los finales y propone los pies de ilustración",
    "Pixels trimmed off the printed frame of each illustration": "Píxeles que se recortan del marco impreso de cada ilustración",
    "Title:": "Título:",
    "Author:": "Autor:",
    "Introduction {N}:": "Introducción {N}:",
    "Story start {N}:": "Inicio de la historia {N}:",
    "Book page on that block:": "Pág. del libro en ese bloque:",
    "Story end {N}:": "Fin de la historia {N}:",
    "Ollama model:": "Modelo de Ollama:",
    "Book language:": "Idioma del libro:",
    "Illustrations": "Ilustraciones",
    "Illustration captions": "Pies de ilustración",
    "Place plates (<img:N>)": "Colocar láminas (<img:N>)",
    "Start Ollama (Docker)": "Arrancar Ollama (Docker)",
    "Starts the \"ollama\" container if it is stopped and stops it at the end (frees VRAM)": "Arranca el contenedor «ollama» si está parado y lo detiene al acabar (libera VRAM)",
    "Frame trim:": "Recorte del marco:",
    "Graph test (no AI)": "Test del grafo (sin IA)",
    "Checks pages, jumps and endings in seconds, without Qwen and without writing anything": "Comprueba páginas, saltos y finales en segundos, sin Qwen y sin escribir nada",
    "Repair jumps (no AI)": "Reparar saltos (sin IA)",
    "On the .cyoa already generated: lost jumps, plates with <img:N>, loose captions.\nKeeps a .bak copy first.": "Sobre el .cyoa ya generado: saltos perdidos, láminas con <img:N>, pies sueltos.\nGuarda antes una copia .bak.",
    "3. Generate book": "3. Generar libro",
    "Load settings": "Cargar ajustes",
    "Settings (*.json)": "Ajustes (*.json)",
    "Settings loaded from {f}": "Ajustes cargados de {f}",
    "Save settings": "Guardar ajustes",
    "Settings saved to {f}": "Ajustes guardados en {f}",
    "Scanned PDF": "PDF escaneado",
    "Single-page PDF": "PDF de páginas sueltas",
    "Marker's Markdown": "Markdown de Marker",
    "Book": "Libro",
    "eVenture book (*.cyoa)": "Libro eVenture (*.cyoa)",
    "eVenture book (*.cyoa *.json)": "Libro eVenture (*.cyoa *.json)",
    "Review pages": "Revisar páginas",
    "There is no single-page PDF or .md yet (stages 1 and 2).": "Aún no hay PDF de páginas sueltas ni .md (etapas 1 y 2).",
    "ERROR: could not run {prog}": "ERROR: no se pudo ejecutar {prog}",
    "(ended with code {code})": "(terminado con código {code})",
    "(stopped)": "(detenido)",
    "Stopping the \"ollama\" container to free the VRAM...": "Deteniendo el contenedor «ollama» para liberar la VRAM...",
    "Cancelling...": "Cancelando...",
    "PDF missing": "Falta el PDF",
    "Pick the scanned PDF first.": "Elige primero el PDF escaneado.",
    "=== Stage 1: cut calibrator (split_pdf.py) ===": "=== Etapa 1: calibrador de corte (split_pdf.py) ===",
    "Done: \"Review pages\" or stage 2.": "Listo: «Revisar páginas» o etapa 2.",
    "Split not finished.": "División sin terminar.",
    "The single-page PDF isn't there (stage 1).": "No está el PDF de páginas sueltas (etapa 1).",
    "=== Stage 2: Marker on {name} ===": "=== Etapa 2: Marker sobre {name} ===",
    "Stage 2 complete. Check the blocks and try the \"Graph test\" before generating.": "Etapa 2 completada. Revisa los bloques y prueba el «Test del grafo» antes de generar.",
    "Pick the single-page PDF.": "Elige el PDF de páginas sueltas.",
    "=== Stage 2: text of the PDF's layer ({name}) ===": "=== Etapa 2: texto de la capa del PDF ({name}) ===",
    ".md missing": "Falta el .md",
    "Marker's Markdown isn't there (stage 2).": "No está el Markdown de Marker (etapa 2).",
    "Book missing": "Falta el libro",
    "Give the .cyoa file.": "Indica el archivo .cyoa.",
    "No book": "No hay libro",
    "{name} doesn't exist: generate it first.": "No existe {name}: genéralo antes.",
    "Repair": "Reparar",
    "Repair {name}?\nThe current book is kept as {name}.bak.": "¿Reparar {name}?\nEl libro actual se guarda como {name}.bak.",
    "The book already exists": "El libro ya existe",
    "{name} already exists.\n\nReplace it? The current one is kept as {name}.bak and its illustrations as {stem}_img.bak (the vector drawings you made are in the current book).": "{name} ya existe.\n\n¿Sustituirlo? El actual se guarda como {name}.bak y sus ilustraciones como {stem}_img.bak (los dibujos vectoriales que hayas hecho están en el libro actual).",
    "=== Starting the \"ollama\" container ===": "=== Arrancando el contenedor «ollama» ===",
    "Ollama ready.": "Ollama listo.",
    "Ollama not answering after 30 s": "Ollama no responde tras 30 s",
    "=== Stage 3: Qwen + illustrations ===": "=== Etapa 3: Qwen + ilustraciones ===",
    "{name} ready: \"Open in the creator\" to check it and turn the illustrations into vectors": "{name} listo: «Abrir en el creador» para revisarlo y pasar las ilustraciones a vectorial",
    "Interface language": "Idioma de la interfaz",
    "The new language applies the next time the eVenture tools start.": "El nuevo idioma se aplica la próxima vez que arranquen las herramientas eVenture.",
}
tr = tool_i18n.translator(_ES)


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def md_blocks(md_text: str) -> dict[int, str]:
    """
    @brief Marker's paginated Markdown as {block number: text} ({N} = PDF page N, from 0).
    @param md_text The whole .md.
    @return The blocks.
    """
    marks = list(BLOCK.finditer(md_text))
    return {int(m.group(1)): md_text[m.end(): marks[i + 1].start() if i + 1 < len(marks) else len(md_text)].strip()
            for i, m in enumerate(marks)}


def guess_title_author(md_text: str) -> tuple[str, str]:
    """
    @brief Title and author from the cover block ({0}): its last "## " heading, and the
           short plain line under it ("## Retorno a Brookmere" / "Rose Estes").
    @param md_text The whole .md.
    @return (title, author), "" where not found.
    """
    cover = md_blocks(md_text).get(0, "")
    lines = [ln.strip() for ln in cover.splitlines() if ln.strip()]
    title, author = "", ""
    for i, ln in enumerate(lines):
        if ln.startswith("## ") and not ln.isupper():
            title = ln[3:].strip()
            nxt = lines[i + 1] if i + 1 < len(lines) else ""
            author = nxt if nxt and not nxt.startswith("#") and len(nxt.split()) <= 4 and not nxt.isupper() else ""
    return title, author


def suggest_title_from_filename(pdf_path: Path) -> str:
    """@brief '04 - Retorno a Brookmere_sueltas.pdf' -> 'Retorno a Brookmere'."""
    stem = re.sub(r"^\d+[\s._-]+", "", pdf_path.stem)
    stem = re.sub(r"[\s._-]+(sueltas|escaner|scan|ocr)$", "", stem, flags=re.IGNORECASE)
    words = re.sub(r"[_.-]+", " ", stem).strip().split()
    minor = {"de", "del", "la", "las", "el", "los", "y", "en", "a", "por", "para", "con", "sin"}
    return " ".join(w.capitalize() if i == 0 or w.lower() not in minor else w.lower() for i, w in enumerate(words))


def ollama_models() -> list[str]:
    """@brief Models the local Ollama has (empty when it isn't running)."""
    try:
        with urllib.request.urlopen(f"{OLLAMA_HOST}/api/tags", timeout=0.6) as resp:
            return sorted(m["name"] for m in json.load(resp).get("models", []))
    except (OSError, ValueError):
        return []


def default_config() -> dict:
    """@brief parse_book.DEFAULT_CONFIG (asked to parse_book itself, so both always agree)."""
    try:
        out = subprocess.run([str(ENV_PYTHON), str(PARSE_BOOK), "--dump-default-config", "-"],
                             capture_output=True, text=True, timeout=60)
        return json.loads(out.stdout)
    except (OSError, ValueError, subprocess.TimeoutExpired):
        return {"title": "Librojuego", "author": "Autor Desconocido", "intro_pdf_page": None,
                "first_story_pdf_page": None, "first_story_book_page": None, "last_story_pdf_page": None,
                "ollama": {"model": "qwen2.5:14b"},
                "illustrations": {"enabled": True, "pad_px": 26, "generate_captions": True, "place_plates": True}}


# ---------------------------------------------------------------------------
# page viewer
# ---------------------------------------------------------------------------


def file_dialog(parent: QtWidgets.QWidget, title: str, directory: str, filters: str, save: bool = False,
                suffix: str = "", confirm_overwrite: bool = True) -> str:
    """
    @brief Pick a file with Qt's own dialog, modal over the parent and always in front of it.
           The native one (GTK / xdg-desktop-portal) can't be made transient for a Qt window
           on this Wayland desktop, so it opened behind the main window.
    @param parent    Window it belongs to (raised and activated first).
    @param title     Dialog title.
    @param directory Folder, or a file path to start from (save: the name offered).
    @param filters   Name filters ("Books (*.cyoa *.json);;All (*)").
    @param save      Save dialog (any name) instead of opening an existing file.
    @param suffix    Added to a typed name without one when saving ("cyoa").
    @param confirm_overwrite Ask before replacing an existing file when saving.
    @return The chosen path, or "" when cancelled.
    """
    window = parent.window()
    window.raise_()
    window.activateWindow()
    dlg = QtWidgets.QFileDialog(window, title, directory, filters)
    dlg.setOption(QtWidgets.QFileDialog.Option.DontUseNativeDialog, True)
    dlg.setOption(QtWidgets.QFileDialog.Option.DontConfirmOverwrite, not confirm_overwrite)
    dlg.setWindowModality(QtCore.Qt.WindowModality.WindowModal)
    if save:
        dlg.setAcceptMode(QtWidgets.QFileDialog.AcceptMode.AcceptSave)
        dlg.setFileMode(QtWidgets.QFileDialog.FileMode.AnyFile)
        dlg.setDefaultSuffix(suffix)
    else:
        dlg.setFileMode(QtWidgets.QFileDialog.FileMode.ExistingFile)
    if dlg.exec() != QtWidgets.QDialog.DialogCode.Accepted or not dlg.selectedFiles():
        return ""
    return dlg.selectedFiles()[0]


def dark_palette() -> QtGui.QPalette:
    """@brief Fusion with the gtk3 dark colours (base #252a33, white text, light selection with black text)."""
    p = QtGui.QPalette()
    roles = QtGui.QPalette.ColorRole
    for role, col in ((roles.Window, "#2B2F38"), (roles.WindowText, "#FFFFFF"), (roles.Base, "#252A33"),
                      (roles.AlternateBase, "#2B3039"), (roles.Text, "#FFFFFF"), (roles.Button, "#353A45"),
                      (roles.ButtonText, "#FFFFFF"), (roles.Highlight, "#DBDEE5"), (roles.HighlightedText, "#000000"),
                      (roles.ToolTipBase, "#252A33"), (roles.ToolTipText, "#FFFFFF"), (roles.Link, "#88D498"),
                      (roles.PlaceholderText, "#9AA0AA"), (roles.BrightText, "#FFFFFF")):
        p.setColor(role, QtGui.QColor(col))
    p.setColor(QtGui.QPalette.ColorGroup.Disabled, roles.Text, QtGui.QColor("#7A808A"))
    p.setColor(QtGui.QPalette.ColorGroup.Disabled, roles.ButtonText, QtGui.QColor("#7A808A"))
    return p

class PageViewer(QtWidgets.QWidget):
    """
    @brief The single-page PDF and the Markdown side by side, on the same page: Marker's
           block {N} is PDF page N. Shows the book page it becomes with the current
           calibration, so "PDF Inicio {N}" and "Pág. libro" can be read off the screen.
    """

    def __init__(self, parent: QtWidgets.QWidget | None = None) -> None:
        """@brief An empty viewer (set_files() loads it)."""
        super().__init__(parent)
        self.setWindowFlag(QtCore.Qt.WindowType.Window)
        self.setWindowTitle(tr("eVenture · review pages"))
        self.resize(1300, 860)
        self.blocks: dict[int, str] = {}
        self.offset = 5
        self.doc = QtPdf.QPdfDocument(self)
        self.pdf = QtPdfWidgets.QPdfView()
        self.pdf.setDocument(self.doc)
        self.pdf.setPageMode(QtPdfWidgets.QPdfView.PageMode.SinglePage)
        self.pdf.setZoomMode(QtPdfWidgets.QPdfView.ZoomMode.FitInView)
        self.text = QtWidgets.QPlainTextEdit()
        self.text.setReadOnly(True)
        self.text.setFont(QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.SystemFont.FixedFont))
        self.spin = QtWidgets.QSpinBox()
        self.spin.setPrefix("{")
        self.spin.setSuffix("}")
        self.spin.valueChanged.connect(self._show)
        self.where = QtWidgets.QLabel()
        prev_btn, next_btn = QtWidgets.QPushButton(tr("◀ Previous")), QtWidgets.QPushButton(tr("Next ▶"))
        prev_btn.clicked.connect(lambda: self.spin.setValue(self.spin.value() - 1))
        next_btn.clicked.connect(lambda: self.spin.setValue(self.spin.value() + 1))
        bar = QtWidgets.QHBoxLayout()
        for w in (QtWidgets.QLabel(tr("Block / PDF page:")), self.spin, prev_btn, next_btn, self.where):
            bar.addWidget(w)
        bar.addStretch(1)
        split = QtWidgets.QSplitter()
        split.addWidget(self.pdf)
        split.addWidget(self.text)
        split.setSizes([600, 700])
        lay = QtWidgets.QVBoxLayout(self)
        lay.addLayout(bar)
        lay.addWidget(split, 1)
        QtGui.QShortcut(QtGui.QKeySequence("PgDown"), self, lambda: self.spin.setValue(self.spin.value() + 1))
        QtGui.QShortcut(QtGui.QKeySequence("PgUp"), self, lambda: self.spin.setValue(self.spin.value() - 1))

    def set_files(self, pdf: Path | None, md: Path | None, offset: int | None, block: int) -> None:
        """
        @brief Load the PDF and / or the Markdown and go to a block.
        @param pdf    Single-page PDF, or None.
        @param md     Marker Markdown, or None.
        @param offset PDF block of book page 0 (first story block - first story page), None if not set.
        @param block  Block to show.
        """
        self.offset = offset
        self.doc.close()
        if pdf and pdf.exists():
            self.doc.load(str(pdf))
        self.blocks = md_blocks(md.read_text(encoding="utf-8")) if md and md.exists() else {}
        top = max(self.doc.pageCount() - 1, max(self.blocks, default=0))
        self.spin.setRange(0, max(0, top))
        self.spin.setValue(min(block, top))
        self._show()

    def _show(self) -> None:
        """@brief The current block on both sides, and the book page it becomes."""
        n = self.spin.value()
        if self.doc.pageCount():
            self.pdf.pageNavigator().jump(min(n, self.doc.pageCount() - 1), QtCore.QPointF(), 0)
        self.text.setPlainText(self.blocks.get(n, tr("(no block in the .md)") if self.blocks else tr("(no .md)")))
        book = n - self.offset if self.offset is not None else None
        self.where.setText("" if book is None else tr("→ book page {book}", book=book) if book > 0
                           else tr("→ before the story"))


# ---------------------------------------------------------------------------
# main window
# ---------------------------------------------------------------------------

class ConverterWindow(QtWidgets.QMainWindow):
    """@brief The three stages, the book settings, and the log of the running step."""

    def __init__(self) -> None:
        """@brief Build the window with parse_book's defaults."""
        super().__init__()
        self.setWindowTitle(tr("eVenture — Gamebook converter"))
        self.resize(1000, 900)
        self.defaults = default_config()
        self.proc: QtCore.QProcess | None = None
        self.queue: list[tuple[str, list[str], dict[str, str] | None]] = []
        self.on_done: list = []
        self.stop_docker = False
        self.viewer: PageViewer | None = None
        self.tmp = Path(tempfile.mkdtemp(prefix="eventure_gui_"))

        central = QtWidgets.QWidget()
        lay = QtWidgets.QVBoxLayout(central)
        lay.addWidget(self._files_box())
        lay.addWidget(self._stage1_box())
        lay.addWidget(self._stage2_box())
        lay.addWidget(self._stage3_box())
        run_bar = QtWidgets.QHBoxLayout()
        self.progress = QtWidgets.QProgressBar()
        self.progress.setTextVisible(True)
        self.progress.setFormat(tr("%v / %m pages"))
        self.progress.hide()
        self.cancel_btn = QtWidgets.QPushButton(tr("Cancel"))
        self.cancel_btn.setEnabled(False)
        self.cancel_btn.clicked.connect(self._cancel)
        run_bar.addWidget(self.progress, 1)
        run_bar.addWidget(self.cancel_btn)
        lay.addLayout(run_bar)
        self.log_box = QtWidgets.QPlainTextEdit()
        self.log_box.setReadOnly(True)
        self.log_box.setMaximumBlockCount(20000)
        self.log_box.setFont(QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.SystemFont.FixedFont))
        lay.addWidget(self.log_box, 1)
        self.setCentralWidget(central)

        tools = self.addToolBar(tr("Tools"))
        tools.setMovable(False)
        for text, slot in ((tr("Review pages (PDF + .md)"), self._open_viewer), (tr("Tree / Endings"), self._stats),
                           (tr("Open in the creator"), self._open_creator), (tr("Load settings…"), self._load_config),
                           (tr("Save settings…"), self._save_config)):
            tools.addAction(text, slot)
        spacer = QtWidgets.QWidget()
        spacer.setSizePolicy(QtWidgets.QSizePolicy.Policy.Expanding, QtWidgets.QSizePolicy.Policy.Preferred)
        tools.addWidget(spacer)
        tools.addWidget(QtWidgets.QLabel(tr("Interface:") + " "))
        self.ui_lang = QtWidgets.QComboBox()
        for code, name in tool_i18n.LANGUAGES:
            self.ui_lang.addItem(name, code)
        self.ui_lang.setCurrentIndex(max(0, self.ui_lang.findData(tool_i18n.language())))
        self.ui_lang.setToolTip(tr("Language of the eVenture tools (not of the book)"))
        self.ui_lang.currentIndexChanged.connect(self._ui_language)
        tools.addWidget(self.ui_lang)
        self.statusBar().showMessage(tr("Conversion environment: {env}", env=ENV_PYTHON.parent.parent.name)
                                     if ENV_PYTHON.exists() else tr("cyoa_env is missing: the conversion can't run"))
        self._apply_config(self.defaults)

    # -- layout -----------------------------------------------------------------

    def _path_row(self, grid: QtWidgets.QGridLayout, row: int, label: str, browse, tip: str) -> QtWidgets.QLineEdit:
        """
        @brief A file row: label, path field, "…" button.
        @param grid   Layout to add to.
        @param row    Its row.
        @param label  Label text.
        @param browse Slot of the "…" button.
        @param tip    Tooltip of the field.
        @return The path field.
        """
        edit = QtWidgets.QLineEdit()
        edit.setToolTip(tip)
        btn = QtWidgets.QPushButton("…")
        btn.setFixedWidth(36)
        btn.clicked.connect(browse)
        grid.addWidget(QtWidgets.QLabel(label), row, 0)
        grid.addWidget(edit, row, 1)
        grid.addWidget(btn, row, 2)
        return edit

    def _files_box(self) -> QtWidgets.QGroupBox:
        """@brief The project files (each one derived from the one before when picked)."""
        box = QtWidgets.QGroupBox(tr("Files"))
        grid = QtWidgets.QGridLayout(box)
        self.raw_pdf = self._path_row(grid, 0, tr("Scanned PDF:"), self._browse_raw_pdf,
                                      tr("The original scan (double pages)"))
        self.single_pdf = self._path_row(grid, 1, tr("Single-page PDF:"), self._browse_single_pdf,
                                         tr("Output of stage 1, input of Marker and of the illustrations"))
        self.md = self._path_row(grid, 2, tr("Markdown (.md):"), self._browse_md,
                                 tr("Marker's output: {N} blocks, one per page"))
        self.out = self._path_row(grid, 3, tr("Book (.cyoa):"), self._browse_out,
                                  tr("The book that is generated (JSON). Its illustrations go to <name>_img/"))
        return box

    def _stage1_box(self) -> QtWidgets.QGroupBox:
        """@brief Stage 1: split the double-page scan (split_pdf.py opens its own calibration window)."""
        box = QtWidgets.QGroupBox(tr("Stage 1 · Split the scan into single pages"))
        row = QtWidgets.QHBoxLayout(box)
        self.dpi = QtWidgets.QSpinBox()
        self.dpi.setRange(100, 600)
        self.dpi.setValue(200)
        self.dpi.setSuffix(tr(" dpi"))
        self.dpi.setToolTip(tr("200 dpi: fast and enough for the OCR and the illustrations"))
        self.skip_blanks = QtWidgets.QCheckBox(tr("Skip blank pages"))
        self.skip_blanks.setChecked(True)
        self.step1_btn = QtWidgets.QPushButton(tr("1. Split PDF"))
        self.step1_btn.clicked.connect(self._step1)
        for w in (QtWidgets.QLabel(tr("Resolution:")), self.dpi, self.skip_blanks):
            row.addWidget(w)
        row.addStretch(1)
        row.addWidget(self.step1_btn)
        return box

    def _stage2_box(self) -> QtWidgets.QGroupBox:
        """@brief Stage 2: Marker OCR on the GPU."""
        box = QtWidgets.QGroupBox(tr("Stage 2 · Text with Marker (GPU)"))
        row = QtWidgets.QHBoxLayout(box)
        hint = QtWidgets.QLabel(tr("Then \"Review pages\" shows each {N} block next to its PDF page."))
        hint.setStyleSheet("color:#9AA0AA;")
        self.text_btn = QtWidgets.QPushButton(tr("Use the PDF's text"))
        self.text_btn.setToolTip(tr("If the PDF already has a good text layer (OCR at the source), builds the .md from it in "
                                    "seconds, without Marker.\nIf the layer is no good, it says so and Marker is needed."))
        self.text_btn.clicked.connect(self._step2_text)
        self.step2_btn = QtWidgets.QPushButton(tr("2. Run Marker"))
        self.step2_btn.clicked.connect(self._step2)
        row.addWidget(hint, 1)
        row.addWidget(self.text_btn)
        row.addWidget(self.step2_btn)
        return box

    def _stage3_box(self) -> QtWidgets.QGroupBox:
        """@brief Stage 3: the book settings and the conversion buttons."""
        box = QtWidgets.QGroupBox(tr("Stage 3 · Book (.cyoa) with Qwen"))
        grid = QtWidgets.QGridLayout(box)
        self.title = QtWidgets.QLineEdit()
        self.author = QtWidgets.QLineEdit()

        def block_spin(tip: str) -> QtWidgets.QSpinBox:
            """@brief A page-number field; 0 shows "automatic" (detected from the .md and the scan)."""
            spin = QtWidgets.QSpinBox()
            spin.setRange(0, 2000)
            spin.setSpecialValueText(tr("automatic"))
            spin.setToolTip(tip + tr("\n\"automatic\" = detected by itself (the \"Graph test\" shows what was detected)"))
            return spin

        self.intro_pdf = block_spin(tr("{N} block where the introduction starts (¡ATENCIÓN!); it runs up to \"Start\" - 1"))
        self.first_pdf = block_spin(tr("{N} block where the story starts"))
        self.first_book = block_spin(tr("Page number printed on that block.\nSet by hand, every page follows on from it; "
                                        "automatic reads the number of each page from the scan"))
        self.last_pdf = block_spin(tr("Last block of the story (it stops by itself at the creatures index)"))
        self.language = QtWidgets.QComboBox()
        self.language.addItem("Español", "es")
        self.language.addItem("English", "en")
        self.language.setToolTip(tr("The book's language: the instructions to Qwen, the jumps (\"pasa a la página\" / "
                                    "\"turn to page\"), the endings (\"FIN\" / \"THE END\") and \"Continuar...\" / \"Continue...\""))
        self.model = QtWidgets.QComboBox()
        self.model.setEditable(True)
        self.model.addItems(ollama_models())
        self.model.setToolTip(tr("Ollama model: cleans the OCR, names the choices, classifies the endings "
                                 "and suggests the illustration captions"))
        self.pad = QtWidgets.QSpinBox()
        self.pad.setRange(0, 200)
        self.pad.setSuffix(" px")
        self.pad.setToolTip(tr("Pixels trimmed off the printed frame of each illustration"))
        cells = ((tr("Title:"), self.title), (tr("Author:"), self.author),
                 (tr("Introduction {N}:"), self.intro_pdf), (tr("Story start {N}:"), self.first_pdf),
                 (tr("Book page on that block:"), self.first_book), (tr("Story end {N}:"), self.last_pdf),
                 (tr("Ollama model:"), self.model), (tr("Book language:"), self.language))
        for i, (label, w) in enumerate(cells):
            grid.addWidget(QtWidgets.QLabel(label), i // 2, (i % 2) * 2)
            grid.addWidget(w, i // 2, (i % 2) * 2 + 1)
        opts = QtWidgets.QHBoxLayout()
        self.images = QtWidgets.QCheckBox(tr("Illustrations"))
        self.captions = QtWidgets.QCheckBox(tr("Illustration captions"))
        self.plates = QtWidgets.QCheckBox(tr("Place plates (<img:N>)"))
        self.docker = QtWidgets.QCheckBox(tr("Start Ollama (Docker)"))
        self.docker.setChecked(True)
        self.docker.setToolTip(tr("Starts the \"ollama\" container if it is stopped and stops it at the end (frees VRAM)"))
        for w in (self.images, self.captions, self.plates, self.docker, QtWidgets.QLabel(tr("Frame trim:")), self.pad):
            opts.addWidget(w)
        opts.addStretch(1)
        grid.addLayout(opts, 5, 0, 1, 4)
        btns = QtWidgets.QHBoxLayout()
        self.dry_btn = QtWidgets.QPushButton(tr("Graph test (no AI)"))
        self.dry_btn.setToolTip(tr("Checks pages, jumps and endings in seconds, without Qwen and without writing anything"))
        self.repair_btn = QtWidgets.QPushButton(tr("Repair jumps (no AI)"))
        self.repair_btn.setToolTip(tr("On the .cyoa already generated: lost jumps, plates with <img:N>, loose captions.\n"
                                      "Keeps a .bak copy first."))
        self.build_btn = QtWidgets.QPushButton(tr("3. Generate book"))
        self.build_btn.setStyleSheet("font-weight:bold; padding:4px 14px;")
        self.dry_btn.clicked.connect(self._dry_run)
        self.repair_btn.clicked.connect(self._repair)
        self.build_btn.clicked.connect(self._build)
        btns.addStretch(1)
        for b in (self.dry_btn, self.repair_btn, self.build_btn):
            btns.addWidget(b)
        grid.addLayout(btns, 6, 0, 1, 4)
        return box

    # -- settings ---------------------------------------------------------------

    def _apply_config(self, cfg: dict) -> None:
        """@brief Fill the form from a parse_book config."""
        oll, ill = cfg.get("ollama", {}), cfg.get("illustrations", {})
        self.title.setText(cfg.get("title", ""))
        self.author.setText(cfg.get("author", ""))
        self.intro_pdf.setValue(int(cfg.get("intro_pdf_page") or 0))
        self.first_pdf.setValue(int(cfg.get("first_story_pdf_page") or 0))
        self.first_book.setValue(int(cfg.get("first_story_book_page") or 0))
        self.last_pdf.setValue(int(cfg.get("last_story_pdf_page") or 0))
        self.model.setCurrentText(oll.get("model", ""))
        self.language.setCurrentIndex(max(0, self.language.findData(cfg.get("language", "es"))))
        self.pad.setValue(int(ill.get("pad_px", 26)))
        self.images.setChecked(bool(ill.get("enabled", True)))
        self.captions.setChecked(bool(ill.get("generate_captions", True)))
        self.plates.setChecked(bool(ill.get("place_plates", True)))

    def config(self) -> dict:
        """@brief The form as a parse_book config (parse_book merges it over its defaults)."""
        return {
            "title": self.title.text().strip(),
            "author": self.author.text().strip(),
            "language": self.language.currentData(),
            "intro_pdf_page": self.intro_pdf.value() or None,
            "first_story_pdf_page": self.first_pdf.value() or None,
            "first_story_book_page": self.first_book.value() or None,
            "last_story_pdf_page": self.last_pdf.value() or None,
            "ollama": {"model": self.model.currentText().strip()},
            "illustrations": {"enabled": self.images.isChecked(), "extract_from_pdf": bool(self.single_pdf.text().strip()),
                              "pad_px": self.pad.value(), "generate_captions": self.captions.isChecked(),
                              "place_plates": self.plates.isChecked()},
        }

    def _load_config(self) -> None:
        """@brief Read the settings of a book from a JSON file."""
        f = file_dialog(self, tr("Load settings"), str(BOOKS_DIR), tr("Settings (*.json)"))
        if f:
            self._apply_config(json.loads(Path(f).read_text(encoding="utf-8")))
            self.log(tr("Settings loaded from {f}", f=f))

    def _save_config(self) -> None:
        """@brief Keep the settings of a book in a JSON file (parse_book.py -c reads it too)."""
        f = file_dialog(self, tr("Save settings"), str(BOOKS_DIR), tr("Settings (*.json)"), save=True, suffix="json")
        if f:
            Path(f).write_text(json.dumps(self.config(), ensure_ascii=False, indent=2), encoding="utf-8")
            self.log(tr("Settings saved to {f}", f=f))

    # -- files ------------------------------------------------------------------

    def _path(self, edit: QtWidgets.QLineEdit) -> Path | None:
        """@brief A path field's value, or None when empty."""
        text = edit.text().strip()
        return Path(text) if text else None

    def _suggest_out(self, folder: Path) -> None:
        """@brief The book next to the PDFs, named after the title; never an existing book by default."""
        title = self.title.text().strip() or "Librojuego"
        out = folder / f"{title}.cyoa"
        if out.exists():
            out = folder / f"{title} (nuevo).cyoa"
        self.out.setText(str(out))

    def _guess_language(self, pdf: Path) -> None:
        """@brief A PDF under a folder named "en" / "es" (books_raw/en...) sets the book's language."""
        for part in pdf.parts[::-1]:
            idx = self.language.findData(part.lower())
            if idx >= 0:
                self.language.setCurrentIndex(idx)
                return

    def _md_for(self, single: Path) -> Path:
        """@brief Where Marker leaves the .md of a single-page PDF."""
        return single.parent / "raw_md" / single.stem / f"{single.stem}.md"

    def _browse_raw_pdf(self) -> None:
        """@brief Pick the scan: the other paths follow from it."""
        f = file_dialog(self, tr("Scanned PDF"), str(BOOKS_DIR), "PDF (*.pdf)")
        if f:
            raw = Path(f)
            self.raw_pdf.setText(f)
            self._guess_language(raw)
            single = raw.parent / f"{raw.stem}_sueltas.pdf"
            self.single_pdf.setText(str(single))
            self._set_md(self._md_for(single))
            if not self.md.text() or not Path(self.md.text()).exists():
                self.title.setText(suggest_title_from_filename(raw))
            self._suggest_out(raw.parent)

    def _browse_single_pdf(self) -> None:
        """@brief Pick the single-page PDF (its .md is looked for where Marker leaves it)."""
        f = file_dialog(self, tr("Single-page PDF"), str(BOOKS_DIR), "PDF (*.pdf)")
        if f:
            single = Path(f)
            self.single_pdf.setText(f)
            self._guess_language(single)
            self.title.setText(suggest_title_from_filename(single))
            self._set_md(self._md_for(single))
            self._suggest_out(single.parent)

    def _browse_md(self) -> None:
        """@brief Pick Marker's .md."""
        f = file_dialog(self, tr("Marker's Markdown"), str(BOOKS_DIR), "Markdown (*.md)")
        if f:
            self._set_md(Path(f))

    def _set_md(self, md: Path) -> None:
        """@brief Use a .md; when it exists, title and author come from its cover block."""
        self.md.setText(str(md))
        if md.exists():
            title, author = guess_title_author(md.read_text(encoding="utf-8"))
            if title:
                self.title.setText(title)
            if author:
                self.author.setText(author)

    def _browse_out(self) -> None:
        """@brief Pick the book to write (or to repair)."""
        f = file_dialog(self, tr("Book"), self.out.text() or str(BOOKS_DIR), tr("eVenture book (*.cyoa)"),
                        save=True, suffix="cyoa", confirm_overwrite=False)
        if f:
            self.out.setText(f if f.endswith(".cyoa") else f + ".cyoa")

    # -- tools ------------------------------------------------------------------

    def _open_viewer(self) -> None:
        """@brief The PDF and the .md side by side, at the first story block."""
        pdf, md = self._path(self.single_pdf), self._path(self.md)
        if not (pdf and pdf.exists()) and not (md and md.exists()):
            QtWidgets.QMessageBox.information(self, tr("Review pages"),
                                              tr("There is no single-page PDF or .md yet (stages 1 and 2)."))
            return
        if self.viewer is None:
            self.viewer = PageViewer()
        known = self.first_pdf.value() and self.first_book.value()
        self.viewer.set_files(pdf, md, self.first_pdf.value() - self.first_book.value() if known else None,
                              self.first_pdf.value() or 0)
        self.viewer.show()
        self.viewer.raise_()

    def _stats(self) -> None:
        """@brief The decision tree and the endings of the book."""
        out = self._path(self.out)
        if not out or not out.exists():
            f = file_dialog(self, tr("Book"), str(BOOKS_DIR), tr("eVenture book (*.cyoa *.json)"))
            if not f:
                return
            out = Path(f)
        self.log_box.clear()
        self._run([(str(ENV_PYTHON), [str(PARSE_BOOK), "--stats", str(out)], None)])

    def _open_creator(self) -> None:
        """
        @brief The book in eVenture Studio (a separate program): the build next to this folder
               (build/eventure-studio), else the one on the PATH; when there is none, say where
               to get it.
        """
        out = self._path(self.out)
        built = SCRIPT_DIR / "build" / (STUDIO + (".exe" if os.name == "nt" else ""))
        studio = str(built) if built.exists() else shutil.which(STUDIO)
        if not studio:
            QtWidgets.QMessageBox.information(self, tr("Open in the creator"), tr(
                "eVenture Studio isn't installed: build it (cmake -B build && cmake --build build) "
                "or download it from the project's Releases, or use its web page."))
            return
        QtCore.QProcess.startDetached(studio, [str(out)] if out and out.exists() else [])

    # -- running steps ----------------------------------------------------------

    def log(self, text: str) -> None:
        """@brief One line in the log."""
        self.log_box.appendPlainText(text)

    def _busy(self, busy: bool) -> None:
        """@brief Lock the buttons while a step runs."""
        for b in (self.step1_btn, self.step2_btn, self.text_btn, self.dry_btn, self.repair_btn, self.build_btn):
            b.setEnabled(not busy)
        self.cancel_btn.setEnabled(busy)
        if not busy:
            self.progress.hide()

    def _run(self, steps: list[tuple[str, list[str], dict[str, str] | None]], on_done=None) -> None:
        """
        @brief Run child processes one after another (a step that fails stops the rest).
        @param steps   (program, arguments, extra environment or None) each.
        @param on_done Called with True (all done) or False (failed / cancelled) at the end.
        """
        self.queue = list(steps)
        self.on_done = [on_done] if on_done else []
        self._busy(True)
        self._next()

    def _next(self) -> None:
        """@brief Start the next queued step."""
        prog, args, env = self.queue.pop(0)
        self.proc = QtCore.QProcess(self)
        self.proc.setProcessChannelMode(QtCore.QProcess.ProcessChannelMode.MergedChannels)
        penv = QtCore.QProcessEnvironment.systemEnvironment()
        for k, v in {**(env or {}), "EVENTURE_UI_LANG": tool_i18n.language()}.items():  # parse_book logs in our language
            penv.insert(k, v)
        self.proc.setProcessEnvironment(penv)
        self.proc.readyReadStandardOutput.connect(self._read)
        self.proc.finished.connect(self._finished)
        self.proc.errorOccurred.connect(self._error)
        self.proc.start(prog, args)

    def _read(self) -> None:
        """@brief The step's output: progress lines move the bar, the rest goes to the log."""
        while self.proc is not None and self.proc.canReadLine():
            line = bytes(self.proc.readLine()).decode("utf-8", "replace").rstrip()
            m = re.fullmatch(r"@@PROGRESS (\d+) (\d+)", line)
            if m:
                self.progress.setMaximum(int(m.group(2)))
                self.progress.setValue(int(m.group(1)))
                self.progress.show()
            elif line:
                self.log(line)

    def _error(self, err: QtCore.QProcess.ProcessError) -> None:
        """@brief A program that could not start."""
        if err == QtCore.QProcess.ProcessError.FailedToStart and self.proc is not None:
            self.log(tr("ERROR: could not run {prog}", prog=self.proc.program()))
            self.queue.clear()
            self._end(False)

    def _finished(self, code: int, status: QtCore.QProcess.ExitStatus) -> None:
        """@brief A step ended: the next one, or the end of the run."""
        self._read()
        ok = status == QtCore.QProcess.ExitStatus.NormalExit and code == 0
        if not ok:
            self.log(tr("(ended with code {code})", code=code) if status == QtCore.QProcess.ExitStatus.NormalExit
                     else tr("(stopped)"))
        if ok and self.queue:
            self._next()
        else:
            self.queue.clear()
            self._end(ok)

    def _end(self, ok: bool) -> None:
        """@brief The run is over: unlock, stop Ollama if this run started it, report."""
        self.proc = None
        if self.stop_docker:
            self.stop_docker = False
            self.log(tr("Stopping the \"ollama\" container to free the VRAM..."))
            subprocess.run(["docker", "stop", "ollama"], capture_output=True)
        self._busy(False)
        for fn in self.on_done:
            fn(ok)
        self.on_done = []

    def _cancel(self) -> None:
        """@brief Stop the running step (and drop the ones after it)."""
        self.queue.clear()
        if self.proc is not None and self.proc.state() != QtCore.QProcess.ProcessState.NotRunning:
            self.log(tr("Cancelling..."))
            self.proc.terminate()
            QtCore.QTimer.singleShot(3000, lambda p=self.proc: p and p.state() != QtCore.QProcess.ProcessState.NotRunning
                                     and p.kill())

    # -- stage 1 / 2 --------------------------------------------------------------

    def _step1(self) -> None:
        """@brief split_pdf.py (its calibration window opens first)."""
        raw = self._path(self.raw_pdf)
        if not raw or not raw.exists():
            QtWidgets.QMessageBox.warning(self, tr("PDF missing"), tr("Pick the scanned PDF first."))
            return
        single = self._path(self.single_pdf) or raw.parent / f"{raw.stem}_sueltas.pdf"
        self.single_pdf.setText(str(single))
        args = [str(SCRIPT_DIR / "split_pdf.py"), "-i", str(raw), "-o", str(single), "--dpi", str(self.dpi.value())]
        if not self.skip_blanks.isChecked():
            args.append("--keep-blanks")
        self.log_box.clear()
        self.log(tr("=== Stage 1: cut calibrator (split_pdf.py) ==="))
        self._run([(str(ENV_PYTHON), args, None)],
                  lambda ok: self.log(tr("Done: \"Review pages\" or stage 2.") if ok and single.exists()
                                      else tr("Split not finished.")))

    def _step2(self) -> None:
        """@brief Marker on the single-page PDF (GPU), paginated Markdown without images."""
        single = self._path(self.single_pdf)
        if not single or not single.exists():
            QtWidgets.QMessageBox.warning(self, tr("PDF missing"), tr("The single-page PDF isn't there (stage 1)."))
            return
        marker = ENV_PYTHON.parent / "marker_single"
        out_dir = single.parent / "raw_md"
        out_dir.mkdir(parents=True, exist_ok=True)
        path = ":".join(p for p in os.environ.get("PATH", "").split(":") if not (Path(p) / "docker").exists())
        self.log_box.clear()
        self.log(tr("=== Stage 2: Marker on {name} ===", name=single.name))
        md = self._md_for(single)

        def done(ok: bool) -> None:
            """@brief Marker finished: use its .md."""
            if ok and md.exists():
                self._set_md(md)
                self.log(tr("Stage 2 complete. Check the blocks and try the \"Graph test\" before generating."))

        self._run([(str(marker), [str(single), "--output_dir", str(out_dir), "--output_format", "markdown",
                                  "--paginate_output", "--disable_image_extraction"],
                    {"TORCH_DEVICE": "cuda", "PATH": path, "HF_HUB_OFFLINE": "1"})], done)  # never download

    def _step2_text(self) -> None:
        """@brief The .md from the PDF's own text layer (parse_book --pdf-to-md), when it is good enough."""
        single = self._path(self.single_pdf)
        if not single or not single.exists():
            QtWidgets.QMessageBox.warning(self, tr("PDF missing"), tr("Pick the single-page PDF."))
            return
        md = self._md_for(single)

        def done(ok: bool) -> None:
            """@brief Use the new .md."""
            if ok and md.exists():
                self._set_md(md)

        self.log_box.clear()
        self.log(tr("=== Stage 2: text of the PDF's layer ({name}) ===", name=single.name))
        self._run([(str(ENV_PYTHON), [str(PARSE_BOOK), "--pdf-to-md", str(single), str(md)], None)], done)

    # -- stage 3 ------------------------------------------------------------------

    def _book_args(self) -> list[str] | None:
        """@brief parse_book.py arguments for the form (the settings go through a JSON file), or None."""
        md, out = self._path(self.md), self._path(self.out)
        if not md or not md.exists():
            QtWidgets.QMessageBox.warning(self, tr(".md missing"), tr("Marker's Markdown isn't there (stage 2)."))
            return None
        if not out:
            QtWidgets.QMessageBox.warning(self, tr("Book missing"), tr("Give the .cyoa file."))
            return None
        cfg_file = self.tmp / "config.json"
        cfg_file.write_text(json.dumps(self.config(), ensure_ascii=False), encoding="utf-8")
        args = [str(PARSE_BOOK), "-i", str(md), "-o", str(out), "-c", str(cfg_file), "--progress"]
        pdf = self._path(self.single_pdf)
        if pdf and pdf.exists():
            args += ["-p", str(pdf)]
        return args

    def _dry_run(self) -> None:
        """@brief The graph without the model, in seconds, nothing written."""
        args = self._book_args()
        if args:
            self.log_box.clear()
            self._run([(str(ENV_PYTHON), args + ["--dry-run"], None)])

    def _repair(self) -> None:
        """@brief Repair the existing book's links and plates (a .bak copy is kept)."""
        args = self._book_args()
        out = self._path(self.out)
        if not args or not out:
            return
        if not out.exists():
            QtWidgets.QMessageBox.warning(self, tr("No book"), tr("{name} doesn't exist: generate it first.", name=out.name))
            return
        ask = QtWidgets.QMessageBox.question(self, tr("Repair"), tr("Repair {name}?\nThe current book is kept as {name}.bak.",
                                                                     name=out.name))
        if ask == QtWidgets.QMessageBox.StandardButton.Yes:
            self.log_box.clear()
            self._run([(str(ENV_PYTHON), args + ["--repair"], None)])

    def _build(self) -> None:
        """@brief The whole conversion with Qwen (Ollama started first when asked)."""
        args = self._book_args()
        out = self._path(self.out)
        if not args or not out:
            return
        if out.exists():
            ask = QtWidgets.QMessageBox.warning(
                self, tr("The book already exists"),
                tr("{name} already exists.\n\nReplace it? The current one is kept as {name}.bak and its illustrations "
                   "as {stem}_img.bak (the vector drawings you made are in the current book).", name=out.name, stem=out.stem),
                QtWidgets.QMessageBox.StandardButton.Yes | QtWidgets.QMessageBox.StandardButton.No,
                QtWidgets.QMessageBox.StandardButton.No)
            if ask != QtWidgets.QMessageBox.StandardButton.Yes:
                return
            args.append("--overwrite")
        steps: list[tuple[str, list[str], dict[str, str] | None]] = []
        self.log_box.clear()
        if self.docker.isChecked() and not ollama_models():
            running = subprocess.run(["docker", "inspect", "-f", "{{.State.Running}}", "ollama"],
                                     capture_output=True, text=True).stdout.strip() == "true"
            if not running:
                self.log(tr("=== Starting the \"ollama\" container ==="))
                self.stop_docker = True
                steps.append(("docker", ["start", "ollama"], None))
            wait = ("import time, urllib.request\nfor _ in range(60):\n    try:\n"
                    f"        urllib.request.urlopen('{OLLAMA_HOST}/api/tags', timeout=1); print({tr('Ollama ready.')!r}); break\n"
                    f"    except OSError: time.sleep(0.5)\nelse: raise SystemExit({tr('Ollama not answering after 30 s')!r})")
            steps.append((str(ENV_PYTHON), ["-c", wait], None))
        self.log(tr("=== Stage 3: Qwen + illustrations ==="))
        steps.append((str(ENV_PYTHON), args, None))
        self._run(steps, lambda ok: ok and self.statusBar().showMessage(
            tr("{name} ready: \"Open in the creator\" to check it and turn the illustrations into vectors", name=out.name),
            15000))

    def _ui_language(self) -> None:
        """@brief Interface combo: save the tools' language (every tool uses it from its next start)."""
        tool_i18n.set_language(str(self.ui_lang.currentData()))
        QtWidgets.QMessageBox.information(self, tr("Interface language"),
                                          tr("The new language applies the next time the eVenture tools start."))

    def closeEvent(self, event: QtGui.QCloseEvent) -> None:
        """@brief Leaving stops a running step."""
        if self.proc is not None:
            self._cancel()
            self.proc.waitForFinished(4000)
        event.accept()


def main() -> None:
    """@brief Entry point."""
    app = QtWidgets.QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setPalette(dark_palette())
    win = ConverterWindow()
    win.show()
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
