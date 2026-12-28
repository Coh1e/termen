#define COBJMACROS
#include "gui/gdi_render.h"
#include "common/render_trace.h"
#include <initguid.h>
#include <dwrite_2.h>
#include <d2d1.h>
#include <shellscalingapi.h>
#include "gui/color_font.h"
#include "gui/software.h"
#include "gui/win_surface.h"
#include "gui/gpu_retry.h"
#include "gui/bitmap.h"
#include "gui/font_coverage.h"
#include "common/diagnostic.h"

#include <stdlib.h>
#include <math.h>
#include <wchar.h>
#include <string.h>

typedef struct {
    double em;
    WCHAR name[LF_FACESIZE];
    termole_face request;
    IDWriteFont *coverage;
    IDWriteFontFace *face;
    HFONT handle;
    unsigned strike,first,last;
    bool checked;
} font_family;

typedef struct {
    font_family families[128];
    unsigned count, configured;
} font_list;

typedef struct {
    font_family *family;
    UINT16 glyph;
    uint32_t *mask;
} strike_entry;

typedef struct {
    font_family *family;
    uint32_t cp,fg,bg;
    uint32_t *pixels;
    IDWriteTextFormat *format;
    unsigned columns,length;
    WCHAR text[2*TERMOLE_CELL_MAX_CODEPOINTS];
} ink_entry;

struct termole_gdi_renderer {
    ink_entry runs[256];
    size_t run_slots;
    win_surface surface;
#ifdef TERMOLE_GPU_GLYPHS
    draw_list scene;
    gpu_retry retry;
    bool replay_scene;
#endif
    background_effect effect;
    bool argb;
    unsigned depth;
    strike_entry strikes[32][4];
    unsigned next[32];
    termole_style style;
    grid_border border;
    ID2D1DCRenderTarget *dc_target;
    ID2D1SolidColorBrush *brush;
    IDWriteBitmapRenderTarget *target;
    IDWriteRenderingParams *params;
    IDWriteRenderingParams *linear_params;
    IDWriteTextAnalyzer *analyzer;
    uint32_t *ink;
    bool bottom_up;
    HDC scratch;
    HBITMAP bitmap;
    HGDIOBJ previous;
    uint32_t *mask;
    uint32_t *pixels;
    render_cache cache;
#ifdef TERMOLE_RENDER_TRACE
    uint64_t ink_hits, ink_misses;
#endif
    search_caret search_anchor;
    int width, height;
    font_list styles[4];
    int ascent;
    glyph_placement placement;
    color_font *color[4];
    bool color_checked[4];
    float cell_width;
    float cell_height;
    uint32_t default_foreground;
    uint32_t default_background;
};

static HFONT make_font(const wchar_t* family, int size, int weight, BOOL italic, BOOL mono)
{
    BOOL smoothing=FALSE;
    UINT type=0;
    bool lcd=!mono && SystemParametersInfoW(SPI_GETFONTSMOOTHING,0,&smoothing,0) && smoothing &&
        SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE,0,&type,0) && type==FE_FONTSMOOTHINGCLEARTYPE;
    return CreateFontW(-size, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, mono ? NONANTIALIASED_QUALITY : lcd ? CLEARTYPE_QUALITY : ANTIALIASED_QUALITY,
                       FIXED_PITCH | FF_MODERN, family);
}

static void add_family(font_list *list,IDWriteFontCollection *collection,const WCHAR *name,
                       double em,termole_face request)
{
    if (list->count>=128 || wcslen(name)>=LF_FACESIZE) return;
    for (unsigned i=0;i<list->count;++i)
        if (!_wcsicmp(list->families[i].name,name)) return;
    UINT32 index;
    BOOL exists;
    if (FAILED(IDWriteFontCollection_FindFamilyName(collection,name,&index,&exists)) || !exists) return;
    IDWriteFontFamily *family=NULL;
    if (FAILED(IDWriteFontCollection_GetFontFamily(collection,index,&family))) return;
    font_family entry={.em=em,.request=request};
    wcscpy(entry.name,name);
    HRESULT result=IDWriteFontFamily_GetFirstMatchingFont(family,(DWRITE_FONT_WEIGHT)request.weight,
        DWRITE_FONT_STRETCH_NORMAL,(DWRITE_FONT_STYLE)request.slant,&entry.coverage);
    IDWriteFontFamily_Release(family);
    if (FAILED(result)) return;
    // A typographic family can have a different Win32 name. Passing the
    // former to CreateFontW can silently select an unrelated system font.
    IDWriteLocalizedStrings *aliases=NULL;
    WCHAR gdi_name[LF_FACESIZE];
    const WCHAR *selected=name;
    if (SUCCEEDED(IDWriteFont_GetInformationalStrings(entry.coverage,
            DWRITE_INFORMATIONAL_STRING_WIN32_FAMILY_NAMES,&aliases,&exists)) && aliases) {
        if (exists && SUCCEEDED(IDWriteLocalizedStrings_GetString(aliases,0,gdi_name,LF_FACESIZE)) &&
            *gdi_name) selected=gdi_name;
        IDWriteLocalizedStrings_Release(aliases);
    }
    entry.handle=make_font(selected,(int)(em+0.5),request.weight,request.slant!=0,request.no_antialias);
    if (entry.handle) list->families[list->count++]=entry;
    else IDWriteFont_Release(entry.coverage);
}

static void load_list(font_list *list,IDWriteFontCollection *collection,const WCHAR *names,
                      const termole_face_list *spec,unsigned automatic,double base,
                      int aware,termole_zoom zoom,unsigned dpi)
{
    for (unsigned i=0;*names;++i) {
        const WCHAR *comma=wcschr(names,L',');
        const WCHAR *end=comma ? comma : names+wcslen(names);
        while (names<end && *names==' ') ++names;
        while (end>names && end[-1]==' ') --end;
        if (end>names && end-names<LF_FACESIZE) {
            WCHAR name[LF_FACESIZE]={0};
            wmemcpy(name,names,end-names);
            termole_face face=termole_resolve_face(spec,i,automatic);
            double em=termole_resolved_em(&face,aware,zoom,dpi,base);
            add_family(list,collection,name,em,face);
        }
        if (!comma) break;
        names=comma+1;
    }
}

static bool load_families(termole_gdi_renderer *r,const WCHAR *names,double size,
                          const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi)
{
    IDWriteFactory *factory=NULL;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,&IID_IDWriteFactory,(IUnknown **)&factory))) return false;
    IDWriteFontCollection *collection=NULL;
    HRESULT result=IDWriteFactory_GetSystemFontCollection(factory,&collection,FALSE);
    IDWriteFactory_Release(factory);
    if (FAILED(result)) return false;
    int aware=sizes && sizes->dpi_aware;
    for (unsigned s=0;s<4;++s) {
        font_list *list=&r->styles[s];
        if (s && sizes && sizes->lists[s].names[0]) {
            const termole_face_list *spec=&sizes->lists[s];
            WCHAR custom[256];
            if (MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,spec->names,-1,custom,256))
                load_list(list,collection,custom,spec,0,size,aware,zoom,dpi);
        }
        const termole_face_list *regular=sizes ? &sizes->lists[0] : NULL;
        if (!list->count) load_list(list,collection,names,regular,s,size,aware,zoom,dpi);
        if (!list->count) add_family(list,collection,L"Consolas",size,termole_resolve_face(regular,0,s));
        if (!list->count) { IDWriteFontCollection_Release(collection); return false; }
        list->configured=list->count;
        if (!s) size=list->families[0].em;
        add_family(list,collection,L"Segoe UI Emoji",size,termole_resolve_face(NULL,0,s));
        add_family(list,collection,L"Segoe UI Symbol",size,termole_resolve_face(NULL,0,s));
    }
    IDWriteFontCollection_Release(collection);
    return true;
}

static bool private_use(uint32_t cp)
{
    return (cp>=0xe000 && cp<=0xf8ff) || (cp>=0xf0000 && cp<=0xffffd) ||
           (cp>=0x100000 && cp<=0x10fffd);
}

static font_family *select_family(termole_gdi_renderer *r, const uint32_t *text, unsigned count, unsigned style)
{
    font_list *list=&r->styles[style];
    font_family *fallback = NULL;
    // Private-use mappings have meaning only in the user's chosen fonts.
    unsigned limit=count && private_use(text[0]) ? list->configured : list->count;
    for (unsigned i = 0; i < limit; ++i) {
        font_family *face = &list->families[i];
        unsigned j = 0;
        for (; j < count; ++j) {
            if (font_control(text[j])) continue;
            BOOL supported = FALSE;
            if (FAILED(IDWriteFont_HasCharacter(face->coverage, text[j], &supported)) || !supported)
                break;
            if (!fallback) fallback = face;
        }
        if (j == count) return face;
    }
    return fallback ? fallback : &list->families[0];
}

const wchar_t *termole_gdi_cluster_family(termole_gdi_renderer *r, const termole_cell *cell, unsigned style)
{
    return r && cell && cell->codepoint_count <= TERMOLE_CELL_MAX_CODEPOINTS && style < 4 ?
        select_family(r, cell->codepoints, cell->codepoint_count, style)->name : NULL;
}

const wchar_t *termole_gdi_family(termole_gdi_renderer *r, uint32_t cp, unsigned style)
{
    return r && style < 4 ? select_family(r, &cp, 1, style)->name : NULL;
}

static D2D1_COLOR_F ink_color(uint32_t rgb)
{
    return (D2D1_COLOR_F){((rgb>>16)&255)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f,1};
}

static void release_dc_target(termole_gdi_renderer *r)
{
    if (r->brush) ID2D1SolidColorBrush_Release(r->brush);
    if (r->dc_target) ID2D1DCRenderTarget_Release(r->dc_target);
    r->brush=NULL;
    r->dc_target=NULL;
}

static void init_dc_target(termole_gdi_renderer *r)
{
    ID2D1Factory *factory=NULL;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&IID_ID2D1Factory,NULL,(void**)&factory))) return;
    D2D1_RENDER_TARGET_PROPERTIES props={.type=D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        .pixelFormat={DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE},.dpiX=96,.dpiY=96};
    HRESULT hr=ID2D1Factory_CreateDCRenderTarget(factory,&props,&r->dc_target);
    ID2D1Factory_Release(factory);
    if (FAILED(hr)) return;
    RECT rect={0,0,2*(int)r->cell_width,(int)r->cell_height};
    D2D1_COLOR_F initial=ink_color(0);
    if (FAILED(ID2D1DCRenderTarget_BindDC(r->dc_target,r->scratch,&rect)) ||
        FAILED(ID2D1DCRenderTarget_CreateSolidColorBrush(r->dc_target,&initial,NULL,&r->brush)))
        release_dc_target(r);
}

static void configure_coverage(termole_gdi_renderer *r)
{
    if (!r->dc_target) return;
    /* Linear blending needs uncorrected coverage, without display contrast
       or subpixel filtering applied by DirectWrite before compositing. */
    bool linear=r->placement.gamma_correct && r->linear_params;
    ID2D1DCRenderTarget_SetTextAntialiasMode(r->dc_target,
        linear ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT);
    ID2D1DCRenderTarget_SetTextRenderingParams(r->dc_target,linear ? r->linear_params : NULL);
}

/* Keep the DirectWrite bitmap target for systems where the DC target fails. */
static void init_ink(termole_gdi_renderer *r)
{
    IDWriteFactory *factory=NULL;
    IDWriteGdiInterop *interop=NULL;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,&IID_IDWriteFactory,(IUnknown **)&factory))) return;
    int w=2*(int)r->cell_width,h=(int)r->cell_height;
    (void)IDWriteFactory_CreateTextAnalyzer(factory,&r->analyzer);
    if (SUCCEEDED(IDWriteFactory_CreateRenderingParams(factory,&r->params)) &&
        SUCCEEDED(IDWriteFactory_GetGdiInterop(factory,&interop)) &&
        SUCCEEDED(IDWriteGdiInterop_CreateBitmapRenderTarget(interop,NULL,w,h,&r->target)) &&
        SUCCEEDED(IDWriteBitmapRenderTarget_SetPixelsPerDip(r->target,1.0f))) {
        HDC dc=IDWriteBitmapRenderTarget_GetMemoryDC(r->target);
        DIBSECTION dib={0};
        if (GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof dib,&dib)==sizeof dib &&
            dib.dsBm.bmHeight==h && dib.dsBm.bmBitsPixel==32 && dib.dsBm.bmWidthBytes==4*w &&
            dib.dsBm.bmBits) {
            /* GetObject returns a positive height even for top-down DIBs. */
            uint32_t *bits=dib.dsBm.bmBits;
            bits[0]=0;
            if (SetPixelV(dc,0,0,RGB(255,255,255)) && GdiFlush()) {
                r->bottom_up=!bits[0];
                r->ink=bits;
            }
        }
    }
    if (r->ink) {
        init_dc_target(r);
        if (r->dc_target && SUCCEEDED(IDWriteFactory_CreateCustomRenderingParams(factory,1,0,0,
            DWRITE_PIXEL_GEOMETRY_FLAT,DWRITE_RENDERING_MODE_DEFAULT,&r->linear_params)))
            configure_coverage(r);
        const size_t max_slots=(2u*1024*1024)/(w*h*sizeof(uint32_t));
        r->run_slots=max_slots<ARRAYSIZE(r->runs) ? max_slots : ARRAYSIZE(r->runs);
    }
    if (interop) IDWriteGdiInterop_Release(interop);
    IDWriteFactory_Release(factory);
}

static UINT32 digit_advance(font_family *family, bool warn)
{
    IDWriteFontFace *face=NULL;
    if (FAILED(IDWriteFont_CreateFontFace(family->coverage,&face))) return 0;
    const UINT32 sample[]={'0','a','i','l','M','W'};
    UINT16 ids[ARRAYSIZE(sample)];
    DWRITE_GLYPH_METRICS metrics[ARRAYSIZE(sample)];
    const UINT32 count=warn ? ARRAYSIZE(sample) : 1;
    UINT32 advance=0;
    if (SUCCEEDED(IDWriteFontFace_GetGlyphIndices(face,sample,count,ids)) &&
        SUCCEEDED(IDWriteFontFace_GetDesignGlyphMetrics(face,ids,count,metrics,FALSE))) {
        if (ids[0]) advance=metrics[0].advanceWidth;
        int first=-1;
        for (int i=1;i<(int)count;++i) if (ids[i]) {
            if (first<0) first=i;
            if (metrics[first].advanceWidth!=metrics[i].advanceWidth) {
                char name[4*LF_FACESIZE]={0};
                WideCharToMultiByte(CP_UTF8,0,family->name,-1,name,sizeof name,NULL,NULL);
                app_log(APP_WARNING,"termole: %s: primary font appears proportional (disable with tweak.font-monospace-warn=false)\n",name);
                break;
            }
        }
    }
    IDWriteFontFace_Release(face);
    return advance;
}

termole_gdi_renderer* termole_gdi_create(const wchar_t* font_family, double em, int theme)
{
    return termole_gdi_create_sized(font_family,em,theme,NULL,(termole_zoom){0},96);
}

termole_gdi_renderer* termole_gdi_create_sized(const wchar_t *font_family,double em,int theme,
    const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi)
{
    if (!(em >= 6)) em = 6;
    if (em > 96) em = 96;
    const wchar_t* family = (font_family && *font_family) ? font_family : L"Consolas";

    termole_gdi_renderer* renderer = calloc(1, sizeof(*renderer));
    if (!renderer) return NULL;

    if (!load_families(renderer,family,termole_face_em(sizes,0,zoom,dpi,em),sizes,zoom,dpi)) {
        termole_gdi_destroy(renderer);
        return NULL;
    }

    em=renderer->styles[0].families[0].em;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) {
        termole_gdi_destroy(renderer);
        return NULL;
    }
    HGDIOBJ previous = SelectObject(dc, renderer->styles[0].families[0].handle);
    TEXTMETRICW metrics;
    GetTextMetricsW(dc, &metrics);
    renderer->ascent = metrics.tmAscent;
    SIZE extent = { 0, 0 };
    GetTextExtentPoint32W(dc, L"M", 1, &extent);
    renderer->cell_width = (float)(extent.cx > 0 ? extent.cx : metrics.tmAveCharWidth);
    renderer->cell_height = (float)(metrics.tmHeight + metrics.tmExternalLeading);
    /* GDI rounds the requested em and includes Windows-specific leading.
       Use the unrounded em and the primary face's design metrics for layout. */
    DWRITE_FONT_METRICS fm;
    IDWriteFont_GetMetrics(renderer->styles[0].families[0].coverage, &fm);
    /* Keep the grid tied to the digit advance when fallback selects a
       proportional face. Retain the GDI estimate for faces without zero. */
    UINT32 advance=digit_advance(&renderer->styles[0].families[0],sizes && !sizes->suppress_width_warning);
    if (advance && fm.designUnitsPerEm)
        renderer->cell_width=(float)fmax(1,round(em*advance/fm.designUnitsPerEm));
    if (fm.designUnitsPerEm && (fm.ascent || fm.descent)) {
        double unit = em / fm.designUnitsPerEm;
        double height = ceil(unit * (fm.ascent + fm.descent + (fm.lineGap > 0 ? fm.lineGap : 0)));
        renderer->cell_height = (float)height;
        renderer->ascent = (int)round((height + unit * (fm.ascent - fm.descent)) / 2);
    }
    SelectObject(dc, previous);
    DeleteDC(dc);

    int w=(int)renderer->cell_width,h=(int)renderer->cell_height;
    if (w<=0 || h<=0 || !font_measure(sizes,zoom,dpi,em,&w,&h,renderer->ascent,
        fm.designUnitsPerEm ? -em*fm.underlinePosition/fm.designUnitsPerEm : 0,
        fm.designUnitsPerEm ? em*fm.underlineThickness/fm.designUnitsPerEm : 1,&renderer->placement)) {
        termole_gdi_destroy(renderer);
        return NULL;
    }

    renderer->cell_width=(float)w;
    renderer->cell_height=(float)h;
    renderer->ascent=renderer->placement.baseline;
    if (theme == 1) {
        renderer->default_foreground = 0x001E1E1Eu;
        renderer->default_background = 0x00FAFAFAu;
    } else {
        renderer->default_foreground = 0x00CCCCCCu;
        renderer->default_background = 0x000C0C0Cu;
    }
    renderer->scratch = CreateCompatibleDC(NULL);
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 2 * (int)renderer->cell_width;
    info.bmiHeader.biHeight = -(int)renderer->cell_height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    renderer->bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS,
                                        (void **)&renderer->mask, NULL, 0);
    if (!renderer->scratch || !renderer->bitmap) {
        termole_gdi_destroy(renderer);
        return NULL;
    }
    renderer->previous = SelectObject(renderer->scratch, renderer->bitmap);
    SetTextAlign(renderer->scratch, TA_BASELINE | TA_LEFT);
    SetTextColor(renderer->scratch, RGB(255,255,255));
    SetBkColor(renderer->scratch, 0);
    renderer->depth=sizes ? sizes->surface_depth : 0;
    if (!renderer->depth && renderer->placement.gamma_correct) renderer->depth=16;
    init_ink(renderer);
    return renderer;
}

void termole_gdi_precision(termole_gdi_renderer *r,unsigned depth,bool gamma)
{
    if (!depth && gamma) depth=16;
    if (depth!=r->depth) win_surface_close(&r->surface);
    if (gamma!=r->placement.gamma_correct) {
        r->placement.gamma_correct=gamma;
        configure_coverage(r);
        render_cache_reset(&r->cache);
        for (size_t i=0;i<r->run_slots;++i) {
            free(r->runs[i].pixels);
            r->runs[i]=(ink_entry){0};
        }
    }
    r->depth=depth;
}

void termole_gdi_colors(termole_gdi_renderer *renderer, uint32_t fg, uint32_t bg)
{
    if (fg <= 0xffffff) renderer->default_foreground = fg;
    if (bg <= 0xffffff) renderer->default_background = bg;
}

void termole_gdi_border(termole_gdi_renderer *renderer,grid_border border)
{
    renderer->border=border;
}

void termole_gdi_style(termole_gdi_renderer *renderer, const termole_style *style)
{
    renderer->style = *style;
}

void termole_gdi_destroy(termole_gdi_renderer* renderer)
{
    if (!renderer) return;
    for (unsigned s=0;s<4;++s) {
        font_list *list=&renderer->styles[s];
        for (unsigned i=0;i<list->count;++i) {
            if (list->families[i].face) IDWriteFontFace_Release(list->families[i].face);
            DeleteObject(list->families[i].handle);
            IDWriteFont_Release(list->families[i].coverage);
        }
    }
    for (unsigned b=0;b<32;++b)
        for (unsigned i=0;i<4;++i) free(renderer->strikes[b][i].mask);
    for (size_t i=0;i<renderer->run_slots;++i) free(renderer->runs[i].pixels);
    release_dc_target(renderer);
    if (renderer->target) IDWriteBitmapRenderTarget_Release(renderer->target);
    if (renderer->analyzer) IDWriteTextAnalyzer_Release(renderer->analyzer);
    if (renderer->params) IDWriteRenderingParams_Release(renderer->params);
    if (renderer->linear_params) IDWriteRenderingParams_Release(renderer->linear_params);
    if (renderer->previous) SelectObject(renderer->scratch, renderer->previous);
    if (renderer->bitmap) DeleteObject(renderer->bitmap);
    if (renderer->scratch) DeleteDC(renderer->scratch);
    for (unsigned i=0;i<4;++i) color_font_destroy(renderer->color[i]);
    render_cache_reset(&renderer->cache);
    win_surface_close(&renderer->surface);
#ifdef TERMOLE_GPU_GLYPHS
    draw_list_destroy(&renderer->scene);
#endif
    free(renderer->pixels);
    free(renderer);
}

float termole_gdi_cell_width(const termole_gdi_renderer* renderer)
{
    return renderer ? renderer->cell_width : 0.0f;
}

unsigned termole_gdi_font_dpi(HWND window,unsigned system,const termole_face_sizes *sizes)
{
    if (!sizes || !sizes->dpi_aware) return system;
    HMONITOR monitor=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
    UINT x=0,y=0;
    if (!monitor || FAILED(GetDpiForMonitor(monitor,MDT_RAW_DPI,&x,&y))) return system;
    return termole_font_dpi(1,system,y);
}

HFONT termole_gdi_face(const termole_gdi_renderer *renderer,unsigned style,unsigned index,
                       double *em,termole_face *request)
{
    if (!renderer || style>=4 || index>=renderer->styles[style].count) return NULL;
    const font_family *face=&renderer->styles[style].families[index];
    if (em) *em=face->em;
    if (request) *request=face->request;
    return face->handle;
}

int termole_gdi_baseline(const termole_gdi_renderer *renderer)
{
    return renderer ? renderer->ascent : 0;
}

bool termole_gdi_client_rect(const termole_gdi_renderer *renderer,grid_layout padding,
                             unsigned dpi,bool pixels,unsigned width,unsigned height,RECT *out)
{
    if (!renderer || !out || !dpi || !width || !height) return false;
    uint64_t w,h;
    if (pixels) {
        w=((uint64_t)width*dpi+48)/96;
        h=((uint64_t)height*dpi+48)/96;
    } else {
        w=(uint64_t)width*(unsigned)renderer->cell_width+grid_horizontal(padding);
        h=(uint64_t)height*(unsigned)renderer->cell_height+grid_window_height(padding);
    }
    if (!w || !h || w>INT16_MAX || h>INT16_MAX) return false;
    *out=(RECT){0,0,(LONG)w,(LONG)h};
    return true;
}

float termole_gdi_cell_height(const termole_gdi_renderer* renderer)
{
    return renderer ? renderer->cell_height : 0.0f;
}

static void append_codepoint(WCHAR* out, int* length, uint32_t codepoint)
{
    if (codepoint > 0x10FFFF) codepoint = 0xFFFD;
    if (codepoint >= 0x10000) {
        codepoint -= 0x10000;
        out[(*length)++] = (WCHAR)(0xD800 + (codepoint >> 10));
        out[(*length)++] = (WCHAR)(0xDC00 + (codepoint & 0x3FF));
    } else {
        out[(*length)++] = (WCHAR)codepoint;
    }
}


static color_font *emoji_font(termole_gdi_renderer *r,const termole_cell *cell)
{
    unsigned style=(cell->attributes&TERMOLE_CELL_BOLD ? 1u : 0u) |
                   (cell->attributes&TERMOLE_CELL_ITALIC ? 2u : 0u);
    if (!r->color_checked[style]) {
        font_list *list=&r->styles[style];
        for (unsigned i=0;i<list->count;++i) {
            font_family *face=&list->families[i];
            if (_wcsicmp(face->name,L"Segoe UI Emoji")) continue;
            r->color[style]=color_font_create((float)face->em,2*(int)r->cell_width,
                (int)r->cell_height,r->ascent,face->request.no_antialias);
            break;
        }
        r->color_checked[style]=true;
    }
    return r->color[style];
}

static int emoji_text(const termole_cell *cell,WCHAR *text)
{
    bool emoji = cell->codepoints[0] >= 0x1f000 && cell->codepoints[0] <= 0x1faff;
    int length = 0;
    for (uint8_t i = 0; i < cell->codepoint_count; ++i) {
        if (cell->codepoints[i] == 0xfe0e) return 0;
        if (cell->codepoints[i] == 0xfe0f || cell->codepoints[i] == 0x20e3) emoji = true;
        append_codepoint(text, &length, cell->codepoints[i]);
    }
    return emoji ? length : 0;
}

static const uint32_t *color_glyph(void *context, const termole_cell *cell)
{
    WCHAR text[TERMOLE_CELL_MAX_CODEPOINTS * 2];
    int length=emoji_text(cell,text);
    return length ? color_font_draw(emoji_font(context,cell), text, length, cell->width == 2 ? 2 : 1) : NULL;
}

static unsigned be16(const BYTE *p) { return (unsigned)p[0]*256+p[1]; }
static uint32_t be32(const BYTE *p) { return (be16(p)<<16)|be16(p+2); }

/* CBLC and EBLC use 48-byte size records. sbix instead stores offsets to
   its strikes. Only use the nearest strike if it exceeds the requested em. */
static void choose_strike(font_family *family)
{
    const UINT32 tags[]={DWRITE_MAKE_OPENTYPE_TAG('C','B','L','C'),
                         DWRITE_MAKE_OPENTYPE_TAG('E','B','L','C'),
                         DWRITE_MAKE_OPENTYPE_TAG('s','b','i','x')};
    family->checked=true;
    for (unsigned table=0;table<3;++table) {
        const void *data=NULL;
        void *context=NULL;
        UINT32 size=0;
        BOOL exists=FALSE;
        if (FAILED(IDWriteFontFace_TryGetFontTable(family->face,tags[table],&data,&size,&context,&exists)) || !exists)
            continue;
        if (data && size>=8) {
            const BYTE *p=data;
            unsigned stride=table==2 ? 4 : 48;
            uint32_t count=be32(p+4);
            if (count>(size-8)/stride) count=(size-8)/stride;
            for (uint32_t i=0;i<count;++i) {
                const BYTE *entry=p+8+i*stride;
                unsigned em;
                if (table==2) {
                    uint32_t off=be32(entry);
                    if (off>size-2) continue;
                    em=be16(p+off);
                } else em=entry[45];
                if (!em || em>1024 || (family->strike &&
                    fabs(em-family->em)>=fabs(family->strike-family->em))) continue;
                family->strike=em;
                family->first=table==2 ? 0 : be16(entry+40);
                family->last=table==2 ? 65535 : be16(entry+42);
            }
        }
        IDWriteFontFace_ReleaseFontTable(family->face,context);
    }
}

static const uint32_t *strike_mask(termole_gdi_renderer *r,font_family *family,UINT16 index)
{
    if (r->placement.scaling_filter==FILTER_NONE) return NULL;
    if (!family->checked) choose_strike(family);
    if (family->strike<=family->em || index<family->first || index>family->last) return NULL;
    double ratio=family->strike/family->em;
    if (ratio>128) return NULL;
    int w=2*(int)r->cell_width,h=(int)r->cell_height;
    int sw=(int)ceil(w*ratio),sh=(int)ceil(h*ratio);
    if (sw>65535 || sh>65535 || (size_t)sw*sh>4194304 || (size_t)w*h>65536) return NULL;
    /* Cache coverage only, so selection, inverse and palette changes can
       reuse it without retaining any caller-owned cell or foreground data. */
    unsigned bucket=index%32;
    for (unsigned i=0;i<4;++i) {
        strike_entry *hit=&r->strikes[bucket][i];
        if (hit->family==family && hit->glyph==index) return hit->mask;
    }
    IDWriteFactory *factory=NULL;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,&IID_IDWriteFactory,(IUnknown **)&factory))) return NULL;
    FLOAT advance=(FLOAT)sw/2;
    DWRITE_GLYPH_OFFSET offset={0};
    DWRITE_GLYPH_RUN run={family->face,(FLOAT)family->strike,1,&index,&advance,&offset,FALSE,0};
    IDWriteGlyphRunAnalysis *analysis=NULL;
    HRESULT hr=IDWriteFactory_CreateGlyphRunAnalysis(factory,&run,1,NULL,DWRITE_RENDERING_MODE_ALIASED,
        DWRITE_MEASURING_MODE_NATURAL,(FLOAT)(r->placement.dx*ratio),
        (FLOAT)((r->ascent+r->placement.dy)*ratio),&analysis);
    IDWriteFactory_Release(factory);
    if (FAILED(hr)) return NULL;
    RECT bounds={0,0,sw,sh};
    uint32_t *src=malloc((size_t)sw*sh*sizeof *src);
    BYTE *alpha=(BYTE *)src;
    hr=src ? IDWriteGlyphRunAnalysis_CreateAlphaTexture(analysis,DWRITE_TEXTURE_ALIASED_1x1,
        &bounds,alpha,sw*sh) : E_OUTOFMEMORY;
    IDWriteGlyphRunAnalysis_Release(analysis);
    if (FAILED(hr)) { free(src); return NULL; }
    for (int i=sw*sh-1;i>=0;--i) src[i]=alpha[i]*0x01010101u;
    uint32_t *mask=malloc((size_t)w*h*sizeof *mask);
    bool ok=mask && bitmap_shrink(r->placement.scaling_filter,src,sw,sh,sw,mask,w,h,w,r->placement.workers);
    free(src);
    if (!ok) { free(mask); return NULL; }
    strike_entry *slot=&r->strikes[bucket][r->next[bucket]++%4];
    free(slot->mask);
    *slot=(strike_entry){family,index,mask};
    return mask;
}

/* Shape one scalar within its terminal cell. Never join neighboring cells. */
static UINT16 feature_index(termole_gdi_renderer *r,font_family *family,UINT32 cp,UINT16 fallback)
{
    const termole_face *spec=&family->request;
    if (!spec->feature_count || !r->analyzer) return fallback;
    DWRITE_FONT_FEATURE features[16];
    for (unsigned i=0;i<spec->feature_count;++i) {
        features[i].nameTag=(DWRITE_FONT_FEATURE_TAG)spec->features[i].tag;
        features[i].parameter=spec->features[i].value;
    }
    DWRITE_TYPOGRAPHIC_FEATURES set={features,spec->feature_count};
    const DWRITE_TYPOGRAPHIC_FEATURES *sets[]={&set};
    WCHAR text[2]={(WCHAR)cp,0};
    UINT32 length=1,count=0;
    if (cp>0xffff) {
        text[0]=(WCHAR)(0xd800+((cp-0x10000)>>10));
        text[1]=(WCHAR)(0xdc00+(cp&1023));
        length=2;
    }
    DWRITE_SCRIPT_ANALYSIS script={0};
    UINT16 clusters[2],indices[8];
    DWRITE_SHAPING_TEXT_PROPERTIES props[2];
    DWRITE_SHAPING_GLYPH_PROPERTIES glyphs[8];
    HRESULT hr=IDWriteTextAnalyzer_GetGlyphs(r->analyzer,text,length,family->face,FALSE,FALSE,
        &script,L"en-us",NULL,sets,&length,1,8,clusters,props,indices,glyphs,&count);
    return SUCCEEDED(hr) && count==1 && indices[0] ? indices[0] : fallback;
}

static const uint32_t *natural_glyph(termole_gdi_renderer *r,font_family *family,UINT32 cp,uint32_t fg,uint32_t bg)
{
    if (!r->ink || family->request.no_antialias) return NULL;
    if (!family->face && FAILED(IDWriteFont_CreateFontFace(family->coverage,&family->face))) return NULL;
    UINT16 index=0;
    if (FAILED(IDWriteFontFace_GetGlyphIndices(family->face,&cp,1,&index)) || (!index && !private_use(cp))) return NULL;
    /* Preserve the selected face's .notdef for missing private-use icons. */
    if (index) index=feature_index(r,family,cp,index);
    const uint32_t *mask=strike_mask(r,family,index);
    if (mask) {
        size_t count=2*(size_t)r->cell_width*(size_t)r->cell_height;
        for (size_t i=0;i<count;++i) {
            unsigned a=mask[i]>>24;
            uint32_t pixel=0;
            for (int shift=0;shift<24;shift+=8)
                pixel|=((((fg>>shift)&255)*a+((bg>>shift)&255)*(255-a)+127)/255)<<shift;
            r->ink[i]=pixel;
        }
        return r->ink;
    }
    FLOAT advance=r->cell_width;
    DWRITE_GLYPH_OFFSET offset={0};
    DWRITE_GLYPH_RUN run={family->face,(FLOAT)family->em,1,&index,&advance,&offset,FALSE,0};
    size_t count=2*(size_t)r->cell_width*(size_t)r->cell_height;
    if (r->dc_target) {
        D2D1_COLOR_F paper=ink_color(bg),ink=ink_color(fg);
        D2D1_POINT_2F point={r->placement.dx,r->ascent+r->placement.dy};
        ID2D1DCRenderTarget_BeginDraw(r->dc_target);
        ID2D1DCRenderTarget_Clear(r->dc_target,&paper);
        ID2D1SolidColorBrush_SetColor(r->brush,&ink);
        ID2D1DCRenderTarget_DrawGlyphRun(r->dc_target,point,&run,(ID2D1Brush*)r->brush,DWRITE_MEASURING_MODE_NATURAL);
        if (SUCCEEDED(ID2D1DCRenderTarget_EndDraw(r->dc_target,NULL,NULL)) && GdiFlush()) return r->mask;
        release_dc_target(r);
    }
    for (size_t i=0;i<count;++i) r->ink[i]=bg;
    HRESULT result=IDWriteBitmapRenderTarget_DrawGlyphRun(r->target,r->placement.dx,
        r->ascent+r->placement.dy,DWRITE_MEASURING_MODE_NATURAL,&run,r->params,RGB(fg>>16,(fg>>8)&255,fg&255),NULL);
    if (FAILED(result)) return NULL;
    if (!r->bottom_up) return r->ink;
    int stride=2*(int)r->cell_width,h=(int)r->cell_height;
    for (int y=0;y<h;++y)
        memcpy(r->mask+y*stride,r->ink+(h-1-y)*stride,stride*sizeof(*r->mask));
    return r->mask;
}

static const uint32_t *native_color(termole_gdi_renderer *r,const ink_entry *key)
{
    D2D1_COLOR_F paper=ink_color(key->bg),ink=ink_color(key->fg);
    FLOAT x=r->placement.dx,y=r->placement.dy;
    D2D1_RECT_F rect={x,y,x+r->cell_width*key->columns,y+r->cell_height};
    ID2D1DCRenderTarget *target=r->dc_target;
    ID2D1DCRenderTarget_BeginDraw(target);
    ID2D1DCRenderTarget_Clear(target,&paper);
    ID2D1SolidColorBrush_SetColor(r->brush,&ink);
    ID2D1DCRenderTarget_DrawText(target,key->text,key->length,key->format,&rect,(ID2D1Brush*)r->brush,
        D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT,DWRITE_MEASURING_MODE_NATURAL);
    if (SUCCEEDED(ID2D1DCRenderTarget_EndDraw(target,NULL,NULL)) && GdiFlush()) return r->mask;
    release_dc_target(r);
    return NULL;
}

static const uint32_t *opaque_glyph(void *context,const termole_cell *cell,uint32_t fg,uint32_t bg)
{
    termole_gdi_renderer *r=context;
    unsigned style=(cell->attributes&TERMOLE_CELL_BOLD ? 1u : 0u) |
                   (cell->attributes&TERMOLE_CELL_ITALIC ? 2u : 0u);
    uint32_t cp=cell->codepoints[0];
    ink_entry key={.cp=cp,.fg=fg,.bg=bg};
    if (cell->codepoint_count==1 && cp<0x1f000 && !font_control(cp)) {
        key.family=select_family(r,cell->codepoints,1,style);
    } else {
        /* Keep premultiplied layers for linear blending, hidden blink ink
           and extended clusters whose text lives outside this cell. */
        if (!r->dc_target || r->placement.gamma_correct || (cell->attributes&TERMOLE_CELL_BLINK) ||
            cell->codepoint_count>=TERMOLE_CELL_MAX_CODEPOINTS) return NULL;
        key.length=emoji_text(cell,key.text);
        if (!key.length) return NULL;
        key.format=color_font_format(emoji_font(r,cell));
        if (!key.format) return NULL;
        key.columns=cell->width==2 ? 2 : 1;
    }
    /* A DC draw synchronizes with GDI. Cache complete runs, including the
       background because Direct2D adjusts edge pixels to both colors. */
    uint32_t hash=cp*2654435761u+fg*2246822519u+bg*3266489917u+style;
    ink_entry *entry=r->run_slots ? &r->runs[(hash^(hash>>16))%r->run_slots] : NULL;
    if (entry && entry->family==key.family && entry->cp==cp && entry->fg==fg && entry->bg==bg &&
        entry->format==key.format && entry->columns==key.columns && entry->length==key.length &&
        !memcmp(entry->text,key.text,key.length*sizeof(WCHAR))) {
#ifdef TERMOLE_RENDER_TRACE
        ++r->ink_hits;
#endif
        return entry->pixels;
    }
#ifdef TERMOLE_RENDER_TRACE
    ++r->ink_misses;
#endif
    const uint32_t *pixels=key.format ? native_color(r,&key) : natural_glyph(r,key.family,cp,fg,bg);
    if (!pixels || !entry) return pixels;
    size_t bytes=2*(size_t)r->cell_width*(size_t)r->cell_height*sizeof(uint32_t);
    key.pixels=entry->pixels ? entry->pixels : malloc(bytes);
    if (!key.pixels) return pixels;
    memcpy(key.pixels,pixels,bytes);
    *entry=key;
    return key.pixels;
}

static const uint32_t *draw_text(termole_gdi_renderer *renderer, const termole_cell *cell,
                                 const uint32_t *points, unsigned count, WCHAR *text, int length)
{
    bool bold = cell->attributes & TERMOLE_CELL_BOLD;
    bool italic = cell->attributes & TERMOLE_CELL_ITALIC;
    unsigned style = bold | (italic << 1);
    font_family *family = select_family(renderer, points, count, style);
    if (count==1 && !font_control(points[0])) {
        // A coverage mask is the same natural run drawn white on black.
        // Reuse it across cells and color changes instead of synchronizing
        // the Direct2D DC for every occurrence of a glyph.
        const uint32_t *ink=cell->codepoint_count==1 && cell->codepoints[0]==points[0] && points[0]<0x1f000
            ? opaque_glyph(renderer,cell,0xffffff,0)
            : natural_glyph(renderer,family,points[0],0xffffff,0);
        if (ink) return ink;
    }
    HFONT font = family->handle;
    HDC dc = renderer->scratch;
    HGDIOBJ previous = SelectObject(dc, font);
    RECT rect = {0, 0, 2 * (int)renderer->cell_width, (int)renderer->cell_height};
    UINT flags=ETO_OPAQUE;
    WCHAR missing=0;
    WCHAR alternate=0;
    if (count==1 && family->request.feature_count &&
        (family->face || SUCCEEDED(IDWriteFont_CreateFontFace(family->coverage,&family->face)))) {
        alternate=feature_index(renderer,family,points[0],0);
        if (alternate) {
            flags|=ETO_GLYPH_INDEX;
            text=&alternate;
            length=1;
        }
    }
    if (count && private_use(points[0])) {
        // GDI font linking can substitute an unrelated private-use symbol.
        // Use the selected font's .notdef glyph when no face covers the icon.
        BOOL supported=FALSE;
        if (SUCCEEDED(IDWriteFont_HasCharacter(family->coverage,points[0],&supported)) && !supported) {
            flags|=ETO_GLYPH_INDEX;
            text=&missing;
            length=1;
        }
    }
    BOOL ok = ExtTextOutW(dc, renderer->placement.dx, renderer->ascent+renderer->placement.dy, flags, &rect, text, length, NULL);
    SelectObject(dc, previous);
    GdiFlush();
    return ok ? renderer->mask : NULL;
}

static const uint32_t *glyph(void *context, const termole_cell *cell)
{
    WCHAR text[TERMOLE_CELL_MAX_CODEPOINTS * 2];
    int length = 0;
    for (uint8_t i = 0; i < cell->codepoint_count; ++i)
        append_codepoint(text, &length, cell->codepoints[i]);
    return draw_text(context,cell,cell->codepoints,cell->codepoint_count,text,length);
}

static const uint32_t *cluster(void *context, const termole_cell *cell, const uint32_t *points,
                               size_t count, bool *colored)
{
    termole_gdi_renderer *r=context;
    if (count>4096) return NULL;
    WCHAR local[34], *text=count<=17 ? local : malloc(2*count*sizeof(WCHAR));
    if (!text) return NULL;
    int length=0;
    bool emoji=points[0]>=0x1f000 && points[0]<=0x1faff, plain=false;
    for (size_t i=0;i<count;++i) {
        if (points[i]==0xfe0e) plain=true;
        if (points[i]==0xfe0f || points[i]==0x20e3) emoji=true;
        append_codepoint(text,&length,points[i]);
    }
    const uint32_t *image=emoji && !plain ? color_font_draw(emoji_font(r,cell),text,length,cell->width==2 ? 2 : 1) : NULL;
    *colored=image!=NULL;
    if (!image) image=draw_text(r,cell,points,(unsigned)count,text,length);
    if (text!=local) free(text);
    return image;
}

void termole_gdi_paint(termole_gdi_renderer *r, HDC dc, const termole_frame *frame, int focused)
{
    if (!r || !dc || !frame) return;
    int width = frame->columns * (int)r->cell_width, height = frame->rows * (int)r->cell_height;
    RECT client;
    HWND window = WindowFromDC(dc);
    if (window && GetClientRect(window, &client)) {
        width = client.right;
        height = client.bottom;
    }
    termole_gdi_paint_client(r, dc, frame, focused, width, height);
}

static int replay_rows(const termole_gdi_renderer *r,HDC dc,int top,int bottom)
{
    int width=r->width,height=bottom-top;
    if (!height) return 1;
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    POINT dest={0,top};
    if (!top && height==r->height && (InSendMessageEx(NULL)&ISMEX_SEND)) {
        RECT clip,client;
        POINT screen={0},origin;
        BITMAP bitmap;
        HWND window=WindowFromDC(dc);
        if (window && (GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD) &&
            GetClipBox(dc,&clip)==SIMPLEREGION && (clip.left<0 || clip.top<0) &&
            GetClientRect(window,&client) && client.right==width && client.bottom==height &&
            GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof bitmap,&bitmap)==sizeof bitmap &&
            bitmap.bmWidth==width && bitmap.bmHeight==height &&
            ClientToScreen(window,&screen) && GetDCOrgEx(dc,&origin))
            dest=gdi_capture_origin(clip,screen,origin,width,height);
    }
    return SetDIBitsToDevice(dc, dest.x, dest.y, width, height, 0, 0, 0, height,
                             r->pixels+(size_t)top*width, &info, DIB_RGB_COLORS) != 0;
}

#ifdef TERMOLE_GPU_GLYPHS
// The atlas owns every glyph in the last complete scene. PrintWindow can
// arrive after the original frame, font cache or D3D device has gone away.
static void replay_pixels(const termole_gdi_renderer *r)
{
    if (!r->replay_scene) return;
    TRACE_TIME(start);
    draw_list_software(&r->scene,r->pixels);
    TRACE_SPAN("glyph_replay",start,render_ticks(),(uint64_t)r->width*r->height*4);
}
#endif

int termole_gdi_replay(const termole_gdi_renderer *r, HDC dc, int width, int height)
{
    if (!r || !dc || !r->pixels || width != r->width || height != r->height) return 0;
#ifdef TERMOLE_GPU_GLYPHS
    replay_pixels(r);
#endif
    return replay_rows(r,dc,0,height);
}

void termole_gdi_paint_client(termole_gdi_renderer *r, HDC dc, const termole_frame *frame,
                              int focused, int width, int height)
{
    termole_gdi_present(r,NULL,dc,frame,focused,width,height);
}

win_surface *termole_gdi_surface(termole_gdi_renderer *r)
{
    return &r->surface;
}

void termole_gdi_effect(termole_gdi_renderer *r,const background_effect *effect)
{
    /* A failed chain is already released. Keep software fallback across opacity changes. */
    r->argb=effect!=NULL;
    if (effect) r->effect=*effect;
}

bool termole_gdi_search_anchor(const termole_gdi_renderer *r,POINT *point)
{
    if (!r || !r->search_anchor.visible) return false;
    *point=(POINT){r->search_anchor.x,r->search_anchor.y};
    return true;
}

static void present_frame(termole_gdi_renderer *r, HWND window, HDC dc, const termole_frame *frame,
                          int focused, int width, int height,bool incremental)
{
    if (r && (frame || width!=r->width || height!=r->height)) r->search_anchor=(search_caret){0};
    if (!r || !dc || width <= 0 || height <= 0 ||
        (size_t)width > SIZE_MAX / sizeof(uint32_t) / height) return;
    if (!frame) {
        if (!r->pixels || width!=r->width || height!=r->height) return;
#ifdef TERMOLE_GPU_GLYPHS
        replay_pixels(r);
        r->replay_scene=false;
#endif
        goto present;
    }
    termole_font font = {(int)r->cell_width, (int)r->cell_height,
                         r->default_foreground, r->default_background, r, glyph, r->style, color_glyph, cluster, true, r->placement, opaque_glyph, r->effect, r->argb, r->border};
    font.search_anchor=&r->search_anchor;
    font.center_coverage=r->placement.gamma_correct;
#ifdef TERMOLE_GPU_GLYPHS
    // Keep DirectWrite's color-dependent edge pixels and native color emoji
    // identical to the software fallback and redirected PrintWindow paints.
    if (window && !r->depth && !r->argb && gpu_ready(&r->retry,GetTickCount64())) {
        if (r->scene.pixels || draw_list_init(&r->scene,2048)) {
            if (r->surface.failed) win_surface_close(&r->surface);
            font.scene=&r->scene;
            font.defer_pixels=true;
        } else gpu_lost(&r->retry,GetTickCount64());
    }
#endif
    if (width != r->width || height != r->height) {
        uint32_t *pixels = realloc(r->pixels, (size_t)width * height * sizeof(*pixels));
        if (!pixels) return;
        render_cache_reset(&r->cache);
        r->pixels = pixels;
    }
#ifdef TERMOLE_GPU_GLYPHS
    // Composition may reuse or evict the old atlas. No borrowed frame
    // pointers are retained for subsequent screenshot requests.
    r->replay_scene=false;
    if (font.scene && !incremental) r->surface.synced=false;
#endif
#ifdef TERMOLE_RENDER_TRACE
    r->ink_hits=r->ink_misses=0;
#endif
    TRACE_TIME(compose_start);
    if (!render_cached(&r->cache,r->pixels, width, height, &font, frame, focused)) {
        r->surface.synced=false;
        r->width = r->height = 0;
        return;
    }
    TRACE_TIME(composed);
    TRACE_SPAN("compose",compose_start,composed,frame->serial);
    TRACE_SPAN("ink_hits",composed,composed,r->ink_hits);
    TRACE_SPAN("ink_misses",composed,composed,r->ink_misses);
    r->width = width;
    r->height = height;
#ifdef TERMOLE_GPU_GLYPHS
    if (font.scene) {
        if (font.scene->valid) {
            r->replay_scene=true;
            if (!win_surface_glyphs(&r->surface,window,font.scene,D3D_DRIVER_TYPE_HARDWARE))
                gpu_lost(&r->retry,GetTickCount64());
            else if (r->surface.synced) {
                gpu_presented(&r->retry);
                return;
            }
            // Failed or occluded presentation must also restore unchanged rows.
            replay_pixels(r);
            r->replay_scene=false;
        } else {
            // Atlas exhaustion or an unsupported overlay can leave a partial
            // list and scratch pixels. Render the same live frame in full.
            render_cache_reset(&r->cache);
            r->surface.synced=false;
            font.scene=NULL;
            font.defer_pixels=false;
            if (!termole_render(r->pixels,width,height,&font,frame,focused)) {
                r->width=r->height=0;
                return;
            }
        }
        incremental=false;
    }
#endif
    if (incremental && r->cache.bottom==r->cache.top && (!r->depth || r->surface.synced)) return;
present:
    /* PrintWindow can supply a redirected window DC. Only an explicit
       on-screen WM_PAINT may present through the swap chain. */
    if (window && r->depth && win_surface_draw_band(&r->surface,window,r->pixels,width,height,r->depth,
            r->placement.workers,D3D_DRIVER_TYPE_HARDWARE,frame ? r->cache.top : 0,frame ? r->cache.bottom : height,r->argb) &&
            r->surface.synced) return;
    r->surface.synced=false;
    // After a swap-chain failure the previous GDI contents are unknown.
    bool band=incremental && frame && !r->depth;
    int top=band ? r->cache.top : 0,bottom=band ? r->cache.bottom : height;
    TRACE_TIME(replay_start);
    if (!replay_rows(r,dc,top,bottom) && (top || bottom!=height)) {
        top=0;
        bottom=height;
        replay_rows(r,dc,top,bottom);
    }
    TRACE_SPAN("gdi",replay_start,render_ticks(),(uint64_t)width*(bottom-top)*4);
}

void termole_gdi_present(termole_gdi_renderer *r,HWND window,HDC dc,const termole_frame *frame,
                         int focused,int width,int height)
{
    present_frame(r,window,dc,frame,focused,width,height,false);
}

void termole_gdi_update(termole_gdi_renderer *r,HWND window,HDC dc,const termole_frame *frame,
                        int focused,int width,int height)
{
    present_frame(r,window,dc,frame,focused,width,height,true);
}
