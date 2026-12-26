#include "ft_font.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc == 2 && !FcConfigAppFontAddFile(NULL, (const FcChar8 *)argv[1])) return 3;
    typeface sized={0};
    startup_config multiple={.families="TermoleMissingFont,DejaVu Sans Mono,DejaVu Sans",
        .pixels=16,.face_sizes={.points={12,0,9},.pixels={0,18}},.zoom={.pixels=2}};
    if (!load_font(&sized,&multiple,96)) return 4;
    FT_Face primary=face_for(&sized,'M'), secondary=face_for(&sized,0x1f600);
    if (!primary || !secondary || primary->size->metrics.y_ppem!=20 || secondary->size->metrics.y_ppem!=14) return 5;
    release_font(&sized);
    multiple.face_sizes.dpi_aware=1;
    multiple.zoom=(termole_zoom){.points=1.5,.pixels=2};
    typeface physical={0};
    if (!load_font(&physical,&multiple,192)) return 6;
    primary=face_for(&physical,'M');
    secondary=face_for(&physical,0x1f600);
    if (!primary || !secondary || primary->size->metrics.y_ppem!=24 || secondary->size->metrics.y_ppem!=30) return 7;
    release_font(&physical);
    typeface font = {0};
    startup_config config = { .families = "DejaVu Sans Mono,DejaVu Sans", .pixels = 18 };
    if (!load_font(&font, &config,96)) return 1;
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
    termole_cell cluster = {.codepoints={'e',0x301,0x200c,0x200d,0xfe0f,0xe0061,0xe0100},.codepoint_count=7};
    int ok = cluster_face(&font,&cluster)==latin;
    cluster.codepoints[0]='A';
    cluster.codepoints[1]=0x1f600;
    if (cluster_face(&font,&cluster)!=emoji) ok=0;
    cluster.codepoints[1]=0x10ffff;
    if (cluster_face(&font,&cluster)) ok=0;
    for (int style = 0; style < 4; ++style) {
        cell.attributes = ((style & 1) ? TERMOLE_CELL_BOLD : 0) |
                          ((style & 2) ? TERMOLE_CELL_ITALIC : 0);
        const uint32_t *pixels = font.font.glyph(&font, &cell);
        int ink = 0;
        for (int i = 0; i < w * 2 * h; ++i) ink += pixels[i] != 0;
        if (ink < 20 || font.font.width != w || font.font.height != h) ok = 0;
    }
    if (argc == 2) {
        const uint32_t *pixels = font.font.color_glyph(&font, &cell);
        int yellow = 0;
        if (pixels) for (int i = 0; i < w * 2 * h; ++i) {
            unsigned p = pixels[i];
            if (((p >> 16) & 255) > 180 && ((p >> 8) & 255) > 100 && (p & 255) < 100) ++yellow;
        }
        fprintf(stderr, "FreeType emoji yellow pixels: %d\n", yellow);
        if (yellow < 4) ok = 0;
        cell.codepoints[1] = 0xfe0e;
        cell.codepoint_count = 2;
        if (font.font.color_glyph(&font, &cell)) ok = 0;
    }
    release_font(&font);
    return !ok;
}
