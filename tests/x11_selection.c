#define _POSIX_C_SOURCE 200809L
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "selection_gestures.h"

static void delay(void)
{
    nanosleep(&(struct timespec){0,10000000},NULL);
}

static void button_event(Display *d,Window win,int x,int type,unsigned state,unsigned button)
{
    XEvent e={0};
    if (type==MotionNotify) {
        e.xmotion.type=type;
        e.xmotion.window=win;
        e.xmotion.x=x;
        e.xmotion.y=1;
        e.xmotion.state=state|Button1Mask;
    } else {
        e.xbutton.type=type;
        e.xbutton.window=win;
        e.xbutton.x=x;
        e.xbutton.y=1;
        e.xbutton.button=button;
        e.xbutton.state=state;
    }
    XSendEvent(d,win,False,type==MotionNotify ? PointerMotionMask :
               type==ButtonPress ? ButtonPressMask : ButtonReleaseMask,&e);
    XFlush(d);
}

static void pointer(Display *d,Window win,int x,int type,unsigned state)
{
    button_event(d,win,x,type,state,Button1);
}

static int tracking_probe(Display *d,Window win)
{
    for (int i=0;i<2;++i) {
        pointer(d,win,1,ButtonPress,0);
        button_event(d,win,1,ButtonPress,Button1Mask,Button3);
        pointer(d,win,1,MotionNotify,Button3Mask);
        button_event(d,win,1,ButtonRelease,0,i ? Button3 : Button1);
        pointer(d,win,1,MotionNotify,i ? 0 : Button3Mask);
        button_event(d,win,1,ButtonRelease,0,i ? Button1 : Button3);
    }
    const char *expected="\033[<0;1;1M\033[<2;1;1M\033[<32;1;1M\033[<0;1;1m\033[<34;1;1M\033[<2;1;1m"
                         "\033[<0;1;1M\033[<2;1;1M\033[<32;1;1M\033[<2;1;1m\033[<32;1;1M\033[<0;1;1m";
    for (;*expected;++expected) {
        char byte;
        if (read(0,&byte,1)!=1 || byte!=*expected) return 0;
    }
    return 1;
}

static void chord(Display *d,Window win,KeySym key,unsigned mods)
{
    XEvent e={0};
    e.xkey.type=KeyPress;
    e.xkey.window=win;
    e.xkey.state=mods;
    e.xkey.keycode=XKeysymToKeycode(d,key);
    XSendEvent(d,win,False,KeyPressMask,&e);
    e.xkey.type=KeyRelease;
    XSendEvent(d,win,False,KeyReleaseMask,&e);
    XFlush(d);
}

static void shortcut(Display *d,Window win,KeySym key)
{
    chord(d,win,key,key==XK_KP_Enter || key==XK_F7 ? 0 : key==XK_k ? Mod1Mask :
        key==XK_Insert || key==XK_slash || key==XK_Page_Up || key==XK_Page_Down ? ShiftMask : ControlMask|ShiftMask);
}

static int wait_pixel(Display *d,Window win,int x,int y,unsigned long color)
{
    for (int i=0;i<100;++i) {
        delay();
        XImage *image=XGetImage(d,win,x,y,1,1,AllPlanes,ZPixmap);
        if (!image) return 0;
        int ok=XGetPixel(image,0,0)==color;
        XDestroyImage(image);
        if (ok) return 1;
    }
    return 0;
}

static int selected(Display *d,Window win,int x,unsigned long color)
{
    return wait_pixel(d,win,x,1,color);
}

static int clipboard_text(Display *d,Window win,Atom selection,const char *expected)
{
    for (int i=0;i<100 && XGetSelectionOwner(d,selection)!=win;++i) delay();
    if (XGetSelectionOwner(d,selection)!=win) return 0;
    Window target=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,1,1,0,0,0);
    Atom utf8=XInternAtom(d,"UTF8_STRING",False);
    XConvertSelection(d,selection,utf8,utf8,target,CurrentTime);
    XFlush(d);
    XEvent event;
    int ok=0;
    for (int i=0;i<100;++i) {
        delay();
        if (!XCheckTypedWindowEvent(d,target,SelectionNotify,&event)) continue;
        Atom actual;
        unsigned long count,after;
        unsigned char *data=NULL;
        int format;
        ok=event.xselection.property==utf8 &&
           XGetWindowProperty(d,target,utf8,0,1024,True,utf8,&actual,&format,&count,&after,&data)==Success &&
           actual==utf8 && format==8 && !after && count==strlen(expected) && !memcmp(expected,data,count);
        XFree(data);
        break;
    }
    XDestroyWindow(d,target);
    return ok;
}

static int gesture_probe(Display *d,Window win,int cw,int ch)
{
    for (size_t i=0;i<sizeof gestures/sizeof gestures[0];++i) {
        const struct selection_gesture *g=&gestures[i];
        for (int j=0;j<g->count;++j) {
            XEvent e={0};
            e.xbutton.window=win;
            e.xbutton.button=g->right ? Button3 : Button1;
            e.xbutton.state=g->ctrl ? ControlMask : 0;
            e.xbutton.type=ButtonPress;
            e.xbutton.time=1000*(i+1)+j;
            e.xbutton.x=g->x*cw+1;
            e.xbutton.y=g->y*ch+1;
            XSendEvent(d,win,False,ButtonPressMask,&e);
            if (j==g->count-1) {
                e.xbutton.x=g->end_x*cw+1;
                e.xbutton.y=g->end_y*ch+1;
            }
            e.xbutton.type=ButtonRelease;
            e.xbutton.time=CurrentTime;
            XSendEvent(d,win,False,ButtonReleaseMask,&e);
        }
        XFlush(d);
        if (!clipboard_text(d,win,XA_PRIMARY,g->expected)) return 40+(int)i;
    }
    return 0;
}

static int large_selection(Display *d,Window win,int abort_early)
{
    Atom utf8=XInternAtom(d,"UTF8_STRING",False);
    Atom incr=XInternAtom(d,"INCR",False);
    Window target=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,1,1,0,0,0);
    XSelectInput(d,target,PropertyChangeMask);
    XConvertSelection(d,XA_PRIMARY,utf8,utf8,target,CurrentTime);
    XFlush(d);
    int started=0,ok=0;
    size_t received=0;
    for (int i=0;i<150;++i) {
        XEvent e;
        if (!XCheckWindowEvent(d,target,PropertyChangeMask,&e)) { delay(); continue; }
        if (e.xproperty.state!=PropertyNewValue || e.xproperty.atom!=utf8) continue;
        Atom type;
        int format;
        unsigned long count,after;
        unsigned char *data=NULL;
        if (XGetWindowProperty(d,target,utf8,0,2048,True,AnyPropertyType,&type,&format,
                               &count,&after,&data)!=Success || after) return 0;
        if (!started) {
            if (type!=incr || format!=32 || count!=1 || *(unsigned long *)data!=93*24*3) return 0;
            started=1;
            if (abort_early) { XFree(data); ok=1; break; }
        } else {
            if (type!=utf8 || format!=8) return 0;
            for (unsigned long k=0;k<count;++k)
                if (data[k]!=(unsigned char)"€"[received++%3]) return 0;
            if (!count) { XFree(data); ok=received==93*24*3; break; }
        }
        XFree(data);
        XFlush(d);
    }
    XDestroyWindow(d,target);
    XSync(d,False);
    return ok && XGetSelectionOwner(d,XA_PRIMARY)==win;
}

static int target_probe(Display *d,Window win,int cw,const char *target)
{
    Atom clipboard=XInternAtom(d,"CLIPBOARD",False);
    int primary=!strcmp(target,"primary") || !strcmp(target,"both");
    int copy=!strcmp(target,"clipboard") || !strcmp(target,"both");
    printf("\033[?25l\033[H\033[48;2;17;34;51mhello\033[0m");
    fflush(stdout);
    if (!selected(d,win,1,0x112233)) return 60;
    for (int reverse=0;reverse<2;++reverse) {
        Window sentinel=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,1,1,0,0,0);
        XSetSelectionOwner(d,XA_PRIMARY,sentinel,CurrentTime);
        XSetSelectionOwner(d,clipboard,sentinel,CurrentTime);
        XSync(d,False);
        pointer(d,win,10*cw,ButtonPress,0);
        pointer(d,win,10*cw,ButtonRelease,0);
        if (!selected(d,win,1,0x112233)) return 61;
        int from=reverse ? 4*cw+1 : 1,to=reverse ? 1 : 4*cw+1;
        pointer(d,win,from,ButtonPress,0);
        pointer(d,win,to,MotionNotify,0);
        if (!selected(d,win,1,0x265b98) || XGetSelectionOwner(d,XA_PRIMARY)!=sentinel ||
            XGetSelectionOwner(d,clipboard)!=sentinel) return 62;
        pointer(d,win,to,ButtonRelease,0);
        if (primary && !clipboard_text(d,win,XA_PRIMARY,"hello")) return 63;
        if (copy && !clipboard_text(d,win,clipboard,"hello")) return 64;
        pointer(d,win,10*cw,ButtonPress,0);
        pointer(d,win,10*cw,ButtonRelease,0);
        if (!selected(d,win,1,0x112233) ||
            XGetSelectionOwner(d,XA_PRIMARY)!=(primary ? win : sentinel) ||
            XGetSelectionOwner(d,clipboard)!=(copy ? win : sentinel)) return 65;
        shortcut(d,win,XK_Insert);
        const char *expected=primary || copy ? "hello" : "\033[2;2~";
        for (;*expected;++expected) {
            char ch;
            if (read(0,&ch,1)!=1 || ch!=*expected) return 66;
        }
        if (copy && !primary) {
            shortcut(d,win,reverse ? XK_slash : XK_KP_Enter);
            for (const char *p="hello";*p;++p) {
                char ch;
                if (read(0,&ch,1)!=1 || ch!=*p) return 67;
            }
        }
        if (primary && !copy) {
            const char bound[]="中文\0\033[A\xff";
            shortcut(d,win,reverse ? XK_k : XK_F7);
            for (size_t j=0;j<sizeof bound-1;++j) {
                char ch;
                if (read(0,&ch,1)!=1 || ch!=bound[j]) return 68+reverse;
            }
        }
        XDestroyWindow(d,sentinel);
    }
    return 0;
}

static int osc_prompt(Display *d,Window win,int shown)
{
    XWindowAttributes a;
    if (!XGetWindowAttributes(d,win,&a)) return 0;
    for (int i=0;i<120;++i) {
        delay();
        /* Sample the configured indicator background between the question and buttons. */
        XImage *image=XGetImage(d,win,55*(a.width/93)+1,26*(a.height/27)+1,1,1,AllPlanes,ZPixmap);
        if (!image) return 0;
        unsigned long pixel=XGetPixel(image,0,0);
        XDestroyImage(image);
        if (pixel==(shown ? 0x0a821e : 0x123456)) return 1;
    }
    return 0;
}

static int scripted_osc;
static int osc_request(Display *d,Window win,const char *seq,int accept)
{
    fputs(seq,stdout);
    fflush(stdout);
    if (scripted_osc) {
        Window popup=None,parent=None;
        int revert;
        for (int j=0;j<100;j++) {
            delay();
            XGetInputFocus(d,&popup,&revert);
            if (popup && popup!=PointerRoot && popup!=win &&
                XGetTransientForHint(d,popup,&parent) && parent==win) break;
        }
        if (parent!=win) return 0;
        if (accept<0) {
            XEvent event;
            Window owner=XGetSelectionOwner(d,XInternAtom(d,"CLIPBOARD",False));
            XSelectInput(d,popup,StructureNotifyMask);
            XSetInputFocus(d,None,RevertToNone,CurrentTime);
            XSync(d,False);
            for (int j=0;j<100;j++) {
                delay();
                if (!XCheckTypedWindowEvent(d,popup,DestroyNotify,&event)) continue;
                if (XCheckTypedWindowEvent(d,owner,SelectionRequest,&event)) return 0;
                XSetInputFocus(d,win,RevertToParent,CurrentTime);
                XSync(d,False);
                return 1;
            }
            return 0;
        }
        if (accept) shortcut(d,popup,XK_Tab);
        shortcut(d,popup,XK_Return);
        for (int j=0;j<100;j++) {
            delay();
            XGetInputFocus(d,&popup,&revert);
            if (popup==win) return 1;
        }
        return 0;
    }
    if (!osc_prompt(d,win,1)) return 0;
    if (accept) shortcut(d,win,XK_Tab);
    shortcut(d,win,XK_Return);
    return osc_prompt(d,win,0);
}

static int osc_expect(const char *expected)
{
    char buf[256];
    size_t left=strlen(expected);
    while (left) {
        ssize_t n=read(0,buf,left<sizeof buf ? left : sizeof buf);
        if (n<=0 || memcmp(expected,buf,(size_t)n)) return 0;
        expected+=n;
        left-=(size_t)n;
    }
    return 1;
}

static int osc_reject(Display *d,Window win,Window owner,Atom clip,int change_owner)
{
    XSetSelectionOwner(d,clip,owner,CurrentTime);
    XSync(d,False);
    if (!osc_request(d,win,"\033]52;c;?\a",1)) return 0;
    XEvent e;
    int received=0;
    for (int i=0;i<100 && !received;++i) {
        delay();
        received=XCheckTypedWindowEvent(d,owner,SelectionRequest,&e);
    }
    if (!received) return 0;
    XSelectionRequestEvent r=e.xselectionrequest;
    XSelectInput(d,r.requestor,StructureNotifyMask);
    if (change_owner) XSetSelectionOwner(d,clip,None,CurrentTime);
    static unsigned char data[65537];
    memset(data,'x',sizeof data);
    XChangeProperty(d,r.requestor,r.property,r.target,8,PropModeReplace,data,change_owner ? 1 : 65537);
    XEvent response={0};
    response.xselection=(XSelectionEvent){.type=SelectionNotify,.requestor=r.requestor,.selection=clip,
        .display=d,.property=r.property,.target=r.target,.time=r.time};
    XSendEvent(d,r.requestor,False,0,&response);
    XFlush(d);
    for (int i=0;i<100;++i) {
        XEvent gone;
        if (XCheckTypedWindowEvent(d,r.requestor,DestroyNotify,&gone))
            return poll(&(struct pollfd){.fd=0,.events=POLLIN},1,100)==0;
        delay();
    }
    return 0;
}

static int osc_probe(Display *d,Window win)
{
    Atom clip=XInternAtom(d,"CLIPBOARD",False);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    fputs("\033[?25l\033[H\033[48;2;17;34;51mA\033[0m",stdout);
    fflush(stdout);
    if (!selected(d,win,1,0x112233)) return 80;
    fputs("\033]52;cp;5Lit5paH\a",stdout);
    fflush(stdout);
    if (!clipboard_text(d,win,XA_PRIMARY,"中文") || !clipboard_text(d,win,clip,"中文")) return 81;
    if (!osc_request(d,win,"\033]52;c;YQ==\a\033]52;pc;?\033\\",1) ||
        !osc_expect("\033]52;p;5Lit5paH\033\\")) return 82;
    if (!osc_request(d,win,"\033]52;cp;?\a",0) ||
        !osc_request(d,win,"\033]52;cp;?\a",1) || !osc_expect("\033]52;c;YQ==\a")) return 83;
    // Read our own selection through X11 INCR, including the empty final chunk.
    char *large=malloc(87380+13);
    if (!large) return 84;
    memcpy(large,"\033]52;s;",7);
    for (int i=0;i<87380;i+=4) memcpy(large+7+i,"YWFh",4);
    strcpy(large+7+87380,"YQ==\a");
    fputs(large,stdout);
    fflush(stdout);
    if (!osc_request(d,win,"\033]52;s;?\a",1) || !osc_expect(large)) return 85;
    free(large);
    Window owner=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,1,1,0,0,0);
    if (!osc_reject(d,win,owner,clip,0)) return 89;
    if (!osc_reject(d,win,owner,clip,1)) return 90;
    XSetSelectionOwner(d,clip,owner,CurrentTime);
    XSync(d,False);
    if (scripted_osc && !osc_request(d,win,"\033]52;c;?\a",-1)) return 91;
    if (!osc_request(d,win,"\033]52;c;?\a",1)) return 86;
    XEvent e;
    int received=0;
    for (int i=0;i<100 && !received;++i) {
        delay();
        received=XCheckTypedWindowEvent(d,owner,SelectionRequest,&e);
    }
    if (!received) return 87;
    XSelectInput(d,e.xselectionrequest.requestor,StructureNotifyMask);
    XSetInputFocus(d,None,RevertToNone,CurrentTime);
    XFlush(d);
    for (int i=0;i<100;++i) {
        XEvent gone;
        if (XCheckTypedWindowEvent(d,e.xselectionrequest.requestor,DestroyNotify,&gone)) {
            XDestroyWindow(d,owner);
            XSetInputFocus(d,win,RevertToParent,CurrentTime);
            XSync(d,False);
            return 0;
        }
        delay();
    }
    return 88;
}

static int dialog_probe(Display *d,Window win,int cw,int ch,const char *mode)
{
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    fputs("\033[?25l\033[?2004h\033[H\033[48;2;17;34;51ma\r\nb\033[0m",stdout);
    fflush(stdout);
    if (!selected(d,win,1,0x112233)) return 101;
    pointer(d,win,1,ButtonPress,0);
    XEvent end={0};
    end.xbutton=(XButtonEvent){.type=ButtonRelease,.window=win,.button=Button1,.x=1,.y=ch+1};
    XSendEvent(d,win,False,ButtonReleaseMask,&end);
    XFlush(d);
    if (!clipboard_text(d,win,XA_PRIMARY,"a\nb")) return 102;
    int fallback=!strcmp(mode,"dialog_missing"),error=!strcmp(mode,"dialog_error");
    for (int i=0;i<(fallback || error ? 1 : 5);i++) {
        button_event(d,win,1,ButtonPress,0,Button2);
        button_event(d,win,1,ButtonRelease,0,Button2);
        if (fallback) {
            int shown=0;
            for (int j=0;j<100 && !shown;j++) {
                delay();
                XImage *image=XGetImage(d,win,36*cw+1,9*ch+1,1,1,AllPlanes,ZPixmap);
                if (!image) return 103;
                shown=XGetPixel(image,0,0)==0x0a821e;
                XDestroyImage(image);
            }
            if (!shown) return 103;
            shortcut(d,win,XK_Tab);
            shortcut(d,win,XK_Return);
        } else {
            Window popup=None,parent=None;
            int revert;
            for (int j=0;j<100;j++) {
                delay();
                XGetInputFocus(d,&popup,&revert);
                if (popup!=None && popup!=PointerRoot && popup!=win) break;
            }
            if (popup==None || popup==PointerRoot || popup==win ||
                !XGetTransientForHint(d,popup,&parent) || parent!=win) return 104;
            if (!strcmp(mode,"dialog_close")) {
                /* Keep the PTY child alive until the owner closes. */
                for (;;) pause();
            }
            shortcut(d,win,XK_Tab);
            shortcut(d,win,XK_Return);
            if (i==2) {
                XEvent close={0};
                close.xclient=(XClientMessageEvent){.type=ClientMessage,.window=popup,.format=32,
                    .message_type=XInternAtom(d,"WM_PROTOCOLS",False)};
                close.xclient.data.l[0]=XInternAtom(d,"WM_DELETE_WINDOW",False);
                XSendEvent(d,popup,False,NoEventMask,&close);
                XFlush(d);
            } else if (i==4) {
                /* Resize before choosing Yes. The example places its buttons on the last row. */
                XResizeWindow(d,popup,40*cw,10*ch);
                XSync(d,False);
                XEvent click={0};
                click.xbutton=(XButtonEvent){.type=ButtonPress,.window=popup,.button=Button1,
                    .x=22*cw+1,.y=9*ch+1};
                XSendEvent(d,popup,False,ButtonPressMask,&click);
                click.xbutton.type=ButtonRelease;
                XSendEvent(d,popup,False,ButtonReleaseMask,&click);
                XFlush(d);
            } else {
                if (i==3) shortcut(d,popup,XK_Tab);
                shortcut(d,popup,i==1 ? XK_Escape : XK_Return);
            }
            Window focus=None;
            for (int j=0;j<100 && focus!=win;j++) {
                delay();
                XGetInputFocus(d,&focus,&revert);
            }
            if (focus!=win) return 105;
        }
        if (error) {
            /* A failed script must not leave a second, native question behind. */
            XEvent key={0};
            key.xkey=(XKeyEvent){.type=KeyPress,.window=win,.keycode=XKeysymToKeycode(d,XK_a)};
            XSendEvent(d,win,False,KeyPressMask,&key);
            key.xkey.type=KeyRelease;
            XSendEvent(d,win,False,KeyReleaseMask,&key);
            XFlush(d);
            if (!osc_expect("a")) return 108;
        }
        if ((i>=3 || fallback) && !osc_expect("\033[200~a\nb\033[201~")) return 106;
        fputs("\033[5n",stdout);
        fflush(stdout);
        if (!osc_expect("\033[0n")) return 107;
    }
    return 0;
}

static void compose_pair(Display *d, Window win)
{
    chord(d,win,XK_q,0);
    chord(d,win,XK_x,0);
}

static int answer_search_paste(Display *d,Window owner,Atom selection,const char *text)
{
    XEvent event;
    for (int i=0;i<100;i++) {
        if (!XCheckTypedWindowEvent(d,owner,SelectionRequest,&event)) {
            delay();
            continue;
        }
        XSelectionRequestEvent r=event.xselectionrequest;
        if (r.selection!=selection || r.target!=XInternAtom(d,"UTF8_STRING",False) || !r.property)
            return 0;
        XChangeProperty(d,r.requestor,r.property,r.target,8,PropModeReplace,
                        (const unsigned char *)text,(int)strlen(text));
        XEvent reply={0};
        reply.xselection=(XSelectionEvent){.type=SelectionNotify,.display=d,.requestor=r.requestor,
            .selection=selection,.property=r.property,.target=r.target,.time=r.time};
        /* Subsequent chords use this same connection and follow SelectionNotify. */
        return XSendEvent(d,r.requestor,False,0,&reply)!=0;
    }
    return 0;
}

static int search_title(Display *d,Window win)
{
    const char expected[]="Termole configuration test";
    char *name=NULL;
    int ok=XFetchName(d,win,&name) && name && !strcmp(name,expected);
    if (name) XFree(name);
    Atom actual;
    int format;
    unsigned long count,remaining;
    unsigned char *value=NULL;
    Atom utf8=XInternAtom(d,"UTF8_STRING",False);
    ok=ok && XGetWindowProperty(d,win,XInternAtom(d,"_NET_WM_NAME",False),0,256,False,
        utf8,&actual,&format,&count,&remaining,&value)==Success && actual==utf8 &&
        format==8 && !remaining && count==sizeof expected-1 && !memcmp(value,expected,count);
    if (value) XFree(value);
    return ok;
}

static int search_ime(Display *d, Window win)
{
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    fputs("中\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 111;
    compose_pair(d,win);
    if (!osc_expect("中")) return 112;
    // 128, 129 and 183 UTF-8 bytes. The following key must arrive exactly once.
    const KeySym commits[]={XK_a,XK_b,XK_y};
    for (int i=0;i<3;i++) {
        chord(d,win,XK_q,0);
        chord(d,win,commits[i],0);
        chord(d,win,XK_z,0);
        for (int j=0;j<(i==2 ? 60 : 42);j++)
            if (!osc_expect("中")) return 181;
        if (!osc_expect(i==0 ? "öz" : "尾z")) return 182;
    }
    fputs("\033[?737769l\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 113;
    compose_pair(d,win);
    if (!osc_expect("qx")) return 114;
    shortcut(d,win,XK_r);
    compose_pair(d,win);
    chord(d,win,XK_Return,0);
    if (!clipboard_text(d,win,XA_PRIMARY,"中")) return 115;
    compose_pair(d,win);
    if (!osc_expect("qx")) return 116;
    fputs("\033[?737769h\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 117;
    compose_pair(d,win);
    if (!osc_expect("中")) return 118;
    fputs("\r\n选区🦀clip board\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 119;
    Window owner=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,1,1,0,0,0);
    Atom clip=XInternAtom(d,"CLIPBOARD",False);
    XSetSelectionOwner(d,clip,owner,CurrentTime);
    XSetSelectionOwner(d,XA_PRIMARY,owner,CurrentTime);
    shortcut(d,win,XK_r);
    chord(d,win,XK_v,ControlMask);
    if (!answer_search_paste(d,owner,clip,"clip\nboard")) return 120;
    chord(d,win,XK_Home,0);
    shortcut(d,win,XK_Insert);
    if (!answer_search_paste(d,owner,XA_PRIMARY,"选区")) return 121;
    shortcut(d,win,XK_u);
    for (const char *p="1f980";*p;++p) chord(d,win,*p,0);
    chord(d,win,XK_Return,0);
    chord(d,win,XK_Escape,0);
    fputs("\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n") || !search_title(d,win)) return 135;
    shortcut(d,win,XK_r);
    chord(d,win,XK_r,ControlMask);
    chord(d,win,XK_Return,0);
    if (!clipboard_text(d,win,XA_PRIMARY,"选区🦀clip board") ||
        XGetSelectionOwner(d,clip)!=owner) return 122;
    fputs("\033[2J\033[H\033[?25l\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n") || !selected(d,win,1,0x123456)) return 124;
    shortcut(d,win,XK_r);
    chord(d,win,XK_v,ControlMask);
    if (!answer_search_paste(d,owner,clip,"Foo")) return 125;
    XWindowAttributes area;
    if (!XGetWindowAttributes(d,win,&area)) return 133;
    int x=area.width-1,y=area.height-1;
    if (!wait_pixel(d,win,x,y,0xcc6666) || !search_title(d,win)) return 134;
    fputs("Foo",stdout);
    fflush(stdout);
    if (!selected(d,win,1,0x265b98) || !wait_pixel(d,win,x,y,0xf0c674) || !search_title(d,win)) return 126;
    fputs("\rbar\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n") || !selected(d,win,1,0x123456) ||
        !wait_pixel(d,win,x,y,0xcc6666)) return 127;
    chord(d,win,XK_Return,0);
    if (!wait_pixel(d,win,x,y,0x123456) || !search_title(d,win) ||
        !clipboard_text(d,win,XA_PRIMARY,"选区🦀clip board")) return 128;
    shortcut(d,win,XK_r);
    chord(d,win,XK_v,ControlMask);
    if (!answer_search_paste(d,owner,clip,"bar")) return 129;
    XFlush(d);
    if (!selected(d,win,1,0x265b98)) return 130;
    fputs("\rBAR\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 131;
    chord(d,win,XK_Return,0);
    if (!clipboard_text(d,win,XA_PRIMARY,"BAR") || XGetSelectionOwner(d,clip)!=owner) return 132;
    XDestroyWindow(d,owner);
    fputs("\033[5n",stdout);
    fflush(stdout);
    return osc_expect("\033[0n") ? 0 : 123;
}

static int close_owner(const char *app,const char *config,const char *self)
{
    pid_t pid=fork();
    if (!pid) {
        execl(app,app,"-c",config,"-e",self,"dialog_close",(char *)NULL);
        _exit(127);
    }
    if (pid<0) return 109;
    Display *d=XOpenDisplay(NULL);
    int status=0;
    int sent=0;
    for (int i=0;d && i<400;i++) {
        delay();
        if (waitpid(pid,&status,WNOHANG)==pid) {
            Window root,parent,*children=NULL;
            unsigned count;
            int empty=XQueryTree(d,DefaultRootWindow(d),&root,&parent,&children,&count) && count==0;
            XFree(children);
            XCloseDisplay(d);
            return sent && empty && WIFEXITED(status) && WEXITSTATUS(status)==1 ? 0 : 110;
        }
        if (sent) continue;
        Window popup,owner;
        int revert;
        XGetInputFocus(d,&popup,&revert);
        if (!popup || popup==PointerRoot || !XGetTransientForHint(d,popup,&owner)) continue;
        XEvent close={0};
        close.xclient=(XClientMessageEvent){.type=ClientMessage,.window=owner,.format=32,
            .message_type=XInternAtom(d,"WM_PROTOCOLS",False)};
        close.xclient.data.l[0]=XInternAtom(d,"WM_DELETE_WINDOW",False);
        sent=XSendEvent(d,owner,False,NoEventMask,&close);
        XFlush(d);
    }
    kill(pid,SIGKILL);
    waitpid(pid,NULL,0);
    if (d) XCloseDisplay(d);
    return 111;
}

static int regex_probe(Display *d,Window win)
{
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    fputs("id:AB-42 rev:dead\r\nid:XY-7 rev:cafe\033[5n",stdout);
    fflush(stdout);
    if (!osc_expect("\033[0n")) return 120;
    const struct { KeySym key,label; const char *expected; } cases[]={
        {XK_F6,XK_1,"XY-7"},{XK_F8,XK_2,"dead"},{XK_F7,XK_2,"AB-42"},{XK_F8,XK_1,"cafe"}
    };
    Atom clip=XInternAtom(d,"CLIPBOARD",False);
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        chord(d,win,cases[i].key,0);
        chord(d,win,cases[i].label,0);
        if (!clipboard_text(d,win,clip,cases[i].expected)) return 121+i;
    }
    for (int accept=0;accept<2;accept++) {
        chord(d,win,XK_F9,0);
        chord(d,win,XK_1,0);
        Window popup=None,parent=None;
        int revert;
        for (int j=0;j<100;j++) {
            delay();
            XGetInputFocus(d,&popup,&revert);
            if (popup && popup!=PointerRoot && popup!=win &&
                XGetTransientForHint(d,popup,&parent) && parent==win) break;
        }
        if (parent!=win || XInternAtom(d,"TERMOLE_MATCH_OK",True)!=None) return 125;
        chord(d,popup,accept?XK_Return:XK_Escape,0);
        for (int j=0;j<100;j++) {
            delay();
            XGetInputFocus(d,&popup,&revert);
            if (popup==win) break;
        }
        if (popup!=win) return 126;
    }
    for (int j=0;j<100;j++) {
        delay();
        if (XInternAtom(d,"TERMOLE_MATCH_OK",True)!=None) return 0;
    }
    return 127;
}

static int run_probe(Display *d,int argc,char **argv);

int main(int argc,char **argv)
{
    if (!getenv("TERMOLE_TEST_PRIVATE_XVFB")) return 2;
    if (argc==3 && !strcmp(argv[1],"--match-probe") && !strcmp(argv[2],"XY-7")) {
        Display *display=XOpenDisplay(NULL);
        if (!display) return 5;
        XInternAtom(display,"TERMOLE_MATCH_OK",False);
        XCloseDisplay(display);
        return 0;
    }
    if (argc==4 && !strcmp(argv[1],"close-owner")) return close_owner(argv[2],argv[3],argv[0]);
    struct termios mode;
    if (tcgetattr(0,&mode)) return 3;
    mode.c_lflag &= ~(ICANON|ECHO);
    mode.c_cc[VMIN]=0;
    mode.c_cc[VTIME]=20;
    if (tcsetattr(0,TCSANOW,&mode)) return 4;
    Display *d=XOpenDisplay(NULL);
    if (!d) return 5;
    int result=run_probe(d,argc,argv);
    XCloseDisplay(d);
    return result;
}

static int run_probe(Display *d,int argc,char **argv)
{
    Window root,parent,*children=NULL;
    unsigned count;
    if (!XQueryTree(d,DefaultRootWindow(d),&root,&parent,&children,&count)) return 6;
    if (count!=1) {
        XFree(children);
        return 6;
    }
    Window win=children[0];
    XFree(children);
    XWindowAttributes a;
    if (!XGetWindowAttributes(d,win,&a)) return 7;
    int cw=a.width/93;
    if (argc==2 && !strcmp(argv[1],"search-ime")) return search_ime(d,win);
    if (argc==2 && !strcmp(argv[1],"regex")) return regex_probe(d,win);
    if (argc==2 && !strncmp(argv[1],"dialog",6)) return dialog_probe(d,win,cw,a.height/27,argv[1]);
    if (argc==2 && !strcmp(argv[1],"script-clipboard")) {
        XSetInputFocus(d,win,RevertToParent,CurrentTime);
        XSync(d,False);
        for (int i=0;i<4;i++) {
            for (int j=0;j<30;j++) delay();
            fputs("\a",stdout);
            fflush(stdout);
            if (!osc_prompt(d,win,1)) return 160+i;
            if (i==2) {
                XSetInputFocus(d,None,RevertToNone,CurrentTime);
                XSync(d,False);
            } else if (i==3) {
                fputs("\033c",stdout);
                fflush(stdout);
            } else {
                if (i) shortcut(d,win,XK_Tab);
                shortcut(d,win,XK_Return);
            }
            if (!osc_expect(i==1 ? "accepted" : "denied")) return 164+i;
            if (i==2) {
                XSetInputFocus(d,win,RevertToParent,CurrentTime);
                XSync(d,False);
            }
        }
        return 0;
    }
    scripted_osc=argc==2 && !strcmp(argv[1],"osc52_dialog");
    if (scripted_osc || (argc==2 && !strcmp(argv[1],"osc52"))) return osc_probe(d,win);
    if (argc==2) return target_probe(d,win,cw,argv[1]);
    printf("\033[?25l\033[H\033[48;2;17;34;51mA中BC\033[0m");
    fflush(stdout);
    if (!selected(d,win,1,0x112233)) return 8;
    pointer(d,win,1,ButtonPress,0);
    pointer(d,win,1,ButtonRelease,0);
    delay();
    if (XGetSelectionOwner(d,XA_PRIMARY)==win || !selected(d,win,1,0x112233)) return 9;
    pointer(d,win,3*cw+1,ButtonPress,0);
    pointer(d,win,2*cw+1,MotionNotify,0);
    pointer(d,win,2*cw+1,ButtonRelease,0);
    if (!selected(d,win,cw+1,0x265b98) || !selected(d,win,3*cw+1,0x265b98) ||
        !selected(d,win,4*cw+1,0x112233) || !clipboard_text(d,win,XA_PRIMARY,"中B")) return 10;
    Atom clipboard=XInternAtom(d,"CLIPBOARD",False);
    shortcut(d,win,XK_c);
    if (!clipboard_text(d,win,clipboard,"中B")) return 11;
    printf("\033[?1002h\033[?1006h\033]17;#aabbcc\a");
    fflush(stdout);
    if (!selected(d,win,cw+1,0xaabbcc)) return 12;
    if (!tracking_probe(d,win)) return 37;
    pointer(d,win,1,ButtonPress,ShiftMask);
    pointer(d,win,cw+1,MotionNotify,0);
    pointer(d,win,cw+1,ButtonRelease,0);
    if (!selected(d,win,1,0xaabbcc) || !clipboard_text(d,win,XA_PRIMARY,"A中") ||
        !clipboard_text(d,win,clipboard,"中B")) return 13;
    shortcut(d,win,XK_v);
    const char *expected="中B";
    while (*expected) {
        char byte;
        if (read(0,&byte,1)!=1 || byte!=*expected++) return 14;
    }
    printf("\033[?1002l\033[?1006l\033[H\033[2J\033[48;2;40;50;60mabcdef\r\nghiJKL\r\n中a文z");
    fflush(stdout);
    if (!selected(d,win,5*cw,0x28323c)) return 19;
    pointer(d,win,3*cw+1,ButtonPress,ControlMask);
    XEvent block={0};
    block.xbutton.type=ButtonRelease;
    block.xbutton.window=win;
    block.xbutton.button=Button1;
    block.xbutton.x=cw+1;
    block.xbutton.y=2*(a.height/27)+1;
    XSendEvent(d,win,False,ButtonReleaseMask,&block);
    XFlush(d);
    if (!selected(d,win,3*cw+1,0xaabbcc) || !selected(d,win,1,0x28323c) ||
        !clipboard_text(d,win,XA_PRIMARY,"bcd\nhiJ\n中a文")) return 20;
    block.xbutton.button=Button3;
    block.xbutton.x=1;
    block.xbutton.y=1;
    block.xbutton.type=ButtonPress;
    XSendEvent(d,win,False,ButtonPressMask,&block);
    block.xbutton.type=ButtonRelease;
    XSendEvent(d,win,False,ButtonReleaseMask,&block);
    XFlush(d);
    if (!selected(d,win,1,0xaabbcc) || !clipboard_text(d,win,XA_PRIMARY,"abcd\nghiJ\n中a文")) return 21;
    printf("\033[H\033[2J\033[48;2;30;40;50msee [dir/name.txt] now");
    fflush(stdout);
    if (!selected(d,win,15*cw,0x1e2832)) return 22;
    for (int mode=0;mode<2;++mode) {
        int x=(7+mode)*cw+1;
        for (int i=0;i<2;++i) {
            pointer(d,win,x,ButtonPress,mode ? ControlMask : 0);
            pointer(d,win,x,ButtonRelease,0);
        }
        if (!selected(d,win,mode ? 4*cw : 6*cw,0xaabbcc) ||
            !clipboard_text(d,win,XA_PRIMARY,mode ? "[dir/name.txt]" : "dir/name.txt")) return 23+mode;
    }
    pointer(d,win,21*cw,ButtonPress,0);
    pointer(d,win,21*cw,ButtonRelease,0);
    if (!selected(d,win,6*cw,0x1e2832)) return 25;
    printf("\033[H\033[2J\033[48;2;31;41;51mone 'two three' four");
    fflush(stdout);
    if (!selected(d,win,3*cw,0x1f2933)) return 26;
    for (int i=1;i<=4;++i) {
        pointer(d,win,6*cw+1,ButtonPress,0);
        pointer(d,win,6*cw+1,ButtonRelease,0);
        if (i==3 && (!selected(d,win,8*cw,0xaabbcc) ||
                     !clipboard_text(d,win,XA_PRIMARY,"two three"))) return 27;
        if (i==4 && (!selected(d,win,3*cw,0xaabbcc) ||
                     !clipboard_text(d,win,XA_PRIMARY,"one 'two three' four"))) return 28;
    }
    pointer(d,win,21*cw,ButtonPress,0);
    pointer(d,win,21*cw,ButtonRelease,0);
    printf("\033[H\033[2J\033[48;2;40;60;80mhead。foo:bar🦀tail");
    fflush(stdout);
    if (!selected(d,win,7*cw,0x283c50)) return 29;
    for (int i=0;i<2;++i) {
        pointer(d,win,7*cw+1,ButtonPress,0);
        pointer(d,win,7*cw+1,ButtonRelease,0);
    }
    if (!selected(d,win,10*cw,0xaabbcc) || !clipboard_text(d,win,XA_PRIMARY,"foo:bar")) return 30;
    pointer(d,win,21*cw,ButtonPress,0);
    pointer(d,win,21*cw,ButtonRelease,0);
    printf("\033[H\033[2J\033[48;2;41;61;81m" GESTURE_FIRST "\r\n" GESTURE_SECOND
           "\r\n" GESTURE_SIZED "\r\n" GESTURE_EMBEDDED);
    fflush(stdout);
    if (!selected(d,win,1,0x293d51)) return 36;
    int gesture_error=gesture_probe(d,win,cw,a.height/27);
    if (gesture_error) return gesture_error;
    pointer(d,win,21*cw,ButtonPress,0);
    pointer(d,win,21*cw,ButtonRelease,0);
    printf("\033[H\033[2J\033[48;2;21;31;41m");
    for (int i=0;i<93*24;++i) printf("€");
    printf("\033[0m\033]117\a");
    fflush(stdout);
    if (!selected(d,win,6*cw,0x151f29)) return 15;
    pointer(d,win,1,ButtonPress,0);
    XEvent release={0};
    release.xbutton.type=ButtonRelease;
    release.xbutton.window=win;
    release.xbutton.button=Button1;
    release.xbutton.x=92*cw+1;
    release.xbutton.y=23*(a.height/27)+1;
    XSendEvent(d,win,False,ButtonReleaseMask,&release);
    XFlush(d);
    if (!selected(d,win,6*cw,0x265b98)) return 16;
    if (!large_selection(d,win,1)) return 17;
    if (!large_selection(d,win,0)) return 18;
    pointer(d,win,10*cw,ButtonPress,0);
    pointer(d,win,10*cw,ButtonRelease,0);
    printf("\033[H\033[2J");
    for (int i=0;i<29;++i) printf("%s%s\033[48;2;%d;80;90m%02d",i ? "\r\n" : "",i==1 ? "\033]133;A\a" : "",20+i,i);
    fflush(stdout);
    if (!selected(d,win,1,0x16505a)) return 31;
    shortcut(d,win,XK_z);
    if (!selected(d,win,1,0x15505a)) return 37;
    shortcut(d,win,XK_x);
    if (!selected(d,win,1,0x16505a)) return 38;
    shortcut(d,win,XK_Page_Up);
    if (!selected(d,win,1,0x14505a)) return 35;
    shortcut(d,win,XK_Page_Down);
    if (!selected(d,win,1,0x16505a)) return 36;
    pointer(d,win,cw+1,ButtonPress,0);
    XEvent edge={0};
    edge.xmotion.type=MotionNotify;
    edge.xmotion.window=win;
    edge.xmotion.state=Button1Mask;
    edge.xmotion.x=cw+1;
    edge.xmotion.y=-1;
    XSendEvent(d,win,False,PointerMotionMask,&edge);
    XFlush(d);
    if (!selected(d,win,1,0x14505a)) return 32;
    pointer(d,win,cw+1,ButtonRelease,0);
    if (!clipboard_text(d,win,XA_PRIMARY,"0\n01\n02")) return 33;
    pointer(d,win,cw+1,ButtonPress,ControlMask);
    edge.xmotion.y=a.height;
    XSendEvent(d,win,False,PointerMotionMask,&edge);
    XFlush(d);
    if (!selected(d,win,1,0x16505a)) return 34;
    release.xbutton.x=cw+1;
    release.xbutton.y=a.height;
    XSendEvent(d,win,False,ButtonReleaseMask,&release);
    XFlush(d);
    if (!clipboard_text(d,win,XA_PRIMARY,"0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n0\n1\n2\n3\n4\n5\n6\n7\n8")) return 35;
    return 0;
}
