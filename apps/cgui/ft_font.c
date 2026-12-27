#define _POSIX_C_SOURCE 200809L
#include "ft_font.h"
#include "gui/font_coverage.h"
#include "gui/bitmap.h"
#include "common/diagnostic.h"
#include FT_SYNTHESIS_H
#include <stdlib.h>
#include <string.h>

static unsigned cell_style(const termole_cell *cell)
{
    return !!(cell->attributes&TERMOLE_CELL_BOLD) | (!!(cell->attributes&TERMOLE_CELL_ITALIC)<<1);
}

static FT_Face match_face(typeface *f,const char *name,termole_face request,unsigned pixels)
{
    FcPattern *p=FcPatternCreate();
    if (!p) return NULL;
    FcPatternAddString(p,FC_FAMILY,(const FcChar8 *)name);
    FcPatternAddInteger(p,FC_WEIGHT,FcWeightFromOpenType((int)request.weight));
    FcPatternAddInteger(p,FC_SLANT,request.slant==1 ? FC_SLANT_OBLIQUE :
                                   request.slant==2 ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
    FcConfigSubstitute(NULL,p,FcMatchPattern);
    FcDefaultSubstitute(p);
    FcResult result;
    FcPattern *match=FcFontMatch(NULL,p,&result);
    FcPatternDestroy(p);
    if (!match) return NULL;
    /* A missing explicit family must not silently become Fontconfig's default. */
    bool found=!strcmp(name,"monospace") || !strcmp(name,"sans-serif") || !strcmp(name,"serif");
    FcChar8 *family=NULL,*file=NULL;
    for (int j=0;!found && FcPatternGetString(match,FC_FAMILY,j,&family)==FcResultMatch;++j)
        found=!FcStrCmpIgnoreCase(family,(const FcChar8 *)name);
    FT_Face face=NULL;
    int index=0;
    FcPatternGetInteger(match,FC_INDEX,0,&index);
    if (found && FcPatternGetString(match,FC_FILE,0,&file)==FcResultMatch &&
        !FT_New_Face(f->library,(const char *)file,index,&face) && FT_Set_Pixel_Sizes(face,0,pixels)) {
        FT_Done_Face(face);
        face=NULL;
    }
    FcPatternDestroy(match);
    return face;
}

static bool load_list(typeface *f,unsigned style,const char *names,const termole_face_list *spec,
                      unsigned automatic,const startup_config *cfg,unsigned dpi,double base)
{
    char buffer[256],*rest=NULL;
    strcpy(buffer,names);
    unsigned used=0,slot=0;
    for (char *name=strtok_r(buffer,",",&rest);name && slot<8;name=strtok_r(NULL,",",&rest),++slot) {
        termole_face request=termole_resolve_face(spec,slot,automatic);
        double em=termole_resolved_em(&request,cfg->face_sizes.dpi_aware,cfg->zoom,dpi,base);
        FT_Face face=match_face(f,name,request,(unsigned)(em+0.5));
        if (!face) continue;
        f->configured[style][used]=face;
        if (request.feature_count) {
            f->shapers[style][used]=hb_ft_font_create_referenced(face);
            f->feature_count[style][used]=request.feature_count;
            for (unsigned i=0;i<request.feature_count;++i) {
                unsigned t=request.features[i].tag;
                f->features[style][used][i]=(hb_feature_t){
                    HB_TAG(t,t>>8,t>>16,t>>24),request.features[i].value,0,HB_FEATURE_GLOBAL_END};
            }
        }
        f->synthetic[style][used]=(request.weight>=700 && !(face->style_flags&FT_STYLE_FLAG_BOLD) ? 1 : 0) |
            (request.slant && !(face->style_flags&FT_STYLE_FLAG_ITALIC) ? 2 : 0) |
            (request.no_antialias ? 4 : 0);
        ++used;
    }
    return used!=0;
}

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

static FT_Face styled_face(typeface *f,unsigned style,const uint32_t *points,size_t count,unsigned *synthetic)
{
    for (unsigned i=0;i<8 && f->configured[style][i];++i) {
        FT_Face face=f->configured[style][i];
        size_t j=0;
        for (;j<count;++j)
            if (!font_control(points[j]) && !FT_Get_Char_Index(face,points[j])) break;
        if (j==count) {
            if (synthetic) *synthetic=f->synthetic[style][i];
            return face;
        }
    }
    if (synthetic) *synthetic=style;
    return find_face(f,points[0],false,points,count);
}

FT_Face face_for(typeface *f, uint32_t cp)
{
    return styled_face(f,0,&cp,1,NULL);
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
    bitmap_filter filter=f->font.placement.scaling_filter;
    if ((dw<b->width || dh<b->rows) && filter!=FILTER_NONE &&
        b->width<=65535 && b->rows<=65535 && (size_t)b->width*b->rows<=16777216) {
        uint32_t *source=malloc((size_t)b->width*b->rows*sizeof *source);
        if (source) {
            for (unsigned y=0;y<b->rows;++y) {
                const unsigned char *p=b->buffer+(ptrdiff_t)y*b->pitch;
                for (unsigned x=0;x<b->width;++x,p+=4)
                    source[(size_t)y*b->width+x]=((uint32_t)p[3]<<24)|(p[2]<<16)|(p[1]<<8)|p[0];
            }
            bool ok=bitmap_shrink(filter,source,b->width,b->rows,b->width,
                f->mask+((h-dh)/2)*stride+(w-dw)/2,dw,dh,stride,f->font.placement.workers);
            free(source);
            if (ok) return f->mask;
        }
    }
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
    return styled_face(f,cell_style(cell),cell->codepoints,cell->codepoint_count,NULL);
}

static FT_UInt feature_index(typeface *f,FT_Face face,unsigned style,uint32_t cp)
{
    FT_UInt index=FT_Get_Char_Index(face,cp);
    if (!index) return 0;
    for (unsigned i=0;i<8 && f->configured[style][i];++i) {
        if (f->configured[style][i]!=face || !f->shapers[style][i]) continue;
        hb_buffer_t *buffer=hb_buffer_create();
        hb_buffer_add_utf32(buffer,&cp,1,0,1);
        hb_buffer_guess_segment_properties(buffer);
        hb_shape(f->shapers[style][i],buffer,f->features[style][i],f->feature_count[style][i]);
        unsigned n=0;
        const hb_glyph_info_t *glyphs=hb_buffer_get_glyph_infos(buffer,&n);
        if (n==1 && glyphs[0].codepoint) index=glyphs[0].codepoint;
        hb_buffer_destroy(buffer);
        break;
    }
    return index;
}

static const uint32_t *cluster(void *ctx, const termole_cell *cell, const uint32_t *points,
                               size_t count, bool *colored)
{
    typeface *f = ctx;
    int width = f->font.width * 2, height = f->font.height;
    memset(f->mask, 0, (size_t)width * height * sizeof(*f->mask));
    *colored=false;
    unsigned style=cell_style(cell),synthetic=0;
    FT_Face shared=count>1 ? styled_face(f,style,points,count,&synthetic) : NULL;
    for (size_t i = 0; i < count; ++i) {
        uint32_t cp = points[i];
        if (font_control(cp)) continue;
        FT_Face face = shared ? shared : styled_face(f,style,&cp,1,&synthetic);
        if (!face) face = face_for(f, 'M');
        bool mono=(synthetic&4)!=0;
#ifdef TERMOLE_RENDER_TRACE
        if (face) ++f->mask_loads;
#endif
        if (!face || FT_Load_Glyph(face, feature_index(f,face,style,cp), FT_LOAD_NO_BITMAP | (mono ? FT_LOAD_TARGET_MONO : FT_LOAD_TARGET_NORMAL))) continue;
        FT_GlyphSlot slot = face->glyph;
        if (synthetic&1) FT_GlyphSlot_Embolden(slot);
        if (synthetic&2) FT_GlyphSlot_Oblique(slot);
        if (FT_Render_Glyph(slot, mono ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL)) continue;
        FT_Bitmap *b = &slot->bitmap;
        if (b->pixel_mode != FT_PIXEL_MODE_GRAY && b->pixel_mode != FT_PIXEL_MODE_MONO) continue;
        for (int y = 0; y < (int)b->rows; ++y) {
            int dy = f->ascent + f->font.placement.dy - slot->bitmap_top + y;
            if (dy < 0 || dy >= height) continue;
            for (int x = 0; x < (int)b->width; ++x) {
                int dx = f->font.placement.dx + slot->bitmap_left + x;
                if (dx < 0 || dx >= width) continue;
                const unsigned char *row=b->buffer+y*b->pitch;
                unsigned a=b->pixel_mode==FT_PIXEL_MODE_MONO ?
                    ((row[x>>3] & (0x80u>>(x&7))) ? 255u : 0u) : row[x];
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
    /* Keep explicit families first. If none are installed, Fontconfig's
       implicit sans-serif default can triple the terminal's cell width. */
    if (config->families[0])
        FcPatternAddString(pattern, FC_FAMILY, (const FcChar8 *)"monospace");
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
    const termole_face_list *regular=&config->face_sizes.lists[0];
    bool individual=regular->individual;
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
    /* Fontconfig ranks concrete names above generic aliases. Resolve
       explicit lists in order before consulting its system fallback set. */
    bool styled=individual || strchr(config->families,',')!=NULL;
    for (unsigned i=0;i<8;++i)
        if (regular->faces[i].weight || regular->faces[i].slant || regular->faces[i].no_antialias || regular->faces[i].feature_count) styled=true;
    for (unsigned s=0;s<4;++s) {
        const termole_face_list *custom=&config->face_sizes.lists[s];
        if (s && *custom->names && load_list(f,s,custom->names,custom,0,config,dpi,em)) continue;
        if (styled || (s && *custom->names))
            load_list(f,s,*config->families ? config->families : "monospace",regular,s,config,dpi,em);
    }
    FT_Face primary = face_for(f, 'M');
    if (!primary) return false;
    if (!config->face_sizes.suppress_width_warning) {
        FT_Pos advance=0;
        for (const char *p="ailMW";*p;++p) {
            FT_UInt index=FT_Get_Char_Index(primary,*p);
            if (!index || FT_Load_Glyph(primary,index,FT_LOAD_NO_SCALE)) continue;
            FT_Pos width=primary->glyph->metrics.horiAdvance;
            if (advance && advance!=width) {
                app_log(APP_WARNING,"termole: %s: primary font appears proportional (disable with tweak.font-monospace-warn=false)\n",
                        primary->family_name ? primary->family_name : "font");
                break;
            }
            advance=width;
        }
    }
    FT_Size_Metrics m = primary->size->metrics;
    f->ascent = (int)(m.ascender >> 6);
    int w = (int)(m.max_advance >> 6), h = (int)((m.ascender - m.descender) >> 6);
    if (w < 1 || h < 1 || w > 256 || h > 256) return false;
    glyph_placement placement;
    if (!font_measure(&config->face_sizes,config->zoom,dpi,em,&w,&h,f->ascent,
                      -FT_MulFix(primary->underline_position,m.y_scale)/64.0,
                      FT_MulFix(primary->underline_thickness,m.y_scale)/64.0,&placement)) return false;
    f->ascent=placement.baseline;
    f->font = (termole_font){w, h, config->foreground, config->background, f, glyph, config->style, color_glyph, cluster, false, placement, NULL};
    f->mask = calloc(2 * w * h, sizeof(*f->mask));
    return f->mask != NULL;
}

void release_font(typeface *f)
{
    for (unsigned s=0;s<4;++s)
        for (unsigned i=0;i<8 && f->configured[s][i];++i) {
            if (f->shapers[s][i]) hb_font_destroy(f->shapers[s][i]);
            FT_Done_Face(f->configured[s][i]);
        }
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
