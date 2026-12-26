#pragma once
#include <termole/core.h>
#include <wchar.h>
#include <dwrite.h>

typedef struct color_font color_font;
color_font *color_font_create(float size, int width, int height, int baseline, int aliased);
/* Borrowed format for native color rendering. */
IDWriteTextFormat *color_font_format(color_font *font);
void color_font_destroy(color_font *font);
const uint32_t *color_font_draw(color_font *font, const wchar_t *text, unsigned length, int columns);
