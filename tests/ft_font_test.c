#include "ft_font.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    typeface font = {0};
    startup_config config = { .families = "DejaVu Sans Mono,DejaVu Sans", .pixels = 18 };
    if (!load_font(&font, &config)) return 1;
    FT_Face latin = face_for(&font, 'A');
    FT_Face emoji = face_for(&font, 0x1f600);
    if (!latin || !emoji || strcmp(latin->family_name, "DejaVu Sans Mono") ||
        strcmp(emoji->family_name, "DejaVu Sans")) {
        fprintf(stderr, "DejaVu Sans Mono and DejaVu Sans required for fallback test\n");
        release_font(&font);
        return 2;
    }
    int w = font.font.width, h = font.font.height;
    termole_cell cell = { .codepoints = {0x1f600}, .codepoint_count = 1, .width = 2 };
    int ok = 1;
    for (int style = 0; style < 4; ++style) {
        cell.attributes = ((style & 1) ? TERMOLE_CELL_BOLD : 0) |
                          ((style & 2) ? TERMOLE_CELL_ITALIC : 0);
        const uint32_t *pixels = font.font.glyph(&font, &cell);
        int ink = 0;
        for (int i = 0; i < w * 2 * h; ++i) ink += pixels[i] != 0;
        if (ink < 20 || font.font.width != w || font.font.height != h) ok = 0;
    }
    release_font(&font);
    return !ok;
}
