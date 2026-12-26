#pragma once
#include <termole/core.h>
#include <stdbool.h>
#include "font_geometry.h"

/* Top-down XRGB8888 pixels. By default glyph coverage uses the low byte.
   Scratch holds at most two terminal columns. */
typedef struct {
    int width, height;
    uint32_t foreground, background;
    void *context;
    const uint32_t *(*glyph)(void *, const termole_cell *);
    termole_style style;
    /* Optional premultiplied ARGB8888, with the same stride as glyph.
       A null result selects the normal foreground coverage mask. */
    const uint32_t *(*color_glyph)(void *, const termole_cell *);
    /* Extended text is borrowed only for this call. Set color for ARGB output. */
    const uint32_t *(*cluster)(void *, const termole_cell *, const uint32_t *, size_t, bool *color);
    /* Set when glyph and monochrome cluster masks have separate RGB coverage. */
    bool rgb_coverage;
    glyph_placement placement;
} termole_font;

bool termole_render(uint32_t *pixels, int width, int height, const termole_font *font,
                    const termole_frame *frame, bool focused);
