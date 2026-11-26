/**
 * @file tracer.c
 * @brief art_convert.py's tracer in C (tracer.h). OpenCV's steps it relies on are reproduced
 *        as OpenCV does them: INTER_AREA reduction, GaussianBlur's kernel and borders,
 *        4-connected components, approxPolyDP (Douglas-Peucker on a closed contour) and
 *        contourArea; numpy's linear percentile. tests/trace_cmp.sh compares the two.
 */
#include "tracer.h"

#include "vecart.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* grey levels                                                          */
/* ------------------------------------------------------------------ */

uint8_t *trace_gray(const uint8_t *rgba, int w, int h, int png) {
    uint8_t *g = malloc((size_t)w * (size_t)h);
    if (!g) return NULL;
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
        unsigned r = rgba[i * 4], gr = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
        if (png) /* png_set_rgb_to_gray(png, 1, 0.299, 0.587): 15-bit coefficients */
            g[i] = (uint8_t)((9797u * r + 19234u * gr + 3737u * b) >> 15);
        else /* libjpeg's Y: FIX(0.299), FIX(0.587), FIX(0.114) at 16 bits, rounded */
            g[i] = (uint8_t)((19595u * r + 38470u * gr + 7471u * b + 32768u) >> 16);
    }
    return g;
}

/* ------------------------------------------------------------------ */
/* cv2.resize(INTER_AREA)                                               */
/* ------------------------------------------------------------------ */

/** @brief saturate_cast<uchar>(float). */
static uint8_t sat_u8(float v) {
    int i = (int)lrintf(v);
    return (uint8_t)(i < 0 ? 0 : i > 255 ? 255 : i);
}

/** One weight of OpenCV's area table. */
typedef struct { int di, si; float alpha; } AreaTab;

/** @brief OpenCV computeResizeAreaTab(). @return Entries written. */
static int area_tab(int ssize, int dsize, double scale, AreaTab *tab) {
    int k = 0;
    for (int dx = 0; dx < dsize; dx++) {
        double fsx1 = dx * scale, fsx2 = fsx1 + scale;
        double cell = scale < ssize - fsx1 ? scale : ssize - fsx1;
        int sx1 = (int)ceil(fsx1), sx2 = (int)floor(fsx2);
        if (sx2 > ssize - 1) sx2 = ssize - 1;
        if (sx1 > sx2) sx1 = sx2;
        if (sx1 - fsx1 > 1e-3) tab[k++] = (AreaTab){ dx, sx1 - 1, (float)((sx1 - fsx1) / cell) };
        for (int sx = sx1; sx < sx2; sx++) tab[k++] = (AreaTab){ dx, sx, (float)(1.0 / cell) };
        if (fsx2 - sx2 > 1e-3) {
            double part = fsx2 - sx2 < 1 ? fsx2 - sx2 : 1;
            tab[k++] = (AreaTab){ dx, sx2, (float)((part < cell ? part : cell) / cell) };
        }
    }
    return k;
}

/** @brief cv::resize(INTER_AREA) of 8-bit greys, sw x sh (pitch sp) to dw x dh. */
static void resize_area(const uint8_t *src, int sw, int sh, int sp, uint8_t *dst, int dw, int dh) {
    double sx = (double)sw / dw, sy = (double)sh / dh;
    if (sx >= 1 && sy >= 1) {
        int ix = (int)lrint(sx), iy = (int)lrint(sy);
        if (fabs(sx - ix) < 2.2e-16 && fabs(sy - iy) < 2.2e-16) { /* resizeAreaFast_: whole cells */
            float scale = 1.f / (float)(ix * iy);
            for (int y = 0; y < dh; y++)
                for (int x = 0; x < dw; x++) {
                    int sum = 0;
                    for (int j = 0; j < iy; j++)
                        for (int i = 0; i < ix; i++) sum += src[(y * iy + j) * sp + x * ix + i];
                    dst[y * dw + x] = sat_u8((float)sum * scale);
                }
            return;
        }
        AreaTab *xt = malloc(sizeof(AreaTab) * (size_t)(sw * 2 + dw * 2 + 4));
        AreaTab *yt = malloc(sizeof(AreaTab) * (size_t)(sh * 2 + dh * 2 + 4));
        float *buf = calloc((size_t)dw, sizeof(float)), *sum = calloc((size_t)dw, sizeof(float));
        if (!xt || !yt || !buf || !sum) { free(xt); free(yt); free(buf); free(sum); return; }
        int xn = area_tab(sw, dw, sx, xt), yn = area_tab(sh, dh, sy, yt);
        int prev = yt[0].di;
        for (int j = 0; j < yn; j++) { /* ResizeArea_Invoker over every row */
            const uint8_t *S = src + yt[j].si * sp;
            float beta = yt[j].alpha;
            for (int x = 0; x < dw; x++) buf[x] = 0;
            for (int k = 0; k < xn; k++) buf[xt[k].di] += S[xt[k].si] * xt[k].alpha;
            if (yt[j].di != prev) {
                for (int x = 0; x < dw; x++) {
                    dst[prev * dw + x] = sat_u8(sum[x]);
                    sum[x] = beta * buf[x];
                }
                prev = yt[j].di;
            } else {
                for (int x = 0; x < dw; x++) sum[x] += beta * buf[x];
            }
        }
        for (int x = 0; x < dw; x++) dst[prev * dw + x] = sat_u8(sum[x]);
        free(xt); free(yt); free(buf); free(sum);
        return;
    }
    /* enlarging (on either side): OpenCV's generic resize with 2-tap INTER_AREA weights, fixed
       point (INTER_RESIZE_COEF_BITS 11); its scales are 1 / (dst / src) */
    int *xo = malloc(sizeof(int) * (size_t)dw), *yo = malloc(sizeof(int) * (size_t)dh);
    short *xa = malloc(sizeof(short) * (size_t)dw * 2), *ya = malloc(sizeof(short) * (size_t)dh * 2);
    if (!xo || !yo || !xa || !ya) { free(xo); free(yo); free(xa); free(ya); return; }
    for (int pass = 0; pass < 2; pass++) {
        int n = pass ? dh : dw, ss = pass ? sh : sw;
        double inv = (double)n / ss, scale = 1.0 / inv;
        for (int d = 0; d < n; d++) {
            int s = (int)floor(d * scale);
            float f = (float)((d + 1) - (s + 1) * inv);
            f = f <= 0 ? 0.f : f - (float)floor(f);
            if (!pass) { /* columns: off the edges, the edge pixel alone */
                if (s < 0) { f = 0; s = 0; }
                if (s >= ss - 1) { f = 0; s = ss - 1; }
            }
            (pass ? yo : xo)[d] = s;
            short *a = (pass ? ya : xa) + d * 2;
            a[0] = (short)lrintf((1.f - f) * 2048);
            a[1] = (short)lrintf(f * 2048);
        }
    }
    for (int y = 0; y < dh; y++) { /* rows: clamped to the picture */
        int y0 = yo[y] < sh ? yo[y] : sh - 1, y1 = yo[y] + 1 < sh ? yo[y] + 1 : sh - 1;
        const uint8_t *r0 = src + y0 * sp, *r1 = src + y1 * sp;
        for (int x = 0; x < dw; x++) {
            int x0 = xo[x], x1 = x0 + 1 < sw ? x0 + 1 : x0;
            int h0 = r0[x0] * xa[x * 2] + (x1 != x0 ? r0[x1] * xa[x * 2 + 1] : 0);
            int h1 = r1[x0] * xa[x * 2] + (x1 != x0 ? r1[x1] * xa[x * 2 + 1] : 0);
            if (x1 == x0) { h0 = r0[x0] * 2048; h1 = r1[x0] * 2048; } /* HResize past xmax: S[sx] * ONE */
            /* VResizeLinearVec_32s8u (OpenCV's SIMD rows, what cv2 runs): >> 4, the high half of
               a 16-bit multiply, (+ 2) >> 2; not the scalar (+ 2^21) >> 22, which rounds otherwise */
            int t0 = (int)(((int32_t)(int16_t)(h0 >> 4) * ya[y * 2]) >> 16);
            int t1 = (int)(((int32_t)(int16_t)(h1 >> 4) * ya[y * 2 + 1]) >> 16);
            int v = (t0 + t1 + 2) >> 2;
            dst[y * dw + x] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
    }
    free(xo); free(yo); free(xa); free(ya);
}

/* ------------------------------------------------------------------ */
/* cv2.GaussianBlur(float, (0, 0), sigma)                               */
/* ------------------------------------------------------------------ */

/** @brief BORDER_REFLECT_101: an index outside 0..n-1 reflected without repeating the edge. */
static int reflect101(int i, int n) {
    if (n == 1) return 0;
    while (i < 0 || i >= n) i = i < 0 ? -i : 2 * n - i - 2;
    return i;
}

/** @brief Blur w x h floats in place with a sigma (the kernel size OpenCV picks for float images). */
static void gaussian_blur(float *img, int w, int h, double sigma) {
    int n = ((int)lrint(sigma * 4 * 2 + 1)) | 1, r = n / 2;
    float *k = malloc(sizeof(float) * (size_t)n), *tmp = malloc(sizeof(float) * (size_t)w * (size_t)h);
    if (!k || !tmp) { free(k); free(tmp); return; }
    double *kd = malloc(sizeof(double) * (size_t)n), sum = 0, s2 = -0.5 / (sigma * sigma);
    if (!kd) { free(k); free(tmp); return; }
    for (int i = 0; i < n; i++) { double x = i - (n - 1) * 0.5; kd[i] = exp(s2 * x * x); sum += kd[i]; }
    for (int i = 0; i < n; i++) k[i] = (float)(kd[i] / sum);
    free(kd);
    for (int y = 0; y < h; y++) /* rows, then columns */
        for (int x = 0; x < w; x++) {
            float acc = 0;
            for (int i = 0; i < n; i++) acc += k[i] * img[y * w + reflect101(x + i - r, w)];
            tmp[y * w + x] = acc;
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float acc = 0;
            for (int i = 0; i < n; i++) acc += k[i] * tmp[reflect101(y + i - r, h) * w + x];
            img[y * w + x] = acc;
        }
    free(k);
    free(tmp);
}

/* ------------------------------------------------------------------ */
/* the four tones                                                       */
/* ------------------------------------------------------------------ */

/** @brief qsort of floats. */
static int float_cmp(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

/** @brief numpy.percentile(sorted, q), linear. */
static double percentile(const float *sorted, int n, double q) {
    double idx = q / 100.0 * (n - 1);
    int lo = (int)floor(idx), hi = lo + 1 < n ? lo + 1 : lo;
    double f = idx - lo;
    return sorted[lo] + (sorted[hi] - sorted[lo]) * f;
}

/** @brief art_convert.clean(): flip 4-connected regions of a value smaller than min_area pixels. */
static void clean(uint8_t *m, int w, int h, int min_area) {
    int *stack = malloc(sizeof(int) * (size_t)w * (size_t)h), *region = malloc(sizeof(int) * (size_t)w * (size_t)h);
    uint8_t *seen = malloc((size_t)w * (size_t)h);
    if (!stack || !region || !seen) { free(stack); free(region); free(seen); return; }
    for (int target = 1; target >= 0; target--) { /* specks of the layer, then holes in it */
        memset(seen, 0, (size_t)w * (size_t)h);
        for (int start = 0; start < w * h; start++) {
            if (seen[start] || m[start] != target) continue;
            int top = 0, n = 0;
            stack[top++] = start;
            seen[start] = 1;
            while (top) {
                int p = stack[--top], x = p % w, y = p / w;
                region[n++] = p;
                int nb[4] = { x > 0 ? p - 1 : -1, x < w - 1 ? p + 1 : -1, y > 0 ? p - w : -1, y < h - 1 ? p + w : -1 };
                for (int k = 0; k < 4; k++)
                    if (nb[k] >= 0 && !seen[nb[k]] && m[nb[k]] == target) { seen[nb[k]] = 1; stack[top++] = nb[k]; }
            }
            if (n < min_area)
                for (int i = 0; i < n; i++) m[region[i]] = (uint8_t)(1 - target);
        }
    }
    free(stack); free(region); free(seen);
}

/* ------------------------------------------------------------------ */
/* rings along the pixel edges (art_convert.trace_rings())              */
/* ------------------------------------------------------------------ */

typedef struct { int x, y; } Pt;

/** A ring of corner points. */
typedef struct { Pt *p; int n; } Ring;

/**
 * @brief Closed loops along the edges of a mask's pixels (corner coordinates), in the order
 *        art_convert.py makes them: the edges listed top, right, bottom, left (each row by row),
 *        a corner's outgoing edges taken last-in first, rings started from the oldest corner left.
 * @return How many rings (into *out, malloc'd).
 */
static int trace_rings(const uint8_t *m, int w, int h, Ring **out) {
    int cw = w + 1, ncorner = cw * (h + 1);
    int *cnt = calloc((size_t)ncorner, sizeof(int)), *order = malloc(sizeof(int) * (size_t)ncorner);
    int (*to)[2] = malloc(sizeof(int[2]) * (size_t)ncorner); /* at most two edges leave a corner */
    uint8_t *listed = calloc((size_t)ncorner, 1);
    *out = NULL;
    if (!cnt || !order || !to || !listed) { free(cnt); free(order); free(to); free(listed); return 0; }
    int norder = 0, nedges = 0;
#define IN(x, y) ((x) >= 0 && (y) >= 0 && (x) < w && (y) < h && m[(y) * w + (x)])
#define EDGE(ax, ay, bx, by) do { int a_ = (ay) * cw + (ax); \
        if (!listed[a_]) { listed[a_] = 1; order[norder++] = a_; } \
        to[a_][cnt[a_]++] = (by) * cw + (bx); nedges++; } while (0)
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (IN(x, y) && !IN(x, y - 1)) EDGE(x, y, x + 1, y);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (IN(x, y) && !IN(x + 1, y)) EDGE(x + 1, y, x + 1, y + 1);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (IN(x, y) && !IN(x, y + 1)) EDGE(x + 1, y + 1, x, y + 1);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (IN(x, y) && !IN(x - 1, y)) EDGE(x, y + 1, x, y);
#undef IN
#undef EDGE
    int nr = 0, cap = 16, oi = 0;
    Ring *rings = malloc(sizeof(Ring) * (size_t)cap);
    Pt *pts = malloc(sizeof(Pt) * (size_t)(nedges + 1));
    int used = 0;
    while (rings && pts) {
        while (oi < norder && !cnt[order[oi]]) oi++;
        if (oi == norder) break;
        int start = order[oi], cur = start, begin = used;
        pts[used++] = (Pt){ start % cw, start / cw };
        for (;;) {
            int nxt = to[cur][--cnt[cur]];
            if (nxt == start) break;
            pts[used++] = (Pt){ nxt % cw, nxt / cw };
            cur = nxt;
            if (!cnt[cur]) break; /* cannot happen for a closed boundary; stay safe */
        }
        if (nr == cap) {
            Ring *r2 = realloc(rings, sizeof(Ring) * (size_t)(cap *= 2));
            if (!r2) break;
            rings = r2;
        }
        rings[nr++] = (Ring){ pts + begin, used - begin };
    }
    free(cnt); free(order); free(to); free(listed);
    if (!rings || !pts || !nr) { free(rings); free(pts); return 0; }
    *out = rings;
    return nr; /* rings[0].p owns every point */
}

/* ------------------------------------------------------------------ */
/* cv2.approxPolyDP(closed) and contourArea                             */
/* ------------------------------------------------------------------ */

typedef struct { int start, end; } Slice;

/** @brief OpenCV approxPolyDP_() on a closed contour. @return Points written to dst. */
static int approx_poly(const Pt *src, int count, Pt *dst, double eps, Slice *stack) {
    int top = 0, init_iters = 3, pos = 0, new_count = 0, le_eps = 0;
    Slice slice = { 0, 0 }, right = { 0, 0 };
    Pt start_pt = { -1000000, -1000000 }, end_pt, pt;
    if (!count) return 0;
    eps *= eps;
#define READ_PT(p_, pos_) do { p_ = src[pos_]; if (++(pos_) >= count) pos_ = 0; } while (0)
    right.start = 0; /* 1. two points far apart */
    for (int i = 0; i < init_iters; i++) {
        double max_dist = 0;
        pos = (pos + right.start) % count;
        READ_PT(start_pt, pos);
        for (int j = 1; j < count; j++) {
            READ_PT(pt, pos);
            double dx = pt.x - start_pt.x, dy = pt.y - start_pt.y, dist = dx * dx + dy * dy;
            if (dist > max_dist) { max_dist = dist; right.start = j; }
        }
        le_eps = max_dist <= eps;
    }
    if (!le_eps) { /* 2. the stack */
        right.end = slice.start = pos % count;
        slice.end = right.start = (right.start + slice.start) % count;
        stack[top++] = right;
        stack[top++] = slice;
    } else {
        dst[new_count++] = start_pt;
    }
    while (top > 0) { /* 3. split until every slice is straight enough */
        slice = stack[--top];
        end_pt = src[slice.end];
        pos = slice.start;
        READ_PT(start_pt, pos);
        if (pos != slice.end) {
            double dx = end_pt.x - start_pt.x, dy = end_pt.y - start_pt.y, max_dist = 0;
            while (pos != slice.end) {
                READ_PT(pt, pos);
                double dist = fabs((double)(pt.y - start_pt.y) * dx - (double)(pt.x - start_pt.x) * dy);
                if (dist > max_dist) { max_dist = dist; right.start = (pos + count - 1) % count; }
            }
            le_eps = max_dist * max_dist <= eps * (dx * dx + dy * dy);
        } else {
            le_eps = 1;
            start_pt = src[slice.start];
        }
        if (le_eps) {
            dst[new_count++] = start_pt;
        } else {
            right.end = slice.end;
            slice.end = right.start;
            stack[top++] = right;
            stack[top++] = slice;
        }
    }
#undef READ_PT
    /* 4. points left on nearly straight lines go */
    count = new_count;
    pos = count - 1;
#define READ_DST(p_, pos_) do { p_ = dst[pos_]; if (++(pos_) >= count) pos_ = 0; } while (0)
    READ_DST(start_pt, pos);
    int wpos = pos;
    READ_DST(pt, pos);
    for (int i = 0; i < count && new_count > 2; i++) {
        READ_DST(end_pt, pos);
        double dx = end_pt.x - start_pt.x, dy = end_pt.y - start_pt.y;
        double dist = fabs((double)(pt.x - start_pt.x) * dy - (double)(pt.y - start_pt.y) * dx);
        double inner = (double)(pt.x - start_pt.x) * (end_pt.x - pt.x) + (double)(pt.y - start_pt.y) * (end_pt.y - pt.y);
        if (dist * dist <= 0.5 * eps * (dx * dx + dy * dy) && dx != 0 && dy != 0 && inner >= 0) {
            new_count--;
            dst[wpos] = start_pt = end_pt;
            if (++wpos >= count) wpos = 0;
            READ_DST(pt, pos);
            i++;
            continue;
        }
        dst[wpos] = start_pt = pt;
        if (++wpos >= count) wpos = 0;
        pt = end_pt;
    }
#undef READ_DST
    return new_count;
}

/** @brief cv2.contourArea(): the shoelace area. */
static double contour_area(const Pt *p, int n) {
    double a = 0;
    for (int i = 0; i < n; i++) {
        const Pt *q = &p[(i + 1) % n];
        a += (double)p[i].x * q->y - (double)q->x * p[i].y;
    }
    return fabs(a) / 2;
}

/* ------------------------------------------------------------------ */
/* the command string                                                   */
/* ------------------------------------------------------------------ */

typedef struct { char *s; size_t n, cap; } Str;

/** @brief Append text. */
static void put(Str *b, const char *t) {
    size_t n = strlen(t);
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        while (cap < b->n + n + 1) cap *= 2;
        char *s = realloc(b->s, cap);
        if (!s) return;
        b->s = s;
        b->cap = cap;
    }
    memcpy(b->s + b->n, t, n + 1);
    b->n += n;
}

/** The traced tones: thresholds on 0 (black) .. 1 (paper), lightest first, ink last. */
static const struct { double below; int pattern; } layers[3] = { { 0.72, 2 }, { 0.50, 1 }, { 0.28, 0 } };

/** @brief art_convert.encode(): one even-odd polygon per layer. @return malloc'd string. */
static char *encode(Ring *const rings[3], const int nrings[3], double eps, double min_ring, Pt *tmp, Slice *stack) {
    Str b = { NULL, 0, 0 };
    put(&b, "C1");
    for (int l = 0; l < 3; l++) {
        int any = 0;
        for (int r = 0; r < nrings[l]; r++) {
            int n = approx_poly(rings[l][r].p, rings[l][r].n, tmp, eps, stack);
            if (n < 3 || contour_area(tmp, n) < min_ring) continue;
            char num[48];
            if (any) snprintf(num, sizeof(num), "/%d,%d", tmp[0].x, tmp[0].y);
            else snprintf(num, sizeof(num), " T%d P%d,%d", layers[l].pattern, tmp[0].x, tmp[0].y);
            put(&b, num);
            for (int i = 1; i < n; i++) {
                snprintf(num, sizeof(num), ",%d,%d", tmp[i].x, tmp[i].y);
                put(&b, num);
            }
            any = 1;
        }
    }
    return b.s;
}

char *trace_picture(const uint8_t *gray, int pw, int ph, const TraceSettings *s, double *match) {
    int W = s->w, H = s->h;
    /* art_convert.crop_43() with a bottom edge: the box as given, squeezed into the canvas */
    int px0 = (int)(s->crop[0] * pw), px1 = (int)(s->crop[2] * pw), py0 = (int)(s->crop[1] * ph);
    int py1 = (int)(s->crop[3] * ph);
    if (py1 > ph) py1 = ph;
    if (px1 > pw) px1 = pw;
    if (px0 < 0) px0 = 0;
    if (py0 < 0) py0 = 0;
    if (px1 - px0 < 1 || py1 - py0 < 1) return NULL;
    uint8_t *small = malloc((size_t)W * (size_t)H), *mask[3] = { NULL, NULL, NULL };
    float *tone = malloc(sizeof(float) * (size_t)W * (size_t)H), *sorted = malloc(sizeof(float) * (size_t)W * (size_t)H);
    char *best = NULL;
    if (!small || !tone || !sorted) goto done;
    resize_area(gray + py0 * pw + px0, px1 - px0, py1 - py0, pw, small, W, H);
    for (int i = 0; i < W * H; i++) tone[i] = small[i];
    if (s->blur > 0) gaussian_blur(tone, W, H, s->blur);
    memcpy(sorted, tone, sizeof(float) * (size_t)W * (size_t)H);
    qsort(sorted, (size_t)W * (size_t)H, sizeof(float), float_cmp);
    /* numpy does this in float32 (the array's type): so does this */
    float lo = (float)percentile(sorted, W * H, 2), hi = (float)percentile(sorted, W * H, 98);
    float range = hi - lo > 1.f ? hi - lo : 1.f, gamma = (float)s->gamma;
    Ring *rings[3] = { NULL, NULL, NULL };
    int nrings[3] = { 0, 0, 0 }, maxpts = 0;
    for (int l = 0; l < 3; l++) {
        if (!(mask[l] = malloc((size_t)W * (size_t)H))) goto done;
        for (int i = 0; i < W * H; i++) {
            float t = (tone[i] - lo) / range;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            mask[l][i] = powf(t, gamma) < (float)layers[l].below;
        }
        clean(mask[l], W, H, 6);
        nrings[l] = trace_rings(mask[l], W, H, &rings[l]);
        for (int r = 0; r < nrings[l]; r++)
            if (rings[l][r].n > maxpts) maxpts = rings[l][r].n;
    }
    Pt *tmp = malloc(sizeof(Pt) * (size_t)(maxpts + 1));
    Slice *stack = malloc(sizeof(Slice) * (size_t)(2 * maxpts + 8));
    if (tmp && stack) {
        double eps = 0.6;
        for (;;) { /* coarser until it fits the budget (art_convert.py / art_studio.py) */
            free(best);
            best = encode(rings, nrings, eps, eps * eps * 2, tmp, stack);
            if (!best || (int)strlen(best) <= s->budget || eps > 6) break;
            eps *= 1.15;
        }
        if (best && match) { /* against what an exact trace would draw */
            char *exact = encode(rings, nrings, 0, 0, tmp, stack);
            uint8_t *a = malloc((size_t)W * (size_t)H), *b = malloc((size_t)W * (size_t)H);
            *match = 0;
            if (exact && a && b && vecart_draw(exact, W, H, a) && vecart_draw(best, W, H, b)) {
                int same = 0;
                for (int i = 0; i < W * H; i++) same += a[i] == b[i];
                *match = (double)same / (W * H);
            }
            free(exact); free(a); free(b);
        }
    }
    free(tmp);
    free(stack);
    for (int l = 0; l < 3; l++) {
        if (rings[l]) free(rings[l][0].p);
        free(rings[l]);
        rings[l] = NULL;
    }
done:
    for (int l = 0; l < 3; l++) free(mask[l]);
    free(small); free(tone); free(sorted);
    return best;
}
