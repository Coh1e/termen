#pragma once

/* Zero initialization is the identity. Keep fractional steps until rasterization. */
typedef struct termole_zoom {
    double factor, points, pixels;
} termole_zoom;

static inline double termole_font_pixels(termole_zoom zoom, double base, unsigned dpi)
{
    double size=(base*(zoom.factor ? zoom.factor : 1) + zoom.points*96/72)*dpi/96 + zoom.pixels;
    /* Both backends use the current GDI renderer's supported range. */
    return size<6 ? 6 : size>96 ? 96 : size;
}
