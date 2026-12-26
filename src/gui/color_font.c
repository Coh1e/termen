#define COBJMACROS
#include <windows.h>
#include <dwrite_2.h>
#include "gui/color_font.h"
#include <stdlib.h>
#include <string.h>

struct color_font {
    IDWriteTextRenderer renderer;
    IDWriteFactory2 *factory;
    IDWriteTextFormat *format;
    int width, height, aliased;
    uint32_t *pixels;
    BYTE *coverage;
    BOOL drew;
    WCHAR previous[2 * 17]; /* base plus up to 16 combining codepoints */
    unsigned length;
    int columns;
};

/* The drawing callback is borrowed by synchronous IDWriteTextLayout::Draw. */
static ULONG STDMETHODCALLTYPE retain(IDWriteTextRenderer *self) { (void)self; return 2; }
static ULONG STDMETHODCALLTYPE release(IDWriteTextRenderer *self) { (void)self; return 1; }

static HRESULT STDMETHODCALLTYPE query(IDWriteTextRenderer *self, REFIID id, void **out)
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IDWritePixelSnapping) &&
        !IsEqualIID(id, &IID_IDWriteTextRenderer)) return E_NOINTERFACE;
    *out = self;
    retain(self);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE snapping(IDWriteTextRenderer *self, void *ctx, BOOL *disabled)
{
    (void)self; (void)ctx;
    *disabled = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE transform(IDWriteTextRenderer *self, void *ctx, DWRITE_MATRIX *m)
{
    (void)self; (void)ctx;
    *m = (DWRITE_MATRIX){1,0,0,1,0,0};
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE scale(IDWriteTextRenderer *self, void *ctx, FLOAT *value)
{
    (void)self; (void)ctx;
    *value = 1.0f;
    return S_OK;
}

static HRESULT layer(color_font *font, const DWRITE_COLOR_GLYPH_RUN *run)
{
    if (run->paletteIndex == 0xffff) return E_NOTIMPL;
    IDWriteGlyphRunAnalysis *analysis = NULL;
    HRESULT hr = IDWriteFactory2_CreateGlyphRunAnalysis(font->factory, &run->glyphRun,
        NULL, font->aliased ? DWRITE_RENDERING_MODE_ALIASED : DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
        DWRITE_MEASURING_MODE_NATURAL,
        DWRITE_GRID_FIT_MODE_DISABLED, DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE,
        run->baselineOriginX, run->baselineOriginY, &analysis);
    if (FAILED(hr)) return hr;
    RECT rect = {0, 0, font->width, font->height};
    int count = font->width * font->height;
    hr = IDWriteGlyphRunAnalysis_CreateAlphaTexture(analysis, DWRITE_TEXTURE_ALIASED_1x1,
                                                   &rect, font->coverage, count);
    IDWriteGlyphRunAnalysis_Release(analysis);
    if (FAILED(hr)) return hr;
    DWRITE_COLOR_F c = run->runColor;
    unsigned rgb[] = {(unsigned)(255*c.b+.5f), (unsigned)(255*c.g+.5f), (unsigned)(255*c.r+.5f), 255};
    for (int i = 0; i < count; ++i) {
        unsigned alpha = (unsigned)(font->coverage[i] * c.a + .5f);
        if (!alpha) continue;
        uint32_t dst = font->pixels[i], pixel = 0;
        for (unsigned j = 0; j < 4; ++j) {
            unsigned old = (dst >> (8*j)) & 255;
            pixel |= ((rgb[j]*alpha + old*(255-alpha) + 127)/255) << (8*j);
        }
        font->pixels[i] = pixel;
        font->drew = TRUE;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE draw_run(IDWriteTextRenderer *self, void *ctx, FLOAT x, FLOAT y,
    DWRITE_MEASURING_MODE mode, const DWRITE_GLYPH_RUN *run,
    const DWRITE_GLYPH_RUN_DESCRIPTION *desc, IUnknown *effect)
{
    (void)ctx; (void)effect;
    color_font *font = (color_font *)self;
    IDWriteColorGlyphRunEnumerator *layers = NULL;
    HRESULT hr = IDWriteFactory2_TranslateColorGlyphRun(font->factory, x, y, run, desc,
                                                        mode, NULL, 0, &layers);
    if (FAILED(hr)) return hr;
    for (;;) {
        BOOL more = FALSE;
        hr = IDWriteColorGlyphRunEnumerator_MoveNext(layers, &more);
        if (FAILED(hr) || !more) break;
        const DWRITE_COLOR_GLYPH_RUN *run_layer = NULL;
        hr = IDWriteColorGlyphRunEnumerator_GetCurrentRun(layers, &run_layer);
        if (FAILED(hr)) break;
        hr = layer(font, run_layer);
        if (FAILED(hr)) break;
    }
    IDWriteColorGlyphRunEnumerator_Release(layers);
    return hr;
}

/* No decorations or inline objects are attached to these cell layouts. */
static IDWriteTextRendererVtbl callbacks = {
    query, retain, release, snapping, transform, scale, draw_run, NULL, NULL, NULL
};

void color_font_destroy(color_font *font)
{
    if (!font) return;
    if (font->format) IDWriteTextFormat_Release(font->format);
    if (font->factory) IDWriteFactory2_Release(font->factory);
    free(font->pixels);
    free(font->coverage);
    free(font);
}

color_font *color_font_create(float size, int width, int height, int baseline, int aliased)
{
    color_font *font = calloc(1, sizeof *font);
    if (!font) return NULL;
    font->renderer.lpVtbl = &callbacks;
    font->aliased = aliased;
    font->width = width;
    font->height = height;
    font->coverage = malloc((size_t)width * height);
    font->pixels = calloc((size_t)width * height, sizeof(uint32_t));
    if (!font->pixels || !font->coverage ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory2,
                                   (IUnknown **)&font->factory)) ||
        FAILED(IDWriteFactory2_CreateTextFormat(font->factory, L"Segoe UI Emoji", NULL,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            (FLOAT)size, L"en-us", &font->format))) {
        color_font_destroy(font);
        return NULL;
    }
    IDWriteTextFormat_SetWordWrapping(font->format, DWRITE_WORD_WRAPPING_NO_WRAP);
    /* Use the same cell origin and baseline as monochrome text. */
    if (FAILED(IDWriteTextFormat_SetLineSpacing(font->format,DWRITE_LINE_SPACING_METHOD_UNIFORM,
                                                (FLOAT)height,(FLOAT)baseline))) {
        color_font_destroy(font);
        return NULL;
    }
    return font;
}

IDWriteTextFormat *color_font_format(color_font *font)
{
    return font && !font->aliased ? font->format : NULL;
}

const uint32_t *color_font_draw(color_font *font, const wchar_t *text, unsigned length, int columns)
{
    if (!font || !length || length > ARRAYSIZE(font->previous)) return NULL;
    if (length == font->length && columns == font->columns &&
        !memcmp(text, font->previous, length * sizeof(WCHAR))) return font->pixels;
    IDWriteTextLayout *layout = NULL;
    HRESULT hr = IDWriteFactory2_CreateTextLayout(font->factory, text, length, font->format,
        (FLOAT)(font->width * columns / 2), (FLOAT)font->height, &layout);
    if (FAILED(hr)) return NULL;
    font->length = 0;
    font->drew = FALSE;
    memset(font->pixels, 0, (size_t)font->width * font->height * sizeof(uint32_t));
    hr = IDWriteTextLayout_Draw(layout, NULL, &font->renderer, 0, 0);
    IDWriteTextLayout_Release(layout);
    if (FAILED(hr) || !font->drew) return NULL;
    memcpy(font->previous, text, length * sizeof(WCHAR));
    font->length = length;
    font->columns = columns;
    return font->pixels;
}
