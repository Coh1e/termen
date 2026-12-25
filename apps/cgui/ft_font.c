#define _POSIX_C_SOURCE 200809L
#include "ft_font.h"
#include FT_SYNTHESIS_H
#include <stdlib.h>
#include <string.h>

FT_Face face_for(typeface *f, uint32_t cp)
{
    for (int i = 0; i < f->matches->nfont; ++i) {
        FcPattern *p = f->matches->fonts[i];
        FcCharSet *charset = NULL;
        if (FcPatternGetCharSet(p, FC_CHARSET, 0, &charset) == FcResultMatch &&
            !FcCharSetHasChar(charset, cp)) continue;
        if (!f->faces[i]) {
            FcChar8 *file = NULL;
            int index = 0;
            FcPatternGetInteger(p, FC_INDEX, 0, &index);
            if (FcPatternGetString(p, FC_FILE, 0, &file) != FcResultMatch) continue;
            FT_Face face = NULL;
            if (FT_New_Face(f->library, (char *)file, index, &face)) continue;
            if (FT_Set_Pixel_Sizes(face, 0, f->pixels)) {
                FT_Done_Face(face);
                continue;
            }
            f->faces[i] = face;
        }
        if (FT_Get_Char_Index(f->faces[i], cp)) return f->faces[i];
    }
    return NULL;
}

static const uint32_t *glyph(void *ctx, const termole_cell *cell)
{
    typeface *f = ctx;
    int width = f->font.width * 2, height = f->font.height;
    memset(f->mask, 0, (size_t)width * height * sizeof(*f->mask));
    for (int i = 0; i < cell->codepoint_count; ++i) {
        uint32_t cp = cell->codepoints[i];
        if (cp == 0x200d || cp == 0xfe0e || cp == 0xfe0f) continue;
        FT_Face face = face_for(f, cp);
        if (!face) face = face_for(f, 'M');
        if (!face || FT_Load_Char(face, cp, FT_LOAD_NO_BITMAP)) continue;
        FT_GlyphSlot slot = face->glyph;
        if (cell->attributes & TERMOLE_CELL_BOLD) FT_GlyphSlot_Embolden(slot);
        if (cell->attributes & TERMOLE_CELL_ITALIC) FT_GlyphSlot_Oblique(slot);
        if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL)) continue;
        FT_Bitmap *b = &slot->bitmap;
        if (b->pixel_mode != FT_PIXEL_MODE_GRAY) continue;
        for (int y = 0; y < (int)b->rows; ++y) {
            int dy = f->ascent - slot->bitmap_top + y;
            if (dy < 0 || dy >= height) continue;
            for (int x = 0; x < (int)b->width; ++x) {
                int dx = slot->bitmap_left + x;
                if (dx < 0 || dx >= width) continue;
                unsigned a = b->buffer[y * b->pitch + x];
                uint32_t *dest = f->mask + dy * width + dx;
                if (*dest < a) *dest = a;
            }
        }
    }
    return f->mask;
}

bool load_font(typeface *f, const startup_config *config)
{
    if (FT_Init_FreeType(&f->library)) return false;
    FcPattern *pattern = FcPatternCreate();
    if (!pattern) return false;
    char families[sizeof config->families];
    strcpy(families, config->families[0] ? config->families : "monospace");
    char *rest = NULL;
    for (char *name = strtok_r(families, ",", &rest); name; name = strtok_r(NULL, ",", &rest))
        FcPatternAddString(pattern, FC_FAMILY, (const FcChar8 *)name);
    FcPatternAddBool(pattern, FC_SCALABLE, FcTrue);
    FcConfigSubstitute(NULL, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    f->matches = FcFontSort(NULL, pattern, FcTrue, NULL, &result);
    FcPatternDestroy(pattern);
    if (!f->matches || !f->matches->nfont) return false;
    f->faces = calloc((size_t)f->matches->nfont, sizeof(*f->faces));
    if (!f->faces) return false;
    f->pixels = config->pixels ? config->pixels : 18;
    FT_Face primary = face_for(f, 'M');
    if (!primary) return false;
    FT_Size_Metrics m = primary->size->metrics;
    f->ascent = (int)(m.ascender >> 6);
    int w = (int)(m.max_advance >> 6), h = (int)((m.ascender - m.descender) >> 6);
    if (w < 1 || h < 1 || w > 256 || h > 256) return false;
    f->font = (termole_font){w, h, config->foreground, config->background, f, glyph, config->style};
    f->mask = calloc(2 * w * h, sizeof(*f->mask));
    return f->mask != NULL;
}

void release_font(typeface *f)
{
    if (f->faces) {
        for (int i = 0; i < f->matches->nfont; ++i)
            if (f->faces[i]) FT_Done_Face(f->faces[i]);
        free(f->faces);
    }
    if (f->matches) FcFontSetDestroy(f->matches);
    if (f->library) FT_Done_FreeType(f->library);
    free(f->mask);
}
