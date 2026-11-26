/**
 * @file pictures.js
 * @brief The browser's picture decoder for the reader core (core/picture_web.c), shared by the
 *        reader page and Studio: picture bytes asked for by the C side are decoded once with
 *        createImageBitmap, kept as RGBA (the latest few), and copied into C memory when asked
 *        again. The first ask starts the decode and gets 0; onReady() redraws when it ends.
 */
"use strict";

const Pictures = (() => {
  const KEPT = 8; // decoded pictures kept here (the C side keeps its own 4)
  const cache = new Map(); // bytes key -> { w, h, data } | null (decoding) | "bad"

  /**
   * @brief FNV-1a of picture bytes (the key of a decoded picture).
   * @param {Uint8Array} bytes
   * @returns {string}
   */
  function key(bytes) {
    let h = 0x811c9dc5;
    for (let i = 0; i < bytes.length; i++) h = Math.imul(h ^ bytes[i], 16777619) >>> 0;
    return `${h.toString(16)}:${bytes.length}`;
  }

  /**
   * @brief Decode bytes, keep the RGBA, tell the page.
   * @param {string} k
   * @param {Uint8Array} bytes
   * @param {Function} onReady
   */
  async function decode(k, bytes, onReady) {
    try {
      const bmp = await createImageBitmap(new Blob([bytes]), { premultiplyAlpha: "none", colorSpaceConversion: "none" });
      const cv = new OffscreenCanvas(bmp.width, bmp.height);
      const ctx = cv.getContext("2d");
      ctx.drawImage(bmp, 0, 0);
      cache.set(k, { w: bmp.width, h: bmp.height, data: new Uint8Array(ctx.getImageData(0, 0, bmp.width, bmp.height).data.buffer) });
      bmp.close();
    } catch {
      cache.set(k, "bad");
    }
    for (const [old, v] of cache) { // the oldest decoded ones go
      if (cache.size <= KEPT) break;
      if (v) cache.delete(old);
    }
    onReady();
  }

  return {
    /**
     * @brief Module.webPicture for picture_web.c.
     * @param {Function} getModule () -> the Emscripten module.
     * @param {Function} onReady   Called when a decode ends (drop the C cache and redraw).
     * @returns {Function} (ptr, len, wptr, hptr) -> malloc'd RGBA pointer or 0.
     */
    handler(getModule, onReady) {
      return (ptr, len, wptr, hptr) => {
        const M = getModule();
        const bytes = M.HEAPU8.subarray(ptr, ptr + len);
        const k = key(bytes);
        const pic = cache.get(k);
        if (pic === undefined) {
          cache.set(k, null);
          decode(k, bytes.slice(), onReady);
          return 0;
        }
        if (!pic || pic === "bad") return 0;
        cache.delete(k); // most recent last
        cache.set(k, pic);
        const out = M._malloc(pic.data.length);
        if (!out) return 0;
        M.HEAPU8.set(pic.data, out);
        M.HEAP32[wptr >> 2] = pic.w;
        M.HEAP32[hptr >> 2] = pic.h;
        return out;
      };
    },
    /** @brief Forget every picture (another book). */
    clear() { cache.clear(); },
  };
})();
