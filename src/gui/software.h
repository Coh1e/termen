#pragma once
#include <termole/core.h>
#include <termole/grid.h>
#include <stdbool.h>
#include "font_geometry.h"
#include "opacity.h"
#include "draw_list.h"

typedef struct { int x,y; bool visible; } search_caret;

/* Top-down XRGB8888 pixels. By default glyph coverage uses the low byte.
   Each non-null buffer contains height rows of 2 * width pixels, even
   for single-column glyphs. Clear unused pixels to transparent or paper. */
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
    /* Optional opaque RGB run with final cell colors and offsets already applied. */
    const uint32_t *(*opaque)(void *,const termole_cell *,uint32_t fg,uint32_t bg);
    /* Request a premultiplied ARGB surface instead of XRGB. */
    background_effect effect;
    bool argb;
    grid_border border;
    bool row_slice;
    search_caret *search_anchor;
    bool center_coverage;
    size_t tile_offset;
    draw_list *scene;
    // X11 can reconstruct pixels from the complete list on presentation failure.
    bool defer_pixels;
} termole_font;

typedef struct {
    termole_cell *cells;
    struct tile_cache *tiles;
    draw_list *recorded;
    bool *dirty_rows;
    draw_instance *suffix;
    size_t suffix_capacity,cell_count;
    unsigned epoch;
    termole_style style;
    int width,height,top,bottom;
    uint32_t fg,bg;
    uint16_t columns,rows,x,y;
    uint8_t dim,code,visible;
    bool focused,argb;
    grid_border border;
    background_effect effect;
} render_cache;

/* Zero-initialize. Reset before replacing the font or pixel buffer and at teardown. */
void render_cache_reset(render_cache *cache);
bool render_cached(render_cache *cache,uint32_t *pixels,int width,int height,
                   const termole_font *font,const termole_frame *frame,bool focused);

bool termole_render(uint32_t *pixels, int width, int height, const termole_font *font,
                    const termole_frame *frame, bool focused);
