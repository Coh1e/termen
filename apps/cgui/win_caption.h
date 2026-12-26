#pragma once
#include "config.h"
#include <windows.h>
#include <windowsx.h>
#include <wchar.h>

typedef struct {
    grid_layout layout;
    termole_face_list font, fallback;
    COLORREF paper,ink,border,buttons[3];
    int pressed;
    HFONT fonts[8];
    int count,height;
} window_caption;

typedef struct { int left,right,bottom,button; } caption_rect;

static COLORREF caption_rgb(uint32_t color)
{
    return RGB(color>>16,color>>8,color);
}

static void caption_release(window_caption *bar)
{
    while (bar->count) DeleteObject(bar->fonts[--bar->count]);
    bar->height=0;
}

static void caption_configure(window_caption *bar,const startup_config *cfg)
{
    caption_release(bar);
    bar->layout=cfg->layout;
    bar->font=cfg->caption_font;
    bar->fallback=cfg->face_sizes.lists[0];
    bar->paper=cfg->frame_colors[0]!=UINT32_MAX ? cfg->frame_colors[0] :
               cfg->has_foreground ? caption_rgb(cfg->foreground) : GetSysColor(COLOR_WINDOWTEXT);
    bar->ink=cfg->frame_colors[1]!=UINT32_MAX ? cfg->frame_colors[1] :
             cfg->has_background ? caption_rgb(cfg->background) : GetSysColor(COLOR_WINDOW);
    bar->border=cfg->frame_colors[2]!=UINT32_MAX ? cfg->frame_colors[2] : bar->paper;
    for (int i=0;i<3;i++) bar->buttons[i]=cfg->button_colors[i]!=UINT32_MAX ?
        cfg->button_colors[i] : bar->paper;
}

static caption_rect caption_bounds(const window_caption *bar,HWND window,bool fullscreen)
{
    grid_layout p;
    RECT area;
    if (!bar->layout.custom_caption || fullscreen || !GetClientRect(window,&area) ||
        !grid_scale(bar->layout,GetDpiForWindow(window),&p)) return (caption_rect){0};
    p=grid_active(p,false,IsZoomed(window));
    if (!p.caption) return (caption_rect){0};
    int b=p.border.width, button=(area.right-2*b)/3;
    if (button<0) button=0;
    if (button>p.button) button=p.button;
    return (caption_rect){b,area.right-b,b+p.caption,button};
}

static int caption_hit(caption_rect r,POINT pt)
{
    if (pt.x<r.left || pt.x>=r.right || pt.y<r.left || pt.y>=r.bottom) return HTNOWHERE;
    int dx=r.right-pt.x;
    return dx<=r.button ? HTCLOSE : dx<=2*r.button ? HTMAXBUTTON :
           dx<=3*r.button ? HTMINBUTTON : HTCAPTION;
}

static HFONT caption_font(HDC dc,window_caption *bar,int height,const WCHAR *title)
{
    if (bar->height!=height) caption_release(bar);
    bar->height=height;
    for (int list=0;list<3 && !bar->count;list++) {
        const termole_face_list *spec=list ? &bar->fallback : &bar->font;
        const char *name=list==2 ? "Consolas" : spec->names;
        for (int i=0;*name && i<8;i++) {
            const termole_face *face=&spec->faces[spec->individual ? i : 0];
            int n=(int)strcspn(name,",");
            WCHAR family[LF_FACESIZE]={0};
            int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,n,family,LF_FACESIZE-1);
            name+=n;
            if (*name) name++;
            if (!count) continue;
            HFONT font=CreateFontW(-((height+1)/2),0,0,0,face->weight ? face->weight : FW_NORMAL,
                !!face->slant,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
                face->no_antialias ? NONANTIALIASED_QUALITY : CLEARTYPE_QUALITY,DEFAULT_PITCH,family);
            if (!font) continue;
            HGDIOBJ old=SelectObject(dc,font);
            WCHAR actual[LF_FACESIZE]={0};
            GetTextFaceW(dc,LF_FACESIZE,actual);
            SelectObject(dc,old);
            if (!_wcsicmp(actual,family) || list==2) bar->fonts[bar->count++]=font;
            else DeleteObject(font);
        }
    }
    int length=(int)wcslen(title);
    WORD glyphs[2049];
    for (int i=0;i<bar->count && length>0 && length<=2048;i++) {
        HGDIOBJ old=SelectObject(dc,bar->fonts[i]);
        DWORD n=GetGlyphIndicesW(dc,title,length,glyphs,GGI_MARK_NONEXISTING_GLYPHS);
        SelectObject(dc,old);
        if (n!=(DWORD)length) continue;
        int j=0;
        while (j<length && glyphs[j]!=0xffff) ++j;
        if (j==length) return bar->fonts[i];
    }
    return bar->count ? bar->fonts[0] : NULL;
}

static void caption_fill(HDC dc,RECT r,COLORREF color)
{
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,GetStockObject(DC_BRUSH));
}

static void caption_draw(window_caption *bar,caption_rect r,HWND window,HDC dc)
{
    if (!r.bottom) return;
    int saved=SaveDC(dc);
    if (!saved) return;
    caption_fill(dc,(RECT){0,0,r.right+r.left,r.bottom},bar->border);
    int end=r.right-3*r.button, h=r.bottom-r.left;
    caption_fill(dc,(RECT){r.left,r.left,end,r.bottom},bar->paper);
    WCHAR title[2049];
    if (end>r.left+6 && GetWindowTextW(window,title,2049)) {
        HFONT font=caption_font(dc,bar,h,title);
        HGDIOBJ old=font ? SelectObject(dc,font) : NULL;
        SetTextColor(dc,bar->ink);
        SetBkMode(dc,TRANSPARENT);
        RECT text={r.left+5,r.left,end,r.bottom};
        DrawTextW(dc,title,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        if (font) SelectObject(dc,old);
    }
    int d=MulDiv(h<r.button ? h : r.button,18,100);
    SelectObject(dc,GetStockObject(NULL_BRUSH));
    SelectObject(dc,GetStockObject(DC_PEN));
    SetDCPenColor(dc,bar->ink);
    for (int i=0;i<3 && r.button;i++) {
        int x=end+i*r.button,c=x+r.button/2,y=r.left+h/2;
        caption_fill(dc,(RECT){x,r.left,x+r.button,r.bottom},bar->buttons[i]);
        if (!d) continue;
        if (!i) { MoveToEx(dc,c-d,y+d,NULL); LineTo(dc,c+d+1,y+d); }
        else if (i==1) {
            int s=IsZoomed(window) ? (d+2)/3 : 0;
            Rectangle(dc,c-d,y-d+s,c+d+1-s,y+d+1);
            if (s) Rectangle(dc,c-d+s,y-d,c+d+1,y+d+1-s);
        } else {
            MoveToEx(dc,c-d,y-d,NULL); LineTo(dc,c+d+1,y+d+1);
            MoveToEx(dc,c-d,y+d,NULL); LineTo(dc,c+d+1,y-d-1);
        }
    }
    RestoreDC(dc,saved);
}
