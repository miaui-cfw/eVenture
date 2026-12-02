/**
 * @file app.js
 * @brief The eVenture reader page: loads NekoReader's WebAssembly reader (miaweb.c), feeds it
 *        books, settings and buttons, and shows its 640 x 480 screen on the canvas.
 *
 * Everything the reader decides (pages, choices, items, events) happens in miaweb.c; this
 * file is the browser's side: files, the contents list, settings, saves in localStorage,
 * the keyboard / gamepad / mouse, and the browser's picture decoder for the C side.
 */
"use strict";

const SCREEN_W = 640, SCREEN_H = 480;
const BOOK_DIR = "/book";
/** miaweb.c buttons. */
const BTN = { UP: 0, DOWN: 1, LEFT: 2, RIGHT: 3, A: 4, B: 5, X: 6, Y: 7, START: 8 };
const ROW_BACK = -2;
const TEXT_PX = [20, 24, 28];             // main.c text_px[]: Small, Medium, Large
const ART_PAPER = [102, 128, 256];        // main.c art_paper[]: Soft, Medium, Normal
const SAVE_PREFIX = "eventure.sav:";
const SETTINGS_KEY = "eventure.settings";

/** Interface strings: English, with their Spanish. */
const ES = {
  "Open Book…": "Abrir libro…", "Examples": "Ejemplos", "Theme": "Tema", "Font": "Fuente",
  "Text Size": "Tamaño del texto", "Line Spacing": "Interlineado", "Pictures Paper": "Papel de los dibujos",
  "Language": "Idioma", "Contents": "Índice", "Restart Adventure": "Reiniciar aventura",
  "Full Screen": "Pantalla completa", "Small": "Pequeño", "Medium": "Mediano", "Large": "Grande",
  "Compact": "Compacto", "Normal": "Normal", "Relaxed": "Amplio",
  "OPEN": "ABRIR", "BACK": "ATRÁS", "Back to the Adventure": "Volver a la aventura", "Cancel": "Cancelar",
  "Gamebooks for NekoReader, in your browser.": "Librojuegos de NekoReader, en tu navegador.",
  "Open a .cyoa book, drop one here, or play an example.":
    "Abre un libro .cyoa, suéltalo aquí o juega un ejemplo.",
  "A book with its pictures in a folder: drop the whole folder, or pick the book and its pictures together.":
    "Un libro con sus imágenes en una carpeta: suelta la carpeta entera, o elige el libro y sus imágenes a la vez.",
  "Arrows: D-pad · Enter, Space or X: A · Esc or Z: B (contents) · S / A: mark a choice · click a choice to take it":
    "Flechas: cruceta · Intro, Espacio o X: A · Esc o Z: B (índice) · S / A: marcar una opción · clic en una opción para tomarla",
  "Text set in": "Texto en", "Books stay on your computer: nothing is uploaded.":
    "Los libros se quedan en tu ordenador: no se sube nada.",
  "Play an example…": "Jugar un ejemplo…", "Can't open this book": "No se puede abrir este libro",
  "This book needs a newer NekoReader\n{0}": "Este libro necesita un NekoReader más nuevo\n{0}",
  "No book in these files (.cyoa or .json).": "No hay ningún libro en estos archivos (.cyoa o .json).",
  "You will lose the progress of this adventure.\nYour marks and endings found are kept.":
    "Perderás el progreso de esta aventura.\nTus marcas y finales se conservan.",
  "Loading…": "Cargando…",
  "Write a book in eVenture Studio": "Escribe un libro en eVenture Studio",
};

/** @brief The page's state. */
const state = {
  M: null,              // the Emscripten module
  themes: [],           // the reader core's built-in themes: { name, bg, fg, accent, paper }
  families: {},         // font family -> [regular, italic, bold, bold-italic] paths
  settings: { theme: "Nord", font: "Crimson Pro", size: 1, spacing: 1, lang: "en", paper: {} },
  bookKey: "",          // localStorage key of the open book's save
  lastSave: "",
  toc: null,            // { rows: [...], sel } while the contents show
  message: null,        // { ok, cancel } while a message shows
  animating: false,
  frame: 0,
  imageData: null,
};

/**
 * @brief An interface string in the chosen language.
 * @param {string} text English text.
 * @param {...string} args Values for {0}, {1}…
 * @returns {string}
 */
function tr(text, ...args) {
  let out = state.settings.lang === "es" && ES[text] ? ES[text] : text;
  args.forEach((a, i) => { out = out.replace(`{${i}}`, a); });
  return out;
}

/** @brief Write the interface strings into the page (data-i18n elements, the selects' options). */
function applyLanguage() {
  document.documentElement.lang = state.settings.lang;
  for (const el of document.querySelectorAll("[data-i18n]")) el.textContent = tr(el.dataset.i18n);
  fillSelect("size", ["Small", "Medium", "Large"].map(tr), state.settings.size);
  fillSelect("spacing", ["Compact", "Normal", "Relaxed"].map(tr), state.settings.spacing);
  fillSelect("paper", paperLabels(), paperLevel());
  fillSelect("lang", ["English", "Español"], state.settings.lang === "es" ? 1 : 0);
  document.getElementById("examples").options[0].textContent = tr("Play an example…");
}

/**
 * @brief Replace a select's options.
 * @param {string} id Element id.
 * @param {string[]} labels Option labels (values are their indices).
 * @param {number} selected Index selected.
 */
function fillSelect(id, labels, selected) {
  const el = document.getElementById(id);
  el.replaceChildren(...labels.map((l, i) => new Option(l, String(i), false, i === selected)));
}

/* ------------------------------------------------------------------ */
/* the C side                                                           */
/* ------------------------------------------------------------------ */

/**
 * @brief Call a miaweb.c export.
 * @param {string} name Function name without the underscore.
 * @param {string} ret "number", "string" or null.
 * @param {Array} args Arguments (strings are passed as C strings).
 */
function C(name, ret, args = []) {
  const types = args.map((a) => (typeof a === "string" ? "string" : "number"));
  return state.M.ccall(name, ret, types, args);
}

/* ------------------------------------------------------------------ */
/* settings: themes, fonts                                              */
/* ------------------------------------------------------------------ */

/**
 * @brief main.c font_name(): "CrimsonPro-BoldItalic.ttf" -> ["Crimson Pro", 3].
 * @param {string} file
 * @returns {[string, number]} Family and style (0 regular, 1 italic, 2 bold, 3 bold-italic).
 */
function fontName(file) {
  const suffixes = [["BoldItalic", 3], ["BoldIt", 3], ["Bold-Italic", 3], ["Bold", 2], ["Italic", 1], ["It", 1], ["Regular", 0]];
  let base = file.replace(/\.[^.]*$/, ""), style = 0;
  const dash = base.indexOf("-");
  if (dash >= 0) {
    const tail = base.slice(dash + 1).toLowerCase();
    const hit = suffixes.find(([s]) => s.toLowerCase() === tail);
    if (hit) { style = hit[1]; base = base.slice(0, dash); }
  }
  let family = "";
  for (let i = 0; i < base.length; i++) {
    const ch = base[i];
    if (i && /[A-Z]/.test(ch) && /[a-z]/.test(base[i - 1])) family += " ";
    family += ch === "_" ? " " : ch;
  }
  return [family, style];
}

/** @brief main.c fonts_load(): the reader core's built-in fonts as families, each with its four style files. */
function loadFonts() {
  const fams = {};
  for (let i = 0, n = C("mw_font_count", "number"); i < n; i++) {
    const f = C("mw_font_file", "string", [i]);
    const [family, style] = fontName(f);
    (fams[family] ||= ["", "", "", ""])[style] = f;
  }
  for (const files of Object.values(fams)) if (!files[0]) files[0] = files.find(Boolean);
  state.families = Object.fromEntries(Object.entries(fams).sort(([a], [b]) => a.localeCompare(b)));
}

/** @brief The reader core's built-in themes (main.c themes_load(), sorted by name). */
function loadThemes() {
  const M = state.M, out = M._malloc(16), themes = [];
  for (let i = 0, n = C("mw_theme_count", "number"); i < n; i++) {
    const name = M.UTF8ToString(C("mw_theme", "number", [i, out, out + 4, out + 8, out + 12]));
    const [bg, fg, accent, paper] = M.HEAP32.subarray(out >> 2, (out >> 2) + 4);
    themes.push({ name, bg: bg >>> 0, fg: fg >>> 0, accent: accent >>> 0, paper });
  }
  M._free(out);
  return themes;
}

/** @brief The theme chosen. */
function currentTheme() {
  return state.themes.find((t) => t.name.toLowerCase() === String(state.settings.theme).toLowerCase())
    || state.themes.find((t) => t.name === "Nord") || state.themes[0];
}

/** @brief main.c paper_level(): the reader's Pictures Paper for the theme, else the theme's own. */
function paperLevel() {
  const own = state.settings.paper[state.settings.theme];
  return own !== undefined ? own : currentTheme()?.paper ?? 2;
}

/** @brief Hand the settings to the reader (fonts, geometry, theme, labels) and save them. */
function applySettings() {
  const s = state.settings;
  const files = state.families[s.font] || Object.values(state.families)[0];
  C("mw_fonts", "number", [...files, TEXT_PX[s.size]]);
  C("mw_geometry", null, [s.spacing, ART_PAPER[paperLevel()]]);
  const t = currentTheme();
  const bg = t.bg;
  C("mw_theme_set", null, [t.bg, t.fg, t.accent]);
  C("mw_language", null, [s.lang]);
  document.body.style.setProperty("--page", `#${bg.toString(16).padStart(6, "0")}`);
  localStorage.setItem(SETTINGS_KEY, JSON.stringify(s));
  draw();
}

/** @brief Fill the settings controls and wire them. */
function setupControls() {
  const s = state.settings;
  fillSelect("theme", state.themes.map((t) => t.name), Math.max(0, state.themes.indexOf(currentTheme())));
  const fams = Object.keys(state.families);
  fillSelect("font", fams, Math.max(0, fams.indexOf(s.font)));
  applyLanguage();
  const on = (id, fn) => document.getElementById(id).addEventListener("change", (e) => { fn(e.target); applySettings(); });
  on("theme", (el) => { s.theme = state.themes[+el.value].name; fillSelect("paper", paperLabels(), paperLevel()); });
  on("font", (el) => { s.font = fams[+el.value]; });
  on("size", (el) => { s.size = +el.value; });
  on("spacing", (el) => { s.spacing = +el.value; });
  on("paper", (el) => { s.paper[s.theme] = +el.value; });
  on("lang", (el) => { s.lang = el.value === "1" ? "es" : "en"; applyLanguage(); });
  for (const id of ["theme", "font", "size", "spacing", "paper", "lang"]) // keys go to the book, not the select
    document.getElementById(id).addEventListener("change", (e) => e.target.blur());
}

/** @brief The Pictures Paper labels in the chosen language (main.c S_SOFT, S_MID, S_NORMAL). */
function paperLabels() {
  return state.settings.lang === "es" ? ["Suave", "Medio", "Normal"] : ["Soft", "Medium", "Normal"];
}

/* ------------------------------------------------------------------ */
/* books                                                                */
/* ------------------------------------------------------------------ */

/** @brief Empty the virtual folder the book lives in. */
function clearBookDir() {
  const FS = state.M.FS;
  const rm = (path) => {
    for (const name of FS.readdir(path)) {
      if (name === "." || name === "..") continue;
      const p = `${path}/${name}`;
      if (FS.isDir(FS.stat(p).mode)) { rm(p); FS.rmdir(p); } else FS.unlink(p);
    }
  };
  if (FS.analyzePath(BOOK_DIR).exists) rm(BOOK_DIR); else FS.mkdir(BOOK_DIR);
}

/**
 * @brief Write a file into the book's folder, making its sub-folders.
 * @param {string} rel Path relative to the book's folder.
 * @param {Uint8Array} data
 */
function writeBookFile(rel, data) {
  const FS = state.M.FS;
  const parts = rel.split("/").filter((p) => p && p !== "." && p !== "..");
  let dir = BOOK_DIR;
  for (const p of parts.slice(0, -1)) {
    dir += `/${p}`;
    if (!FS.analyzePath(dir).exists) FS.mkdir(dir);
  }
  FS.writeFile(`${dir}/${parts[parts.length - 1]}`, data);
}

/**
 * @brief Open a book from files: the first .cyoa / .json is the book, the others may be its
 *        pictures. A ZIP .cyoa carries its own; a plain-JSON book names each one ("images/12.jpg")
 *        and keeps it in <book>_img/ (the creator's cyoa_creator.py write_temp()): each is
 *        written where the loader reads it, found by its path beside the book, else by its name.
 * @param {{path: string, file: File}[]} entries Files with their paths ("folder/x_img/1.png" or "1.png").
 */
async function openFiles(entries) {
  const book = entries.find((e) => /\.(cyoa|json)$/i.test(e.path));
  if (!book) { showMessage(tr("No book in these files (.cyoa or .json).")); return; }
  const data = new Uint8Array(await book.file.arrayBuffer());
  let nodes = {};
  try { nodes = JSON.parse(new TextDecoder().decode(data)).nodes || {}; } catch { /* a ZIP package */ }
  const dir = book.path.includes("/") ? book.path.slice(0, book.path.lastIndexOf("/") + 1) : "";
  const byPath = new Map(entries.map((e) => [e.path, e]));
  const byName = new Map(entries.map((e) => [e.file.name, e]));
  clearBookDir();
  Pictures.clear();
  for (const node of Object.values(nodes)) {
    const rel = node && node.image;
    if (typeof rel !== "string" || !rel || rel.startsWith("/") || rel.split("/").includes("..")) continue;
    const pic = byPath.get(dir + rel) || byName.get(rel.split("/").pop());
    if (pic && pic !== book) writeBookFile(rel, new Uint8Array(await pic.file.arrayBuffer()));
  }
  writeBookFile(book.file.name, data);
  openBook(book.file.name);
}

/**
 * @brief Open the book written in the virtual folder, continuing its save.
 * @param {string} name File name in BOOK_DIR.
 */
function openBook(name) {
  closeToc();
  const err = C("mw_open", "string", [`${BOOK_DIR}/${name}`]);
  const opened = !err;
  document.getElementById("welcome").classList.toggle("hidden", opened);
  for (const id of ["contents", "restart"]) document.getElementById(id).disabled = !opened;
  if (!opened) {
    const newer = "Needs a newer NekoReader: ";
    showMessage(err.startsWith(newer) ? tr("This book needs a newer NekoReader\n{0}", err.slice(newer.length))
                                      : `${tr("Can't open this book")}\n${err}`);
    state.bookKey = "";
    return;
  }
  state.bookKey = SAVE_PREFIX + name;
  const saved = localStorage.getItem(state.bookKey);
  if (saved) C("mw_restore", "number", [saved]);
  state.lastSave = C("mw_save", "string");
  document.title = `${C("mw_title", "string") || name} · eVenture`;
  draw();
  document.getElementById("canvas").focus();
}

/**
 * @brief Open one of the example books shipped with the page.
 * @param {string} file Its name in books/.
 */
async function openExample(file) {
  const res = await fetch(`books/${encodeURIComponent(file)}`);
  if (!res.ok) return;
  clearBookDir();
  Pictures.clear();
  writeBookFile(file, new Uint8Array(await res.arrayBuffer()));
  openBook(file);
}

/** @brief Keep the adventure in localStorage when it changed. */
function saveProgress() {
  if (!state.bookKey) return;
  const text = C("mw_save", "string");
  if (text && text !== state.lastSave) {
    localStorage.setItem(state.bookKey, text);
    state.lastSave = text;
  }
}

/* ------------------------------------------------------------------ */
/* drawing                                                              */
/* ------------------------------------------------------------------ */

/** @brief Draw the screen now, and every frame while it moves. */
function draw() {
  if (!state.M || state.frame) return;
  state.frame = requestAnimationFrame(() => {
    state.frame = 0;
    const moving = C("mw_draw", "number", [performance.now() >>> 0]);
    blit();
    if (moving) draw();
    else saveProgress(); // an event's fade may have moved the story on
  });
}

/** @brief Copy the C screen (0xXXRRGGBB) to the canvas. */
function blit() {
  const M = state.M;
  const ctx = document.getElementById("canvas").getContext("2d");
  state.imageData ||= ctx.createImageData(SCREEN_W, SCREEN_H);
  const src = M.HEAPU32.subarray(C("mw_pixels", "number") >> 2, (C("mw_pixels", "number") >> 2) + SCREEN_W * SCREEN_H);
  const dst = new Uint32Array(state.imageData.data.buffer);
  for (let i = 0; i < src.length; i++) {
    const p = src[i];
    dst[i] = 0xff000000 | (p & 0xff) << 16 | (p & 0xff00) | (p >>> 16 & 0xff);
  }
  ctx.putImageData(state.imageData, 0, 0);
}

/** @brief Scale the screen to the largest whole multiple that fits (pixel-perfect), else fit it. */
function fitScreen() {
  const stage = document.getElementById("stage");
  const help = document.getElementById("help");
  const w = stage.clientWidth, h = stage.clientHeight - help.offsetHeight - 8;
  const fit = Math.min(w / SCREEN_W, h / SCREEN_H);
  const k = fit >= 1 ? Math.floor(fit) : fit;
  const el = document.getElementById("screen");
  el.style.width = `${Math.floor(SCREEN_W * k)}px`;
  el.style.height = `${Math.floor(SCREEN_H * k)}px`;
  el.classList.toggle("pixelated", fit >= 1);
  el.style.fontSize = `${15 * k}px`; // the contents and messages grow with the screen
}

/* ------------------------------------------------------------------ */
/* input                                                                */
/* ------------------------------------------------------------------ */

/**
 * @brief A console button: to the contents or the message when they show, else to the reader.
 * @param {number} b BTN.*
 */
function press(b) {
  if (state.message) {
    if (b === BTN.A) closeMessage(true);
    else if (b === BTN.B) closeMessage(false);
    return;
  }
  if (state.toc) { tocButton(b); return; }
  if (!state.bookKey) return;
  if (C("mw_button", "number", [b, performance.now() >>> 0])) openToc();
  saveProgress();
  draw();
}

/** Keyboard keys -> buttons (the creator's X / Z / S / A, plus Enter, Space, Esc). */
const KEYS = {
  ArrowUp: BTN.UP, ArrowDown: BTN.DOWN, ArrowLeft: BTN.LEFT, ArrowRight: BTN.RIGHT,
  Enter: BTN.A, " ": BTN.A, x: BTN.A, X: BTN.A, Escape: BTN.B, Backspace: BTN.B, z: BTN.B, Z: BTN.B,
  s: BTN.X, S: BTN.X, a: BTN.Y, A: BTN.Y,
};

/** @brief Keys, when no form control has the focus. */
function onKey(e) {
  if (e.ctrlKey || e.metaKey || e.altKey) return;
  if (e.target instanceof HTMLSelectElement || e.target instanceof HTMLButtonElement && e.key !== "Escape") {
    if (e.key === "Enter" || e.key === " ") return;
  }
  const b = KEYS[e.key];
  if (b === undefined) return;
  e.preventDefault();
  press(b);
}

/**
 * @brief A click on the screen: the contents row, or the page (a choice, else page on / back).
 * @param {MouseEvent} e
 */
function onClick(e) {
  if (state.toc || state.message || !state.bookKey) return;
  const r = e.currentTarget.getBoundingClientRect();
  const x = Math.floor((e.clientX - r.left) * SCREEN_W / r.width), y = Math.floor((e.clientY - r.top) * SCREEN_H / r.height);
  if (C("mw_click", "number", [x, y, performance.now() >>> 0])) openToc();
  saveProgress();
  draw();
}

/** @brief The mouse wheel scrolls the node by lines. */
function onWheel(e) {
  if (state.toc || state.message || !state.bookKey) return;
  e.preventDefault();
  C("mw_scroll", null, [Math.sign(e.deltaY) * 3, performance.now() >>> 0]);
  draw();
}

/** Standard gamepad buttons -> console buttons (A is the right face button, as on the console). */
const PAD = { 1: BTN.A, 0: BTN.B, 3: BTN.X, 2: BTN.Y, 9: BTN.START, 12: BTN.UP, 13: BTN.DOWN, 14: BTN.LEFT, 15: BTN.RIGHT };
const padHeld = {};

/** @brief Poll the gamepads: a press on the way down, the D-pad repeating while held. */
function pollPads(now) {
  for (const pad of navigator.getGamepads ? navigator.getGamepads() : []) {
    if (!pad) continue;
    for (const [i, b] of Object.entries(PAD)) {
      const down = pad.buttons[i]?.pressed;
      const key = `${pad.index}:${i}`;
      if (!down) { delete padHeld[key]; continue; }
      const held = padHeld[key];
      if (held === undefined) { padHeld[key] = now + 300; press(b); }
      else if (b <= BTN.RIGHT && now >= held) { padHeld[key] = now + 80; press(b); }
    }
  }
  requestAnimationFrame(pollPads);
}

/* ------------------------------------------------------------------ */
/* the contents (main.c toc_open / toc_button)                          */
/* ------------------------------------------------------------------ */

/** @brief Open the contents on the special page being read, else "Back to the Adventure". */
function openToc() {
  const M = state.M;
  const buf = M._malloc(64 * 4);
  const n = C("mw_contents", "number", [buf, 64]);
  const rows = Array.from(M.HEAP32.subarray(buf >> 2, (buf >> 2) + n));
  M._free(buf);
  if (!n) return;
  const ref = C("mw_reference", "number");
  state.toc = { rows, sel: Math.max(0, rows.indexOf(ref >= 0 ? ref : ROW_BACK)) };
  renderToc();
  document.getElementById("toc").classList.remove("hidden");
}

/** @brief Close the contents. */
function closeToc() {
  state.toc = null;
  document.getElementById("toc").classList.add("hidden");
}

/** @brief Draw the contents rows, the selected one as a pill. */
function renderToc() {
  const ul = document.getElementById("toc-rows");
  ul.replaceChildren(...state.toc.rows.map((ch, i) => {
    const li = document.createElement("li");
    li.textContent = ch === ROW_BACK ? tr("Back to the Adventure") : C("mw_special_title", "string", [ch]);
    li.classList.toggle("sel", i === state.toc.sel);
    li.addEventListener("click", () => { state.toc.sel = i; tocButton(BTN.A); });
    return li;
  }));
}

/**
 * @brief A press in the contents.
 * @param {number} b BTN.*
 */
function tocButton(b) {
  const t = state.toc, n = t.rows.length;
  if (b === BTN.UP) t.sel = (t.sel + n - 1) % n;
  else if (b === BTN.DOWN) t.sel = (t.sel + 1) % n;
  else if (b === BTN.LEFT) t.sel = Math.max(0, t.sel - 8);
  else if (b === BTN.RIGHT) t.sel = Math.min(n - 1, t.sel + 8);
  else if (b === BTN.B || b === BTN.START) { closeToc(); return; }
  else if (b === BTN.A) {
    const ch = t.rows[t.sel];
    closeToc();
    if (ch !== ROW_BACK) C("mw_open_reference", null, [ch]);
    else if (C("mw_reference", "number") >= 0) C("mw_button", "number", [BTN.B, performance.now() >>> 0]);
    saveProgress();
    draw();
    return;
  }
  renderToc();
}

/* ------------------------------------------------------------------ */
/* messages                                                             */
/* ------------------------------------------------------------------ */

/**
 * @brief A message over the screen; with onOk, a question (A / OK confirms, B / Cancel goes back).
 * @param {string} text
 * @param {Function} [onOk]
 */
function showMessage(text, onOk) {
  state.message = { onOk };
  document.getElementById("message-text").textContent = text;
  document.getElementById("message-cancel").textContent = tr("Cancel");
  document.getElementById("message-cancel").classList.toggle("hidden", !onOk);
  document.getElementById("message").classList.remove("hidden");
}

/**
 * @brief Close the message.
 * @param {boolean} ok Confirmed.
 */
function closeMessage(ok) {
  const m = state.message;
  state.message = null;
  document.getElementById("message").classList.add("hidden");
  if (ok && m?.onOk) m.onOk();
  document.getElementById("canvas").focus();
}

/* ------------------------------------------------------------------ */
/* files: the picker and drag & drop                                    */
/* ------------------------------------------------------------------ */

/**
 * @brief Every file of a dropped item, folders walked, with its path.
 * @param {FileSystemEntry} entry
 * @param {{path: string, file: File}[]} out
 */
async function walkEntry(entry, out) {
  if (entry.isFile) {
    const file = await new Promise((ok, bad) => entry.file(ok, bad));
    out.push({ path: entry.fullPath.replace(/^\//, ""), file });
  } else if (entry.isDirectory) {
    const reader = entry.createReader();
    for (;;) {
      const batch = await new Promise((ok, bad) => reader.readEntries(ok, bad));
      if (!batch.length) break;
      for (const e of batch) await walkEntry(e, out);
    }
  }
}

/** @brief Drop files or a folder on the page. */
async function onDrop(e) {
  e.preventDefault();
  const entries = [];
  const items = [...(e.dataTransfer.items || [])].map((i) => i.webkitGetAsEntry?.()).filter(Boolean);
  if (items.length) for (const it of items) await walkEntry(it, entries);
  else for (const f of e.dataTransfer.files) entries.push({ path: f.name, file: f });
  if (entries.length) openFiles(entries);
}

/* ------------------------------------------------------------------ */
/* start                                                                */
/* ------------------------------------------------------------------ */

/** @brief Load the reader, the themes, the settings and the examples, and wire the page. */
async function main() {
  try {
    Object.assign(state.settings, JSON.parse(localStorage.getItem(SETTINGS_KEY) || "{}"));
  } catch { /* keep the defaults */ }
  const onReady = () => { C("mw_pictures_changed", null); draw(); };
  const [M, examples] = await Promise.all([
    MiaWeb({ webPicture: Pictures.handler(() => state.M, onReady) }),
    fetch("books/index.json").then((r) => (r.ok ? r.json() : [])).catch(() => []),
  ]);
  state.M = M;
  C("mw_init", "number");
  state.themes = loadThemes();
  loadFonts();
  if (!state.families[state.settings.font]) state.settings.font = "Crimson Pro";
  if (!state.themes.some((t) => t.name === state.settings.theme)) state.settings.theme = state.themes[0].name;

  const ex = document.getElementById("examples");
  ex.replaceChildren(new Option("", ""), ...examples.map((f) => new Option(f.replace(/\.cyoa$/i, ""), f)));
  ex.addEventListener("change", () => { if (ex.value) openExample(ex.value); ex.value = ""; ex.blur(); });
  setupControls();
  applySettings();

  const file = document.getElementById("file");
  document.getElementById("open").addEventListener("click", () => file.click());
  file.addEventListener("change", () => {
    const entries = [...file.files].map((f) => ({ path: f.name, file: f }));
    file.value = "";
    if (entries.length) openFiles(entries);
  });
  document.getElementById("contents").addEventListener("click", (e) => { e.target.blur(); press(BTN.START); });
  document.getElementById("restart").addEventListener("click", (e) => {
    e.target.blur();
    showMessage(tr("You will lose the progress of this adventure.\nYour marks and endings found are kept."), () => {
      C("mw_restart", null);
      saveProgress();
      draw();
    });
  });
  document.getElementById("fullscreen").addEventListener("click", (e) => {
    e.target.blur();
    if (document.fullscreenElement) document.exitFullscreen(); else document.getElementById("stage").requestFullscreen();
  });
  document.getElementById("message-ok").addEventListener("click", () => closeMessage(true));
  document.getElementById("message-cancel").addEventListener("click", () => closeMessage(false));
  const canvas = document.getElementById("canvas");
  canvas.addEventListener("click", onClick);
  canvas.addEventListener("wheel", onWheel, { passive: false });
  document.addEventListener("keydown", onKey);
  document.addEventListener("dragover", (e) => e.preventDefault());
  document.addEventListener("drop", onDrop);
  window.addEventListener("resize", fitScreen);
  document.addEventListener("fullscreenchange", fitScreen);
  fitScreen();
  requestAnimationFrame(pollPads);
}

main();
