#include "ft_font.h"
#include "gui/bitmap.h"
#include "font_geometry_probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int nerd_icons(const char *path)
{
    if (!FcConfigAppFontAddFile(NULL,(const FcChar8 *)path)) return 1;
    startup_config cfg={0};
    typeface f={0};
    if (!config_lua_text("return { main = { font = 'DejaVu Sans Mono, JetBrainsMono Nerd Font:pixelsize=27' } }",&cfg)
        || !load_font(&f,&cfg,96)) return 2;
    int ink[2]={0};
    for (int i=0;i<2;++i) {
        termole_cell cell={.codepoints={i ? 0xf120 : 0xe0b0},.codepoint_count=1,.width=1};
        FT_Face face=cluster_face(&f,&cell);
        if (!face || !strstr(face->family_name,"JetBrainsMono") ||
            !FT_Get_Char_Index(face,cell.codepoints[0])) { release_font(&f); return 3; }
        const uint32_t *mask=f.font.glyph(&f,&cell);
        if (mask) for (int y=0;y<f.font.height;++y) for (int x=0;x<f.font.width;++x)
            ink[i]+=mask[y*2*f.font.width+x]!=0;
        fprintf(stderr,"%s U+%04X ink=%d\n",face->family_name,cell.codepoints[0],ink[i]);
    }
    release_font(&f);
    return !ink[0] || !ink[1] || ink[0]==ink[1];
}

static int missing_family_probe(void)
{
    const char *specs[]={
        "monospace", "TermenMissingA,TermenMissingB",
        "TermenMissingA,DejaVu Sans", "TermenMissingA,DejaVu Sans Mono",
        "monospace,DejaVu Sans"
    };
    char fallback[256]={0};
    int width=0;
    for (int i=0;i<5;++i) {
        typeface f={0};
        startup_config cfg={0};
        char text[192];
        snprintf(text,sizeof text,"return { main = { font = '%s:pixelsize=20' } }",specs[i]);
        if (!config_lua_text(text,&cfg) || !load_font(&f,&cfg,96)) return 0;
        FT_Face face=face_for(&f,'M');
        if (!face || !face->family_name) { release_font(&f); return 0; }
        if (!i) {
            snprintf(fallback,sizeof fallback,"%s",face->family_name);
            width=f.font.width;
        }
        fprintf(stderr,"%s -> %s width=%d\n",specs[i],face->family_name,f.font.width);
        const char *expected=(i<2 || i==4) ? fallback : i==2 ? "DejaVu Sans" : "DejaVu Sans Mono";
        int ok=!strcmp(face->family_name,expected) && (expected!=fallback || width==f.font.width);
        release_font(&f);
        if (!ok) return 0;
    }
    return 1;
}

static int feature_probe(void)
{
    uint64_t hash[2]={0};
    for (int mode=0;mode<2;++mode) {
        typeface f={0};
        startup_config cfg={0};
        char spec[192];
        snprintf(spec,sizeof spec,"return { main = { font = 'DejaVu Sans:pixelsize=36:fontfeatures=salt=%d,DejaVu Sans Mono:fontfeatures=ss01:fontfeatures=cv06=1' } }",mode);
        if (!config_lua_text(spec,&cfg) || !load_font(&f,&cfg,96)) return 0;
        int ok=1;
        for (int s=0;s<4;++s)
            if (f.feature_count[s][1]!=2 || f.features[s][1][1].tag!=HB_TAG('c','v','0','6') ||
                f.features[s][1][1].value!=1) ok=0;
        for (unsigned cp='0';cp<='z';++cp) {
            termole_cell cell={.width=1,.codepoint_count=1,.codepoints={cp}};
            const uint32_t *ink=f.font.glyph(&f,&cell);
            if (ink) for (int i=0;i<2*f.font.width*f.font.height;++i)
                hash[mode]=hash[mode]*16777619u+ink[i];
        }
        release_font(&f);
        if (!ok) return 0;
    }
    fprintf(stderr,"DejaVu Sans salt hashes %llu %llu\n",(unsigned long long)hash[0],(unsigned long long)hash[1]);
    return hash[0] && hash[1] && hash[0]!=hash[1];
}

int main(int argc, char **argv)
{
    /* This standalone probe owns Fontconfig's process-wide configuration.
       Release it after the last face, including on early test returns. */
    if (atexit(FcFini)!=0) return 26;
    if (argc==3 && !strcmp(argv[1],"--nerd")) return nerd_icons(argv[2]);
    if (argc == 2 && !FcConfigAppFontAddFile(NULL, (const FcChar8 *)argv[1])) return 3;
    if (!missing_family_probe()) return 25;
    if (!feature_probe()) return 24;
    if (!width_warning_probe()) return 22;
    if (!timer_probe()) return 23;
    if (!overflow_probe()) return 41;
    if (!gamma_probe()) return 21;
    if (!font_geometry_probe()) return 20;
    startup_config custom={0};
    typeface normal={0},spaced={0};
    if (!config_lua_text("return { main = { font = 'DejaVu Sans Mono:pixelsize=20' } }",&custom) ||
        !load_font(&normal,&custom,96) ||
        !config_lua_text("return { main = { font = 'DejaVu Sans Mono:pixelsize=20', line_height = '32px', letter_spacing = '3px' } }",&custom) ||
        !load_font(&spaced,&custom,96) || spaced.font.width!=normal.font.width+3 || spaced.font.height!=32) return 19;
    release_font(&normal);
    release_font(&spaced);
    if (!config_lua_text("return { main = { dpi_aware = true, font = 'DejaVu Sans Mono:pixelsize=16', font_bold = 'DejaVu Sans Mono', font_italic = 'Missing,DejaVu Sans:size=12:slant=italic', font_bold_italic = 'TermenMissingFont' } }",&custom)) return 8;
    typeface variants={0};
    if (!load_font(&variants,&custom,192)) return 9;
    termole_cell letter={.codepoints={'A'},.codepoint_count=1,.width=1};
    FT_Face base=cluster_face(&variants,&letter);
    letter.attributes=TERMOLE_CELL_BOLD;
    FT_Face regular=cluster_face(&variants,&letter);
    letter.attributes=TERMOLE_CELL_ITALIC;
    FT_Face italic=cluster_face(&variants,&letter);
    letter.attributes|=TERMOLE_CELL_BOLD;
    FT_Face both=cluster_face(&variants,&letter);
    if (!base || !regular || !italic || !both || regular->style_flags&FT_STYLE_FLAG_BOLD ||
        base->size->metrics.y_ppem!=16 || regular->size->metrics.y_ppem!=16 ||
        strcmp(italic->family_name,"DejaVu Sans") || italic->size->metrics.y_ppem!=32 ||
        strcmp(both->family_name,"DejaVu Sans Mono") || both->size->metrics.y_ppem!=16 ||
        !(both->style_flags&FT_STYLE_FLAG_BOLD || variants.synthetic[3][0]&1)) return 10;
    size_t mask_size=(size_t)variants.font.width*2*variants.font.height*sizeof(uint32_t);
    uint32_t *snapshot=malloc(mask_size);
    if (!snapshot) return 11;
    letter.attributes=0;
    memcpy(snapshot,variants.font.glyph(&variants,&letter),mask_size);
    letter.attributes=TERMOLE_CELL_BOLD;
    if (memcmp(snapshot,variants.font.glyph(&variants,&letter),mask_size)) return 12;
    letter.attributes=TERMOLE_CELL_ITALIC;
    if (!memcmp(snapshot,variants.font.glyph(&variants,&letter),mask_size)) return 13;
    free(snapshot);
    release_font(&variants);
    startup_config aa={0};
    typeface mixed={0};
    if (!config_lua_text("return { main = { font = 'DejaVu Sans Mono:antialias=false', font_bold = 'DejaVu Sans Mono:antialias=true' } }",&aa)
        || !load_font(&mixed,&aa,96)) return 14;
    for (int bold=0;bold<2;++bold) {
        letter.attributes=bold ? TERMOLE_CELL_BOLD : 0;
        const uint32_t *mask=mixed.font.glyph(&mixed,&letter);
        int ink=0,partial=0;
        for (int i=0;i<mixed.font.width*mixed.font.height;++i) {
            ink+=mask[i]!=0;
            partial+=mask[i]>0 && mask[i]<255;
        }
        if (!ink || !!partial!=bold) return 15;
    }
    release_font(&mixed);
    typeface sized={0};
    startup_config multiple={.families="TermenMissingFont,DejaVu Sans Mono,DejaVu Sans",
        .pixels=16,.face_sizes={.lists={{.individual=1,.faces={{.points=12},{.pixels=18},{.points=9}}}}},.zoom={.pixels=2}};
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
        if (pixels) {
            size_t bytes=(size_t)2*w*h*sizeof(*pixels);
            uint32_t *filtered=malloc(bytes);
            if (!filtered) { release_font(&font); return 24; }
            memcpy(filtered,pixels,bytes);
            for (int i=0;i<w*2*h;++i) {
                unsigned a=filtered[i]>>24;
                if (((filtered[i]>>16)&255)>a || ((filtered[i]>>8)&255)>a || (filtered[i]&255)>a) ok=0;
            }
            font.font.placement.scaling_filter=FILTER_NEAREST;
            pixels=font.font.color_glyph(&font,&cell);
            if (!pixels || !memcmp(filtered,pixels,bytes)) ok=0;
            free(filtered);
        }
        cell.codepoints[1] = 0xfe0e;
        cell.codepoint_count = 2;
        if (font.font.color_glyph(&font, &cell)) ok = 0;
    }
    release_font(&font);
    return !ok;
}
