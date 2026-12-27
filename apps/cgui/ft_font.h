#pragma once
#include "config.h"
#include "gui/software.h"
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>

typedef struct {
    FT_Library library;
    FT_Face configured[4][8];
    unsigned synthetic[4][8];
    hb_font_t *shapers[4][8];
    hb_feature_t features[4][8][16];
    unsigned feature_count[4][8];
    FcFontSet *matches;
    FT_Face *faces;
    unsigned pixels;
    unsigned *face_pixels;
    int ascent;
    uint32_t *mask;
    termole_font font;
#ifdef TERMOLE_RENDER_TRACE
    uint64_t mask_loads;
#endif
} typeface;

bool load_font(typeface *f, const startup_config *config,unsigned dpi);
void release_font(typeface *f);
FT_Face cluster_face(typeface *f, const termole_cell *cell);
FT_Face face_for(typeface *f, uint32_t cp);
