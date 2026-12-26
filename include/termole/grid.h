#pragma once
#include <termole/core.h>
#include <stdbool.h>

typedef enum {
    GRID_START, GRID_CENTER, GRID_FULLSCREEN, GRID_MAXIMIZED
} grid_alignment;

typedef struct {
    uint32_t color; /* 0 uses foreground, otherwise opaque ARGB */
    uint16_t width;
    bool open_top;
} grid_border;

typedef struct {
    uint16_t left, top, right, bottom;
    grid_alignment align;
    bool snap;
    uint32_t delay_ms;
    grid_border border;
    bool hide_maximized, undecorated;
    bool custom_caption;
    uint16_t caption, button;
} grid_layout;

static inline grid_layout grid_active(grid_layout p,bool fullscreen,bool maximized)
{
    if (fullscreen || (maximized && p.hide_maximized) || p.undecorated) p.border.width=p.caption=0;
    return p;
}

static inline int grid_border_width(grid_layout p) { return p.undecorated ? 0 : p.border.width; }
static inline int grid_horizontal(grid_layout p) { return p.left + p.right + 2*grid_border_width(p); }
static inline int grid_vertical(grid_layout p) { return p.top+p.bottom+(p.border.open_top ? 1 : 2)*grid_border_width(p); }
static inline int grid_window_height(grid_layout p) { return grid_vertical(p)+p.caption; }

static inline bool grid_scale(grid_layout logical, unsigned dpi, grid_layout *result)
{
    if (!dpi || dpi > UINT16_MAX) return false;
    unsigned border=(grid_border_width(logical)*dpi+48u)/96u;
    if (border>INT16_MAX) return false;
    logical.border.width=(uint16_t)border;
    uint16_t *sides[] = {&logical.left, &logical.top, &logical.right, &logical.bottom};
    for (int i = 0; i < 4; ++i) {
        unsigned px = (*sides[i] * dpi + 48u) / 96u;
        if (px + border > INT16_MAX) return false;
        *sides[i] = (uint16_t)px;
    }
    if (logical.custom_caption && !logical.undecorated) {
        unsigned height=(logical.caption*dpi+48u)/96u, button=(logical.button*dpi+48u)/96u;
        if (height+border+logical.top>INT16_MAX || button>INT16_MAX) return false;
        logical.caption=(uint16_t)height;
        logical.button=(uint16_t)button;
    } else logical.caption=0;
    *result = logical;
    return true;
}

static inline int grid_cells(int available, int advance)
{
    int count = available / advance;
    return count < 1 ? 1 : count > 1000 ? 1000 : count;
}

/* Derive the drawing and hit-test origin from immutable padding each time. */
static inline void grid_align(grid_layout p, termole_style *style, int w, int h,
                              int cw, int ch, bool fullscreen, bool maximized)
{
    p=grid_active(p,fullscreen,maximized);
    style->pad_x = p.left+p.border.width;
    style->pad_y = p.top+(p.border.open_top ? 0 : p.border.width);
    if (!(p.align == GRID_CENTER || (p.align == GRID_FULLSCREEN && fullscreen) ||
          (p.align == GRID_MAXIMIZED && (fullscreen || maximized)))) return;
    w -= grid_horizontal(p);
    h -= grid_vertical(p);
    int extra_x = w - grid_cells(w, cw) * cw;
    int extra_y = h - grid_cells(h, ch) * ch;
    if (extra_x > 0) style->pad_x += extra_x / 2;
    if (extra_y > 0) style->pad_y += extra_y / 2;
}

static inline int grid_snap_extent(int extent, int margins, int advance)
{
    return margins + grid_cells(extent - margins + advance / 2, advance) * advance;
}
