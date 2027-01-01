#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#ifdef TEST_CURSOR_IMAGE
#include <X11/extensions/Xfixes.h>
#endif
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <time.h>
#include <termios.h>
#include <unistd.h>
#include "standalone_palette.h"

static int save(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    if (!file) return 0;
    int written = fputs(text, file);
    return fclose(file) == 0 && written >= 0;
}

#include "pipe_probe.h"
static int send_chord(Display *d, Window win,KeySym key,unsigned mods)
{
    XEvent e = {0};
    e.xkey.type = KeyPress;
    e.xkey.window = win;
    e.xkey.root = DefaultRootWindow(d);
    e.xkey.display = d;
    e.xkey.state = mods;
    e.xkey.keycode = XKeysymToKeycode(d,key);
    e.xkey.same_screen = True;
    int sent = XSendEvent(d, win, False, KeyPressMask, &e);
    e.xkey.type=KeyRelease;
    sent=sent && XSendEvent(d,win,False,KeyReleaseMask,&e);
    XFlush(d);
    return sent;
}

static int pipe_history_click(Display *d, Window win, Time time)
{
    XEvent mouse={0};
    mouse.xbutton=(XButtonEvent){.type=ButtonPress,.display=d,.window=win,
        .button=9,.state=ControlMask,.time=time,.x=2,.y=2,.same_screen=True};
    if (!XSendEvent(d,win,False,ButtonPressMask,&mouse)) return 0;
    mouse.xbutton.type=ButtonRelease;
    if (!XSendEvent(d,win,False,ButtonReleaseMask,&mouse)) return 0;
    XFlush(d);
    return 1;
}

static int link_click(Display *d,Window win,unsigned button)
{
    XEvent e={0};
    e.xbutton=(XButtonEvent){.type=ButtonPress,.display=d,.window=win,.root=DefaultRootWindow(d),
        .x=2,.y=2,.state=button==Button2 ? 0 : ControlMask|ShiftMask,.button=button,.same_screen=True};
    if (!XSendEvent(d,win,False,ButtonPressMask,&e)) return 0;
    e.xbutton.type=ButtonRelease;
    e.xbutton.state|=button==Button1 ? Button1Mask : button==Button2 ? Button2Mask : Button3Mask;
    if (!XSendEvent(d,win,False,ButtonReleaseMask,&e)) return 0;
    XFlush(d);
    return 1;
}

static int reload(Display *d,Window win,KeySym key)
{
    return send_chord(d,win,key,ControlMask|ShiftMask);
}

#ifdef TEST_CURSOR_IMAGE
static unsigned long cursor_serial(Display *d)
{
    XFixesCursorImage *image=XFixesGetCursorImage(d);
    if (!image) return 0;
    unsigned long serial=image->cursor_serial;
    XFree(image);
    return serial;
}

static int await_pointer(Display *d,int visible)
{
    for (int retry=0;retry<60;retry++) {
        XFixesCursorImage *image=XFixesGetCursorImage(d);
        if (!image) return 0;
        int drawn=0;
        for (int i=0;i<image->width*image->height;i++)
            if (image->pixels[i]>>24) { drawn=1; break; }
        XFree(image);
        if (drawn==visible) return 1;
        nanosleep(&(struct timespec){0,10000000},NULL);
    }
    return 0;
}
#endif

static int zoom_probe(Display *d,Window win)
{
    XWindowAttributes original,current;
    struct winsize before,after;
    if (!XGetWindowAttributes(d,win,&original) || ioctl(0,TIOCGWINSZ,&before)) return 0;
    KeySym keys[]={XK_equal,XK_KP_Subtract,XK_KP_Add,XK_0};
    for (int i=0;i<4;i++) {
        if (!send_chord(d,win,keys[i],ControlMask)) return 0;
        for (int retry=0;;retry++) {
            if (retry==80 || !XGetWindowAttributes(d,win,&current)) return 0;
            if (i%2 ? current.height==original.height && current.width==original.width :
                      current.height>original.height) break;
            nanosleep(&(struct timespec){0,10000000},NULL);
        }
        if (ioctl(0,TIOCGWINSZ,&after) || before.ws_col!=after.ws_col || before.ws_row!=after.ws_row) return 0;
    }
    return 1;
}

static int matches(Display *d, Window win, const char *expected, unsigned long bg)
{
    char *title = NULL;
    if (!XFetchName(d, win, &title)) return 0;
    int ok = !strcmp(title, expected);
    XFree(title);
    if (!ok) return 0;
    XImage *image = XGetImage(d, win, 0, 0, 100, 20, AllPlanes, ZPixmap);
    if (!image) return 0;
    int red = 0, background = 0;
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 100; ++x) {
            unsigned long pixel = XGetPixel(image, x, y);
            if (pixel == bg) ++background;
            if (pixel == standalone_ansi[1]) ++red;
        }
    }
    XDestroyImage(image);
    return red > 40 && background > 50;
}

static int await_beam(Display *d, Window win, int visible, int attempts)
{
    for (int i=0;i<attempts;++i) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        XImage *pixels=XGetImage(d,win,0,2,2,1,AllPlanes,ZPixmap);
        if (!pixels) return 0;
        int matched=XGetPixel(pixels,0,0)==(visible ? 0xffffff : 0x282c34) &&
                    XGetPixel(pixels,1,0)==0x282c34;
        XDestroyImage(pixels);
        if (matched) return 1;
    }
    return 0;
}

static int wait_box(Display *d,Window win,unsigned long rgb)
{
    XWindowAttributes attr;
    if (!XGetWindowAttributes(d,win,&attr)) return 0;
    for (int retry=0;retry<60;retry++) {
        XImage *image=XGetImage(d,win,attr.width-1,attr.height-1,1,1,AllPlanes,ZPixmap);
        if (!image) return 0;
        unsigned long actual=XGetPixel(image,0,0);
        XDestroyImage(image);
        if (actual==rgb) return 1;
        nanosleep(&(struct timespec){0,10000000},NULL);
    }
    return 0;
}

static int sized_ink(Display *d,Window win)
{
    struct winsize grid;
    XWindowAttributes a;
    if (ioctl(0,TIOCGWINSZ,&grid) || grid.ws_col<9 || grid.ws_row<5 ||
        !XGetWindowAttributes(d,win,&a)) return 0;
    int w=a.width/grid.ws_col,h=a.height/grid.ws_row;
    if (!w || !h) return 0;
    fputs("\033[5;1H\033[38;2;255;0;0m\033]66;w=7;        X\a\033[0m\033[H",stdout);
    fflush(stdout);
    for (int i=0;i<60;i++) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        XImage *image=XGetImage(d,win,0,4*h,9*w,h,AllPlanes,ZPixmap);
        if (!image) return 0;
        int inside=0,outside=0;
        for (int y=0;y<h;y++) for (int x=0;x<9*w;x++) {
            unsigned long pixel=XGetPixel(image,x,y);
            if (((pixel>>16)&255)>128 && ((pixel>>8)&255)<80 && (pixel&255)<80) {
                if (x<8*7*w/9 || x>=7*w) ++outside;
                else ++inside;
            }
        }
        XDestroyImage(image);
        if (inside || outside) return inside && !outside;
    }
    return 0;
}

static int launcher_decision(Display *d,Window win,int scripted,unsigned jump,int accept,int keyboard)
{
    Window input=win,parent=None;
    int revert;
    if (keyboard ? !send_chord(d,win,XK_s,0) : !link_click(d,win,Button1)) return 0;
    if (scripted) {
        for (int j=0;j<100;j++) {
            nanosleep(&(struct timespec){0,10000000},NULL);
            XGetInputFocus(d,&input,&revert);
            if (input && input!=PointerRoot && input!=win &&
                XGetTransientForHint(d,input,&parent) && parent==win) break;
        }
        if (parent!=win) { fprintf(stderr,"no launcher popup, focus=%lu owner=%lu\n",input,win); return 0; }
    } else if (!wait_box(d,win,jump)) return 0;
    if (!access("url.result",F_OK)) return 0;
    if (accept && !send_chord(d,input,XK_Tab,0)) return 0;
    // Enter alone must decline the built-in keyboard preview.
    if (!send_chord(d,input,(accept || (keyboard && !scripted)) ? XK_Return : XK_Escape,0)) return 0;
    for (int j=0;j<100;j++) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        if (scripted) {
            XGetInputFocus(d,&input,&revert);
            if (input!=win) continue;
        }
        if (!accept || !access("url.result",F_OK)) return wait_box(d,win,0x282c34);
    }
    fprintf(stderr,"launcher did not finish, accept=%d focus=%lu owner=%lu\n",accept,input,win);
    return 0;
}

static int wait_text(Display *d, Window win, unsigned long rgb, int attempts)
{
    for (int i=0;i<attempts;++i) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        XImage *image=XGetImage(d,win,0,0,1,64,AllPlanes,ZPixmap);
        if (!image) return 0;
        int found=0;
        for (int y=0;y<64;++y) if (XGetPixel(image,0,y)==rgb) found=1;
        XDestroyImage(image);
        if (found) return 1;
    }
    return 0;
}

static int check_shape(Display *d,Window win,int stage,int focused)
{
    XSetInputFocus(d,focused ? win : None,RevertToParent,CurrentTime);
    XSync(d,False);
    for (int j=0;j<80;++j) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        XImage *im=XGetImage(d,win,0,0,3,3,AllPlanes,ZPixmap);
        if (!im) return 0;
        unsigned long bg=0x123456, fg=0xffffff;
        int ok=XGetPixel(im,2,2)==bg &&
            XGetPixel(im,0,2)==(!focused && stage==4 ? bg : fg) &&
            XGetPixel(im,2,0)==(!focused && stage!=4 ? fg : bg);
        XDestroyImage(im);
        if (ok) return 1;
    }
    return 0;
}

static int expect_reply(const char *bytes)
{
    for (;*bytes;++bytes) {
        char ch;
        if (read(0,&ch,1)!=1 || ch!=*bytes) return 0;
    }
    return 1;
}

static int query_palette(void)
{
    for (unsigned i=0;i<256;++i) printf("\033]4;%u;?\033\\",i);
    printf("\033]10;?\a\033]11;?\a\033]12;?\a");
    fflush(stdout);
    for (unsigned i=0;i<256;++i) {
        unsigned rgb=i==2 ? 0x15a23b : standalone_color(i);
        char bytes[64];
        snprintf(bytes,sizeof bytes,"\033]4;%u;rgb:%04x/%04x/%04x\033\\",i,
                 (rgb>>16)*257,((rgb>>8)&255)*257,(rgb&255)*257);
        if (!expect_reply(bytes)) {
            fprintf(stderr,"palette mismatch at %u\n",i);
            return 0;
        }
    }
    return expect_reply("\033]10;rgb:cccc/cccc/cccc\a\033]11;rgb:2828/2c2c/3434\a\033]12;rgb:ffff/ffff/ffff\a");
}

static int wheel_probe(Display *d, Window win)
{
    /* A receiver can create an empty file before writing. Diagnostics from
       polling it must not scroll the PTY whose history we test next. */
    if (!freopen("wheel.stderr","w",stderr)) return 144;
    int dynamic=getenv("TERMOLE_TEST_OSC_OVERLAYS")!=NULL;
    unsigned match=dynamic ? 0x17ac59 : 0x405060;
    unsigned miss=dynamic ? 0x7239ae : 0xab2345;
    unsigned jump=dynamic ? 0x17ac59 : 0xf6c982;
    unsigned indicator=dynamic ? 0x1683ac : 0xff00ff;
    struct termios mode;
    if (tcgetattr(0,&mode)) return 15;
    mode.c_lflag &= ~(ECHO | ICANON | ISIG); /* Read Ctrl+Z instead of suspending the probe. */
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(0,TCSANOW,&mode)) return 16;
    if (!query_palette()) return 74;
    fputs("\033]777;notify;job;done\a\033]9;suppressed\a",stdout);
    fflush(stdout);
    if (!expect_reply("Y")) return 87;
    if (!send_chord(d,win,XK_F3,0) || !send_chord(d,win,XK_F4,0) ||
        !send_chord(d,win,XK_k,0) || !expect_reply("k")) return 127;
    char pipe_dir[512];
    if (!getcwd(pipe_dir,sizeof pipe_dir)) return 125;
    printf("\033]7;file://%s/pipe%%20目录\a\033[?1049hprivate\033[5n",pipe_dir);
    fflush(stdout);
    if (!expect_reply("\033[0n") || !pipe_history_click(d,win,10) || !send_chord(d,win,XK_F3,0) ||
        !send_chord(d,win,XK_F4,0) || !send_chord(d,win,XK_F2,0) ||
        !expect_reply("\033OQ")) return 126;
    fputs("\033[?1049l",stdout);
    fflush(stdout);
    nanosleep(&(struct timespec){1,50000000},NULL);
    fputs("\033]4;12;#1683ac\a",stdout);
    for (int i=1;i<=28;++i)
        printf("%s%s\033[48;2;%d;80;90m    \033[0m%d",i==1 ? "\033[H" : "\r\n",
               i==3 ? "\033[5;4;38;2;120;160;201m" : "",i+20,i);
    printf("\033]7;file://%s/pipe%%20目录\a",pipe_dir);
    fputs(PIPE_MARK "\033]11;?\a",stdout);
    fflush(stdout);
    if (!expect_reply("\033]11;rgb:2828/2c2c/3434\a") || !send_chord(d,win,XK_F6,0)) return 121;
    for (int i=0;i<5;i++) {
        if (i==4) {
            if (!pipe_history_click(d,win,1200)) return 122;
        } else if (i==2) {
            for (int click=0;click<2;++click) {
                XEvent mouse={0};
                mouse.xbutton=(XButtonEvent){.type=ButtonPress,.display=d,.window=win,
                    .button=8,.state=ControlMask,.time=100+click*50,.x=2,.y=2,.same_screen=True};
                if (!XSendEvent(d,win,False,ButtonPressMask,&mouse)) return 122;
                mouse.xbutton.type=ButtonRelease;
                if (!XSendEvent(d,win,False,ButtonReleaseMask,&mouse)) return 122;
            }
            XFlush(d);
        } else if (!send_chord(d,win,XK_F1+i,0)) return 122;
        int tries=0;
        while (!pipe_received(i)) {
            if (++tries>100) { fprintf(stderr,"missing pipe %d\n",i); return 140+i; }
            nanosleep(&(struct timespec){0,20000000},NULL);
        }
    }
    if (!send_chord(d,win,XK_F7,0)) return 124;
    const int top[]={5,3,5,3,5};
    for (int step=0;step<5;++step) {
        if (step) {
            XEvent wheel={0};
            wheel.xbutton.type=ButtonPress;
            wheel.xbutton.window=win;
            wheel.xbutton.button=step%2 ? Button4 : Button5;
            XSendEvent(d,win,False,ButtonPressMask,&wheel);
            XFlush(d);
        }
        int ok=0;
        for (int j=0;j<80 && !ok;++j) {
            nanosleep(&(struct timespec){0,10000000},NULL);
            XImage *image=XGetImage(d,win,1,1,1,1,AllPlanes,ZPixmap);
            if (!image) return 40;
            ok=XGetPixel(image,0,0)==((unsigned long)(20+top[step])<<16 | 0x505a);
            XDestroyImage(image);
        }
        if (!ok) return 41+step;
        XWindowAttributes attr;
        if (!XGetWindowAttributes(d,win,&attr)) return 44;
        XImage *strip=XGetImage(d,win,attr.width-4,0,1,attr.height,AllPlanes,ZPixmap);
        if (!strip) return 45;
        int visible=0;
        for (int y=0;y<attr.height;++y) if (XGetPixel(strip,0,y)==indicator) visible=1;
        XDestroyImage(strip);
        if (visible != (step%2)) return 46+step;
        if (step%2 && (!wait_text(d,win,0x78a0c9,10) || !wait_text(d,win,0x506a86,90))) return 54+step;
    }
    printf("\033[?1049h\033]133;C;cmdline_url=echo%%20ok\aQ\033]133;D;-9\a\a\033]99;i=n:d=0:f=5bel5YW3;build\a\033]99;i=n:p=body:e=1;5Lit5paH\a\033[4;1Hdir/file:abc\033[?996n\033[?2031h\033[H\033[?25h\033P$q q\033\\\033[6 q\033P$q q\033\\\033]2;ready\a");
    fflush(stdout);
    int ready = 0;
    for (int i = 0; i < 100 && !ready; ++i) {
        char *title = NULL;
        if (XFetchName(d,win,&title)) {
            ready = !strcmp(title,"ready");
            XFree(title);
        }
        nanosleep(&(struct timespec){0,10000000},NULL);
    }
    if (!ready) return 17;
    for (int pass=0;pass<2;pass++) {
        if (pass) {
            printf("\033[?1042l\033]555;\033\\\033[?1042h");
            fflush(stdout);
        }
        int flashed=0;
        for (int i=0;i<100;++i) {
            XImage *sample=XGetImage(d,win,1,1,1,1,AllPlanes,ZPixmap);
            if (!sample) return 85;
            int orange=XGetPixel(sample,0,0)==0xff8800;
            XDestroyImage(sample);
            if (orange) flashed=1;
            else if (flashed) { flashed=2; break; }
            nanosleep(&(struct timespec){0,5000000},NULL);
        }
        if (flashed!=2) return 86+pass;
    }
    if (!await_beam(d,win,1,100)) return 41;
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    printf("\033[5 q");
    fflush(stdout);
    if (!await_beam(d,win,0,100)) return 43;
    /* Output with no cursor movement must restart the visible phase. */
    printf("\033[0m");
    fflush(stdout);
    if (!await_beam(d,win,1,15) || !await_beam(d,win,0,100)) return 44;
    XSetInputFocus(d,None,RevertToPointerRoot,CurrentTime);
    XSync(d,False);
    if (!await_beam(d,win,1,15)) return 45;
    for (int i=0;i<35;++i) if (!await_beam(d,win,1,1)) return 46;
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    if (!await_beam(d,win,1,1) || !await_beam(d,win,0,100)) return 47;
    printf("\033[6 q\033[H\033[5;9;38;2;120;160;201m \033[0m");
    fflush(stdout);
    if (!wait_text(d,win,0x78a0c9,90) || !wait_text(d,win,0x506a86,90) ||
        !wait_text(d,win,0x78a0c9,90)) return 48;
    printf("\033[H\033[4:2;58:5:2m \033[0m");
    fflush(stdout);
    if (!wait_text(d,win,0x15a23b,90)) return 71;
    printf("\033]4;2;rgb:ff/cc/11\a");
    fflush(stdout);
    if (!wait_text(d,win,0xffcc11,90)) return 72;
    printf("\033]104;2\033\\");
    fflush(stdout);
    if (!wait_text(d,win,0x15a23b,90)) return 73;
    printf("\033[H\033[2K\033]11;#453287\a");
    fflush(stdout);
    if (!wait_text(d,win,0x453287,90)) return 75;
    printf("\033]111\a");
    fflush(stdout);
    if (!wait_text(d,win,0x282c34,90)) return 76;
    printf("\033[2;1H\033[42m \033[0m\033[H\033]4;2;#11ff33\a\033]12;#cc33dd\a");
    fflush(stdout);
    if (!wait_text(d,win,0x11ff33,90) || !wait_text(d,win,0xcc33dd,90)) return 78;
    if (!zoom_probe(d,win)) return 119;
    XEvent page={0};
    page.xkey.window=win;
    page.xkey.state=ShiftMask;
    page.xkey.keycode=XKeysymToKeycode(d,XK_Page_Up);
    page.xkey.type=KeyPress;
    XSendEvent(d,win,False,KeyPressMask,&page);
    page.xkey.type=KeyRelease;
    XSendEvent(d,win,False,KeyReleaseMask,&page);
    XFlush(d);
    if (!expect_reply("\033[?997;1n\033P1$r2 q\033\\\033P1$r6 q\033\\\033[5;2~")) return 81;
#ifdef TEST_CURSOR_IMAGE
    /* This child runs on an isolated Xvfb display. */
    XWarpPointer(d,None,win,0,0,0,0,20,20);
    XSync(d,False);
    if (!await_pointer(d,1)) return 101;
    unsigned long text=cursor_serial(d);
    printf("\033]22;pointer\a");
    fflush(stdout);
    unsigned long hand=text;
    for (int retry=0;retry<60 && hand==text;retry++) {
        nanosleep(&(struct timespec){0,10000000},NULL);
        hand=cursor_serial(d);
    }
    if (!hand || hand==text || !await_pointer(d,1)) return 104;
    if (!send_chord(d,win,XK_k,0) || !expect_reply("k")) return 102;
    if (!await_pointer(d,0)) return 103;
    XWarpPointer(d,None,win,0,0,0,0,30,20);
    if (!await_pointer(d,1) || cursor_serial(d)!=hand || !send_chord(d,win,XK_k,0) || !expect_reply("k") ||
        !await_pointer(d,0)) return 88;
    XSetInputFocus(d,None,RevertToPointerRoot,CurrentTime);
    if (!await_pointer(d,1) || cursor_serial(d)!=hand) return 89;
    printf("\033]22;\a");
    fflush(stdout);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
#endif
    char folder[512],expected_path[600],received_path[600];
    if (!getcwd(folder,sizeof folder) || mkdir("工作 目录",0700)) return 105;
    snprintf(expected_path,sizeof expected_path,"%s/工作 目录\n",folder);
    printf("\033]7;file://%s/工作%%20目录\a",folder);
    fflush(stdout);
    /* Wait for an ordered VT reply before requesting the new window. */
    printf("\033[5n");
    fflush(stdout);
    if (!expect_reply("\033[0n")) return 106;
    if (!send_chord(d,win,XK_n,ControlMask|ShiftMask)) return 107;
    int spawned=0;
    for (int retry=0;retry<150 && !spawned;retry++) {
        FILE *result=fopen("工作 目录/spawned.cwd","rb");
        if (result) {
            spawned=fgets(received_path,sizeof received_path,result) && !strcmp(received_path,expected_path);
            fclose(result);
        }
        if (!spawned) nanosleep(&(struct timespec){0,10000000},NULL);
    }
    if (!spawned) return 108;
    XRaiseWindow(d,win);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    page.xkey.state=ControlMask|ShiftMask;
    for (int i=0;i<2;++i) {
        page.xkey.keycode=XKeysymToKeycode(d,i ? XK_x : XK_z);
        page.xkey.type=KeyPress;
        XSendEvent(d,win,False,KeyPressMask,&page);
        page.xkey.type=KeyRelease;
        XSendEvent(d,win,False,KeyReleaseMask,&page);
    }
    XFlush(d);
    if (!expect_reply("\032\030")) return 82;
    page.xkey.keycode=XKeysymToKeycode(d,XK_j);
    page.xkey.type=KeyPress;
    XSendEvent(d,win,False,KeyPressMask,&page);
    page.xkey.type=KeyRelease;
    XSendEvent(d,win,False,KeyReleaseMask,&page);
    XFlush(d);
    if (!expect_reply("J")) return 83;
    fputs("\033[?998n\033[?2033h",stdout);
    fflush(stdout);
    if (!expect_reply("\033[?999;1n\033[?999;1n")) return 131;
    XUnmapWindow(d,win);
    XFlush(d);
    if (!expect_reply("\033[?999;2n")) return 132;
    XMapWindow(d,win);
    XFlush(d);
    if (!expect_reply("\033[?999;1n")) return 133;
    fputs("\033[?2033l",stdout);
    fflush(stdout);
    XSetInputFocus(d,win,RevertToParent,CurrentTime);
    XSync(d,False);
    if (!sized_ink(d,win)) return 128;
    fputs("\033]4;3;#17ac59;1;#7239ae\a\033[H\033]8;;https://termen.invalid\aLink\033]8;;\a\033[5n",stdout);
    fflush(stdout);
    if (!expect_reply("\033[0n")) return 114;
    if (!send_chord(d,win,XK_r,ControlMask|ShiftMask) || !wait_box(d,win,match) ||
        !send_chord(d,win,XK_l,0) || !send_chord(d,win,XK_i,0) ||
        !send_chord(d,win,XK_n,0) || !send_chord(d,win,XK_k,0) ||
        !send_chord(d,win,XK_z,0) || !wait_box(d,win,miss) ||
        !send_chord(d,win,XK_BackSpace,0) || !wait_box(d,win,match) ||
        !send_chord(d,win,XK_r,ControlMask) || !send_chord(d,win,XK_Escape,0) ||
        !wait_box(d,win,0x282c34) || !send_chord(d,win,XK_r,ControlMask) ||
        !expect_reply("\022")) return 129;
    if (!send_chord(d,win,XK_r,ControlMask|ShiftMask) || !send_chord(d,win,XK_r,ControlMask) ||
        !wait_box(d,win,match) || !send_chord(d,win,XK_Return,0) ||
        !wait_box(d,win,0x282c34) || !send_chord(d,win,XK_Insert,ShiftMask) ||
        !expect_reply("Link")) return 130;
    /* The previous accepted match owns PRIMARY. Appending it must miss. */
    if (!send_chord(d,win,XK_r,ControlMask|ShiftMask) || !send_chord(d,win,XK_l,0) ||
        !wait_box(d,win,match) || !link_click(d,win,Button2) || !wait_box(d,win,miss) ||
        !send_chord(d,win,XK_Escape,0) || !wait_box(d,win,0x282c34)) return 131;
    if (!send_chord(d,win,XK_o,ControlMask|ShiftMask) || !wait_text(d,win,jump,60)) return 115;
    if (!launcher_decision(d,win,dynamic,jump,0,1)) return 116;
    if (!send_chord(d,win,XK_F9,0) || !wait_text(d,win,jump,60)) return 118;
    if (!send_chord(d,win,XK_s,ShiftMask)) return 120;
    /* Row four contains dir/file:abc. Copy mode includes file: and labels
       bottom-up, while launch mode offers only the web target. */
    if (!expect_reply("file:abc")) return 121;
    fputs("\033[?1002h\033[?1006h\033[5n",stdout);
    fflush(stdout);
    if (!expect_reply("\033[0n")) return 126;
    if (!launcher_decision(d,win,dynamic,jump,0,0)) return 124;
    if (!launcher_decision(d,win,dynamic,jump,1,0)) return 128;
    if (!link_click(d,win,Button3) || !send_chord(d,win,XK_v,ControlMask|ShiftMask) ||
        !expect_reply("https://termen.invalid")) return 125;
    fputs("\033[?1002l\033[?1006l\033[5n",stdout);
    fflush(stdout);
    if (!expect_reply("\033[0n")) return 127;
    if (!send_chord(d,win,XK_F9,0) || !wait_text(d,win,jump,60) ||
        !send_chord(d,win,XK_a,ShiftMask) || !expect_reply("https://termen.invalid")) return 123;
    if (XGetSelectionOwner(d,XInternAtom(d,"CLIPBOARD",False))!=win) return 122;
    fputs("\033[H\033[2K",stdout);
    fflush(stdout);
    if (!send_chord(d,win,XK_u,ControlMask|ShiftMask) || !wait_box(d,win,match) ||
        !send_chord(d,win,XK_d,0) || !send_chord(d,win,XK_8,0) ||
        !send_chord(d,win,XK_0,0) || !send_chord(d,win,XK_0,0) ||
        !wait_box(d,win,miss) || !send_chord(d,win,XK_Return,0) ||
        !wait_box(d,win,0x282c34)) return 113;
    const KeySym entry_keys[]={XK_0,XK_1,XK_f,XK_6,XK_0,XK_d,XK_0,XK_Return};
    if (!send_chord(d,win,XK_u,ControlMask|ShiftMask)) return 109;
    for (size_t i=0;i<sizeof entry_keys/sizeof *entry_keys;i++)
        if (!send_chord(d,win,entry_keys[i],0)) return 110;
    if (!expect_reply("😍")) return 111;
    if (!send_chord(d,win,XK_u,ControlMask|ShiftMask) || !send_chord(d,win,XK_a,0) ||
        !send_chord(d,win,XK_c,ControlMask) || !send_chord(d,win,XK_k,0) || !expect_reply("k")) return 112;
    fputs("\033]99;i=probe:p=alive;\a\033[5n\033]99;p=alive;\033\\",stdout);
    fflush(stdout);
    if (!expect_reply("\033]99;i=probe:p=alive;\033\\\033[0n\033]99;i=0:p=alive;\033\\")) return 84;
    XEvent toggle={0};
    toggle.xkey.window=win;
    toggle.xkey.type=KeyPress;
    toggle.xkey.state=ControlMask|ShiftMask;
    toggle.xkey.keycode=XKeysymToKeycode(d,XK_t);
    XSendEvent(d,win,False,KeyPressMask,&toggle);
    XSendEvent(d,win,False,KeyPressMask,&toggle);
    toggle.xkey.type=KeyRelease;
    XSendEvent(d,win,False,KeyReleaseMask,&toggle);
    XFlush(d);
    const char *settings[] = {NULL,
        "require('termen').module.load('./app.lua') return { scrollback = { multiplier = 1.5 }, mouse = { alternate_scroll_mode = true }, colors_light = { background = '123456', cursor = '000000 ffffff' } }",
        "require('termen').module.load('./app.lua') return { scrollback = { multiplier = 0/0 }, mouse = { alternate_scroll_mode = false } }",
        "require('termen').module.load('./app.lua') return { scrollback = { multiplier = 0 }, cursor = { unfocused_style = 'hollow' }, colors_light = { background = '123456', cursor = '000000 ffffff' } }",
        "require('termen').module.load('./app.lua') return { main = { resize_keep_grid = false, font_size_adjustment = '8px' }, scrollback = { multiplier = 2 }, cursor = { unfocused_style = 'none' }, colors_light = { background = '123456', cursor = '000000 ffffff' } }"};
    const char *expected[] = {"\033[?997;2n.","\033[A.","\033[A\033[A.","Q.","Q\033[A\033[A."};
    for (int i = 0; i < 5; ++i) {
        if (i && (!save("wheel.lua",settings[i]) || !reload(d,win,i==1 ? XK_F6 : XK_F5))) return 18;
        if (i<=1) {
            int painted=0;
            XFlush(d);
            for (int j=0;j<80 && !painted;++j) {
                nanosleep(&(struct timespec){0,10000000},NULL);
                XImage *image=XGetImage(d,win,80,20,1,1,AllPlanes,ZPixmap);
                if (!image) return 31;
                painted=XGetPixel(image,0,0)==(i ? 0x123456 : 0xf7f4ed);
                XDestroyImage(image);
            }
            if (!painted) return 32+i;
            if (!i) {
                if (!wait_text(d,win,0x11ff33,90) || !wait_text(d,win,0xcc33dd,90)) return 79;
                printf("\033]104;2\a\033]112\a");
                fflush(stdout);
                if (!wait_text(d,win,0xb5bd68,90)) return 80;
            } else {
                printf("\033]11;?\a");
                fflush(stdout);
                if (!expect_reply("Q\033]11;rgb:1212/3434/5656\a")) return 77;
            }
        }
        if (i && (!check_shape(d,win,i,1) || !check_shape(d,win,i,0) ||
                  !check_shape(d,win,i,1))) return 60+i;
        if (i==4) {
            XWindowAttributes original,current;
            struct winsize before,after;
            if (!XGetWindowAttributes(d,win,&original) || ioctl(0,TIOCGWINSZ,&before) ||
                !send_chord(d,win,XK_equal,ControlMask|ShiftMask)) return 81;
            for (int retry=0;;retry++) {
                if (retry==80 || ioctl(0,TIOCGWINSZ,&after)) return 82;
                if (after.ws_col<before.ws_col && after.ws_row<before.ws_row) break;
                nanosleep(&(struct timespec){0,10000000},NULL);
            }
            if (!XGetWindowAttributes(d,win,&current) || current.width!=original.width ||
                current.height!=original.height) return 83;
        }
        XEvent event = {0};
        event.xbutton.type = ButtonPress;
        event.xbutton.window = win;
        event.xbutton.button = Button4;
        XSendEvent(d,win,False,ButtonPressMask,&event);
        event.xkey.type = KeyPress;
        event.xkey.keycode = XKeysymToKeycode(d,XK_period);
        XSendEvent(d,win,False,KeyPressMask,&event);
        XFlush(d);
        for (const char *p = expected[i]; *p; ++p) {
            char byte;
            if (read(0,&byte,1) != 1 || byte != *p) return 20 + i;
        }
    }
    return 0;
}

static int wait_class(Display *d,Window win,const char *expected)
{
    for (int attempt=0;attempt<100;++attempt) {
        XClassHint hint={0};
        if (XGetClassHint(d,win,&hint)) {
            int ok=!strcmp(hint.res_name,"termen") && !strcmp(hint.res_class,expected);
            XFree(hint.res_name);
            XFree(hint.res_class);
            if (ok) return 1;
        }
        nanosleep(&(struct timespec){0,10000000},NULL);
    }
    return 0;
}

static int dpi_config(int stage)
{
    char config[320];
    snprintf(config,sizeof config,"return {title='DPI%d',font='DejaVu Sans Mono:%s',dpi_aware=%s,pad='4x3',initial_window_size_chars='40x12'}",
        stage,stage==2 ? "pixelsize=16" : "size=12",stage ? "true" : "false");
    return save("dpi.lua",config);
}

static int dpi_probe(Display *d,Window win)
{
    XSizeHints original={0};
    for (int stage=0;stage<3;++stage) {
        if (stage && (!dpi_config(stage) || !reload(d,win,XK_F5))) return 80;
        char expected[16];
        snprintf(expected,sizeof expected,"DPI%d",stage);
        int ready=0;
        for (int retry=0;retry<100 && !ready;++retry) {
            nanosleep(&(struct timespec){0,20000000},NULL);
            char *title=NULL;
            if (!XFetchName(d,win,&title)) continue;
            ready=!strcmp(title,expected);
            XFree(title);
        }
        XSizeHints hints;
        long supplied;
        XWindowAttributes attrs;
        if (!ready || !XGetWMNormalHints(d,win,&hints,&supplied) || !(hints.flags&PResizeInc) ||
            hints.base_width!=8 || hints.base_height!=6 || !XGetWindowAttributes(d,win,&attrs) ||
            attrs.width!=40*hints.width_inc+8 || attrs.height!=12*hints.height_inc+6) return 81+stage;
        if (!stage) original=hints;
        if (stage==1 && (hints.height_inc<original.height_inc*2-2 ||
                         hints.height_inc>original.height_inc*2+2)) return 84;
        if (stage==2 && (hints.height_inc!=original.height_inc || hints.width_inc!=original.width_inc)) return 85;
    }
    XCloseDisplay(d);
    return 0;
}

static int probe(int wheel)
{
    Display *d = XOpenDisplay(NULL);
    if (!d) return 2;
    Window root = DefaultRootWindow(d), parent, *children = NULL;
    unsigned count = 0;
    if (!XQueryTree(d, root, &root, &parent, &children, &count) || count != 1) return 3;
    Window win = children[0];
    XFree(children);
    if (wheel==2) return dpi_probe(d,win);
    if (wheel) return wheel_probe(d,win);
    printf("\033[2J\033[H\033[41m    \033[0m");
    fflush(stdout);
    for (int pass = 0; pass < 2; ++pass) {
        int seen = 0;
        for (int i = 0; i < 100 && !seen; ++i) {
            nanosleep(&(struct timespec){0, 20000000}, NULL);
            seen = matches(d, win, pass ? "After" : "Before", pass ? 0x123456 : 0x080808);
        }
        if (!seen) return 4 + pass;
        if (!wait_class(d,win,pass ? "Termen.Override" : "Termen.Start")) return 11;
        printf("\033]176;%s\a",pass ? "" : "Termen.Override");
        fflush(stdout);
        if (!wait_class(d,win,pass ? "Termen.After" : "Termen.Override")) return 12;
        if (!pass) {
            if (!save("theme.lua", "require('termen').set('main.app-id','Termen.After');require('termen').set('main.title','After');"
                                  "require('termen').set('colors.background','123456');")) return 6;
        } else if (!save("theme.lua", "require('termen').set('main.title','Broken');error('bad theme');"))
            return 7;
        if (!reload(d,win,XK_F5)) return 8;
    }
    /* The resize is queued after the second reload. A repaint at the new
       width confirms that the terminal event loop has resumed. */
    XResizeWindow(d, win, 1100, 500);
    XFlush(d);
    for (int i = 0; i < 100; ++i) {
        nanosleep(&(struct timespec){0, 20000000}, NULL);
        struct winsize size;
        if (ioctl(STDIN_FILENO, TIOCGWINSZ, &size) || size.ws_col == 93) continue;
        XImage *edge = XGetImage(d, win, 1098, 498, 1, 1, AllPlanes, ZPixmap);
        if (!edge) return 9;
        int painted = XGetPixel(edge, 0, 0) == 0x123456;
        XDestroyImage(edge);
        if (painted && matches(d, win, "After", 0x123456)) {
            if (!save("theme.lua","require('termen').set('main.title','Cleared');require('termen').set('colors.background','123456');") ||
                !reload(d,win,XK_F5)) return 13;
            for (int j=0;j<100 && !matches(d,win,"Cleared",0x123456);++j)
                nanosleep(&(struct timespec){0,20000000},NULL);
            XClassHint hint={0};
            if (!matches(d,win,"Cleared",0x123456) || XGetClassHint(d,win,&hint)) return 14;
            XCloseDisplay(d);
            return 0;
        }
    }
    return 10;
}

int main(int argc, char **argv)
{
    if (argc==3 && !strcmp(argv[1],"--url-probe"))
        return strcmp(argv[2],"https://termen.invalid") || !save("url.result",argv[2]);
    if (argc == 1) return probe(0);
    if (argc == 2 && !strcmp(argv[1],"wheel-child")) return probe(1);
    if (argc==2 && !strcmp(argv[1],"dpi-child")) return probe(2);
    int dpi=argc==3 && !strcmp(argv[2],"dpi");
    int wheel = argc == 3 && !strcmp(argv[2],"wheel");
    char folder[] = "/tmp/termen-reload-XXXXXX";
    if (!mkdtemp(folder) || chdir(folder)) return 11;
    if (dpi && !dpi_config(0)) return 79;
    char app[4096];
    snprintf(app,sizeof app,"local t=require('termen') local c=t.module.load([=[%s]=]) t.module.load('./theme.lua') "
             "c.main.title=nil c.colors.background=nil return c",argv[2]);
    if (!save("app.lua",app) ||
        !save("theme.lua", "require('termen').set('main.app-id','Termen.Start');require('termen').set('main.title','Before');"
                          "require('termen').set('colors.background','080808');")) return 12;
    const char *overlay=getenv("TERMOLE_TEST_OSC_OVERLAYS") ? "" :
        "jump_labels='282c34 f6c982',search_box_match='102030 405060',"
        "search_box_no_match='ffffff ab2345',scrollback_indicator='ffffff ff00ff',";
    char counter[128];
    snprintf(counter,sizeof counter,"%s/runs",folder);
    if (wheel && setenv("TERMOLE_PIPE_COUNTER",counter,1)) return 125;
    char settings[6144];
    int size=snprintf(settings,sizeof settings,"require('termen').module.load('./app.lua') local c={ main = { shell = 'pwd > spawned.cwd', font_size_adjustment = '6px' }, bell = { system = false, visual = true, command_focused = true, command = 'printf bell >> bell.result' }, desktop_notifications = { inhibit_when_focused = false }, scrollback = { lines = 2, indicator_format = 'percentage' }, cursor = { style = 'hollow', blink = false, blink_rate = 250, unfocused_style = 'unchanged', beam_thickness = '1px' }, colors = { %sflash = 'ff8800', flash_alpha = 1, background = '282c34', regular2 = '15a23b', cursor = '282c34 ffffff' }, mouse = { hide_when_typing = true, alternate_scroll_mode = false }, environment = { TERMOLE_PIPE_CHECK = '中文=ok' }, key_bindings = { pipe_visible = '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.0; exit 7] F1', pipe_scrollback = { '[false] F12', '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.1; exit 7] F2' }, pipe_selected = '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.2; exit 7] F3', pipe_command_output = '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.3; exit 7] F4', show_urls_copy = 'F9', color_theme_toggle = 'F8 Control+Shift+t', reload_config = 'Control+Shift+F6', noop = 'Control+Shift+F5' }, mouse_bindings = { pipe_scrollback = '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.4; exit 7] Control+BTN_EXTRA', pipe_selected = { '[false] BTN_EXTRA', '[printf x >> \"$TERMOLE_PIPE_COUNTER\"; test \"$TERMOLE_PIPE_CHECK\" = 中文=ok && cat > probe.2; exit 7] Control+BTN_SIDE-2' } }, colors_light = { background = 'f7f4ed' }, url = { launch = '\"%s\" --url-probe ${url}' } }",overlay,argv[0]);
    if (wheel && getenv("TERMOLE_TEST_OSC_OVERLAYS")) {
        if (size<0 || (size_t)size>=sizeof settings ||
            !save("launcher.lua","local t=require('termen') local q=t.app.request() local ok=false "
                  "assert(q.type=='launcher' and q.preview:find('--url-probe',1,true) and "
                  "q.preview:find('https://termen.invalid',1,true)) "
                  "t.tty.on_key(function(k) if k=='Escape' then t.app.exit(1) elseif k=='Tab' then ok=true "
                  "elseif k=='Enter' then t.app.exit(ok and 0 or 1) end end)")) return 129;
        size+=snprintf(settings+size,sizeof settings-size," c.tui={launcher='launcher.lua'} ");
    }
    if (wheel && (mkdir("pipe 目录",0700) || setenv("TERMOLE_PIPE_CHECK","parent",1))) return 125;
    if (wheel && (size<0 || (size_t)size>=sizeof settings || (size_t)size+10>=sizeof settings || !save("wheel.lua",strcat(settings," return c")))) return 19;
    if (wheel && !save("app.lua",
        "local t=require('termen') local started,ended,bell,notice,joined=false,false,false,false,false "
        "t.on('commandStart',function(s,e) started=e.command=='echo ok' end) "
        "t.on('commandEnd',function(s,e) ended=started and e.exit_code==-9 and e.error==nil end) "
        "t.on('bell',function() bell=true end) "
        "t.on('notification',function(s,e) if e.title=='job' then notice=e.body=='done' s:send('Y') "
        "elseif e.title=='suppressed' then s:send('X') "
        "else joined=notice and e.title=='build' and e.app_name=='工具' and e.body=='中文' end end) "
        "t.keymap.set('F6',function(s) s:select_block(4,22,5,22) end) "
        "t.keymap.set('F7',function(s) s:select() end) "
        "t.command.create('test.input',function() t.session.current():send(not ended and '!' or not bell and 'B' "
        "or not notice and 'N' or not joined and 'K' or 'J') end) "
        "t.keymap.set('Shift+Control+j','test.input') "
        "t.set('cursor.blink',false) t.on('reload',function(s,e) "
        "s:select_block(2,3,0,3) local selected=s:selection() s:select() "
        "if e.cols>0 and e.rows>0 and selected=='dir' and s:text():find('dir/file:abc',1,true) and "
        "s:selection()==nil then s:send(s:text('output')) else s:send('!') end end) return true")) return 42;
    pid_t child = fork();
    if (child == 0) {
        if (dpi) execl(argv[1],argv[1],"-c","dpi.lua","-e",argv[0],"dpi-child",(char *)NULL);
        else if (wheel) execl(argv[1],argv[1],"-c","wheel.lua","-o","pad=0x0","-e",argv[0],"wheel-child",(char *)NULL);
        else execl(argv[1], argv[1], "-c", "app.lua", "-e", argv[0], (char *)NULL);
        _exit(127);
    }
    int status;
    int ok = child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status);
    if (ok && WEXITSTATUS(status)) fprintf(stderr,"reload probe exit %d\n",WEXITSTATUS(status));
    if (wheel) {
        FILE *result=fopen("bell.result","rb");
        char received[8]={0};
        if (!result || fread(received,1,sizeof received,result)!=4 || memcmp(received,"bell",4)) {
            fputs("bell probe did not run exactly once\n",stderr);
            ok=0;
        }
        if (result) fclose(result);
        unlink("bell.result");
        if (unlink("url.result")) { fputs("missing URL handler result\n",stderr); ok=0; }
        unlink("工作 目录/spawned.cwd");
        rmdir("工作 目录");
        unlink("spawned.cwd");
        FILE *runs=fopen(counter,"rb");
        char marks[6];
        if (!runs || fread(marks,1,sizeof marks,runs)!=5) {
            fputs("expected exactly five pipe receivers\n",stderr);
            ok=0;
        }
        if (runs) fclose(runs);
        FILE *pending=fopen("wheel.stderr","r");
        if (pending) {
            char line[512];
            while (!ok && fgets(line,sizeof line,pending)) fputs(line,stderr);
            fclose(pending);
            unlink("wheel.stderr");
        }
        unlink(counter);
        if (rmdir("pipe 目录")) ok=0;
        unlink("launcher.lua");
        unlink("wheel.lua");
    }
    if (dpi) unlink("dpi.lua");
    unlink("app.lua");
    unlink("theme.lua");
    if (chdir("/")) return 14;
    rmdir(folder);
    return ok ? WEXITSTATUS(status) : 13;
}
