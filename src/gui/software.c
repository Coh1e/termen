#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "gui/software.h"
#include "gui/pixel_ops.h"
#include "common/render_batch.h"
#include "common/diagnostic.h"
#include "gui/box.h"
#include "gui/render_rows.h"
#include "gui/cursor.h"
#include "gui/unicode_input.h"
#include "gui/find.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/unicode.h"
#include "core/palette.h"
#include "core/frame_text.h"

static bool underline_pixel(unsigned kind,int x,int y,int height,const glyph_placement *p)
{
    int thickness=p->underline_height ? p->underline_height : 1;
    int base=p->underline_height ? p->underline : height*84/100;
    bool on=y>=base && y<base+thickness;
    switch (kind) {
    case 1: return on || (y>=base-2*thickness && y<base-thickness);
    case 2: {
        static const int wave[]={0,1,1,0,-1,-1};
        int top=font_clamp(base+wave[x%6],0,height-thickness);
        return y>=top && y<top+thickness;
    }
    case 3: return on && x%3==0;
    case 4: return on && x%8<5;
    default: return on;
    }
}

/* Link decorations repeat in stroke units across cell boundaries. */
static bool url_pixel(unsigned kind,int x,int y,int height,const glyph_placement *p)
{
    int thickness=p->underline_height ? p->underline_height : 1;
    int base=p->underline_height ? p->underline : height*84/100;
    if (thickness>height) thickness=height;
    if ((kind==1 || kind==2) && thickness>height/3)
        thickness=height>=3 ? height/3 : 1;
    int extent=(kind==1 || kind==2) ? 3*thickness : thickness;
    if (extent>height) extent=height;
    base=font_clamp(base,0,height-extent);
    int phase=x/thickness;
    bool on=y>=base && y<base+thickness;
    switch (kind) {
    case 1: return on || (y>=base+2*thickness && y<base+extent);
    case 2: {
        static const int wave[]={1,0,0,1,2,2};
        int top=font_clamp(base+wave[phase%6]*thickness,0,height-thickness);
        return y>=top && y<top+thickness;
    }
    case 3: return on && phase%2==0;
    case 4: return on && phase%6<4;
    default: return on;
    }
}

static uint32_t intensity(uint32_t rgb, bool white, float amount)
{
    if (!(amount > 1)) return rgb & 0xffffff;
    uint32_t out = 0;
    for (unsigned shift=0; shift<24; shift+=8) {
        float v = (float)((rgb >> shift) & 255);
        float channel = white ? 255 - (255-v)/amount : v/amount;
        out |= (uint32_t)channel << shift;
    }
    return out;
}

static uint32_t faint(const termole_style *s, const uint32_t ansi[16], uint32_t rgb)
{
    for (unsigned i=0; i<8 && s->dim_mask; ++i) {
        if (!(s->dim_mask & (1u<<i))) continue;
        if (rgb==ansi[i]) return s->dim_palette[i];
        if (rgb==ansi[i+8]) return ansi[i];
    }
    return intensity(rgb,s->dim_white,s->dim_amount);
}

static uint32_t bright(const termole_style *s, const uint32_t ansi[16], uint32_t rgb)
{
    if (s->bold_bright==1) return intensity(rgb,true,s->bold_amount);
    if (s->bold_bright==2)
        for (unsigned i=0;i<8;++i) if (rgb==ansi[i]) return ansi[i+8];
    return rgb;
}

static uint32_t blend(uint32_t bg, uint32_t fg, unsigned alpha)
{
    const unsigned inverse = 255 - alpha;
    uint32_t result = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        unsigned value = ((bg >> shift) & 255) * inverse + ((fg >> shift) & 255) * alpha;
        result |= ((value + 127) / 255) << shift;
    }
    return result;
}

/* Decode sRGB before weighting coverage. Half-code thresholds implement
   nearest rounding on encoding without a pow() per channel per pixel. */
static double srgb_decode(double v)
{
    double x=v/255;
    return x<=0.04045 ? x/12.92 : pow((x+0.055)/1.055,2.4);
}

static unsigned linear_channel(unsigned bg,unsigned fg,unsigned alpha)
{
    if (!alpha || bg==fg) return bg;
    if (alpha==255) return fg;
    static _Thread_local double linear[256], threshold[255];
    if (!linear[255]) {
        for (int i=0;i<255;++i) {
            linear[i]=srgb_decode(i);
            threshold[i]=srgb_decode(i+0.5);
        }
        linear[255]=1;
    }
    double value=(linear[bg]*(255-alpha)+linear[fg]*alpha)/255;
    unsigned lo=0,hi=255;
    while (lo<hi) {
        unsigned mid=(lo+hi)/2;
        if (value<threshold[mid]) hi=mid;
        else lo=mid+1;
    }
    return lo;
}

/* Internally XRGB is opaque. Store the uncovered fraction in the high
   byte until presentation so decorations and overlays stay opaque. */
static uint32_t uncovered(uint32_t base,unsigned coverage)
{
    return (((base>>24)*(255-coverage)+127)/255)<<24;
}

// Transparent backgrounds store premultiplied sRGB. Normalize both the
// paper color and the coverage before doing the interpolation in linear light.
static uint32_t translucent_ink(uint32_t bg,uint32_t fg,unsigned coverage)
{
    unsigned paper=255-(bg>>24);
    if (!coverage) return bg;
    if (coverage==255) return fg&0xffffff;
    if (!paper) return uncovered(bg,coverage) | blend(0,fg,coverage);
    double remaining=paper*(255-coverage)/255.0;
    double combined=coverage+remaining;
    uint32_t out=uncovered(bg,coverage);
    for (int shift=0;shift<=16;shift+=8) {
        double ink=srgb_decode((fg>>shift)&255);
        double base=srgb_decode(((bg>>shift)&255)*255.0/paper);
        double value=(ink*coverage+base*remaining)/combined;
        double encoded=value<=0.0031308 ? 12.92*value : 1.055*pow(value,1.0/2.4)-0.055;
        unsigned channel=(unsigned)(encoded*combined+0.5);
        if (channel>255) channel=255;
        out|=channel<<shift;
    }
    return out;
}

static uint32_t color_pixel(const termole_font *font,uint32_t bg,uint32_t src)
{
    unsigned alpha=src>>24;
    if (!alpha) return bg;
    if (!font->placement.gamma_correct)
        return uncovered(bg,alpha) | ((src&0xffffff)+blend(bg,0,alpha));
    if (alpha==255) return src&0xffffff;
    uint32_t out=0;
    for (int shift=0;shift<=16;shift+=8) {
        /* The font backend supplies premultiplied sRGB, not straight RGB. */
        unsigned fg=(((src>>shift)&255)*255+alpha/2)/alpha;
        if (fg>255) fg=255;
        out|=((bg>>24) ? fg : linear_channel((bg>>shift)&255,fg,alpha))<<shift;
    }
    return (bg>>24) ? translucent_ink(bg,out,alpha) : out;
}

static uint32_t glyph_pixel(const termole_font *font,uint32_t bg,uint32_t fg,uint32_t mask)
{
    /* Linear blending needs the same coverage on translucent paper, opaque
       cells and Sixel tiles. A premultiplied surface has only one alpha. */
    if (font->center_coverage)
        mask=((mask>>8)&255)*0x010101u;
    if (bg>>24) {
        // LCD coverage has no single alpha. Use grayscale on transparent paper.
        unsigned a=font->rgb_coverage ? ((mask&255)+((mask>>8)&255)+((mask>>16)&255)+1)/3 : mask&255;
        if (font->placement.gamma_correct) return translucent_ink(bg,fg,a);
        return uncovered(bg,a) | blend(bg,fg,a);
    }
    if (font->placement.gamma_correct) {
        uint32_t out=0;
        for (int shift=0;shift<=16;shift+=8) {
            unsigned alpha=(mask>>(font->rgb_coverage ? shift : 0))&255;
            out|=linear_channel((bg>>shift)&255,(fg>>shift)&255,alpha)<<shift;
        }
        return out;
    }
    if (!font->rgb_coverage) return blend(bg,fg,mask & 255);
    uint32_t result=0;
    for (int shift=0;shift<=16;shift+=8) {
        unsigned alpha=(mask>>shift)&255;
        unsigned value=((bg>>shift)&255)*(255-alpha)+((fg>>shift)&255)*alpha;
        result|=((value+127)/255)<<shift;
    }
    return result;
}

static void indicator(uint32_t *pixels, int stride, int width, int height,
                      const termole_font *font, const termole_frame *frame,draw_item *area)
{
    const termole_style *s = &font->style;
    if (s->indicator_position == TERMOLE_INDICATOR_NONE || !frame->scroll_offset ||
        frame->scroll_offset > frame->history_rows) return;
    const uint32_t first = frame->history_rows - frame->scroll_offset;
    const int cw = font->width, ch = font->height;
    const int margin = ch >= 8 ? 3 : 1;
    if (height < 2*ch + margin || width < 3*margin) return;
    int y = ch;
    if (s->indicator_position == TERMOLE_INDICATOR_RELATIVE && height > 3*ch)
        y += (int)((uint64_t)first * (height - 3*ch) / frame->history_rows);

    char digits[24];
    const char *label = s->indicator_format;
    if (!memchr(label,0,sizeof s->indicator_format)) return;
    if (!strcmp(label,"percentage")) {
        snprintf(digits,sizeof digits,"%u%%",(unsigned)((uint64_t)first * 100 / frame->history_rows));
        label = digits;
    } else if (!strcmp(label,"line")) {
        snprintf(digits,sizeof digits,"%u",(unsigned)(first + 1));
        label = digits;
    }
    int span = 0;
    size_t remaining = strlen(label);
    const char *p = label;
    termole_utf8_decoder decoder = {0};
    uint32_t cp;
    while (remaining && termole_utf8_next(&decoder,&p,&remaining,&cp)) {
        int advance = cw * termole_codepoint_width(cp);
        if (span + advance > width - 3*margin) break;
        span += advance;
    }
    int x = width - 2*margin - span;
    *area=(draw_item){.width=span+2*margin,.height=ch+2*margin,.kind=DRAW_COLOR,
        .source=pixels+(size_t)(y-margin)*stride+x-margin,.pitch=stride};
    uint32_t fg = s->has_indicator_colors ? s->indicator_fg :
                  frame_overlay_color(frame,s,0);
    uint32_t bg = s->has_indicator_colors ? s->indicator_bg :
                  frame_overlay_color(frame,s,12);
    for (int row = y-margin; row < y+ch+margin; ++row)
        for (int col = x-margin; col < width-margin; ++col)
            pixels[(size_t)row*stride+col] = bg;

    decoder = (termole_utf8_decoder){0};
    remaining = strlen(label);
    while (remaining && termole_utf8_next(&decoder,&label,&remaining,&cp)) {
        int cells = termole_codepoint_width(cp);
        if (!cells) continue;
        if (cells*cw > span) break;
        termole_cell cell = {.codepoints={cp}, .codepoint_count=1, .width=(uint8_t)cells};
        const uint32_t *mask = font->glyph(font->context,&cell);
        if (mask) {
            for (int row=0; row<ch; ++row) {
                uint32_t *dst = pixels + (size_t)(y+row)*stride + x;
                for (int col=0; col<cells*cw; ++col)
                    dst[col] = glyph_pixel(font,bg,fg,mask[(size_t)row*2*cw+col]);
            }
        }
        span -= cells*cw;
        x += cells*cw;
    }
}

static const uint32_t *draw_cluster(const termole_font *,const termole_cell *,
                                    const uint32_t *,size_t,bool *);

static void input_box(uint32_t *pixels,int stride,int width,int height,
                        const termole_font *font,const termole_frame *frame,draw_item *area)
{
    termole_unicode_input entry=frame->unicode_input;
    const termole_find *find=entry.active ? NULL : frame->find;
    if ((!entry.active && !find) || entry.digits>6) return;
    const termole_style *s=&font->style;
    unsigned miss=find ? (find->length && !find->hit.total) : !unicode_scalar(entry.value);
    unsigned slot=miss ? 1 : 3;
    uint32_t fg=s->has_search_colors[miss] ? s->search_fg[miss] :
        frame_overlay_color(frame,s,0);
    uint32_t bg=s->has_search_colors[miss] ? s->search_bg[miss] :
        frame_overlay_color(frame,s,slot);
    int cw=font->width,ch=font->height,margin=cw/2;
    if (margin>width/4) margin=width/4;
    if (margin>height/4) margin=height/4;
    int span=width<24*cw ? width : 24*cw;
    char counter[64];
    int count=0;
    if (find) {
        count=snprintf(counter,sizeof counter,"%llu/%llu ",
            (unsigned long long)find->hit.position,(unsigned long long)find->hit.total);
        const char *query=find->query;
        size_t remaining=find->length;
        termole_cell cluster;
        int64_t wanted=(int64_t)(count+1)*cw+2*margin;
        while (wanted<width && find_cluster(&query,&remaining,&cluster)) wanted+=cluster.width*cw;
        if (wanted>span) span=wanted<width ? (int)wanted : width;
    }
    int h=height<ch+2*margin ? height : ch+2*margin;
    int left=width-span,top=height-h;
    int inset=find && !font->border.open_top ? font->border.width : 0;
    int grid_y=find ? s->pad_y-inset : 0;
    for (int r=frame->rows-1;r>=0 && grid_y+(int64_t)(r+1)*ch>top;--r) {
        for (int c=0;c<frame->columns;++c)
            if (frame->cells[(size_t)r*frame->columns+c].selected) { top=0; break; }
        if (!top) break;
    }
    *area=(draw_item){.width=span,.height=h,.kind=DRAW_COLOR,
        .source=pixels+(size_t)top*stride+left,.pitch=stride};
    for (int y=top;y<top+h;++y)
        for (int x=left;x<width;++x) pixels[(size_t)y*stride+x]=bg;
    if (find) {
        int cols=(span-2*margin-1)/cw;
        if (cols<1) return;
        if (count+3>cols) count=0;
        const char *p=find->query;
        size_t n=find->cursor;
        termole_cell cell;
        int before=0;
        while (find_cluster(&p,&n,&cell)) before+=cell.width;
        int skip=before>cols-count-1 ? before-(cols-count-1) : 0;
        int x=left+margin;
        p=find->query;
        n=find->length;
        uint32_t points[FIND_CAP];
        for (int i=0;x<width-margin;++i) {
            size_t length=0;
            if (i<count) {
                cell=(termole_cell){.codepoints={(unsigned char)counter[i]},.codepoint_count=1,.width=1};
            } else {
                if (i==count) x-=skip*cw;
                length=find_cluster_text(&p,&n,&cell,points);
                if (!length) break;
                if (cell.codepoints[0]=='\n') cell.codepoints[0]=0x21b5;
            }
            int advance=cell.width*cw;
            if (!advance) continue;
            if (x>=left+margin+(i<count ? 0 : count*cw) && x+advance<=width-margin) {
                bool colored;
                const uint32_t *image=draw_cluster(font,&cell,points,length,&colored);
                const uint32_t *color=colored ? image : NULL, *mask=colored ? NULL : image;
                if (color || mask) for (int y=0;y<ch && y+margin<h;++y) {
                    uint32_t *line=pixels+(size_t)(top+margin+y)*stride+x;
                    for (int k=0;k<advance;++k) {
                        size_t index=(size_t)y*2*cw+k;
                        if (color) {
                            uint32_t src=color[index];
                            line[k]=color_pixel(font,bg,src);
                        } else line[k]=glyph_pixel(font,bg,fg,mask[index]);
                    }
                }
            }
            x+=advance;
        }
        int caret=left+margin+(count+before-skip)*cw;
        if (font->search_anchor)
            *font->search_anchor=(search_caret){font->border.width+caret,inset+top+margin,true};
        for (int y=0;y<ch && y+margin<h;++y)
            pixels[(size_t)(top+margin+y)*stride+caret]=fg;
        return;
    }
    char label[9]="U+";
    count=2+entry.digits;
    for (int i=count-1;i>=2;--i) {
        label[i]="0123456789ABCDEF"[entry.value&15];
        entry.value>>=4;
    }
    int start=left+margin;
    if (start+count*cw>=width-margin) start=width-margin-1-count*cw;
    for (int i=0;i<=count;++i) {
        int x=start+i*cw;
        if (x+cw<=left+margin) continue;
        termole_cell cell={.codepoints={(uint32_t)label[i]},.codepoint_count=1,.width=1};
        const uint32_t *mask=i<count ? font->glyph(font->context,&cell) : NULL;
        for (int y=0;y<ch && y+margin<h;++y) {
            uint32_t *line=pixels+(size_t)(top+margin+y)*stride;
            if (i==count) line[x]=fg;
            else if (mask) for (int k=0;k<cw && x+k<width-margin;++k)
                if (x+k>=left+margin) line[x+k]=glyph_pixel(font,bg,fg,mask[(size_t)y*2*cw+k]);
        }
    }
}

/* Font providers have two columns of scratch space. Sample each glyph
   before requesting the next, scaling its advance into the explicit span. */
static const uint32_t *draw_cluster(const termole_font *font, const termole_cell *cell,
                                    const uint32_t *text, size_t count, bool *colored)
{
    *colored=false;
    if (count>TERMOLE_CELL_MAX_CODEPOINTS && font->cluster)
        return font->cluster(font->context,cell,text,count,colored);
    const uint32_t *argb=font->color_glyph ? font->color_glyph(font->context,cell) : NULL;
    *colored=argb!=NULL;
    return argb ? argb : font->glyph(font->context,cell);
}

static uint32_t *sized_pixels(const termole_font *font,const termole_cell *cell,
                              int span,uint32_t fg,uint32_t bg,bool dim,const uint32_t *points,size_t count)
{
    int cw=font->width,ch=font->height;
    if ((size_t)span>SIZE_MAX/sizeof(uint32_t)/ch) return NULL;
    uint32_t *pixels=calloc((size_t)span*ch,sizeof *pixels);
    if (!pixels) return NULL;
    int units=0;
    for (size_t i=0;i<count;++i) units+=termole_codepoint_width(points[i]);
    if (!units) return pixels;
    int advance=0;
    for (size_t i=0;i<count;) {
        size_t start=i;
        termole_cell glyph=*cell;
        int width=termole_codepoint_width(points[i]);
        glyph.width=(uint8_t)width;
        glyph.sized=0;
        glyph.codepoint_count=0;
        do {
            if (glyph.codepoint_count<TERMOLE_CELL_MAX_CODEPOINTS)
                glyph.codepoints[glyph.codepoint_count++]=points[i];
            ++i;
        } while (i<count && !termole_codepoint_width(points[i]));
        if (width<=0) continue;
        int left=(int)((int64_t)advance*span/units);
        advance+=width;
        int right=(int)((int64_t)advance*span/units);
        if (left==right) continue;
        bool colored;
        const uint32_t *image=draw_cluster(font,&glyph,points+start,i-start,&colored);
        /* Keep the advance of a hidden color cluster in a mixed OSC 66 run. */
        if (dim && colored) continue;
        const uint32_t *color=colored ? image : NULL, *mask=colored ? NULL : image;
        for (int y=0;y<ch;++y) for (int x=left;x<right;++x) {
            int sx=(int)((int64_t)(x-left)*width*cw/(right-left));
            int sy=y;
            if (color) {
                sx-=font->placement.dx;
                sy-=font->placement.dy;
                if (sx<0 || sx>=width*cw || sy<0 || sy>=ch) continue;
            }
            size_t src=(size_t)sy*cw*2+sx;
            /* LCD subpixels cannot be scaled or moved to a different pixel. */
            uint32_t sample=mask ? mask[src] : 0;
            unsigned a=font->rgb_coverage ? ((sample&255)+2*((sample>>8)&255)+((sample>>16)&255)+2)/4 : sample&255;
            uint32_t value=color ? color[src] : (a<<24)|blend(0,fg,a);
            if (!color && font->placement.gamma_correct && a) {
                uint32_t rgb=0;
                for (int shift=0;shift<=16;shift+=8)
                    rgb|=linear_channel((bg>>shift)&255,(fg>>shift)&255,a)<<shift;
                value=0xff000000u|rgb;
            }
            pixels[(size_t)y*span+x]=value;
        }
    }
    return pixels;
}

typedef struct {
    uint32_t *pixels;
    size_t stride;
    uint32_t color;
} flash_job;

static void flash_rows(void *data,size_t first,size_t end)
{
    flash_job *job=data;
    for (size_t i=first*job->stride;i<end*job->stride;++i)
        job->pixels[i]=uncovered(job->pixels[i],job->color>>24) | blend(job->pixels[i],job->color,job->color>>24);
}

/* Draw after sampling so label formatting and glyph lookup do not count
   toward the measurement. Use the normal face and clip to the client. */
static void timer_label(uint32_t *pixels,int width,int height,const termole_font *font,const char *label)
{
    int cw=font->width,ch=font->height;
    int margin=font->placement.box_dpi ? (int)((font->placement.box_dpi+16)/32) : 3;
    int top=font->style.pad_y,right=width-font->style.pad_x;
    int left=right-(int)strlen(label)*cw-2*margin;
    if (left<font->style.pad_x) left=font->style.pad_x;
    if (left>=right || top>=height) return;
    int bottom=top+ch+2*margin;
    if (bottom>height) bottom=height;
    for (int y=top;y<bottom;++y)
        for (int x=left;x<right;++x) pixels[(size_t)y*width+x]=0x141414;
    for (int x=left+margin;*label && x+cw<=right-margin;x+=cw,++label) {
        if (*label==' ') continue;
        termole_cell cell={.width=1,.codepoint_count=1,.codepoints={(unsigned char)*label}};
        const uint32_t *mask=font->glyph(font->context,&cell);
        if (!mask) continue;
        for (int y=0;y<ch && top+margin+y<bottom;++y) {
            uint32_t *row=pixels+(size_t)(top+margin+y)*width+x;
            for (int k=0;k<cw;++k)
                row[k]=glyph_pixel(font,0x141414,0xffffff,mask[(size_t)y*2*cw+k]);
        }
    }
}

// Grid instances are in row order. Decorations outside the grid are rebuilt
// after the saved suffix, so they never participate in this search.
static size_t row_start(const draw_list *scene,size_t count,unsigned y)
{
    size_t lo=0;
    while (lo<count) {
        size_t mid=lo+(count-lo)/2;
        if (scene->items[mid].y<y) lo=mid+1;
        else count=mid;
    }
    return lo;
}

static bool compose(uint32_t *pixels,int width,int height,const termole_font *font,
                    const termole_frame *frame,bool focused,render_cache *record,int first,int end)
{
    if (!pixels || !frame || !frame->cells || !font || !font->glyph ||
        width <= 0 || height <= 0 || font->width <= 0 || font->height <= 0 ||
        font->width > INT_MAX / 65536 || font->height > INT_MAX / 65536 ||
        (size_t)width > SIZE_MAX / sizeof(*pixels) / height) return false;
    if (font->search_anchor) *font->search_anchor=(search_caret){0};
    unsigned timer=font->placement.render_timer;
    uint64_t start=timer ? render_ticks() : 0;
    termole_font adjusted;
    if (frame->colors.mask) {
        adjusted=*font;
        const uint32_t *rgb=frame->colors.rgb;
        unsigned mask=frame->colors.mask;
        if (mask & (1u<<TERMOLE_FG)) adjusted.foreground=rgb[TERMOLE_FG];
        if (mask & (1u<<TERMOLE_BG)) adjusted.background=rgb[TERMOLE_BG];
        if (mask & (1u<<TERMOLE_CURSOR)) {
            adjusted.style.has_cursor=1;
            adjusted.style.cursor_color=rgb[TERMOLE_CURSOR];
            if (!font->style.has_cursor) adjusted.style.cursor_text=adjusted.background;
        }
        if (mask & (1u<<TERMOLE_SELECTION_BG)) {
            adjusted.style.has_selection_bg=1;
            adjusted.style.selection_bg=rgb[TERMOLE_SELECTION_BG];
        }
        if (mask & (1u<<TERMOLE_SELECTION_FG)) {
            adjusted.style.has_selection_fg=1;
            adjusted.style.selection_fg=rgb[TERMOLE_SELECTION_FG];
        }
        font=&adjusted;
    }
    const termole_style *style = &font->style;
    // Index colors and matching truecolor cells must use the same live OSC 4 palette.
    uint32_t ansi[16];
    if (style->dim_mask || style->bold_bright==2)
        for (unsigned i=0;i<16;++i) ansi[i]=frame_overlay_color(frame,style,i);
    int strike=font->placement.strike_height ? font->placement.strike : font->height/2;
    int strike_height=font->placement.strike_height ? font->placement.strike_height : 1;
    const int cw = font->width, ch = font->height;
    int stroke=box_stroke(cw,ch,font->placement.box_dpi ? font->placement.box_dpi : 96,
                          font->placement.box_dpi ? font->placement.box_factor : 0.04f);
    int beam = cursor_pixels(style->beam, style->beam_points, style->cursor_dpi);
    int underline = cursor_pixels(style->underline_thickness, style->underline_points, style->cursor_dpi);
    /* The cursor follows the unclipped origin, independently of text thickness. */
    if (!style->underline_thickness && font->placement.font_line)
        underline=font->placement.font_line;
    if (underline>ch) underline=ch;
    int cursor_top=font->placement.font_line ?
        font_clamp(font->placement.underline_origin+underline,0,ch-underline) : ch-underline;
    int overline=font->placement.underline_height ? font->placement.underline_height : 1;
    unsigned shape = style->cursor_shape;
    if (frame->cursor_code)
        shape = frame->cursor_code <= 2 ? 3 : frame->cursor_code <= 4 ? 2 :
                frame->cursor_code <= 6 ? 1 : 4;
    if (!focused && style->unfocused_cursor == 1) shape = 4;
    const int left = style->pad_x, top = style->pad_y;
    uint32_t *surface=pixels;
    const size_t count=(size_t)width*height;
    const int stride = width;
    unsigned alpha=255;
    if (font->argb) {
        float value=background_opacity(font->effect,&frame->colors);
        if (value>=0 && value<1) alpha=(unsigned)(value*255+0.5f);
    }
    uint32_t canvas=alpha==255 ? font->background :
        ((255u-alpha)<<24) | blend(0,font->background,alpha);
    const pixel_ops *ops=pixel_ops_native();
    if (!record) ops->fill(pixels,count,canvas);
    draw_item overlays[2]={0};
    draw_list *scene=font->scene;
    size_t prefix=0,tail=0,saved=0;
    if (scene) {
        if (record && record->recorded) {
            prefix=row_start(scene,record->cell_count,top+first*ch);
            size_t after=row_start(scene,record->cell_count,top+end*ch);
            tail=record->cell_count-after;
            // A cursor jump can dirty two distant rows. Preserve the gap
            // before recording either row, since their lengths may change.
            saved=tail;
            for (int row=first+1;row<end-1;row++)
                if (!record->dirty_rows[row]) { saved=record->cell_count-prefix; break; }
            if (saved>record->suffix_capacity) {
                draw_instance *p=realloc(record->suffix,saved*sizeof *p);
                if (!p) { scene->valid=false; return true; }
                record->suffix=p;
                record->suffix_capacity=saved;
            }
            if (saved) memcpy(record->suffix,scene->items+(record->cell_count-saved),saved*sizeof *scene->items);
        }
        draw_list_begin(scene,width,height,canvas);
        scene->count=prefix;
        scene->argb=font->argb;
        if (font->row_slice || timer || frame->flash_argb)
            scene->valid=false;
    }
    width -= 2 * left;
    height -= 2 * top;
    if (width <= 0 || height <= 0) goto overlay;
    pixels += (size_t)top * stride + left;
    bool painted=false;
    size_t previous_row=0;
    for (int row = first; row < end && row * ch < height; ++row) {
        if (record && record->recorded && !record->dirty_rows[row]) {
            draw_list old={.items=record->suffix};
            size_t start=row_start(&old,saved,top+row*ch);
            size_t limit=row_start(&old,saved,top+(row+1)*ch);
            previous_row=scene->count;
            if (limit>start) draw_list_append(scene,old.items+start,limit-start);
            continue;
        }
        // Identical adjacent rows share glyphs and decorations. The cursor
        // and extended frame data (tiles, long clusters) live outside cells.
        const termole_cell *line_cells=frame->cells+(size_t)row*frame->columns;
        if (row>first && (!scene || height-row*ch>=ch) && !frame->extended &&
            (!frame->cursor_visible || (frame->cursor_row!=row && frame->cursor_row!=row-1)) &&
            !memcmp(line_cells,line_cells-frame->columns,(size_t)frame->columns*sizeof *line_cells)) {
            if (scene) {
                size_t start=scene->count;
                draw_list_repeat_row(scene,previous_row,ch);
                previous_row=start;
            }
            if (painted && !record) {
                int lines=height-row*ch;
                if (lines>ch) lines=ch;
                uint32_t *dst=surface+(size_t)(top+row*ch)*stride;
                memcpy(dst,dst-(size_t)ch*stride,(size_t)lines*stride*sizeof *dst);
            }
            continue;
        }
        if (scene) previous_row=scene->count;
        painted=false;
        int spill_col=-1;
        bool overhang=false;
        uint32_t spill_bg=0;
        for (int col = 0; col < frame->columns && col * cw < width; ++col) {
            const termole_cell *cell = line_cells + col;
            if (cell->continuation) continue;
            unsigned attrs = cell->attributes;
            uint32_t fg = cell->foreground_is_default ? font->foreground : cell->foreground;
            uint32_t bg = cell->background_is_default ? font->background : cell->background;
            unsigned fi = cell->foreground_slot - 1u, bi = cell->background_slot - 1u;
            if (fi < 256 && (style->palette_mask[fi/32] & (1u << (fi%32)))) fg = style->palette[fi];
            if (bi < 256 && (style->palette_mask[bi/32] & (1u << (bi%32)))) bg = style->palette[bi];
            if (attrs & TERMOLE_CELL_INVERSE) {
                uint32_t swap = bg;
                bg = fg;
                fg = swap;
            }
            if (cell->selected) {
                bg = style->has_selection_bg ? style->selection_bg : 0x265b98;
                fg = style->has_selection_fg ? style->selection_fg : 0xffffff;
            }
            if (attrs & TERMOLE_CELL_FAINT) fg = faint(style,ansi,fg);
            if (attrs & TERMOLE_CELL_BOLD) fg = bright(style,ansi,fg);
            bool dim = frame->text_dim && (attrs & TERMOLE_CELL_BLINK);
            if (dim) fg = intensity(fg,false,style->dim_amount);
            bool visible = cell->selected || !(attrs & TERMOLE_CELL_INVISIBLE);
            bool draw = visible && cell->codepoint_count &&
                cell->codepoint_count <= TERMOLE_CELL_MAX_CODEPOINTS &&
                !(cell->codepoint_count == 1 && cell->codepoints[0] == ' ');
            /* A summed cluster can hold nine double-width bases and eight
               joiners. Explicit OSC 66 widths are still limited to seven. */
            enum { max_columns=18 };
            int columns=cell->width>=1 && cell->width<=max_columns ? cell->width : 1;
            if (columns>frame->columns-col) columns=frame->columns-col;
            int span=columns*cw;
            unsigned box=draw && !font->placement.box_font && cell->codepoint_count==1 &&
                box_supported(cell->codepoints[0]) ? cell->codepoints[0] : 0;
            if (box) draw=false;
            bool sized=draw && cell->sized;
            /* A summed ZWJ sequence has one natural glyph and a longer
               advance. Keep the provider's two-column scratch contract. */
            termole_cell natural;
            const termole_cell *glyph=cell;
            if (draw && !sized && columns>2) {
                natural=*cell;
                natural.width=2;
                glyph=&natural;
            }
            size_t point_count=0;
            const uint32_t *points=sized || (draw && frame->extended && cell->codepoint_count==TERMOLE_CELL_MAX_CODEPOINTS) ?
                termole_frame_codepoints(frame,(size_t)row*frame->columns+col,&point_count) : NULL;
            bool cursor = (focused || style->unfocused_cursor) && frame->cursor_visible && row == frame->cursor_row &&
                          col == frame->cursor_column;
            uint32_t cursor_color = style->has_cursor ? style->cursor_color : fg;
            if (cursor && shape == 3) {
                fg = style->has_cursor ? style->cursor_text : bg;
                bg = cursor_color;
            }
            uint32_t ink=fg,paper=bg;
            if (font->opaque && font->placement.gamma_correct) {
                /* DirectWrite can change edge coverage when drawing dark
                   ink. Measure one white mask for both color directions. */
                ink=0xffffff;
                paper=0;
            }
            bool translucent=alpha<255 && !(cursor && shape==3) && !cell->selected &&
                !(attrs&TERMOLE_CELL_INVERSE) &&
                (font->effect.mode==ALPHA_ALL ||
                 (bg==font->background && (font->effect.mode==ALPHA_MATCHING ||
                  cell->background_is_default)));
            const uint32_t *opaque=draw && !sized && !translucent && font->opaque ?
                font->opaque(font->context,glyph,ink,paper) : NULL;
            bool colored=false;
            const uint32_t *image=draw && !sized && !opaque ? draw_cluster(font,glyph,points,point_count,&colored) : NULL;
            if (dim && colored) image=NULL;
            const uint32_t *color=colored ? image : NULL, *mask=colored ? NULL : image;
            uint32_t line_color=fg;
            if (attrs & TERMOLE_CELL_UNDERLINE_INDEX) {
                unsigned slot=cell->underline_red;
                line_color=(style->palette_mask[slot/32] & (1u<<(slot%32))) ?
                           style->palette[slot] : palette_rgb(slot);
            } else if (attrs & TERMOLE_CELL_UNDERLINE_RGB)
                line_color=(cell->underline_red<<16) | (cell->underline_green<<8) | cell->underline_blue;
            if (dim && (attrs & (TERMOLE_CELL_UNDERLINE_RGB | TERMOLE_CELL_UNDERLINE_INDEX)))
                line_color=intensity(line_color,false,style->dim_amount);
            bool url=style->url_style && ((attrs & TERMOLE_CELL_URL_HINT) ||
                ((attrs & TERMOLE_CELL_HYPERLINK) && style->osc8_always));
            if (url) {
                attrs |= TERMOLE_CELL_UNDERLINE;
                line_color = style->has_url_color ? style->url_color : fg;
            }
            uint32_t *scaled=sized ? sized_pixels(font,cell,span,fg,bg,dim,points,point_count) : NULL;
            if (sized && !scaled) return false;
            /* The second column of the font buffer can contain a right
               bearing. Keep it under the next glyph, never over a selection,
               cursor or a change of background. Do not extend decorations. */
            if (translucent) bg=bg==font->background ? canvas : ((255u-alpha)<<24) | blend(0,bg,alpha);
            bool under=spill_col==col && spill_bg==bg && !cursor && !cell->selected && !sized;
            const uint32_t *tiles[max_columns]={0};
            unsigned tw[max_columns],th[max_columns];
            /* Selection replaces the background beneath Sixel pixels. */
            if (frame->extended && !(cursor && shape==3)) {
                for (int i=0;i<columns;i++)
                    tiles[i]=frame_tile(frame,font->tile_offset+(size_t)row*frame->columns+col+i,&tw[i],&th[i]);
            }
            if (spill_col!=col && !tiles[0] && !box && !scaled && !opaque && !cursor && !mask &&
                !color && !attrs && bg==canvas) continue;
            painted=true;
            bool spill=columns==1 && !sized && !font->placement.clip_glyphs &&
                !cursor && !cell->selected && col+1<frame->columns && (opaque || mask || color);
            if (spill && frame->extended)
                tiles[1]=frame_tile(frame,font->tile_offset+(size_t)row*frame->columns+col+1,&tw[1],&th[1]);
            spill_col=spill ? col+1 : -1;
            spill_bg=bg;
            // A uniform paper color lets us blend a whole mask row at once.
            // LCD on translucent paper needs the scalar grayscale conversion.
            bool simple=(mask || opaque) && (!under || (scene && scene->valid && !overhang)) && !box && !cursor && !tiles[0] && !tiles[1] &&
                !font->placement.gamma_correct && !font->center_coverage &&
                !(font->rgb_coverage && (bg>>24)) && span<=2*cw &&
                !(attrs&(TERMOLE_CELL_UNDERLINE|TERMOLE_CELL_OVERLINE|TERMOLE_CELL_STRIKETHROUGH));
            bool plain=simple && mask;
            int clipped=width-col*cw,rows=height-row*ch;
            if (rows>ch) rows=ch;
            int extent=spill ? 2*cw : span;
            if (extent>clipped) extent=clipped;
            draw_item item={left+col*cw,top+row*ch,extent,rows,fg,bg,
                            font->rgb_coverage ? DRAW_LCD : DRAW_GRAY,mask,2*cw};
            // No software shadow for ordinary masks or paper. A glyph whose
            // right half contains ink still needs local pixels for its neighbour.
            bool paper_only=!under && !draw && !attrs && !box && !tiles[0] && !cursor && columns==1;
            if (record && (simple || paper_only)) {
                bool ink_right=false;
                if (simple && opaque) {
                    // Reuse the final RGB run directly. Nonzero high bytes
                    // require normalization, and a right bearing needs local
                    // composition with the next cell just like an LCD mask.
                    item.kind=DRAW_COLOR;
                    item.source=opaque;
                    unsigned extra=0;
                    int body=span<clipped ? span : clipped;
                    for (int y=0;y<rows;y++) {
                        const uint32_t *row_pixels=opaque+(size_t)y*2*cw;
                        for (int x=0;x<body;x++) extra|=row_pixels[x]>>24;
                        for (int x=body;x<extent;x++) extra|=row_pixels[x]^bg;
                    }
                    ink_right=extra!=0;
                } else if (plain && spill) {
                    for (int y=0;y<rows && !ink_right;y++)
                        for (int x=cw;x<extent;x++)
                            if (mask[(size_t)y*2*cw+x]) { ink_right=true; break; }
                }
                if (!ink_right) {
                    item.width=span<clipped ? span : clipped;
                    if (paper_only) item.kind=DRAW_PAPER;
                    draw_list_add(scene,&item,attrs);
                    spill_col=-1;
                    overhang=false;
                    free(scaled);
                    continue;
                }
            }
            if (plain) draw_item_software(surface,stride,&item);
            else for (int y = 0; y < rows; ++y) {
                uint32_t *dst = pixels + (size_t)(row * ch + y) * stride + col * cw;
                bool line = visible && (((attrs & TERMOLE_CELL_OVERLINE) && y < overline)
                    || ((attrs & TERMOLE_CELL_STRIKETHROUGH) && y>=strike && y<strike+strike_height));
                for (int x = 0; x < (spill ? 2*cw : span) && col * cw + x < width; ++x) {
                    uint32_t base=under && x<cw ? dst[x] : bg;
                    if (frame->extended && !(under && x<cw)) {
                        int i=x/cw;
                        unsigned u=x-i*cw;
                        if (tiles[i] && u<tw[i] && (unsigned)y<th[i] && base==bg) {
                            uint32_t sample=tiles[i][(size_t)y*tw[i]+u];
                            if (sample>>24) base=sample&0xffffff;
                        }
                    }
                    uint32_t coverage = mask && x<2*cw ? mask[(size_t)y * cw * 2 + x] : 0;
                    bool edge = shape == 1 ? x < beam :
                                shape == 2 ? y >= cursor_top && y < cursor_top+underline :
                                shape == 3 ? false :
                                x == 0 || y == 0 || x == span-1 || y == ch-1;
                    if (cursor && edge) dst[x] = cursor_color;
                    else if (x<span && line) dst[x] = fg;
                    else if (x<span && visible && (attrs & TERMOLE_CELL_UNDERLINE) &&
                             (url ? url_pixel(style->url_style-1,col*cw+x,y,ch,&font->placement) :
                              underline_pixel((attrs & TERMOLE_CELL_UNDERLINE_KIND)>>9,col*cw+x,y,ch,&font->placement)))
                        dst[x] = line_color;
                    else if (box) {
                        unsigned alpha=box_coverage(box,x,y,span,ch,stroke,font->placement.box_pattern);
                        dst[x]=uncovered(base,alpha) | blend(base,fg,alpha);
                    }
                    else if (opaque && x<2*cw) {
                        uint32_t sample=opaque[(size_t)y*cw*2+x]&0xffffff;
                        dst[x]=font->placement.gamma_correct ? glyph_pixel(font,base,fg,sample^paper) :
                               sample==bg ? base : sample;
                    }
                    else if (scaled) {
                        uint32_t src=scaled[(size_t)y*span+x];
                        dst[x]=color_pixel(font,base,src);
                    } else if (color) {
                        int sx=x-font->placement.dx,sy=y-font->placement.dy;
                        uint32_t src=sx>=0 && sx<2*cw && (spill || sx<span) && sy>=0 && sy<ch ? color[(size_t)sy*cw*2+sx] : 0;
                        dst[x] = color_pixel(font,base,src);
                    } else dst[x] = coverage ? glyph_pixel(font, base, fg, coverage) : base;
                }
            }
            if (scene && scene->valid) {
                const uint32_t *origin=surface+(size_t)item.y*stride+item.x;
                item.width=span<clipped ? span : clipped;
                if (!plain) {
                    // Capture the affected cell only. This also preserves
                    // overhang under ink, cursor edges and inline Sixel layers.
                    item.kind=DRAW_COLOR;
                    item.source=origin;
                    item.pitch=stride;
                    if (!under && !draw && !attrs && !box && !tiles[0] && !cursor && columns==1)
                        item.kind=DRAW_PAPER;
                }
                draw_list_add(scene,&item,attrs);
                overhang=false;
                if (spill) for (int y=0;y<rows && !overhang;y++)
                    for (int x=cw;x<extent;x++) if (origin[(size_t)y*stride+x]!=bg) {
                        overhang=true;
                        break;
                    }
            }
            free(scaled);
        }
    }
    if (record) {
        if (tail) draw_list_append(scene,record->suffix+(saved-tail),tail);
        record->cell_count=scene->count;
        record->recorded=scene;
        record->epoch=scene->epoch;
    }
    indicator(pixels, stride, width, height, font, frame,&overlays[0]);
    if (frame->unicode_input.active) input_box(pixels,stride,width,height,font,frame,&overlays[1]);
overlay:
    if (frame->find && !frame->unicode_input.active) {
        // The Windows caption occupies a separate strip above this canvas.
        // The search box may cover padding, but never the client border.
        int b=font->border.width, first=font->border.open_top ? 0 : b;
        int usable=stride-2*b, rows=(int)(count/stride)-first-b;
        if (usable>0 && rows>0)
            input_box(surface+(size_t)first*stride+b,stride,usable,rows,font,frame,&overlays[1]);
    }
    if (scene && scene->valid) {
        // Overlay rasterization can move to avoid a selection. Reuse its
        // final rectangle so the recorded layer follows the same placement.
        for (int i=0;i<2;i++) if (overlays[i].source) {
            size_t offset=overlays[i].source-surface;
            overlays[i].x=offset%stride;
            overlays[i].y=offset/stride;
            draw_list_add(scene,&overlays[i],0);
        }
    }
    if (timer) {
        uint64_t end=render_ticks();
        if (end>=start) {
            char label[48];
            uint64_t ticks=end-start;
            snprintf(label,sizeof label,"%llu.%u0 us",(unsigned long long)(ticks/10),(unsigned)(ticks%10));
            if (timer&TERMOLE_TIMER_OSD) timer_label(surface,stride,(int)(count/stride),font,label);
            if (timer&TERMOLE_TIMER_LOG) app_log(APP_WARNING,"termole: frame rendered in %s\n",label);
        }
    }
    if (frame->flash_argb>>24) {
        flash_job job={surface,(size_t)stride,frame->flash_argb};
        render_rows(flash_rows,&job,count/stride,count/65536,font->placement.workers);
    }
    if (!record && font->argb) for (size_t i=0;i<count;++i) surface[i]^=0xff000000u;
    int b=font->border.width;
    if (b) {
        uint32_t color=font->border.color ? font->border.color : font->foreground;
        color=(color&0xffffffu)|(font->argb ? 0xff000000u : 0);
        int rows=(int)(count/stride);
        if (scene && scene->valid) {
            draw_item edge={.width=stride,.height=b,.paper=color&0xffffff,.kind=DRAW_PAPER};
            if (b>=rows || 2*b>=stride) {
                edge.height=rows;
                draw_list_add(scene,&edge,0);
            } else {
                if (!font->border.open_top) draw_list_add(scene,&edge,0);
                edge.y=rows-b;
                draw_list_add(scene,&edge,0);
                edge.y=0;
                edge.width=b;
                edge.height=rows;
                draw_list_add(scene,&edge,0);
                edge.x=stride-b;
                draw_list_add(scene,&edge,0);
            }
        }
        if (!record) for (int y=0;y<rows;y++) {
            uint32_t *line=surface+(size_t)y*stride;
            if ((!font->row_slice && ((y<b && !font->border.open_top) || y>=rows-b)) || 2*b>=stride) {
                for (int x=0;x<stride;x++) line[x]=color;
            } else {
                for (int x=0;x<b;x++) line[x]=line[stride-1-x]=color;
            }
        }
    }
    return true;
}

bool termole_render(uint32_t *pixels,int width,int height,const termole_font *font,
                    const termole_frame *frame,bool focused)
{
    return compose(pixels,width,height,font,frame,focused,NULL,0,frame ? frame->rows : 0);
}

void render_cache_reset(render_cache *cache)
{
    free(cache->dirty_rows);
    free(cache->suffix);
    free(cache->cells);
    tile_cache_free(cache->tiles);
    *cache=(render_cache){0};
}

/* The owner keeps the same surface and face until reset. Never retain borrowed
   frame pointers. Overlays and extended text can change outside the cell array. */
bool render_cached(render_cache *cache,uint32_t *pixels,int width,int height,
                   const termole_font *font,const termole_frame *frame,bool focused)
{
    int pad=font->style.pad_y, ch=font->height;
    size_t row_bytes=(size_t)frame->columns*sizeof(termole_cell);
    bool deferred=font->scene && font->defer_pixels && !frame->extended && !font->row_slice &&
                  width>2*font->style.pad_x;
    if ((font->scene && !deferred) || frame->colors.has_alpha || font->placement.damage_whole_window || font->placement.render_timer ||
        !pixels || !frame->cells || !row_bytes || !frame->rows || ch<=0 ||
        ch>(height-2*pad-(font->border.open_top ? font->border.width : 0))/frame->rows || row_bytes>16777216u/frame->rows ||
        frame->scroll_offset || frame->unicode_input.active ||
        frame->find || frame->flash_argb || frame->colors.mask) {
        render_cache_reset(cache);
        cache->bottom=height;
        return termole_render(pixels,width,height,font,frame,focused);
    }
    bool reuse=cache->cells && cache->recorded==font->scene &&
        (!deferred || (font->scene->valid && !font->scene->reset && cache->epoch==font->scene->epoch &&
                       cache->cell_count<=font->scene->count)) && cache->argb==font->argb &&
        (!font->argb || (cache->effect.mode==font->effect.mode &&
         background_opacity(cache->effect,NULL)==background_opacity(font->effect,NULL))) &&
        cache->border.open_top==font->border.open_top && cache->border.width==font->border.width && cache->border.color==font->border.color &&
        cache->width==width && cache->height==height &&
        cache->rows==frame->rows && cache->columns==frame->columns &&
        cache->fg==font->foreground && cache->bg==font->background &&
        cache->dim==frame->text_dim && !memcmp(&cache->style,&font->style,sizeof(font->style));
    if (!reuse) render_cache_reset(cache);
    int first=reuse ? frame->rows : 0,end=reuse ? 0 : frame->rows;
    if ((frame->extended || cache->tiles) && !tile_cache_update(&cache->tiles,frame,&first,&end)) {
        render_cache_reset(cache);
        cache->bottom=height;
        return termole_render(pixels,width,height,font,frame,focused);
    }
    bool ok;
    if (reuse) {
        bool moved=cache->focused!=focused || cache->visible!=frame->cursor_visible ||
            cache->code!=frame->cursor_code || cache->x!=frame->cursor_column || cache->y!=frame->cursor_row;
        for (int row=0;row<frame->rows;++row) {
            size_t index=(size_t)row*frame->columns;
            bool changed=(moved && ((cache->visible && row==cache->y) ||
                           (frame->cursor_visible && row==frame->cursor_row))) ||
                memcmp(cache->cells+index,frame->cells+index,row_bytes);
            if (deferred) cache->dirty_rows[row]=changed;
            if (changed) {
                if (row<first) first=row;
                if (row>=end) end=row+1;
            }
        }
        if (!end) {
            cache->top=cache->bottom=0;
            return true;
        }
        cache->top=pad+first*ch;
        cache->bottom=pad+end*ch;
        if (deferred) {
            ok=compose(pixels,width,height,font,frame,focused,cache,first,end);
        } else {
            termole_frame slice=*frame;
            slice.cells+=(size_t)first*frame->columns;
            slice.rows=end-first;
            if (slice.cursor_row<first || slice.cursor_row>=end) slice.cursor_visible=0;
            else slice.cursor_row-=first;
            termole_font local=*font;
            local.style.pad_y=0;
            local.row_slice=true;
            local.tile_offset=(size_t)first*frame->columns;
            ok=termole_render(pixels+(size_t)cache->top*width,width,(end-first)*ch,&local,&slice,focused);
        }
    } else {
        cache->bottom=height;
        ok=compose(pixels,width,height,font,frame,focused,deferred ? cache : NULL,0,frame->rows);
        if (ok) cache->cells=malloc(row_bytes*frame->rows);
        if (ok && deferred) cache->dirty_rows=malloc(frame->rows*sizeof(bool));
        if (!cache->cells || (deferred && !cache->dirty_rows)) {
            render_cache_reset(cache);
            cache->bottom=height;
            return ok;
        }
        cache->argb=font->argb;
        cache->effect=font->effect;
        cache->style=font->style;
        cache->border=font->border;
        cache->fg=font->foreground;
        cache->bg=font->background;
        cache->width=width;
        cache->height=height;
        cache->columns=frame->columns;
        cache->rows=frame->rows;
        cache->dim=frame->text_dim;
    }
    if (!ok) {
        render_cache_reset(cache);
        return false;
    }
    size_t offset=(size_t)first*frame->columns;
    memcpy(cache->cells+offset,frame->cells+offset,row_bytes*(end-first));
    cache->focused=focused;
    cache->visible=frame->cursor_visible;
    cache->code=frame->cursor_code;
    cache->x=frame->cursor_column;
    cache->y=frame->cursor_row;
    return true;
}
