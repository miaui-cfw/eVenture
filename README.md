# eVenture - Gamebooks for low end devices

Tools to make **gamebooks** ("choose your own adventure" books) for **NekoReader**, the e-book
reader of the Anbernic RG35XX. A gamebook is a `.cyoa` file: plain JSON with one node per page,
its choices, its pictures as small vector drawings, and its endings.

<img width="320" alt="captura" src="https://github.com/user-attachments/assets/39bbb66b-0e57-463c-ab7a-a54c5e830138" /> <img width="320" alt="captura" src="https://github.com/user-attachments/assets/fc4b7259-3927-48fe-a68c-1910916fbbe0" /> <img width="320" alt="captura" src="https://github.com/user-attachments/assets/3086c267-bced-4901-b201-ef42c6814c96" />

## Write a gamebook in your browser

**[Open eVenture Studio on the web](https://miaui-cfw.github.io/eVenture/studio/)**: nothing to
install, no account, nothing to set up. Click **New Book**, write your first page, add a choice,
and play it at once in the console beside the editor, exactly as the RG35XX will show it. When
it's ready, **Save** downloads the `.cyoa`: copy it to the console, or share it so anyone can play
it in the [web reader](https://miaui-cfw.github.io/eVenture/).

Simple to start, with room to grow. A book can have:

- **Branching paths** that split and join again, with a map of every decision so no page gets lost.
- **Items** that pages give and take away, and choices that need an item, or need you *not* to
  have one.
- **Deaths and victories**, each with a screen of its own: a title, a picture, points and a sound.
- **Special pages** the reader opens at any time (an introduction, a map, a glossary), which
  unlock and change as the story goes on.
- **Pictures**: a photo or a scan turned into a small drawing, or one you
  [draw by hand](VECTOR_ART.md).

The [tutorial](#tutorial) takes you through all of it in about half an hour. Your books never
leave your computer: the page opens and saves them in the browser.

There are two ways to get a book:

- **Write one** in **eVenture Studio**, the creator, from an empty book, in the browser or as a
  desktop app. The [tutorial](#tutorial) builds the small example in [examples/](examples/) step
  by step.
- **Convert a printed gamebook** from its scanned PDF with the **converter**: split the pages,
  read the text (OCR), let a local language model clean it up and find the choices, then review
  the book in the creator.

<img width="640" alt="imagen" src="https://github.com/user-attachments/assets/d6076003-b928-47eb-821b-c0bc891ea732" />

Everything runs locally: no online services, and the web pages read your files in the browser
without uploading them.

| Tool | What it is for |
|---|---|
| [eVenture Studio](#eventure-studio--the-creator) | Write, edit and test a book, with NekoReader's own page view (desktop app and web page) |
| [Web reader](#the-web-reader) | Play `.cyoa` books in the browser |
| [`cyoa_converter.py`](#cyoa_converterpy--the-book-converter) | The book converter: a scanned gamebook in, a `.cyoa` out (runs the three stages below) |
| [`split_pdf.py`](#split_pdfpy--stage-1-single-pages) | Stage 1: split a double-page scan into single pages |
| [`parse_book.py`](#parse_bookpy--stage-3-the-book) | Stage 3: the text into a book, with Qwen (also graph checks and repairs) |
| [`art_convert.py`](#art_convertpy--drawings-from-the-command-line) | A vector drawing from the command line, from a picture or a scanned page (Art Studio's tracer) |
| [`cyoa_format.py`, `tool_i18n.py`](#cyoa_formatpy-and-tool_i18npy--shared-modules) | The format's metadata and the tools' interface language, for the Python tools |

## The project

The project has two halves:

- **C, one code base for Windows, Linux, macOS and the [browser](https://miaui-cfw.github.io/eVenture/)**: eVenture Studio and the web
  reader. Both draw every page with **NekoReader's own C code** (its loader and renderer, from the
  NekoReader submodule), so what you see is what the console shows, on every platform.
- **Python, the converter only**: OCR, the language model and the scan tools, which need a GPU
  and a heavy environment and stay on the desktop.

How to get:

- **Web, nothing to install:** the project's [GitHub Pages site](https://miaui-cfw.github.io/eVenture/).
  The reader is the main page and the creator is at
  [`studio/`](https://miaui-cfw.github.io/eVenture/studio/). Books you open there stay on your
  computer; saving a book downloads it.
- **Desktop:** download `eventure-studio-<system>` from the project's **Releases** (or, for the
  latest commit, from the *Build* run's artifacts on GitHub Actions):
  - **Windows:** unzip and run `eventure-studio.exe`.
  - **macOS (Apple silicon):** unzip and open *eVenture Studio.app*. It isn't signed: the first
    time, right click it › **Open**.
  - **Linux:** untar and run `./eventure-studio`. It needs SDL2 and SDL2_image (see its
    `README.txt`), and zenity or kdialog for the file dialogs.

The interface is in English or Spanish: **Options › Interface Language** in Studio. The choice is
shared with the Python tools (`~/.config/MiaUI/eventure-tools.json`), and `EVENTURE_UI_LANG=en|es`
overrides it.

## Tutorial

*Your first gamebook with eVenture Studio*, about half an hour from an empty book to a file you
can play on the console: pages and choices, an introduction, items, endings, a victory screen of
its own with a sound, a special page that unlocks, and a picture!

| Language | Tutorial |
|---|---|
| English | [TUTORIAL.md](TUTORIAL.md) |
| Español | [TUTORIAL.es.md](TUTORIAL.es.md) |
| Português | *not yet: would you write it?* |
| Italiano | *not yet: would you write it?* |
| Français | *not yet: would you write it?* |
| Deutsch | *not yet: would you write it?* |
| 中文 | *not yet: would you write it?* |
| 日本語 | *not yet: would you write it?* |

**Translations are welcome.** Copy `TUTORIAL.md` to `TUTORIAL.<code>.md` (`pt`, `it`, `fr`,
`de`, `zh`, `ja`...), translate it, and send it as a pull request; translating the example book
too (`examples/`, as *La casa de Hollow Lane* is for Spanish) makes it complete. Keep the node
names, the items in the choices' *Needs* and the event names (`death`, `victory`) as they are in
your example, and name the menus as the interface shows them (it is in English and Spanish so
far: a translation of the interface, `studio/i18n_es.inc` being the model, is welcome as well).

**Drawing by hand:** [VECTOR_ART.md](VECTOR_ART.md) teaches the vector drawing commands one
by one, with pictures, and builds a lantern for an item screen (English only).

## The `.cyoa` format

A gamebook is one JSON file (or a ZIP with its pictures): one node per page, its choices, its pictures as small vector drawings, its endings and events, special pages and items.
**[FORMAT.md](FORMAT.md) is the specification**, version 1. eVenture defines the format; NekoReader
and the web reader read it. In short:

```json
{
  "format_version": 1, "generator": "eventure-studio 1.0", "requires": ["events", "vector_art", "items"],
  "title": "The House on Hollow Lane", "author": "eVenture", "language": "en", "start_node": "intro",
  "nodes": {
    "3": { "text": "The garden is a tangle of brambles...", "event": "give", "item": "lantern",
           "choices": [{"label": "Look into the well", "target": "6"}, {"label": "Go in by the back door", "target": "2"}] },
    "8": { "text": "The padlock falls open...", "event": "victory", "choices": [] },
    "victory": { "type": "event", "text": "The silver bell rings out over Hollow Lane.", "points": 200,
                 "art": {"w": 240, "h": 160, "cmd": "C1 R20,12,200,10 ..."}, "sound": [[1047, 0, 180], [784, 0, 180]] }
  }
}
```

Every tool writes the JSON the same way, byte for byte (Python's `json.dumps(...,ensure_ascii=False, indent=2)`), so saving a book in another tool changes only what was edited.

---

## eVenture Studio — the creator

![eVenture Studio](docs/images/studio.png)

```sh
eventure-studio ["My Book.cyoa"]
```

It opens a book (or drop one on the window), or the empty workspace: then **File › New Book…**
or **File › Open…**. The window has three parts:

- **The console** (top left): the page exactly as NekoReader shows it, at 640 × 480, with its
  themes, fonts, text sizes and line spacing (**Options**). Click it and play with the keyboard:
  arrows = D-pad, X = A, Z = B, S = X, A = Y, Enter = START. Below it are the status line (page,
  items, unlocked pages, the run's decisions and score) and the *trail* of the nodes you went
  through: click one to go back there, with the items you had at that point. *Go to §* opens any
  node; *Restart* starts a new run.
- **The decision map** (bottom left, **F2** to show or hide it): every node in columns by
  distance from the start. Green = the current node, amber = the trail, red = death, dark green =
  victory, teal = special pages, gold = event nodes, violet = plates, dashed = unreachable, bold on
  yellow = a picture not yet turned into a vector drawing. Click a node to open it, drag to move
  the map, Ctrl + wheel to zoom, right click for the node menu.
- **The node editor** (right): everything about the node shown, applied a moment after you stop
  typing. A node is a **story page** (text, event, the item a *give* / *take* event gives or
  takes, the choices with their targets and the items they need), a **special page** (its
  title, *unlocked by*, *replaces*) or an **event** (the screen shown on leaving a page: its
  title, line of text, outcome, points, sound and drawings). Every node can have a picture, its vector drawing and a caption. Notes in red say
  what the console will do differently (a missing target, items no page gives, a caption too
  long for one line...).

| Action | Where |
|---|---|
| New book | **File › New Book…** (Ctrl+N): title, author, language, first node, then where to save it |
| New node | **+ New Node** above the map (Ctrl+Shift+N), or right click on empty map space |
| Node linked from another | Right click a node › **Create Linked Node from §N…** (adds the choice too) |
| Duplicate / delete a node | Right click a node (deleting removes every reference to it; never the start) |
| Choices | The table: **+** adds a row, **-** removes the selected one, the arrows move it, **Go to Target** opens its node |
| Add a picture | **Picture: From File… / Paste** in the editor, drop a file on the window, or right click a node › **Add Picture…**; then *where it goes*: the node's own page, or a plate |
| A drawing from the picture | **Edit Drawing in Art Studio…** (it opens by itself when a picture is added) |
| Place a plate | **Insert Plate…** above the text puts `<img:N>` at the end of the text |
| An event's sound | **+ Note** in an event node (start Hz, end Hz, ms), **Play** to hear it |
| Undo a node's edits | **Revert Node** (back to the saved version) |
| Save | **Ctrl+S** (a `.bak` of the file is kept once per session; a ZIP package is rewritten with its pictures) |

On the web, *Open…* picks a book from your computer (pick its pictures with it, or drop its
folder on the page), and *Save* downloads the book.

The console plays the sounds the console plays (another choice, the event screens), with
NekoReader's own synthesizer; **Options › Sound** turns them off.

### Art Studio

![Art Studio](docs/images/artstudio.png)

Turns a picture into a vector drawing: four flat tones (paper, two dot patterns, ink), traced and
simplified to a few kilobytes. The picture is on the left with a crop box (drag inside to move
it, a corner to resize it, Shift + a side to squash or stretch it, a double click for the
canvas' shape again); the drawing is on the right at 2x, in the reading theme you pick. *Gamma*
darkens the greys, *Blur* smooths the shading, *Bytes* is the size budget.

- **Canvas:** *Book 4:3 · 272×204* for pages, *Event · 240×160* for event screens (the event
  nodes' own pictures open on it).
- **Use in node N** puts the drawing into the node with the settings it was made with: opening
  it again restores the crop and the sliders. An event node that has a drawing offers **Add**
  (one of its drawings is shown at random) or **Replace**.
- **Save victory / Save death (.h + .json)** exports a 240×160 drawing for NekoReader's own
  built-in screens (`src/event_art.h`).

Its tracer (`studio/tracer.c`) is `art_convert.py`'s, step for step: given the same picture, the
two make the same drawing, byte for byte (`tests/trace_cmp.sh`).

## The web reader

![The web reader](docs/images/web.png)

A page that plays `.cyoa` books, with the same reader core as Studio.

- **Open Book…** takes a `.cyoa`. For a plain-JSON book with pictures, pick the book and its
  pictures together, or drop the whole folder. *Play an example…* opens the books in `examples/`.
- **Controls:** arrows = D-pad; Enter, Space or X = A; Esc or Z = B (the contents); S / A mark a
  choice (the console's X / Y). A click on a choice takes it, the left third of the screen pages
  back and the rest pages on; the wheel scrolls. A gamepad works as the console's buttons (A is
  the right face button).
- **Settings:** theme, font, text size, line spacing and Pictures Paper are NekoReader's; the
  language switches the page and the reader's own labels ("Start again", the event screens).
- **Saves** are the console's `Saves/CYOA/<book>.sav` text, one per book, kept in the browser:
  open the book again and it continues. They are signed as on the console (a last `check=` line);
  one edited by hand is ignored.
- The screen is scaled by whole numbers (2x, 3x...) when the window is large enough.

Not there yet: the event sounds, L1 / R1, and loading or exporting a console save.

---

## The Python tools: the converter

They run on Linux. The converter's window needs the system Python 3 with **PySide6** from the
distribution (`sudo apt install python3-pyside6.qtwidgets python3-pyside6.qtpdf
python3-pyside6.qtpdfwidgets`). The stages need a virtual environment `cyoa_env/` in this folder:

```sh
python3.12 -m venv cyoa_env
cyoa_env/bin/pip install opencv-python-headless numpy pypdfium2 pillow ollama pydantic marker-pdf
```

plus [Ollama](https://ollama.com) in Docker (a container named `ollama`) with the model
`qwen2.5:14b`, and a GPU for Marker. Tesseract is used when it is installed (optional).

### `cyoa_converter.py` — the book converter

```sh
python3 cyoa_converter.py
```

One window for the whole conversion of a printed gamebook. Each stage runs as a child process
with its log in the window and a Cancel button.

1. **Split PDF** runs `split_pdf.py` on the scanned PDF: a window to place the cut between the
   two pages, then a single-page PDF.
2. **Run Marker** reads the text (GPU) into a Markdown file with one `{N}` block per PDF page.
   **Use the PDF's text** does it in seconds instead, when the PDF already has a good text layer.
   **Review pages** shows each block next to its page, to check the OCR.
3. **Generate book** runs `parse_book.py` with Qwen. Before that, **Graph test (no AI)** checks
   pages, jumps and endings in seconds without writing anything. The page fields (introduction,
   story start, first page number, story end) are detected by themselves when left on
   *automatic*. **Book language** picks the rules for Spanish or English books.

Afterwards **Repair jumps (no AI)** fixes lost jumps and plates on the book already made,
**Tree / Endings** prints the decision tree and the endings, and **Open in the creator** opens
the result in eVenture Studio (`build/eventure-studio` in this folder, else `eventure-studio` on
the `PATH`). **Save settings… / Load settings…** keep a book's settings as JSON.

### `split_pdf.py` — stage 1: single pages

```sh
cyoa_env/bin/python split_pdf.py -i scan.pdf -o scan_sueltas.pdf [--dpi 200] [--no-gui]
```

Each double-page sheet is cut into its left and right pages; blank sheets are skipped
(`--keep-blanks` keeps them). The calibration window shows the sheets with a blue line (where
the left page ends) and a green one (where the right page starts); drag them clear of the
letters and press **Apply the Cut and Split the PDF**. `--left-end` / `--right-start` set the
lines without the window.

### `parse_book.py` — stage 3: the book

```sh
cyoa_env/bin/python parse_book.py -i pages.md -p scan_sueltas.pdf -o "My Book.cyoa" --language en
```

Builds the book from Marker's Markdown and the single-page PDF:

- finds the introduction, the story and each page's printed number (read from the scan);
- the local model (`qwen2.5:14b` through Ollama) cleans each page's OCR and names its choices,
  while the code keeps it honest: only the jumps printed on the page, in their order, and the
  OCR itself when the model rewrites too much or garbles the quotes;
- asks the model separately whether each ending is a death or a victory;
- extracts the illustrations from the PDF and places picture-only pages as plates in the page
  they face; the introduction and the glossary become special pages.

Other uses:

| Option | Does |
|---|---|
| `--dry-run` | Checks the graph in a fraction of a second, without the model and without writing |
| `--repair` | Repairs the jumps and plates of an existing book, without the model |
| `--stats BOOK` | Prints the decision tree, the routes and the endings of a book |
| `--pdf-to-md PDF MD` | Builds the per-page Markdown from the PDF's text layer (no Marker) |
| `--dump-default-config -` | Prints the settings template (page numbers, model, illustrations) |
| `-c CONFIG` | Uses a settings file (what the converter saves) |
| `--overwrite` | Replaces an existing book (it is kept as `.bak`, its pictures as `_img.bak`) |

### `art_convert.py` — drawings from the command line

```sh
cyoa_env/bin/python art_convert.py "My Book.cyoa" --node 13 --image picture.png --crop 0,0,1 --preview /tmp/13.png
```

Traces a picture into a vector drawing: `--crop x0,y0,x1` (fractions of the picture, 4:3; with
a fourth value the crop is squeezed into the canvas), `--blur`, `--budget` (bytes). The picture
comes from `--image` or from the scan (`--pdf` with `--offset`, PDF page = node + offset).
`--out` writes the drawing into a plain-JSON book; `--preview` saves crop / exact trace / vector
side by side.

### `cyoa_format.py` and `tool_i18n.py` — shared modules

- **`cyoa_format.py`** knows the format's version and its feature tags. `stamp(book, generator)`
  brings `format_version`, `generator` and `requires` up to date; the Python tools that write a
  book call it (Studio has the same in `studio/book.c`). A new feature means a new tag in
  [FORMAT.md](FORMAT.md), here, in `studio/book.c` and in NekoReader's `CYOA_FEATURES`.
- **`tool_i18n.py`** holds the interface language. Each tool writes its strings in English and
  keeps a Spanish table (`_ES`); `tr("Open…")` returns the text in the language chosen.

Both use the standard library only, so the converter's environment can use them too.

---

## Building

The C side builds with CMake. Clone with the submodules (NekoReader and cimgui, with Dear ImGui):

```sh
git clone --recursive <this repository>
# or, in a clone: git submodule update --init --recursive
```

When a NekoReader working copy sits next to this folder (`../NekoReader`), the build uses it
instead of the submodule, so changes to NekoReader show up at once (`-DNEKOREADER_DIR=...` picks
another one).

**Desktop** (eVenture Studio): a C/C++ compiler, CMake, pkg-config, SDL2, SDL2_image, FreeType and
zlib.

| System | Packages |
|---|---|
| Debian / Ubuntu | `sudo apt install cmake ninja-build pkg-config libsdl2-dev libsdl2-image-dev libfreetype-dev zlib1g-dev` |
| macOS | `brew install cmake ninja pkg-config sdl2 sdl2_image freetype` |
| Windows | MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,SDL2,SDL2_image,freetype,zlib}` |

```sh
cmake -B build -G Ninja && cmake --build build      # build/eventure-studio
```

**Web** (the reader page and Studio): [Emscripten](https://emscripten.org) 3.1.69 or newer.

```sh
emcmake cmake -B build-web -G Ninja && cmake --build build-web    # build-web/site
cd build-web/site && python3 -m http.server 8000                   # http://localhost:8000
```

The first web build fetches Emscripten's FreeType, zlib and SDL2 ports into Emscripten's cache.
When that cache is read-only (Debian's `emscripten` package keeps it in `/usr/share`), the build
uses `~/.cache/emscripten` instead, copied once from the system one (about 1.6 GB);
`-DEVENTURE_EM_CACHE=dir` picks another folder, and an `EM_CACHE` of your own is used as it is.

## Source layout

| Path | Holds |
|---|---|
| `core/` | The reader core: `reader.c` (main.c's gamebook reader), `shim/` (the few SDL2 / SDL_ttf / SDL_image calls NekoReader's renderer makes, on FreeType, glyphs placed exactly as SDL_ttf places them), the picture decoders (`picture_sdl.c`: SDL2_image; `picture_web.c`: the browser) |
| `studio/` | eVenture Studio: `main.c` (window, ImGui), `ui.c` (the window, the book operations), `editor.c`, `map.c`, `addpic.c` (adding pictures, sounds), `artstudio.c` + `tracer.c` (Art Studio), `picture.c` (decoding, PNG), `book.c` (the book file, saving, ZIP), `jdoc.c` (editable JSON), `platform.c` (files, settings, dialogs, clipboard), `i18n.c` |
| `web/` | The web reader page (`index.html`, `app.js`, `style.css`), `pictures.js` (the browser's decoder, shared), `studio/` (Studio's page) |
| `cmake/` | Building NekoReader's fonts and themes into the programs; the examples' index |
| `packaging/` | What goes with the desktop packages |
| `tests/` | The checks above |
| `third_party/` | The submodules: NekoReader, cimgui (Dear ImGui) |

## Folders

| Folder | Holds |
|---|---|
| `examples/` | *The House on Hollow Lane* and *La casa de la colina*, the books of the tutorial (English, Spanish) |
| `assets/` | Source pictures of NekoReader's built-in death and victory screens |
| `docs/images/` | Screenshots for the documentation |
| `books_raw/` | Your books and scans (not in the repository) |
| `cyoa_env/` | The converter's Python environment (not in the repository) |

`example.cyoa` is a three-node book used by NekoReader's loader tests.
