#pragma once

/* Zero initialization is the identity. Keep fractional steps until rasterization. */
typedef struct termole_zoom {
    double factor, points, pixels;
} termole_zoom;

/* Positions in the requested list, including unavailable families. */
typedef struct termole_face {
    double points, pixels;
    unsigned weight, slant, no_antialias;
    unsigned feature_count;
    struct { unsigned tag, value; } features[16]; /* DirectWrite byte order */
} termole_face;

typedef struct termole_face_list {
    char names[256];
    termole_face faces[8];
    int individual;
} termole_face_list;

typedef struct {
    double size;
    int pixels, set;
} termole_length;

typedef struct {
    termole_length line_height, spacing, x, y, underline_offset, underline, strike;
} termole_font_layout;

enum { TERMOLE_TIMER_OSD=1, TERMOLE_TIMER_LOG=2 };

typedef struct termole_face_sizes {
    termole_face_list lists[4];
    int dpi_aware, gamma_correct;
    termole_font_layout layout;
    unsigned render_timer,damage_whole_window;
    unsigned workers,workers_set,scaling_filter,surface_depth;
    float box_factor;
    int box_factor_set, box_font, box_pattern, suppress_width_warning;
    int clip_glyphs;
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

static inline termole_face termole_resolve_face(const termole_face_list *list,unsigned index,unsigned automatic)
{
    termole_face face={0};
    if (list) face=list->faces[list->individual && index<8 ? index : 0];
    if (!face.weight) face.weight=400;
    if ((automatic&1) && face.weight<700) face.weight=700;
    if ((automatic&2) && !face.slant) face.slant=2;
    return face;
}

static inline double termole_resolved_em(const termole_face *face,int aware,termole_zoom zoom,
                                         unsigned dpi,double fallback)
{
    if (face->points) return termole_font_pixels(zoom,face->points*96.0/72,dpi);
    if (!face->pixels) return fallback;
    if (!aware) return termole_font_pixels(zoom,face->pixels,dpi);
    zoom.points*=dpi/96.0;
    return termole_font_pixels(zoom,face->pixels,96);
}

static inline double termole_face_em(const termole_face_sizes *sizes,unsigned index,
                                    termole_zoom zoom,unsigned dpi,double fallback)
{
    if (!sizes) return fallback;
    termole_face face=termole_resolve_face(&sizes->lists[0],index,0);
    return termole_resolved_em(&face,sizes->dpi_aware,zoom,dpi,fallback);
}
