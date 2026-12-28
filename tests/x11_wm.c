#define _POSIX_C_SOURCE 200809L
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* Isolated Xvfb with one WM and one terminal client. */
static unsigned long property(Display *d, Window win, const char *key, Atom type, unsigned long wanted)
{
    Atom actual;
    int format;
    unsigned long n, rest, value=0;
    unsigned char *bytes=NULL;
    if (XGetWindowProperty(d,win,XInternAtom(d,key,False),0,64,False,type,
                           &actual,&format,&n,&rest,&bytes)==Success && actual==type && format==32) {
        unsigned long *items=(unsigned long *)bytes;
        for (unsigned long i=0;i<n;i++)
            if (!wanted || items[i]==wanted) { value=items[i]; break; }
    }
    if (bytes) XFree(bytes);
    return value;
}

static int check_origin(Display *d,Window win,int x,int y,int mode,int cols,int rows,int cw,int ch)
{
    unsigned long rgb=mode ? 0x01dd21 : 0x3124ef;
    printf("\033[2J\033[?25l\033[H\033[48;2;%lu;%lu;%lum \033[%d;%dH \033[0m",
           rgb>>16,(rgb>>8)&255,rgb&255,rows,cols);
    fflush(stdout);
    for (int i=0;i<80;i++) {
        nanosleep(&(struct timespec){0,20000000},NULL);
        XImage *image=XGetImage(d,win,x-1,y-1,2,2,AllPlanes,ZPixmap);
        if (!image) return 0;
        int ok=XGetPixel(image,1,1)==rgb && XGetPixel(image,0,1)==0x282c34 && XGetPixel(image,1,0)==0x282c34;
        XDestroyImage(image);
        if (!ok) continue;
        image=XGetImage(d,win,x+cols*cw-1,y+rows*ch-1,2,2,AllPlanes,ZPixmap);
        if (!image) return 0;
        ok=XGetPixel(image,0,0)==rgb && XGetPixel(image,1,0)==0x282c34 && XGetPixel(image,0,1)==0x282c34;
        XDestroyImage(image);
        if (ok) return 1;
    }
    return 0;
}

static int wait_grid(Display *d,Window win,int mode,const XSizeHints *hints,const char *scenario)
{
    Atom full=XInternAtom(d,"_NET_WM_STATE_FULLSCREEN",False);
    Atom horz=XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_HORZ",False);
    Atom vert=XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_VERT",False);
    XWindowAttributes a={0};
    struct winsize size={0};
    for (int i=0;i<250;i++) {
        nanosleep(&(struct timespec){0,20000000},NULL);
        if (!XGetWindowAttributes(d,win,&a) || a.map_state!=IsViewable ||
            ioctl(STDIN_FILENO,TIOCGWINSZ,&size)) continue;
        if (!!property(d,win,"_NET_WM_STATE",XA_ATOM,full)!=(mode==1) ||
            !!property(d,win,"_NET_WM_STATE",XA_ATOM,horz)!=(mode==2) ||
            !!property(d,win,"_NET_WM_STATE",XA_ATOM,vert)!=(mode==2)) continue;
        int hidden=!strcmp(scenario,"undecorated") || (mode==2 && !strcmp(scenario,"hidden"));
        Atom motif=XInternAtom(d,"_MOTIF_WM_HINTS",False);
        if ((property(d,win,"_MOTIF_WM_HINTS",motif,0)==2)!=hidden) continue;
        int cols=(a.width-hints->base_width)/hints->width_inc;
        int rows=(a.height-hints->base_height)/hints->height_inc;
        if (size.ws_col!=cols || size.ws_row!=rows) continue;
        if (mode==1 && (a.width!=WidthOfScreen(a.screen) || a.height!=HeightOfScreen(a.screen))) continue;
        if (mode==2 && (cols<=93 || rows<=27)) continue;
        if (!mode && (cols!=93 || rows!=27)) continue;
        int x=1, y=3;
        if (mode==1) {
            x+=(a.width-7-cols*hints->width_inc)/2;
            y+=(a.height-11-rows*hints->height_inc)/2;
        }
        fprintf(stderr,"mode=%d client=%dx%d pty=%dx%d origin=%d,%d\n",mode,a.width,a.height,cols,rows,x,y);
        return check_origin(d,win,x,y,mode,cols,rows,hints->width_inc,hints->height_inc);
    }
    fprintf(stderr,"timeout mode=%d client=%dx%d pty=%dx%d\n",mode,a.width,a.height,size.ws_col,size.ws_row);
    return 0;
}

int main(int argc,char **argv)
{
    if (argc!=2) return 2;
    if (getenv("TERMOLE_WM_LOG") && !freopen(getenv("TERMOLE_WM_LOG"),"a",stderr)) return 8;
    fprintf(stderr,"checking %s\n",argv[1]);
    Display *d=XOpenDisplay(NULL);
    if (!d) return 3;
    Window root=DefaultRootWindow(d), win=None;
    int ready=!strcmp(argv[1],"ready");
    for (int i=0;i<200 && !win;i++) {
        win=property(d,root,ready ? "_NET_SUPPORTING_WM_CHECK" : "_NET_CLIENT_LIST",XA_WINDOW,0);
        if (!win) nanosleep(&(struct timespec){0,10000000},NULL);
    }
    fprintf(stderr,"window=%lu\n",win);
    if (!win) return 4;
    if (ready) return 0;
    XSizeHints hints;
    long supplied;
    if (!XGetWMNormalHints(d,win,&hints,&supplied) ||
        !(hints.flags&PResizeInc) || !(hints.flags&PBaseSize) ||
        hints.width_inc<=0 || hints.height_inc<=0 || hints.base_width!=7 || hints.base_height!=11) return 5;
    int full=!strcmp(argv[1],"fullscreen");
    int keyboard=!strcmp(argv[1],"keyboard");
    if (!wait_grid(d,win,full ? 1 : 2,&hints,argv[1])) return 6;
    for (int step=0;step<3;step++) {
        XEvent event={0};
        if (full || keyboard) {
            event.xkey=(XKeyEvent){.type=KeyPress,.window=win,.display=d,.root=root,
                .keycode=XKeysymToKeycode(d,full ? XK_F9 : XK_F7),.same_screen=True};
            XSendEvent(d,win,False,KeyPressMask,&event);
            event.type=KeyRelease;
            XSendEvent(d,win,False,KeyReleaseMask,&event);
        } else {
            event.xclient=(XClientMessageEvent){.type=ClientMessage,.display=d,.window=win,
                .message_type=XInternAtom(d,"_NET_WM_STATE",False),.format=32,
                .data.l={step==1,(long)XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_HORZ",False),
                           (long)XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_VERT",False),1,0}};
            XSendEvent(d,root,False,SubstructureRedirectMask|SubstructureNotifyMask,&event);
        }
        XFlush(d);
        if (!wait_grid(d,win,step==1 ? (full ? 1 : 2) : 0,&hints,argv[1])) return 7;
        if (keyboard && !step) {
            event.type=KeyPress;
            event.xkey.keycode=XKeysymToKeycode(d,XK_F8);
            XSendEvent(d,win,False,KeyPressMask,&event);
            event.type=KeyRelease;
            XSendEvent(d,win,False,KeyReleaseMask,&event);
            Atom state=XInternAtom(d,"WM_STATE",False);
            for (int i=0;i<100;i++) {
                if (property(d,win,"WM_STATE",state,0)==IconicState) break;
                if (i==99) return 9;
                nanosleep(&(struct timespec){0,10000000},NULL);
            }
            XMapRaised(d,win);
            XFlush(d);
            if (!wait_grid(d,win,0,&hints,argv[1])) return 10;
        }
    }
    return 0;
}
