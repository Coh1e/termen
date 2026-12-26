#pragma once

/* Zero initialization is the identity. Keep fractional steps until rasterization. */
typedef struct termole_zoom {
    double factor, points, pixels;
} termole_zoom;

/* Positions in the requested list, including unavailable families. */
typedef struct termole_face_sizes {
    unsigned points[8], pixels[8];
    int dpi_aware;
} termole_face_sizes;

/* Window geometry always uses system DPI. Only font measurement can opt in. */
static inline unsigned termole_font_dpi(int aware,unsigned system,unsigned physical)
{
    return aware && physical>=48 && physical<=960 ? physical : system;
}

static inline double termole_font_pixels(termole_zoom zoom, double base, unsigned dpi)
{
    double size=(base*(zoom.factor ? zoom.factor : 1) + zoom.points*96/72)*dpi/96 + zoom.pixels;
    /* Both backends use the current GDI renderer's supported range. */
    return size<6 ? 6 : size>96 ? 96 : size;
}

static inline double termole_face_em(const termole_face_sizes *sizes,unsigned index,
                                    termole_zoom zoom,unsigned dpi,double fallback)
{
    if (!sizes || index>=8) return fallback;
    if (sizes->points[index]) return termole_font_pixels(zoom,sizes->points[index]*96.0/72,dpi);
    if (!sizes->pixels[index]) return fallback;
    if (!sizes->dpi_aware) return termole_font_pixels(zoom,sizes->pixels[index],dpi);
    /* Physical pixel sizes are independent of DPI, point zoom steps are not. */
    zoom.points*=dpi/96.0;
    return termole_font_pixels(zoom,sizes->pixels[index],96);
}
