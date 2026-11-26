/**
 * @file studio-page.js
 * @brief The browser's side of eVenture Studio (studio.js, the C program built with Emscripten):
 *        the canvas, file pickers (Module.pickFile), downloads after a save (Module.downloadFile),
 *        books dropped on the page, and the picture decoder (pictures.js).
 *
 * A book opened here is copied into the program's virtual file system (/upload), with the
 * pictures picked or dropped with it under <book>_img/ as the creator keeps them; saving
 * offers the file as a download. Nothing leaves the computer.
 */
"use strict";

/**
 * @brief Copy files into /upload: the first .cyoa / .json is the book, the others go to <book>_img/.
 * @param {{path: string, file: File}[]} entries Files with their paths in a dropped folder ("x/x_img/1.png").
 * @returns {Promise<string>} The book's path, or "" when there is none.
 */
async function storeFiles(entries) {
  const FS = Module.FS;
  const book = entries.find((e) => /\.(cyoa|json)$/i.test(e.file.name));
  if (!book) return "";
  const stem = book.file.name.replace(/\.[^.]*$/, "");
  const mk = (d) => { if (!FS.analyzePath(d).exists) FS.mkdir(d); };
  mk("/upload");
  const dir = `/upload/${Date.now()}`; // a new folder each time: no stale pictures
  mk(dir);
  mk(`${dir}/${stem}_img`);
  for (const e of entries) {
    const data = new Uint8Array(await e.file.arrayBuffer());
    FS.writeFile(e === book ? `${dir}/${book.file.name}` : `${dir}/${stem}_img/${e.file.name}`, data);
  }
  return `${dir}/${book.file.name}`;
}

/**
 * @brief Copy a picture into /upload and hand it to Studio (studio_picture_path(): it goes to the
 *        node shown, or the one the "Picture" buttons were pressed for).
 * @param {Blob} blob The picture.
 * @param {string} name A file name (its extension says the kind).
 */
async function givePicture(blob, name) {
  const FS = Module.FS, dir = `/upload/pic-${Date.now()}`;
  if (!FS.analyzePath("/upload").exists) FS.mkdir("/upload");
  FS.mkdir(dir);
  FS.writeFile(`${dir}/${name}`, new Uint8Array(await blob.arrayBuffer()));
  Module.ccall("studio_picture_path", null, ["string"], [`${dir}/${name}`]);
}

/** @brief A picture's file name for a blob of a MIME type ("image/png" -> "picture.png"). */
const pictureName = (type) => `picture.${(type.split("/")[1] || "png").replace("jpeg", "jpg")}`;

/**
 * @brief Every file of a dropped item, folders walked.
 * @param {FileSystemEntry} entry
 * @param {{path: string, file: File}[]} out
 */
async function walk(entry, out) {
  if (entry.isFile) out.push({ path: entry.fullPath, file: await new Promise((ok, bad) => entry.file(ok, bad)) });
  else if (entry.isDirectory) {
    const reader = entry.createReader();
    for (let batch; (batch = await new Promise((ok, bad) => reader.readEntries(ok, bad))).length;)
      for (const e of batch) await walk(e, out);
  }
}

var Module = {
  canvas: document.getElementById("canvas"),
  /** @brief Called by C when the program runs: hide "Loading…". */
  onRuntimeInitialized() { document.getElementById("loading").remove(); },
  print: (t) => console.log(t),
  printErr: (t) => console.warn(t),
  /**
   * @brief platform.c plat_open_dialog(): the browser's file picker; the book (and its
   *        pictures, picked together) go into the virtual file system, then plat_web_picked().
   * @param {string} accept ".cyoa,.json"
   */
  pickFile(accept) {
    const books = accept.includes(".cyoa"); // a book (with its pictures), else one picture
    const input = document.createElement("input");
    input.type = "file";
    input.multiple = books;
    input.accept = books ? `${accept},image/*` : "image/*";
    let done = false;
    const answer = (path) => { if (!done) { done = true; Module.ccall("plat_web_picked", null, ["string"], [path]); } };
    input.addEventListener("change", async () => {
      if (books) { answer(await storeFiles([...input.files].map((f) => ({ path: f.name, file: f })))); return; }
      const f = input.files[0];
      if (!f) { answer(""); return; }
      const dir = `/upload/pic-${Date.now()}`, FS = Module.FS;
      if (!FS.analyzePath("/upload").exists) FS.mkdir("/upload");
      FS.mkdir(dir);
      FS.writeFile(`${dir}/${f.name}`, new Uint8Array(await f.arrayBuffer()));
      answer(`${dir}/${f.name}`);
    });
    input.addEventListener("cancel", () => answer(""));
    input.click();
  },
  /** @brief platform.c plat_clipboard_picture(): the browser's clipboard (it may ask for permission). */
  async pastePicture() {
    try {
      for (const item of await navigator.clipboard.read()) {
        const type = item.types.find((t) => t.startsWith("image/"));
        if (type) { await givePicture(await item.getType(type), pictureName(type)); return; }
      }
      console.warn("no picture in the clipboard");
    } catch (e) {
      console.warn("clipboard:", e.message, "(Ctrl+V on the page works too)");
    }
  },
  /**
   * @brief platform.c plat_saved(): offer a file of the virtual file system as a download.
   * @param {string} path
   */
  downloadFile(path) {
    const data = Module.FS.readFile(path);
    const a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([data]));
    a.download = path.split("/").pop();
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  },
  webPicture: Pictures.handler(() => Module, () => Module.ccall("mw_pictures_changed", null, [], [])),
};

document.addEventListener("dragover", (e) => e.preventDefault());
document.addEventListener("drop", async (e) => {
  e.preventDefault();
  const entries = [];
  for (const item of e.dataTransfer.items || []) {
    const entry = item.webkitGetAsEntry?.();
    if (entry) await walk(entry, entries);
  }
  const path = await storeFiles(entries);
  if (path) Module.ccall("studio_open_path", null, ["string"], [path]);
  else { // no book: a picture for the node shown
    const pic = entries.find((e) => e.file.type.startsWith("image/"));
    if (pic) await givePicture(pic.file, pic.file.name);
  }
});

// The keyboard. SDL listens to the window's keys and turns keypress events into text; two things
// get past it: text the browser composes (an accent typed with a dead key in Firefox, an IME),
// which only an editable element receives, and the clipboard, because SDL cancels every key
// pressed with Ctrl, which stops the browser's copy / cut / paste. So a hidden textarea keeps the
// keyboard focus (its keys still reach SDL), what lands in it is typed into the field being
// edited, and Ctrl / Cmd + C, X, V keep the browser's own action.
const keys = document.getElementById("keys");
const focusKeys = () => { if (document.activeElement !== keys) keys.focus({ preventScroll: true }); };
Module.canvas.addEventListener("pointerdown", () => setTimeout(focusKeys, 0));
window.addEventListener("focus", () => setTimeout(focusKeys, 0));
/** @brief Type what the textarea received (SDL's keypress text never gets there) and empty it. */
function flushKeys() {
  const text = keys.value.replace(/[\r\n\t]/g, "");
  keys.value = "";
  if (text) Module.ccall("studio_type_text", null, ["string"], [text]);
}
keys.addEventListener("input", (e) => { if (!e.isComposing) flushKeys(); });
keys.addEventListener("compositionend", () => setTimeout(flushKeys, 0));
window.addEventListener("keydown", (e) => {
  if ((e.ctrlKey || e.metaKey) && !e.altKey && ["c", "x", "v"].includes(e.key.toLowerCase()))
    e.preventDefault = () => {}; // SDL still sees the key (ImGui cuts on Ctrl+X); the browser copies / pastes
}, true);
/** @brief Copy / cut: the selection of the field being edited (ImGui deletes it itself on a cut). */
const copySelection = (e) => {
  const text = Module.ccall("studio_selected_text", "string", [], []);
  if (text) { e.clipboardData.setData("text/plain", text); e.preventDefault(); }
};
document.addEventListener("copy", copySelection);
document.addEventListener("cut", copySelection);

// Ctrl+V: SDL can't reach the browser's clipboard, so a paste goes in here: a picture to the node
// shown, text kept for ImGui's own Ctrl+V (the key reaches it in the next frame, after this event).
document.addEventListener("paste", async (e) => {
  const file = [...(e.clipboardData?.files || [])].find((f) => f.type.startsWith("image/"));
  if (file) { e.preventDefault(); await givePicture(file, pictureName(file.type)); return; }
  const text = e.clipboardData?.getData("text/plain");
  if (text) { e.preventDefault(); Module.ccall("studio_clipboard_text", null, ["string"], [text]); }
});
