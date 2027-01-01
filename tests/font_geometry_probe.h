#pragma once
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "common/diagnostic.h"

static void count_width_warning(void *ctx,const char *line,size_t bytes)
{
    if (bytes && strstr(line,"primary font appears proportional")) ++*(int *)ctx;
}

static bool width_warning_probe(void)
{
    int warnings=0;
    for (int i=0;i<3;++i) {
        startup_config cfg;
        if (!config_lua_text(i==1 ? "return { tweak = { font_monospace_warn = false } }" : "return {  }",&cfg)) return false;
        app_log_route(count_width_warning,&warnings);
#ifdef _WIN32
        termole_gdi_renderer *r=termole_gdi_create_sized(i==2 ? L"Consolas" : L"Arial",18,0,
                                                         &cfg.face_sizes,(termole_zoom){0},96);
        app_log_route(NULL,NULL);
        if (!r) return false;
        termole_gdi_destroy(r);
#else
        typeface f={0};
        strcpy(cfg.families,i==2 ? "DejaVu Sans Mono" : "DejaVu Sans");
        bool ok=load_font(&f,&cfg,96);
        app_log_route(NULL,NULL);
        release_font(&f);
        if (!ok) return false;
#endif
        if (warnings!=1) return false;
    }
    return true;
}

static int font_readback_size(const startup_config *cfg,const termole_frame *frame,uint32_t *pixels,int *height)
{
#ifdef _WIN32
    termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",32,0,&cfg->face_sizes,(termole_zoom){0},96);
    if (!r) return 0;
    int w=(int)termole_gdi_cell_width(r);
    if (height) *height=(int)termole_gdi_cell_height(r);
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,128,96);
    HGDIOBJ old=SelectObject(dc,bitmap);
    termole_gdi_paint_client(r,dc,frame,0,128,96);
    for (int y=0;y<96;++y) for (int x=0;x<128;++x)
        pixels[y*128+x]=GetPixel(dc,x,y);
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(NULL,screen);
    termole_gdi_destroy(r);
#else
    typeface f={0};
    if (!load_font(&f,cfg,192)) return 0;
    int w=f.font.width;
    if (height) *height=f.font.height;
    bool ok=termole_render(pixels,128,96,&f.font,frame,false);
    release_font(&f);
    if (!ok) return 0;
#endif
    return w;
}

static int font_readback(const startup_config *cfg,const termole_frame *frame,uint32_t *pixels)
{
    return font_readback_size(cfg,frame,pixels,NULL);
}

static bool timer_probe(void)
{
    termole_cell cell={.width=1};
    termole_frame frame={.columns=1,.rows=1,.cells=&cell};
    const char *modes[]={"osd","both","log","none"};
    for (int i=0;i<4;++i) {
        startup_config cfg;
        char text[128];
        snprintf(text,sizeof text,"return { main = { gamma_correct_blending = %s }, tweak = { render_timer = '%s' } }",
                 i==1 ? "true" : "false",modes[i]);
        uint32_t pixels[128*96];
        if (!config_lua_text(text,&cfg) || !font_readback(&cfg,&frame,pixels)) return false;
        if ((pixels[128+126]==0x141414)!=(i<2)) return false;
        int ink=0;
        for (int k=0;k<128*96;++k) ink+=((pixels[k]>>8)&255)>100;
        if ((ink>0)!=(i<2)) return false;
    }
    return true;
}

static bool overflow_probe(void)
{
    termole_cell cells[2]={
        {.foreground=0x33ff11,.width=1,.codepoints={0x2588},.codepoint_count=1},
        {.width=1}
    };
    termole_frame frame={.columns=2,.rows=1,.cells=cells};
    uint32_t pixels[128*96];
    startup_config cfg;
    if (!config_lua_text("return { main = { box_drawings_uses_font_glyphs = true } }",&cfg)) return false;
    int w=font_readback(&cfg,&frame,pixels);
    if (w<2 || w>64) return false;
    for (int i=0;i<4;++i) {
        char text[192];
        snprintf(text,sizeof text,"return {box_drawings_uses_font_glyphs=true,horizontal_letter_offset='%dpx',%s}",w,
            i==1 || i==2 ? "tweak={overflowing_glyphs=false}" : "");
        if (!config_lua_text(text,&cfg)) return false;
        cells[0].width=i==2 ? 2 : 1;
        cells[1].continuation=i==2;
        frame.columns=i==3 ? 1 : 2;
        if (font_readback(&cfg,&frame,pixels)!=w) return false;
        int green=0;
        for (int y=0;y<96;++y) for (int x=w;x<2*w;++x)
            green+=((pixels[y*128+x]>>8)&255)>200;
        if ((green>0)!=(i==0 || i==2)) return false;
    }
    return true;
}

static bool gamma_probe(void)
{
    termole_cell cells[2]={
        {.foreground=0xffffff,.width=1,.codepoints={'A'},.codepoint_count=1},
        {.background=0xffffff,.width=1,.codepoints={'A'},.codepoint_count=1}
    };
    termole_frame frame={.columns=2,.rows=1,.cells=cells};
    uint32_t pixels[2][128*96];
    int advance=0,height=0;
    for (int mode=0;mode<2;++mode) {
        startup_config cfg;
        if (!config_lua_text(mode ? "return { main = { gamma_correct_blending = true } }" : "return {  }",&cfg)) return false;
        int w=font_readback_size(&cfg,&frame,pixels[mode],&height);
        if (w<1 || w>64 || (mode && advance!=w)) return false;
        advance=w;
    }
#ifdef _WIN32
    /* DirectWrite's default LCD rasterizer adjusts contrast and gamma.
       Its green channel isn't a lower bound for flat grayscale coverage.
       In linear light the opposite foregrounds must be complementary. */
    int edges=0,changed=0;
    if (height<1 || height>96) return false;
    for (int y=0;y<height;y++) for (int x=0;x<advance;x++) {
        int i=y*128+x;
        double luminance=0;
        for (int col=0;col<2;col++) {
            int j=i+col*advance;
            unsigned rgb=pixels[1][j]&0xffffff;
            if (rgb!=(rgb&255)*0x010101u) return false;
            double v=(rgb&255)/255.0;
            luminance+=v<=0.04045 ? v/12.92 : pow((v+0.055)/1.055,2.4);
            changed+=rgb!=(pixels[0][j]&0xffffff);
            edges+=v>0 && v<1;
        }
        /* Both sRGB channels are rounded to the nearest 8-bit level. */
        if (fabs(luminance-1)>0.009) {
            fprintf(stderr,"complement at %d,%d: %x %x %.6f\n",x,y,pixels[1][i],pixels[1][i+advance],luminance);
            return false;
        }
    }
    return edges>0 && changed>0;
#else
    for (int col=0;col<2;++col) {
        unsigned gain=0;
        for (int y=0;y<96;++y) for (int x=0;x<advance;++x) {
            int i=y*128+col*advance+x;
            int a=(pixels[0][i]>>8)&255,b=(pixels[1][i]>>8)&255;
            if (b<a || ((!a || a==255) && a!=b)) return false;
            gain+=b-a;
        }
        if (!gain) return false;
    }
    return true;
#endif
}

/* Render an I beside a blank decorated cell, as in the Zig renderer test.
   Compare physical ink coordinates, not only the calculated grid dimensions. */
static bool font_geometry_probe(void)
{
    termole_cell cells[3]={
        {.foreground=0xffffff,.width=1,.codepoints={'I'},.codepoint_count=1},
        {.foreground=0xffffff,.width=1,.codepoints={' '},.codepoint_count=1,
         .attributes=TERMOLE_CELL_UNDERLINE|TERMOLE_CELL_STRIKETHROUGH},
        {.foreground=0xffffff,.width=1,.attributes=TERMOLE_CELL_OVERLINE}
    };
    termole_frame frame={.columns=3,.rows=1,.cells=cells,.cursor_visible=true,.cursor_column=2,.cursor_code=4};
    for (int step=2;step<=4;++step) {
        unsigned dpi=step*48;
        int origin_x=0,origin_y=0,advance=0;
        for (int shifted=0;shifted<2;++shifted) {
            startup_config cfg;
            char text[512];
            snprintf(text,sizeof text,"return {line_height=24,underline_offset=1.5,underline_thickness=1.5,strikeout_thickness='1px',%s}",
                     shifted ? "letter_spacing=3,horizontal_letter_offset=1.5,vertical_letter_offset=-1.5" : "");
            if (!config_lua_text(text,&cfg)) return false;
            termole_style style={.has_cursor=1,.cursor_color=0xffffff,.underline_thickness=3};
            uint32_t pixels[128*96];
#ifdef _WIN32
            termole_gdi_renderer *r=termole_gdi_create_sized(L"Consolas",step*8,0,&cfg.face_sizes,(termole_zoom){0},dpi);
            if (!r) return false;
            int w=(int)termole_gdi_cell_width(r),h=(int)termole_gdi_cell_height(r);
            int baseline=termole_gdi_baseline(r);
            HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
            HBITMAP bitmap=CreateCompatibleBitmap(screen,128,96);
            HGDIOBJ old=SelectObject(dc,bitmap);
            termole_gdi_style(r,&style);
            termole_gdi_paint_client(r,dc,&frame,1,128,96);
            for (int y=0;y<96;++y) for (int x=0;x<128;++x)
                pixels[y*128+x]=GetPixel(dc,x,y);
            SelectObject(dc,old);
            DeleteObject(bitmap);
            DeleteDC(dc);
            ReleaseDC(NULL,screen);
            termole_gdi_destroy(r);
#else
            typeface f={0};
            if (!load_font(&f,&cfg,dpi)) return false;
            int w=f.font.width,h=f.font.height,baseline=f.ascent;
            f.font.style=style;
            bool rendered=termole_render(pixels,128,96,&f.font,&frame,true);
            release_font(&f);
            if (!rendered) return false;
#endif
            if (w<1 || w>128/3 || h!=step*16) return false;
            int left=w,top=h;
            for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
                if (pixels[y*128+x]) {
                    if (x<left) left=x;
                    if (y<top) top=y;
                }
                int start=baseline+step+3;
                if (start>h-3) start=h-3;
                bool lit=y<step || (y>=start && y<start+3);
                if (pixels[y*128+x+2*w]!=(lit ? 0xffffffu : 0u)) {
                    fprintf(stderr,"cursor/overline at %d,%d dpi=%u baseline=%d\n",x,y,dpi,baseline);
                    return false;
                }
                bool line=y==h/2 || (y>=baseline+step && y<baseline+2*step);
                if (pixels[y*128+x+w]!=(line ? 0xffffffu : 0u)) {
                    fprintf(stderr,"decoration at %d,%d dpi=%u baseline=%d\n",x,y,dpi,baseline);
                    return false;
                }
            }
            if (left>=w || top>=h) return false;
            if (shifted && (left!=origin_x+step || top!=origin_y-step || w!=advance+2*step)) {
                fprintf(stderr,"geometry dpi=%u dx=%d dy=%d spacing=%d\n",dpi,left-origin_x,top-origin_y,w-advance);
                return false;
            }
            origin_x=left;
            origin_y=top;
            advance=w;
        }
    }
    return true;
}
