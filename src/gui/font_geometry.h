#pragma once
#include <stdbool.h>
#include <termole/zoom.h>

typedef struct {
    int dx,dy,baseline;
    bool gamma_correct,box_font,box_pattern,clip_glyphs;
    float box_factor;
    unsigned box_dpi,render_timer,workers,scaling_filter;
    bool damage_whole_window;
    int underline_origin,font_line;
    int underline,underline_height,strike,strike_height;
} glyph_placement;

static inline double font_physical(termole_length length,unsigned dpi)
{
    return length.pixels ? length.size : length.size*dpi/72.0;
}

static inline int font_round(double value)
{
    return (int)(value<0 ? value-0.5 : value+0.5);
}

static inline int font_clamp(int n,int min,int max)
{
    return n<min ? min : n>max ? max : n;
}

/* Only line height follows the font zoom ratio. The other lengths retain
   their specified point or device pixel size as the face changes. */
static inline bool font_measure(const termole_face_sizes *sizes,termole_zoom zoom,
                                unsigned dpi,double em,int *width,int *height,
                                int ascent,double line_offset,double line_width,glyph_placement *p)
{
    termole_font_layout layout={0};
    if (sizes) layout=sizes->layout;
    p->gamma_correct=sizes && sizes->gamma_correct;
    p->box_font=sizes && sizes->box_font;
    p->box_pattern=sizes && sizes->box_pattern;
    p->clip_glyphs=sizes && sizes->clip_glyphs;
    p->box_factor=sizes && sizes->box_factor_set ? sizes->box_factor : 0.04f;
    p->box_dpi=dpi;
    p->workers=sizes && sizes->workers_set ? sizes->workers : ~0u;
    p->scaling_filter=sizes ? sizes->scaling_filter : 0;
    p->render_timer=sizes ? sizes->render_timer : 0;
    p->damage_whole_window=sizes && sizes->damage_whole_window;
    int w=*width+font_round(font_physical(layout.spacing,dpi));
    if (w<1) w=1;
    int h=*height;
    if (layout.line_height.set) {
        double base=termole_face_em(sizes,0,(termole_zoom){0},dpi,0);
        double ratio=zoom.factor ? zoom.factor : 1;
        if (base>0) ratio=em/base;
        else if (em>zoom.pixels+zoom.points*dpi/72.0)
            ratio*=em/(em-zoom.pixels-zoom.points*dpi/72.0);
        double target=font_physical(layout.line_height,dpi)*ratio;
        if (!(target>=0 && target<32767.5)) return false;
        h=font_clamp(font_round(target),1,32767);
    }
    if (w>32767 || h<1 || h>32767 || w>16777216/h) return false;
    p->baseline=font_clamp(font_round(ascent+(h-*height)*0.5),0,h);
    p->dx=font_round(font_physical(layout.x,dpi));
    p->dy=font_round(font_physical(layout.y,dpi));
    p->font_line=font_clamp(font_round(line_width),1,h);
    p->underline_height=layout.underline.set ?
        font_clamp(font_round(font_physical(layout.underline,dpi)),1,h) : p->font_line;
    int line=layout.underline_offset.set ?
        p->baseline+font_round(font_physical(layout.underline_offset,dpi)) :
        p->baseline+font_round(line_offset);
    p->underline_origin=line;
    p->underline=font_clamp(line,0,h-p->underline_height);
    p->strike_height=font_clamp(font_round(font_physical(layout.strike,dpi)),1,h);
    p->strike=font_clamp(h/2,0,h-p->strike_height);
    *width=w;
    *height=h;
    return true;
}
