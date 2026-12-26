#define _POSIX_C_SOURCE 200809L
#include "ft_font.h"
#include "gui/font_coverage.h"
#include FT_SYNTHESIS_H
#include <stdlib.h>
#include <string.h>

static FT_Face find_face(typeface *f, uint32_t cp, bool color, const uint32_t *points, size_t count)
{
    for (int i = 0; i < f->matches->nfont; ++i) {
        FcPattern *p = f->matches->fonts[i];
        FcBool colored = FcFalse;
        if (color && (FcPatternGetBool(p, FC_COLOR, 0, &colored) != FcResultMatch || !colored))
            continue;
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
            if (FT_Set_Pixel_Sizes(face, 0, f->face_pixels[i]) &&
                (!face->num_fixed_sizes || FT_Select_Size(face, 0))) {
                FT_Done_Face(face);
                continue;
            }
            f->faces[i] = face;
        }
        if (!FT_Get_Char_Index(f->faces[i], cp)) continue;
        if (points) {
            size_t j = 1;
            for (; j < count; ++j) {
                uint32_t next = points[j];
                if (!font_control(next) && !FT_Get_Char_Index(f->faces[i], next)) break;
            }
            if (j < count) continue;
        }
        return f->faces[i];
    }
    return NULL;
}

FT_Face face_for(typeface *f, uint32_t cp)
{
    return find_face(f, cp, false, NULL, 0);
}

static const uint32_t *color_glyph(void *ctx, const termole_cell *cell)
{
    typeface *f = ctx;
    uint32_t cp = cell->codepoints[0];
    bool emoji = cp >= 0x1f000 && cp <= 0x1faff;
    for (int i = 1; i < cell->codepoint_count; ++i) {
        if (cell->codepoints[i] == 0xfe0e) return NULL;
        if (cell->codepoints[i] == 0xfe0f) emoji = true;
    }
    if (!emoji) return NULL;
    FT_Face face = find_face(f, cp, true, NULL, 0);
    if (!face || FT_Load_Char(face, cp, FT_LOAD_COLOR | FT_LOAD_RENDER)) return NULL;
    FT_Bitmap *b = &face->glyph->bitmap;
    if (b->pixel_mode != FT_PIXEL_MODE_BGRA || !b->width || !b->rows) return NULL;
    unsigned stride = 2 * f->font.width, h = f->font.height;
    unsigned w = cell->width == 2 ? stride : stride / 2;
    unsigned dw = b->width, dh = b->rows;
    if (dw > w) { dh = (unsigned)((uint64_t)dh * w / dw); dw = w; }
    if (dh > h) { dw = (unsigned)((uint64_t)dw * h / dh); dh = h; }
    if (!dw || !dh) return NULL;
    memset(f->mask, 0, (size_t)stride * h * sizeof(*f->mask));
    for (unsigned y = 0; y < dh; ++y) {
        const unsigned char *row = b->buffer + (ptrdiff_t)((uint64_t)y * b->rows / dh) * b->pitch;
        uint32_t *out = f->mask + ((h-dh)/2 + y) * stride + (w-dw)/2;
        for (unsigned x = 0; x < dw; ++x) {
            const unsigned char *p = row + 4 * ((uint64_t)x * b->width / dw);
            out[x] = ((uint32_t)p[3]<<24) | (p[2]<<16) | (p[1]<<8) | p[0];
        }
    }
    return f->mask;
}

FT_Face cluster_face(typeface *f, const termole_cell *cell)
{
    return find_face(f, cell->codepoints[0], false, cell->codepoints, cell->codepoint_count);
}

static const uint32_t *cluster(void *ctx, const termole_cell *cell, const uint32_t *points,
                               size_t count, bool *colored)
{
    typeface *f = ctx;
    int width = f->font.width * 2, height = f->font.height;
    memset(f->mask, 0, (size_t)width * height * sizeof(*f->mask));
    *colored=false;
    FT_Face shared = count > 1 ? find_face(f,points[0],false,points,count) : NULL;
    for (size_t i = 0; i < count; ++i) {
        uint32_t cp = points[i];
        if (font_control(cp)) continue;
        FT_Face face = shared ? shared : face_for(f, cp);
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

static const uint32_t *glyph(void *ctx, const termole_cell *cell)
{
    bool colored;
    return cluster(ctx,cell,cell->codepoints,cell->codepoint_count,&colored);
}

bool load_font(typeface *f, const startup_config *config,unsigned dpi)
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
    f->matches = FcFontSort(NULL, pattern, FcFalse, NULL, &result);
    FcPatternDestroy(pattern);
    if (!f->matches || !f->matches->nfont) return false;
    f->faces = calloc((size_t)f->matches->nfont, sizeof(*f->faces));
    if (!f->faces) return false;
    double base=config->points ? config->points*96.0/72 : config->pixels ? config->pixels : 18;
    double em=termole_face_em(&config->face_sizes,0,config->zoom,dpi,termole_font_pixels(config->zoom,base,dpi));
    f->pixels = (unsigned)(em+0.5);
    f->face_pixels=calloc((size_t)f->matches->nfont,sizeof(*f->face_pixels));
    if (!f->face_pixels) return false;
    /* Fontconfig may omit or reorder families. Match sizes by requested name. */
    bool individual=false;
    for (unsigned i=1;i<8;++i)
        if (config->face_sizes.points[i] || config->face_sizes.pixels[i]) individual=true;
    for (int i=0;i<f->matches->nfont;++i) {
        f->face_pixels[i]=f->pixels;
        if (!individual) continue;
        strcpy(families,config->families);
        unsigned slot=0;
        for (char *name=strtok_r(families,",",&rest);name;name=strtok_r(NULL,",",&rest),++slot) {
            FcChar8 *family=NULL;
            bool found=false;
            for (int j=0;FcPatternGetString(f->matches->fonts[i],FC_FAMILY,j,&family)==FcResultMatch;++j)
                if (!FcStrCmpIgnoreCase(family,(const FcChar8 *)name)) { found=true; break; }
            if (found) {
                f->face_pixels[i]=(unsigned)(termole_face_em(&config->face_sizes,slot,config->zoom,dpi,em)+0.5);
                break;
            }
        }
    }
    FT_Face primary = face_for(f, 'M');
    if (!primary) return false;
    FT_Size_Metrics m = primary->size->metrics;
    f->ascent = (int)(m.ascender >> 6);
    int w = (int)(m.max_advance >> 6), h = (int)((m.ascender - m.descender) >> 6);
    if (w < 1 || h < 1 || w > 256 || h > 256) return false;
    f->font = (termole_font){w, h, config->foreground, config->background, f, glyph, config->style, color_glyph, cluster};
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
    free(f->face_pixels);
    free(f->mask);
}
