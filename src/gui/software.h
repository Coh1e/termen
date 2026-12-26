#pragma once
#include <termole/core.h>
#include <stdbool.h>

/* Top-down XRGB8888 pixels. A glyph provider writes coverage into the low
   byte of each scratch pixel. Scratch holds at most two terminal columns. */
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
} termole_font;

bool termole_render(uint32_t *pixels, int width, int height, const termole_font *font,
                    const termole_frame *frame, bool focused);
