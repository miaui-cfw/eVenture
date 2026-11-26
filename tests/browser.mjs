/**
 * @file browser.mjs
 * @brief Drives the built page in headless Chromium over the DevTools protocol (Node 22's
 *        WebSocket, nothing to install): plays a button script through the WebAssembly reader
 *        with the clock play.c uses and prints the same hashes, then saves screenshots.
 *
 * Usage: node browser.mjs URL SCRIPT SHOT_DIR [BOOK]
 *        BOOK: an example in books/ (default The House on Hollow Lane.cyoa), or files under
 *        URL/testbook/ separated by ',' ("Test.cyoa,Test_img/2.png"), opened as if dropped.
 *        (Chromium must listen on --remote-debugging-port=9333)
 */
import { writeFileSync } from "node:fs";

const [url, script, shots, book = "The House on Hollow Lane.cyoa"] = process.argv.slice(2);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

/** @brief The first page target's DevTools socket, with a promise-based send(). */
async function connect() {
  let targets = [];
  for (let i = 0; i < 50 && !targets.length; i++) {
    try { targets = (await (await fetch("http://127.0.0.1:9333/json")).json()).filter((t) => t.type === "page"); }
    catch { await sleep(200); }
  }
  const ws = new WebSocket(targets[0].webSocketDebuggerUrl);
  await new Promise((r) => ws.addEventListener("open", r));
  let id = 0;
  const pending = new Map();
  ws.addEventListener("message", (m) => {
    const msg = JSON.parse(m.data);
    if (msg.id && pending.has(msg.id)) { pending.get(msg.id)(msg); pending.delete(msg.id); }
    if (msg.method === "Runtime.consoleAPICalled") console.error("page:", msg.params.args.map((a) => a.value).join(" "));
    if (msg.method === "Runtime.exceptionThrown") console.error("page exception:", msg.params.exceptionDetails.exception?.description);
  });
  const send = (method, params = {}) => new Promise((r) => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  return { ws, send };
}

const { ws, send } = await connect();
await send("Runtime.enable");
await send("Page.enable");
await send("Emulation.setDeviceMetricsOverride", { width: 1400, height: 1100, deviceScaleFactor: 1, mobile: false });
await send("Page.navigate", { url });
/** @brief Evaluate an expression in the page (awaiting promises). */
const evaluate = async (expression) => {
  const r = await send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
  if (r.result?.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description);
  return r.result?.result?.value;
};
for (let i = 0; i < 100 && !(await evaluate("typeof state !== 'undefined' && !!state.M && state.themes.length > 0")); i++) await sleep(100);
/** @brief A PNG of the page. */
const shot = async (name) => {
  await sleep(300);
  const r = await send("Page.captureScreenshot", { format: "png" });
  writeFileSync(`${shots}/${name}.png`, Buffer.from(r.result.data, "base64"));
};
await shot("1-welcome");
const files = book.split(",");
const open = files.length > 1
  ? `(async () => openFiles(await Promise.all(${JSON.stringify(files)}.map(async (p) =>
      ({ path: p, file: new File([await (await fetch("testbook/" + p)).blob()], p.split("/").pop()) })))))()`
  : `openExample(${JSON.stringify(book)})`;
await evaluate(open);
await shot("2-book");
const bookFile = files[0].split("/").pop();

// the script, as play.c plays it: a fixed clock, animations let finish
const out = await evaluate(`(async () => {
  const hash = () => {
    const M = state.M, p = C("mw_pixels", "number");
    const px = M.HEAPU8.subarray(p, p + 640 * 480 * 4);
    let h = 0x811c9dc5;
    for (let i = 0; i < px.length; i++) if (i % 4 !== 3) h = Math.imul(h ^ px[i], 16777619) >>> 0;
    return h.toString(16).padStart(8, "0");
  };
  const keys = "UDLRABXYS", lines = [];
  let now = 1000;
  const settle = async () => { // a picture's first draw starts its decode: draw again once it is ready
    C("mw_draw", "number", [now]);
    await new Promise((r) => setTimeout(r, 150));
    C("mw_draw", "number", [now]);
  };
  C("mw_open", "string", ["/book/" + ${JSON.stringify(bookFile)}]);
  await settle();
  lines.push("start " + hash());
  for (const c of ${JSON.stringify(script)}) {
    const contents = C("mw_button", "number", [keys.indexOf(c), now]);
    now += 5000;
    await settle();
    lines.push(c + (contents ? " contents" : "") + " " + hash());
  }
  lines.push("--- save", C("mw_save", "string"));
  return lines.join("\\n");
})()`);
process.stdout.write(out);
await evaluate("blit()");
const last = await evaluate("document.getElementById('canvas').toDataURL('image/png')");
writeFileSync(`${shots}/script-end.png`, Buffer.from(last.split(",")[1], "base64"));
// back to a page from the start for the screenshots of the controls
await evaluate(`localStorage.clear()`);
await evaluate(open);
await evaluate("press(BTN.A); press(BTN.DOWN)");
await shot("3-choices");
await evaluate("press(BTN.START)");
await shot("4-contents");
ws.close();
