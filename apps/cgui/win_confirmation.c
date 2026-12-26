#include "gui/win_confirmation.h"
#include "confirmation.h"
#include "core/utf8_encode.h"
#include <windowsx.h>
#include <stdlib.h>
#include <string.h>

struct win_confirmation {
    HWND owner,canvas,window;
    termole_gdi_renderer *renderer;
    termole_vt *vt;
    tui_program *app;
    int cw,ch,cols,rows;
    uint64_t revision;
    bool disabled,cancelled,authorization;
    WCHAR high;
};

static const char *dialog_key(WPARAM key)
{
    switch (key) {
    case VK_ESCAPE: return "\033";
    case VK_RETURN: return "\r";
    case VK_TAB: return "\t";
    case VK_BACK: return "\b";
    case VK_LEFT: return "\033[D";
    case VK_RIGHT: return "\033[C";
    case VK_UP: return "\033[A";
    case VK_DOWN: return "\033[B";
    case VK_HOME: return "\033[H";
    case VK_END: return "\033[F";
    case VK_PRIOR: return "\033[5~";
    case VK_NEXT: return "\033[6~";
    case VK_DELETE: return "\033[3~";
    case VK_INSERT: return "\033[2~";
    default: return NULL;
    }
}

static LRESULT CALLBACK dialog_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    win_confirmation *d=(win_confirmation *)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if (msg==WM_NCCREATE) {
        d=((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)d);
        d->window=hwnd;
    }
    if (!d) return DefWindowProcW(hwnd,msg,wp,lp);
    switch (msg) {
    case WM_KILLFOCUS:
        if (d->authorization) d->cancelled=true;
        break;
    case WM_NCDESTROY:
        d->window=NULL;
        d->cancelled=true;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
        break;
    case WM_CLOSE:
        d->cancelled=true;
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: {
        int cols=LOWORD(lp)/d->cw,rows=HIWORD(lp)/d->ch;
        if (cols && rows && (cols!=d->cols || rows!=d->rows)) {
            if (termole_vt_resize(d->vt,cols,rows)!=TERMOLE_CORE_OK) d->cancelled=true;
            else {
                d->cols=cols;
                d->rows=rows;
                tui_resize(d->app,cols,rows);
                InvalidateRect(hwnd,NULL,FALSE);
            }
        }
        return 0;
    }
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc=msg==WM_PAINT ? BeginPaint(hwnd,&ps) : (HDC)wp;
        const termole_frame *frame;
        RECT rect;
        if (dc && GetClientRect(hwnd,&rect) && termole_vt_frame(d->vt,&frame)==TERMOLE_CORE_OK)
            termole_gdi_paint_client(d->renderer,dc,frame,1,rect.right,rect.bottom);
        else d->cancelled=true;
        if (msg==WM_PAINT) EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_KEYDOWN: {
        const char *key=dialog_key(wp);
        if (key && !(lp&(1L<<30))) tui_key(d->app,key,strlen(key));
        return 0;
    }
    case WM_CHAR: {
        if (wp<32 || wp==127 || (lp&(1L<<30))) return 0;
        uint32_t cp=(WCHAR)wp;
        if (IS_HIGH_SURROGATE(cp)) { d->high=(WCHAR)cp; return 0; }
        if (IS_LOW_SURROGATE(cp)) {
            if (!d->high) return 0;
            cp=0x10000+((d->high-0xd800)<<10)+(cp-0xdc00);
        }
        d->high=0;
        char bytes[4];
        size_t n=termole_utf8_encode(cp,bytes);
        tui_key(d->app,bytes,n);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_MOUSEMOVE: case WM_MOUSEWHEEL: {
        POINT point={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if (msg==WM_MOUSEWHEEL) ScreenToClient(hwnd,&point);
        if (msg==WM_LBUTTONDOWN) SetCapture(hwnd);
        const char *type=msg==WM_LBUTTONDOWN ? "down" : msg==WM_LBUTTONUP ? "up" :
            msg==WM_MOUSEMOVE ? "move" : GET_WHEEL_DELTA_WPARAM(wp)>0 ? "wheelUp" : "wheelDown";
        tui_mouse(d->app,type,point.x<0 ? -1 : point.x/d->cw,point.y<0 ? -1 : point.y/d->ch);
        if (msg==WM_LBUTTONUP && GetCapture()==hwnd) ReleaseCapture();
        return 0;
    }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

void win_confirmation_show(win_confirmation *d)
{
    if (!d || !d->window) return;
    d->disabled=true;
    EnableWindow(d->owner,FALSE);
    ShowWindow(d->window,SW_SHOW);
    SetFocus(d->window);
}

void win_confirmation_close(win_confirmation *d)
{
    if (!d) return;
    bool active=d->window && GetActiveWindow()==d->window;
    if (d->disabled && IsWindow(d->owner)) EnableWindow(d->owner,TRUE);
    if (d->window) DestroyWindow(d->window);
    if (active && IsWindow(d->canvas)) SetFocus(d->canvas);
    tui_close(d->app);
    termole_vt_free(d->vt);
    termole_gdi_destroy(d->renderer);
    free(d);
}

bool win_confirmation_poll(win_confirmation *d,bool *allow)
{
    *allow=false;
    if (d->cancelled || (d->authorization && GetFocus()!=(d->window?d->window:d->canvas))) return false;
    int code=1;
    if (!tui_poll(d->app,&code)) {
        *allow=code==0;
        return false;
    }
    if (d->revision!=tui_revision(d->app)) {
        d->revision=tui_revision(d->app);
        InvalidateRect(d->window,NULL,FALSE);
    }
    return true;
}

win_confirmation *win_confirmation_open(HWND canvas,const wchar_t *path,
    char target,const char *text,size_t size,const termole_cview_options *options,
    const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi)
{
    if (!path || !*path) return NULL;
    win_confirmation *d=calloc(1,sizeof *d);
    if (!d) return NULL;
    d->canvas=canvas;
    d->owner=GetAncestor(canvas,GA_ROOT);
    RECT rect;
    if (!IsWindowEnabled(d->owner) || !GetWindowRect(canvas,&rect)) goto fallback;
    double base=options->font_points ? options->font_points*96.0/72 :
                options->font_size ? options->font_size : 20;
    d->renderer=termole_gdi_create_sized(options->font_family,termole_font_pixels(zoom,base,dpi),
                                        options->theme,sizes,zoom,dpi);
    if (!d->renderer) goto fallback;
    termole_style style=options->style;
    style.pad_x=style.pad_y=0;
    termole_gdi_style(d->renderer,&style);
    termole_gdi_colors(d->renderer,options->foreground,options->background);
    d->cw=(int)termole_gdi_cell_width(d->renderer);
    d->ch=(int)termole_gdi_cell_height(d->renderer);
    if (!d->cw || !d->ch) goto fallback;
    d->cols=(rect.right-rect.left)/d->cw;
    if (d->cols>76) d->cols=76;
    d->rows=(rect.bottom-rect.top)/d->ch;
    if (d->rows>16) d->rows=16;
    if (d->cols<1 || d->rows<1 || termole_vt_create(d->cols,d->rows,&d->vt)!=TERMOLE_CORE_OK)
        goto fallback;
    d->authorization=target!=0;
    confirmation_request request={target=='c'?CONFIRM_CLIPBOARD:target=='p'?CONFIRM_PRIMARY:CONFIRM_PASTE,text,size};
    d->app=confirmation_open(path,d->vt,d->cols,d->rows,&request);
    if (!d->app) goto fallback;
    int code;
    if (!tui_poll(d->app,&code)) return d;
    WNDCLASSW wc={.lpfnWndProc=dialog_proc,.hInstance=GetModuleHandleW(NULL),
                  .hCursor=LoadCursorW(NULL,IDC_ARROW),.lpszClassName=L"TermoleConfirmation"};
    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) goto reject;
    int width=d->cw*d->cols,height=d->ch*d->rows;
    if (!CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"Termole",WS_POPUP,
            rect.left+(rect.right-rect.left-width)/2,rect.top+(rect.bottom-rect.top-height)/2,
            width,height,d->owner,NULL,wc.hInstance,d)) goto reject;
    return d;
reject:
    d->cancelled=true;
    return d;
fallback:
    win_confirmation_close(d);
    return NULL;
}
