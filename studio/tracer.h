/**
 * @file tracer.h
 * @brief A picture into an eVenture vector drawing (NekoReader vecart.h), the same steps as
 *        art_convert.py (the converter's tracer): a crop reduced to the canvas, its greys in four
 *        tones (paper, 25 % dots, 50 % checker, ink), each tone traced along exact pixel edges
 *        into one even-odd polygon, simplified until the command string fits a byte budget.
 */
#ifndef STUDIO_TRACER_H
#define STUDIO_TRACER_H

#include <stddef.h>
#include <stdint.h>

/** What a drawing is made with (Art Studio's "studio" settings). */
typedef struct {
    double crop[4];  /**< Left, top, right, bottom, 0..1 of the picture. */
    int   w, h;      /**< Canvas: 272 x 204 (a page), 240 x 160 (an event). */
    double gamma;    /**< > 1 darkens the greys. */
    double blur;     /**< Smoothing of the shading, canvas pixels. */
    int   budget;    /**< Largest command string, bytes. */
} TraceSettings;

/**
 * @brief Grey levels of RGBA pixels as OpenCV's imread(IMREAD_GRAYSCALE) makes them
 *        (PNG: libpng's rgb_to_gray, 0.299 / 0.587; others: libjpeg's Y).
 * @return malloc'd w x h bytes.
 */
uint8_t *trace_gray(const uint8_t *rgba, int w, int h, int png);

/**
 * @brief Trace a picture.
 * @param gray  The picture's grey levels (trace_gray()), pw x ph.
 * @param match Out: how much of the exact (unsimplified) trace the drawing keeps, 0..1. May be NULL.
 * @return malloc'd command string, or NULL when out of memory.
 */
char *trace_picture(const uint8_t *gray, int pw, int ph, const TraceSettings *s, double *match);

#endif /* STUDIO_TRACER_H */
