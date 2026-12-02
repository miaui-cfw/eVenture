/**
 * @file artstudio.h
 * @brief Art Studio inside eVenture Studio (art_studio.py): a node's picture turned into a vector
 *        drawing. The picture with a crop box on the left, the drawing in a reading theme's
 *        colours on the right (at 2x, as the console shows it), canvas and sliders below; the
 *        drawing goes into the node with the settings it was made with ("studio"), so it opens
 *        again just so. It can also export a death / victory picture for NekoReader's built-in
 *        event screens (src/event_art.h).
 */
#ifndef STUDIO_ARTSTUDIO_H
#define STUDIO_ARTSTUDIO_H

#include <stddef.h>

/**
 * @brief Open Art Studio on a node's picture.
 * @param node     The node the drawing is for.
 * @param data     The picture file (copied).
 * @param png      It is a PNG (its grey levels are taken as libpng gives them).
 * @param event    The node is an event: its drawings are 240 x 160.
 */
void artstudio_open(const char *node, const unsigned char *data, size_t size, int png, int event);

/** @brief Draw Art Studio when it is open (every frame). */
void artstudio_draw(void);

/** @brief Is it open? */
int artstudio_is_open(void);

#endif /* STUDIO_ARTSTUDIO_H */
