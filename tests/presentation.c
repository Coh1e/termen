#define _WIN32_WINNT 0x0A00
#define COBJMACROS
#include "gui/gdi_render.h"
#include "gui/win_surface.h"
#include <wtsapi32.h>
#include <dwmapi.h>
#include <stdio.h>
#include <string.h>

static bool visible_desktop(void)
{
    LPWSTR data=NULL;
    DWORD bytes=0;
    if (WTSQuerySessionInformationW(NULL,WTS_CURRENT_SESSION,WTSSessionInfoEx,&data,&bytes)) {
        const WTSINFOEXW *info=(const WTSINFOEXW *)data;
        bool locked=info && bytes>=sizeof *info && info->Level==1 &&
                    info->Data.WTSInfoExLevel1.SessionFlags==WTS_SESSIONSTATE_LOCK;
        WTSFreeMemory(data);
        if (locked) return false;
    }
    HDESK desk=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if (!desk) return false;
    CloseDesktop(desk);
    return true;
}

typedef struct {
    HWND window;
    HDC target;
    termole_gdi_renderer *renderer;
    int width,height;
    bool desktop;
} scene;

static bool paint(scene *s,const termole_frame *frame)
{
    termole_gdi_present(s->renderer,s->window,s->target,frame,1,s->width,s->height);
    if (!s->desktop && termole_gdi_surface(s->renderer)->synced &&
        !termole_gdi_replay(s->renderer,s->target,s->width,s->height)) return false;
    GdiFlush();
    if (s->desktop) DwmFlush();
    return true;
}

static bool pixel(scene *s,int x,int y,COLORREF expected)
{
    COLORREF actual=CLR_INVALID;
    for (int i=0;i<(s->desktop ? 20 : 1);i++) {
        actual=GetPixel(s->target,x,y);
        if (actual==expected) return true;
        if (s->desktop) Sleep(15);
    }
    if (s->desktop) {
        POINT pt={x,y};
        if (ClientToScreen(s->window,&pt)) {
            HWND owner=WindowFromPoint(pt);
            wchar_t name[64]={0};
            if (GetClassNameW(owner,name,64) && !wcscmp(name,L"LockScreenBackstopFrame"))
                fprintf(stderr,"Windows lock screen covers the probe. Rerun on an unlocked desktop.\n");
        }
    }
    fprintf(stderr,"pixel (%d,%d) expected %06lx got %06lx\n",x,y,expected,actual);
    return false;
}

static bool overlays(scene *s)
{
    termole_vt *vt=NULL;
    bool ok=false;
    termole_style style={.pad_x=50,.pad_y=24,.cursor_color=0x11ff33,.has_cursor=1,
        .selection_bg=0x11ff33,.selection_fg=0xdc2820,.has_selection_bg=1,.has_selection_fg=1};
    termole_gdi_style(s->renderer,&style);
    int cw=(int)termole_gdi_cell_width(s->renderer),ch=(int)termole_gdi_cell_height(s->renderer);
    if (termole_vt_create(4,1,&vt)!=TERMOLE_CORE_OK) return false;
    termole_vt_set_colors(vt,(termole_color_defaults){&style,0xffffff,0x102040});
    const termole_frame *f=NULL;
    if (termole_gdi_surface(s->renderer)->failed) {
        const char tint[]="\033[?25l\033]11;[50]#804020\a";
        const char reset[]="\033]111\a";
        termole_gdi_effect(s->renderer,&(background_effect){.specified=true,.alpha=1});
        if (termole_vt_feed(vt,tint,sizeof tint-1)!=TERMOLE_CORE_OK ||
            termole_vt_frame(vt,&f)!=TERMOLE_CORE_OK || !paint(s,f) ||
            !pixel(s,50,24,RGB(64,32,16)) ||
            termole_vt_feed(vt,reset,sizeof reset-1)!=TERMOLE_CORE_OK ||
            termole_vt_frame(vt,&f)!=TERMOLE_CORE_OK || !paint(s,f) ||
            !pixel(s,50,24,RGB(16,32,64))) goto done;
        termole_gdi_effect(s->renderer,NULL);
    }
    const char *steps[]={"\033[?25lAB\033]17;#dc2820\a\033]19;#11ff33\a",
                         "\033]117\a\033]119\a"};
    for (int i=0;i<2;i++) {
        if (termole_vt_feed(vt,steps[i],strlen(steps[i]))!=TERMOLE_CORE_OK ||
            termole_vt_select(vt,0,0,0,1)!=TERMOLE_CORE_OK ||
            termole_vt_frame(vt,&f)!=TERMOLE_CORE_OK || !paint(s,f) ||
            !pixel(s,50,24,i ? RGB(17,255,51) : RGB(220,40,32))) goto done;
    }
    termole_vt_free(vt);
    vt=NULL;
    const char sixel[]="\033[?25l\033P7;1q#1;2;100;0;0!10~$#2;2;0;0;100!5~\033\\";
    if (termole_vt_create(4,1,&vt)!=TERMOLE_CORE_OK ||
        termole_vt_resize_grid(vt,4,1,cw,ch)!=TERMOLE_CORE_OK ||
        termole_vt_feed(vt,sixel,sizeof sixel-1)!=TERMOLE_CORE_OK ||
        termole_vt_frame(vt,&f)!=TERMOLE_CORE_OK || !paint(s,f) ||
        !pixel(s,52,26,RGB(0,0,255)) || !pixel(s,57,26,RGB(255,0,0))) goto done;
    termole_cell cell={.width=1,.background_is_default=1};
    termole_frame frame={.columns=1,.rows=1,.cells=&cell};
    for (int code=2;code<=8;code+=2) {
        frame.cursor_code=code;
        frame.cursor_visible=0;
        if (!paint(s,&frame) || !pixel(s,50,24,RGB(16,32,64))) goto done;
        frame.cursor_visible=1;
        if (!paint(s,&frame)) goto done;
        int y=0;
        if (code==4) {
            for (y=ch/2;y<ch;y++) if (GetPixel(s->target,50,24+y)==RGB(17,255,51)) break;
            if (y==ch) goto done;
        }
        if (!pixel(s,50,24+y,RGB(17,255,51))) goto done;
    }
    ok=true;
done:
    if (vt) termole_vt_free(vt);
    termole_gdi_style(s->renderer,&(termole_style){0});
    return ok;
}

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); goto done; } } while (0)
int main(int argc,char **argv)
{
    if (argc!=2) return 2;
    scene s={.width=160,.height=84,.desktop=strcmp(argv[1],"offscreen")!=0};
    if (s.desktop && !visible_desktop()) {
        fprintf(stderr,"input desktop unavailable or locked\n");
        return 77;
    }
    D3D_DRIVER_TYPE driver=!strcmp(argv[1],"hardware") ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
    int result=1;
    HBITMAP bitmap=NULL;
    HGDIOBJ previous=NULL;
    ID3D11Texture2D *held=NULL;
    termole_face_sizes sizes={.surface_depth=8};
    termole_cell cell={.width=1,.background_is_default=1};
    termole_frame frame={.columns=1,.rows=1,.cells=&cell};
    static uint32_t blank[160*84];
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    s.window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"Termen presentation",
        WS_POPUP,0,0,160,84,NULL,NULL,GetModuleHandleW(NULL),NULL);
    REQUIRE(s.window);
    if (s.desktop) {
        ShowWindow(s.window,SW_SHOWNOACTIVATE);
        UpdateWindow(s.window);
        s.target=GetDC(s.window);
    } else {
        s.target=CreateCompatibleDC(NULL);
        bitmap=CreateBitmap(240,126,1,32,NULL);
        REQUIRE(bitmap && (previous=SelectObject(s.target,bitmap)));
    }
    s.renderer=termole_gdi_create_sized(L"Consolas",16,0,&sizes,(termole_zoom){0},96);
    REQUIRE(s.renderer && s.target);
    termole_gdi_colors(s.renderer,0xffffff,0x102040);
    win_surface *surface=termole_gdi_surface(s.renderer);
    REQUIRE(win_surface_draw(surface,s.window,blank,160,84,8,1,driver));
    if (surface->driver!=driver) {
        fprintf(stderr,"hardware initialization fell back to WARP\n");
        result=77;
        goto done;
    }
    IDXGISwapChain *chain=surface->chain;
    REQUIRE(paint(&s,&frame) && pixel(&s,50,50,RGB(16,32,64)));
    int ch=(int)termole_gdi_cell_height(s.renderer);
    termole_cell stripes[]={cell,cell,cell};
    termole_frame rows={.columns=1,.rows=3,.cells=stripes};
    REQUIRE(ch>1 && 3*ch<=s.height && paint(&s,&rows));
    // An unsynchronized back buffer cannot preserve the unchanged rows.
    bool partial=s.desktop || surface->synced;
    stripes[1].background_is_default=0;
    stripes[1].background=0x44cc88;
    REQUIRE(paint(&s,&rows));
    REQUIRE(surface->partial);
    if (s.desktop) REQUIRE(surface->synced);
    REQUIRE(surface->band.top==(partial ? ch : 0));
    REQUIRE(surface->band.bottom==(partial ? 2*ch : s.height));
    REQUIRE(pixel(&s,1,ch+1,RGB(68,204,136)) && pixel(&s,1,ch-1,RGB(16,32,64)) &&
            pixel(&s,1,2*ch,RGB(16,32,64)));
    REQUIRE(overlays(&s));
    s.width=240;
    s.height=126;
    REQUIRE(SetWindowPos(s.window,NULL,0,0,s.width,s.height,SWP_NOZORDER|SWP_NOACTIVATE));
    UpdateWindow(s.window);
    frame.flash_argb=0xff405020;
    REQUIRE(paint(&s,&frame) && pixel(&s,50,50,RGB(64,80,32)));
    REQUIRE(surface->chain==chain && surface->width==240 && surface->height==126);
    REQUIRE(SUCCEEDED(IDXGISwapChain_GetBuffer(chain,0,&IID_ID3D11Texture2D,(void **)&held)));
    s.width=200;
    REQUIRE(SetWindowPos(s.window,NULL,0,0,s.width,s.height,SWP_NOZORDER|SWP_NOACTIVATE));
    UpdateWindow(s.window);
    frame.flash_argb=0;
    REQUIRE(paint(&s,&frame) && surface->failed && !surface->chain);
    REQUIRE(pixel(&s,50,50,RGB(16,32,64)) && pixel(&s,199,125,RGB(16,32,64)));
    REQUIRE(overlays(&s));
    frame.flash_argb=0xff405020;
    REQUIRE(paint(&s,&frame) && pixel(&s,50,50,RGB(64,80,32)));
    frame.flash_argb=0;
    termole_gdi_effect(s.renderer,&(background_effect){.specified=true,.alpha=0.5f});
    REQUIRE(paint(&s,&frame) && pixel(&s,50,50,RGB(8,16,32)));
    termole_gdi_effect(s.renderer,NULL);
    REQUIRE(paint(&s,&frame) && pixel(&s,50,50,RGB(16,32,64)) && surface->failed);
    result=0;
done:
    if (held) ID3D11Texture2D_Release(held);
    if (s.renderer) termole_gdi_destroy(s.renderer);
    if (previous) SelectObject(s.target,previous);
    if (bitmap) DeleteObject(bitmap);
    if (s.target && s.desktop) ReleaseDC(s.window,s.target);
    else if (s.target) DeleteDC(s.target);
    if (s.window) DestroyWindow(s.window);
    return result;
}
