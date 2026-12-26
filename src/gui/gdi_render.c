#define COBJMACROS
#include "gui/gdi_render.h"
#include <initguid.h>
#include <dwrite_2.h>
#include <shellscalingapi.h>
#include "gui/color_font.h"
#include "gui/software.h"
#include "gui/font_coverage.h"

#include <stdlib.h>
#include <math.h>
#include <wchar.h>
#include <string.h>

typedef struct {
    double em;
    WCHAR name[LF_FACESIZE];
    IDWriteFont *coverage[4];
    HFONT handles[4];
} font_family;

struct termole_gdi_renderer {
    termole_style style;
    HDC scratch;
    HBITMAP bitmap;
    HGDIOBJ previous;
    uint32_t *mask;
    uint32_t *pixels;
    int width, height;
    font_family families[128];
    unsigned count;
    int ascent;
    color_font *color;
    float cell_width;
    float cell_height;
    uint32_t default_foreground;
    uint32_t default_background;
};

static HFONT make_font(const wchar_t* family, int size, int weight, BOOL italic)
{
    return CreateFontW(-size, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       FIXED_PITCH | FF_MODERN, family);
}

static void add_family(termole_gdi_renderer *r, IDWriteFontCollection *collection,
                       const WCHAR *name, double em)
{
    int size=(int)(em+0.5);
    if (r->count >= 128 || wcslen(name) >= LF_FACESIZE) return;
    for (unsigned i = 0; i < r->count; ++i)
        if (!_wcsicmp(r->families[i].name, name)) return;
    UINT32 index;
    BOOL exists;
    if (FAILED(IDWriteFontCollection_FindFamilyName(collection, name, &index, &exists)) || !exists) return;
    IDWriteFontFamily *family = NULL;
    if (FAILED(IDWriteFontCollection_GetFontFamily(collection, index, &family))) return;
    font_family entry = {0};
    entry.em=em;
    wcscpy(entry.name, name);
    for (unsigned s = 0; s < 4; ++s) {
        if (FAILED(IDWriteFontFamily_GetFirstMatchingFont(family,
                s & 1 ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, s & 2 ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                &entry.coverage[s]))) break;
        entry.handles[s] = make_font(name, size, s & 1 ? FW_BOLD : FW_NORMAL, !!(s & 2));
        if (!entry.handles[s]) break;
    }
    IDWriteFontFamily_Release(family);
    if (entry.handles[3]) r->families[r->count++] = entry;
    else for (int i = 0; i < 4; ++i) {
        if (entry.handles[i]) DeleteObject(entry.handles[i]);
        if (entry.coverage[i]) IDWriteFont_Release(entry.coverage[i]);
    }
}

static void load_families(termole_gdi_renderer *r, const WCHAR *list, double size,
                          const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi)
{
    unsigned index=0;
    IDWriteFactory *factory = NULL;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory,
                                    (IUnknown **)&factory))) return;
    IDWriteFontCollection *collection = NULL;
    if (SUCCEEDED(IDWriteFactory_GetSystemFontCollection(factory, &collection, FALSE))) {
        while (*list) {
            const WCHAR *comma = wcschr(list, L',');
            const WCHAR *end = comma ? comma : list + wcslen(list);
            while (list < end && *list == ' ') ++list;
            while (end > list && end[-1] == ' ') --end;
            if (end > list && end - list < LF_FACESIZE) {
                WCHAR name[LF_FACESIZE] = {0};
                wmemcpy(name, list, end - list);
                add_family(r, collection, name, termole_face_em(sizes,index,zoom,dpi,size));
            }
            if (!comma) break;
            ++index;
            list = comma + 1;
        }
        if (!r->count) add_family(r, collection, L"Consolas", size);
        add_family(r, collection, L"Segoe UI Emoji", size);
        add_family(r, collection, L"Segoe UI Symbol", size);
        IDWriteFontCollection_Release(collection);
    }
    IDWriteFactory_Release(factory);
}

static font_family *select_family(termole_gdi_renderer *r, const uint32_t *text, unsigned count, unsigned style)
{
    font_family *fallback = NULL;
    for (unsigned i = 0; i < r->count; ++i) {
        font_family *face = &r->families[i];
        unsigned j = 0;
        for (; j < count; ++j) {
            if (font_control(text[j])) continue;
            BOOL supported = FALSE;
            if (FAILED(IDWriteFont_HasCharacter(face->coverage[style], text[j], &supported)) || !supported)
                break;
            if (!fallback) fallback = face;
        }
        if (j == count) return face;
    }
    return fallback ? fallback : &r->families[0];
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

    load_families(renderer,family,termole_face_em(sizes,0,zoom,dpi,em),sizes,zoom,dpi);
    if (!renderer->count) {
        termole_gdi_destroy(renderer);
        return NULL;
    }

    em=renderer->families[0].em;
    int font_size=(int)(em+0.5);
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) {
        termole_gdi_destroy(renderer);
        return NULL;
    }
    HGDIOBJ previous = SelectObject(dc, renderer->families[0].handles[0]);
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
    IDWriteFont_GetMetrics(renderer->families[0].coverage[0], &fm);
    if (fm.designUnitsPerEm && (fm.ascent || fm.descent)) {
        double unit = em / fm.designUnitsPerEm;
        double height = ceil(unit * (fm.ascent + fm.descent + (fm.lineGap > 0 ? fm.lineGap : 0)));
        renderer->cell_height = (float)height;
        renderer->ascent = (int)round((height + unit * (fm.ascent - fm.descent)) / 2);
    }
    SelectObject(dc, previous);
    DeleteDC(dc);

    if (renderer->cell_width <= 0.0f || renderer->cell_height <= 0.0f) {
        termole_gdi_destroy(renderer);
        return NULL;
    }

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
    renderer->color = color_font_create(font_size, 2 * (int)renderer->cell_width, (int)renderer->cell_height);
    return renderer;
}

void termole_gdi_colors(termole_gdi_renderer *renderer, uint32_t fg, uint32_t bg)
{
    if (fg <= 0xffffff) renderer->default_foreground = fg;
    if (bg <= 0xffffff) renderer->default_background = bg;
}

void termole_gdi_style(termole_gdi_renderer *renderer, const termole_style *style)
{
    renderer->style = *style;
}

void termole_gdi_destroy(termole_gdi_renderer* renderer)
{
    if (!renderer) return;
    for (unsigned i = 0; i < renderer->count; ++i) {
        for (int j = 0; j < 4; ++j) {
            DeleteObject(renderer->families[i].handles[j]);
            IDWriteFont_Release(renderer->families[i].coverage[j]);
        }
    }
    if (renderer->previous) SelectObject(renderer->scratch, renderer->previous);
    if (renderer->bitmap) DeleteObject(renderer->bitmap);
    if (renderer->scratch) DeleteDC(renderer->scratch);
    color_font_destroy(renderer->color);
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
        h=(uint64_t)height*(unsigned)renderer->cell_height+grid_vertical(padding);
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


static const uint32_t *color_glyph(void *context, const termole_cell *cell)
{
    termole_gdi_renderer *renderer = context;
    bool emoji = cell->codepoints[0] >= 0x1f000 && cell->codepoints[0] <= 0x1faff;
    WCHAR text[TERMOLE_CELL_MAX_CODEPOINTS * 2];
    int length = 0;
    for (uint8_t i = 0; i < cell->codepoint_count; ++i) {
        if (cell->codepoints[i] == 0xfe0e) return NULL;
        if (cell->codepoints[i] == 0xfe0f || cell->codepoints[i] == 0x20e3) emoji = true;
        append_codepoint(text, &length, cell->codepoints[i]);
    }
    return emoji ? color_font_draw(renderer->color, text, length, cell->width == 2 ? 2 : 1) : NULL;
}

static const uint32_t *draw_text(termole_gdi_renderer *renderer, const termole_cell *cell,
                                 const uint32_t *points, unsigned count, WCHAR *text, int length)
{
    bool bold = cell->attributes & TERMOLE_CELL_BOLD;
    bool italic = cell->attributes & TERMOLE_CELL_ITALIC;
    unsigned style = bold | (italic << 1);
    font_family *family = select_family(renderer, points, count, style);
    HFONT font = family->handles[style];
    HDC dc = renderer->scratch;
    HGDIOBJ previous = SelectObject(dc, font);
    RECT rect = {0, 0, 2 * (int)renderer->cell_width, (int)renderer->cell_height};
    BOOL ok = ExtTextOutW(dc, 0, renderer->ascent, ETO_OPAQUE, &rect, text, length, NULL);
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
    const uint32_t *image=emoji && !plain ? color_font_draw(r->color,text,length,cell->width==2 ? 2 : 1) : NULL;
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

int termole_gdi_replay(const termole_gdi_renderer *r, HDC dc, int width, int height)
{
    if (!r || !dc || !r->pixels || width != r->width || height != r->height) return 0;
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    return SetDIBitsToDevice(dc, 0, 0, width, height, 0, 0, 0, height,
                             r->pixels, &info, DIB_RGB_COLORS) != 0;
}

void termole_gdi_paint_client(termole_gdi_renderer *r, HDC dc, const termole_frame *frame,
                              int focused, int width, int height)
{
    if (!r || !dc || !frame || width <= 0 || height <= 0 ||
        (size_t)width > SIZE_MAX / sizeof(uint32_t) / height) return;
    termole_font font = {(int)r->cell_width, (int)r->cell_height,
                         r->default_foreground, r->default_background, r, glyph, r->style, color_glyph, cluster};
    if (width != r->width || height != r->height) {
        uint32_t *pixels = realloc(r->pixels, (size_t)width * height * sizeof(*pixels));
        if (!pixels) return;
        r->pixels = pixels;
    }
    if (!termole_render(r->pixels, width, height, &font, frame, focused)) {
        r->width = r->height = 0;
        return;
    }
    r->width = width;
    r->height = height;
    termole_gdi_replay(r, dc, width, height);
}
