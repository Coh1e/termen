#include "x11_confirmation.h"
#include "gui/surface.h"
#include "core/utf8_encode.h"
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <xkbcommon/xkbcommon.h>
#include <stdlib.h>
#include <string.h>

void x11_confirmation_close(Display *d,Window owner,x11_confirmation *p)
{
    if (p->window) {
        Window focus;
        int revert;
        XGetInputFocus(d,&focus,&revert);
        XWindowAttributes a;
        if (focus==p->window && XGetWindowAttributes(d,owner,&a) && a.map_state==IsViewable)
            XSetInputFocus(d,owner,RevertToParent,CurrentTime);
        XDestroyWindow(d,p->window);
    }
    if (p->image) XDestroyImage(p->image);
    tui_close(p->app);
    termole_vt_free(p->vt);
    *p=(x11_confirmation){0};
}

void x11_confirmation_start(Display *d,Window owner,x11_confirmation *p,const char *path,
                            const confirmation_request *request,const termole_font *font,Atom close)
{
    XWindowAttributes a;
    if (!path || !*path || p->app || !XGetWindowAttributes(d,owner,&a)) return;
    int cols=a.width/font->width,rows=a.height/font->height;
    if (cols>76) cols=76;
    if (rows>16) rows=16;
    if (cols<1 || rows<1 || termole_vt_create(cols,rows,&p->vt)!=TERMOLE_CORE_OK) return;
    termole_vt_set_colors(p->vt,(termole_color_defaults){&font->style,font->foreground,font->background});
    p->authorization=request->kind==CONFIRM_CLIPBOARD || request->kind==CONFIRM_PRIMARY;
    p->app=confirmation_open(path,p->vt,cols,rows,request);
    if (!p->app) {
        x11_confirmation_close(d,owner,p);
        return;
    }
    int code;
    if (!tui_poll(p->app,&code)) return;
    p->cw=font->width;
    p->ch=font->height;
    p->width=cols*p->cw;
    p->height=rows*p->ch;
    int x,y;
    Window child;
    if (!XTranslateCoordinates(d,owner,a.root,(a.width-p->width)/2,(a.height-p->height)/2,&x,&y,&child)) {
        p->cancelled=true;
        return;
    }
    p->window=XCreateSimpleWindow(d,a.root,x,y,p->width,p->height,0,0,0);
    Window win=p->window;
    XSetTransientForHint(d,win,owner);
    XStoreName(d,win,"Termole");
    XSetWMProtocols(d,win,&close,1);
    Atom modal=XInternAtom(d,"_NET_WM_STATE_MODAL",False);
    XChangeProperty(d,win,XInternAtom(d,"_NET_WM_STATE",False),XA_ATOM,32,PropModeReplace,
                    (unsigned char *)&modal,1);
    Atom type=XInternAtom(d,"_NET_WM_WINDOW_TYPE_DIALOG",False);
    XChangeProperty(d,win,XInternAtom(d,"_NET_WM_WINDOW_TYPE",False),XA_ATOM,32,PropModeReplace,
                    (unsigned char *)&type,1);
    unsigned long hints[5]={2,0,0,0,0};
    XChangeProperty(d,win,XInternAtom(d,"_MOTIF_WM_HINTS",False),XInternAtom(d,"_MOTIF_WM_HINTS",False),
                    32,PropModeReplace,(unsigned char *)hints,5);
    XSelectInput(d,win,ExposureMask|FocusChangeMask|StructureNotifyMask|KeyPressMask|KeyReleaseMask|
                        ButtonPressMask|ButtonReleaseMask|PointerMotionMask);
    XMapRaised(d,win);
    p->dirty=true;
}

static void key_event(tui_program *app,XKeyEvent *e)
{
    KeySym key;
    char buf[32];
    int n=XLookupString(e,buf,sizeof buf,&key,NULL);
    const char *seq=NULL;
    switch (key) {
    case XK_Escape: seq="\033"; break;
    case XK_Tab: case XK_ISO_Left_Tab: seq="\t"; break;
    case XK_Return: case XK_KP_Enter: seq="\r"; break;
    case XK_BackSpace: seq="\b"; break;
    case XK_Up: seq="\033[A"; break;
    case XK_Down: seq="\033[B"; break;
    case XK_Left: seq="\033[D"; break;
    case XK_Right: seq="\033[C"; break;
    case XK_Home: seq="\033[H"; break;
    case XK_End: seq="\033[F"; break;
    case XK_Insert: seq="\033[2~"; break;
    case XK_Delete: seq="\033[3~"; break;
    case XK_Page_Up: seq="\033[5~"; break;
    case XK_Page_Down: seq="\033[6~"; break;
    default: break;
    }
    if (seq) tui_key(app,seq,strlen(seq));
    else if (n==1 && (e->state&ControlMask)) tui_key(app,buf,1);
    else {
        uint32_t cp=xkb_keysym_to_utf32(key);
        if (cp) tui_key(app,buf,termole_utf8_encode(cp,buf));
    }
}

bool x11_confirmation_event(Display *d,x11_confirmation *p,XEvent *e,Atom close)
{
    if (!p->app) return false;
    if (!p->window || e->xany.window!=p->window)
        return e->type==KeyPress || e->type==KeyRelease || e->type==ButtonPress ||
               e->type==ButtonRelease || e->type==MotionNotify;
    switch (e->type) {
    case FocusOut:
        if (p->authorization && e->xfocus.mode==NotifyNormal) p->cancelled=true;
        break;
    case DestroyNotify: p->window=None; p->cancelled=true; break;
    case ClientMessage: if ((Atom)e->xclient.data.l[0]==close) p->cancelled=true; break;
    case MapNotify: {
        Window owner,focus;
        int revert;
        XGetInputFocus(d,&focus,&revert);
        if (XGetTransientForHint(d,p->window,&owner) && (focus==owner || focus==PointerRoot))
            XSetInputFocus(d,p->window,RevertToParent,CurrentTime);
        break;
    }
    case ConfigureNotify:
        p->width=e->xconfigure.width;
        p->height=e->xconfigure.height;
        p->dirty=true;
        break;
    case Expose: p->dirty=true; break;
    case KeyPress: key_event(p->app,&e->xkey); break;
    case MotionNotify: tui_mouse(p->app,"move",e->xmotion.x/p->cw,e->xmotion.y/p->ch); break;
    case ButtonPress: case ButtonRelease: {
        bool down=e->type==ButtonPress;
        unsigned b=e->xbutton.button;
        const char *action=b==Button1 ? (down ? "down" : "up") :
                           down && b==Button4 ? "wheelUp" : down && b==Button5 ? "wheelDown" : NULL;
        if (action) tui_mouse(p->app,action,e->xbutton.x<0 ? -1 : e->xbutton.x/p->cw,
                                         e->xbutton.y<0 ? -1 : e->xbutton.y/p->ch);
        break;
    }
    }
    return true;
}

bool x11_confirmation_poll(Display *d,x11_confirmation *p,const termole_font *font,bool *allow)
{
    *allow=false;
    if (p->cancelled) return false;
    int code=1;
    if (!tui_poll(p->app,&code)) {
        *allow=code==0;
        return false;
    }
    int w=p->width,h=p->height,screen=DefaultScreen(d);
    if (w<font->width || h<font->height || (size_t)w*h>64000000) return false;
    if (!p->image || p->image->width!=w || p->image->height!=h ||
        p->cw!=font->width || p->ch!=font->height) {
        p->cw=font->width;
        p->ch=font->height;
        if (termole_vt_resize(p->vt,w/p->cw,h/p->ch)!=TERMOLE_CORE_OK) return false;
        tui_resize(p->app,w/p->cw,h/p->ch);
        if (p->image) XDestroyImage(p->image);
        p->image=XCreateImage(d,DefaultVisual(d,screen),DefaultDepth(d,screen),ZPixmap,0,NULL,w,h,32,0);
        if (!p->image || p->image->bits_per_pixel!=32 || p->image->bytes_per_line!=4*w ||
            !(p->image->data=calloc(h,4*w))) return false;
        p->dirty=true;
    }
    if (!p->dirty && p->revision==tui_revision(p->app)) return true;
    const termole_frame *frame;
    termole_font paint=*font;
    paint.style.pad_x=paint.style.pad_y=0;
    paint.border=(grid_border){0};
    paint.argb=false;
    paint.search_anchor=NULL;
    uint32_t *pixels=(uint32_t *)p->image->data;
    if (termole_vt_frame(p->vt,&frame)!=TERMOLE_CORE_OK ||
        !termole_render(pixels,w,h,&paint,frame,true)) return false;
    if (DefaultDepth(d,screen)==30)
        for (size_t i=0;i<(size_t)w*h;i++) pixels[i]=xrgb_to_rgb30(pixels[i]);
    XPutImage(d,p->window,DefaultGC(d,screen),p->image,0,0,0,0,w,h);
    XFlush(d);
    p->dirty=false;
    p->revision=tui_revision(p->app);
    return true;
}
