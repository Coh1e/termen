#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* Runs as the child of Termole on an isolated Xvfb display. */
static void put32(unsigned char *p,uint32_t value)
{
    for (int i=0;i<4;i++) p[i]=(unsigned char)(value>>(8*i));
}

/* Reuse the v0.1.1 SDL probe's input and channel thresholds on X11. */
static int legacy_render(Display *display,Window window)
{
    fputs("\033[48;2;220;30;30mSDL PIXEL PROBE\033[0m",stdout);
    fflush(stdout);
    for (int attempt=0;attempt<80;attempt++) {
        nanosleep(&(struct timespec){0,50000000},NULL);
        XWindowAttributes a;
        if (!XGetWindowAttributes(display,window,&a) || a.width>4096 || a.height>4096) return 1;
        XImage *image=XGetImage(display,window,0,0,a.width,a.height,AllPlanes,ZPixmap);
        if (!image) return 2;
        unsigned red=0,ink=0;
        for (int y=0;y<a.height;y++) for (int x=0;x<a.width;x++) {
            unsigned p=XGetPixel(image,x,y),r=(p>>16)&255,g=(p>>8)&255,b=p&255;
            red+=r>160 && g<90 && b<90;
            ink+=r>190 && g>190 && b>190;
        }
        if (red>=100 && ink>=100) {
            unsigned char header[54]={'B','M',[10]=54,[14]=40,[26]=1,[28]=32};
            put32(header+2,54+4*a.width*a.height);
            put32(header+18,a.width);
            put32(header+22,a.height);
            FILE *file=fopen("termole-render.bmp","wb");
            int ok=file && fwrite(header,sizeof header,1,file)==1;
            unsigned char row[4096*4];
            for (int y=a.height-1;ok && y>=0;y--) {
                for (int x=0;x<a.width;x++) put32(row+4*x,XGetPixel(image,x,y)|0xff000000u);
                ok=fwrite(row,4*a.width,1,file)==1;
            }
            XDestroyImage(image);
            if (file && fclose(file)) ok=0;
            return ok ? 0 : 3;
        }
        XDestroyImage(image);
    }
    return 4;
}

static int expect_title(Display *display, Window window, const char *expected, int locked)
{
    for (int i = 0; i < 50; ++i) {
        nanosleep(&(struct timespec){0, 20000000}, NULL);
        char *name = NULL;
        if (!XFetchName(display, window, &name)) return 0;
        int matches = !strcmp(name, expected);
        XFree(name);
        if (matches && !locked) return 1;
        if (!matches && locked) return 0;
    }
    return locked;
}

static XImage *wait_pixel(Display *d,Window w,int width,int height,int x,int y,unsigned color)
{
    for (int i=0;i<100;++i) {
        nanosleep(&(struct timespec){0,20000000},NULL);
        XImage *image=XGetImage(d,w,0,0,width,height,AllPlanes,ZPixmap);
        if (!image) break;
        if ((XGetPixel(image,x,y)&0xffffff)==color) return image;
        XDestroyImage(image);
    }
    return NULL;
}

static int damage(Display *d,Window w)
{
    XWindowAttributes a;
    if (!XGetWindowAttributes(d,w,&a)) return 31;
    int width=a.width,height=a.height,mid=height/2;
    fputs("\033[?25l\033[14;1H\033[48;2;170;51;68m     \033[m",stdout);
    fflush(stdout);
    XImage *before=wait_pixel(d,w,width,height,2,mid,0xaa3344);
    if (!before) return 32;
    // Paint a sentinel outside the changed band. A full upload erases it.
    GC gc=XCreateGC(d,w,0,NULL);
    XSetForeground(d,gc,0x00ff00);
    XDrawPoint(d,w,gc,2,2);
    XFreeGC(d,gc);
    XSync(d,False);
    fputs("\033[14;1H\033[48;2;17;85;153m     \033[m",stdout);
    fflush(stdout);
    XImage *partial=wait_pixel(d,w,width,height,2,mid,0x115599);
    if (!partial) return 33;
    if ((XGetPixel(partial,2,2)&0xffffff)!=0x00ff00) return 34;
    // XGetPixel strips the high padding byte of depth-24 GLX images.
    // Restore the sentinel's exact storage before comparing every byte.
    if (partial->bits_per_pixel==32 && before->bits_per_pixel==32)
        memcpy(partial->data+2*partial->bytes_per_line+8,before->data+2*before->bytes_per_line+8,4);
    else XPutPixel(partial,2,2,XGetPixel(before,2,2));
    XDestroyImage(before);
    // Expose must restore unchanged cells even with no new PTY bytes.
    XClearArea(d,w,0,0,0,0,True);
    XFlush(d);
    XImage *restored=wait_pixel(d,w,width,height,2,mid,0x115599);
    if (!restored) return 35;
    int ok=partial->bytes_per_line==restored->bytes_per_line &&
        !memcmp(partial->data,restored->data,(size_t)height*partial->bytes_per_line);
    XDestroyImage(partial);
    XDestroyImage(restored);
    return ok ? 0 : 36;
}

int main(int argc, char **argv)
{
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return 1;
    struct winsize size;
    int pixels=argc==2 && !strcmp(argv[1],"client");
    int fetch=argc==2 && (!strcmp(argv[1],"fetch-replay") || !strcmp(argv[1],"fetch-cjk"));
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &size) ||
        (!pixels && (size.ws_col != (fetch ? 40 : 93) || size.ws_row != (fetch ? 8 : 27)))) return 7;
    Display *display = XOpenDisplay(NULL);
    if (!display) return 2;
    const int timer = argc==2 && !strcmp(argv[1],"timer");
    Window root = DefaultRootWindow(display), parent, *children = NULL, window = None;
    unsigned count = 0;
    if (!XQueryTree(display, root, &root, &parent, &children, &count)) return 3;
    for (unsigned i = 0; i < count; ++i) {
        char *name = NULL;
        if (XFetchName(display, children[i], &name)) {
            if (((timer || fetch) && count==1) || strcmp(name, "Termole configuration test") == 0) window = children[i];
            XFree(name);
        }
    }
    XFree(children);
    if (!window) return 4;
    if (argc==2 && !strcmp(argv[1],"damage")) {
        int result=damage(display,window);
        XCloseDisplay(display);
        return result;
    }
    if (argc==2 && !strcmp(argv[1],"legacy-render")) {
        int result=legacy_render(display,window);
        XCloseDisplay(display);
        return result;
    }
    if (argc==2 && (!strcmp(argv[1],"hidden") || !strcmp(argv[1],"undecorated"))) {
        Atom hints=XInternAtom(display,"_MOTIF_WM_HINTS",False);
        Atom state=XInternAtom(display,"_NET_WM_STATE",False);
        for (int phase=0;phase<2;phase++) {
            int matched=0;
            for (int i=0;i<100;i++) {
                unsigned char *data=NULL;
                Atom type;
                int format;
                unsigned long count,rest;
                if (XGetWindowProperty(display,window,hints,0,5,False,hints,&type,&format,&count,&rest,&data)!=Success)
                    return 24;
                unsigned long *v=(unsigned long *)data;
                matched=phase && !strcmp(argv[1],"hidden") ? type==None :
                    type==hints && format==32 && count==5 && v[0]==2 && !v[2];
                if (data) XFree(data);
                if (matched) break;
                nanosleep(&(struct timespec){0,10000000},NULL);
            }
            if (!matched) return 25+phase;
            if (!phase) XDeleteProperty(display,window,state);
        }
        return 0;
    }
    if (argc==2 && (!strcmp(argv[1],"fullscreen") || !strcmp(argv[1],"maximized"))) {
        int full=!strcmp(argv[1],"fullscreen");
        Atom state=XInternAtom(display,"_NET_WM_STATE",False);
        Atom fs=XInternAtom(display,"_NET_WM_STATE_FULLSCREEN",False);
        Atom type;
        int format;
        unsigned long n,rest;
        unsigned char *bytes=NULL;
        if (XGetWindowProperty(display,window,state,0,3,False,XA_ATOM,&type,&format,&n,&rest,&bytes)
            !=Success || type!=XA_ATOM || format!=32 || rest || n!=(full ? 1 : 2)) return 20;
        Atom *values=(Atom *)bytes;
        int valid=full ? values[0]==fs :
            values[0]==XInternAtom(display,"_NET_WM_STATE_MAXIMIZED_HORZ",False) &&
            values[1]==XInternAtom(display,"_NET_WM_STATE_MAXIMIZED_VERT",False);
        XFree(bytes);
        if (!valid) return 21;
        XSelectInput(display,root,SubstructureNotifyMask);
        XEvent key={0};
        key.xkey=(XKeyEvent){.type=KeyPress,.window=window,.display=display,.root=root,
            .keycode=XKeysymToKeycode(display,XK_F9),.same_screen=True};
        XSendEvent(display,window,False,KeyPressMask,&key);
        XFlush(display);
        for (int i=0;i<100;i++) {
            XEvent event;
            if (XCheckTypedEvent(display,ClientMessage,&event)) {
                XClientMessageEvent *m=&event.xclient;
                return m->window==window && m->message_type==state && m->format==32 &&
                    m->data.l[0]==2 && m->data.l[1]==(long)fs && m->data.l[3]==1 ? 0 : 22;
            }
            nanosleep(&(struct timespec){0,10000000},NULL);
        }
        return 23;
    }
    if (fetch) {
        /* fastfetch 2.72.0 --config tests/fastfetch.jsonc --pipe false */
        printf("\033[m\033[m\033[1m\033[33mOS\033[m\033[m  \033[mWindows 11 专业版!\033[m\n"
               "\033[m\033[1m\033[32mCPU\033[m\033[m  \033[mTest\033[m\n");
        fflush(stdout);
        XWindowAttributes attr;
        if (!XGetWindowAttributes(display,window,&attr)) return 26;
        int cw=(attr.width-16)/40, ch=(attr.height-16)/8;
        if (cw<1 || ch<1) return 27;
        for (int i=0;i<100;i++) {
            nanosleep(&(struct timespec){0,20000000},NULL);
            XImage *image=XGetImage(display,window,0,0,8+23*cw,8+2*ch,AllPlanes,ZPixmap);
            if (!image) return 28;
            int label[2]={0}, glyphs=0, pad=1;
            unsigned shapes[3]={0};
            for (int y=0;y<image->height;y++) for (int x=0;x<image->width;x++) {
                unsigned long c=XGetPixel(image,x,y);
                if (x<8 || y<8) { if (c!=0x282c34) pad=0; continue; }
                int col=(x-8)/cw, row=(y-8)/ch;
                if (col<2+row && c==(row ? 0x12f084 : 0xf0bb12)) ++label[row];
                if (!row && col>=15 && col<21) {
                    unsigned *hash=&shapes[(col-15)/2];
                    *hash=(*hash ^ (unsigned)c)*16777619u;
                }
                if (!row && col>=15 && col<=21 && (c&0x808080)==0x808080)
                    glyphs |= 1<<((col-15)/2);
            }
            XDestroyImage(image);
            if (pad && label[0] && label[1] && glyphs==15) {
                fprintf(stderr,"CJK shapes: %08x %08x %08x, cell=%dx%d\n",shapes[0],shapes[1],shapes[2],cw,ch);
                XCloseDisplay(display);
                if (!strcmp(argv[1],"fetch-cjk") &&
                    (shapes[0]==shapes[1] || shapes[1]==shapes[2] || shapes[0]==shapes[2])) return 30;
                return 0;
            }
            if (!i || i==99) fprintf(stderr,"pad=%d labels=%d,%d glyphs=%d\n",pad,label[0],label[1],glyphs);
        }
        return 29;
    }
    if (argc==2 && !strcmp(argv[1],"sixel")) {
        printf("\033[?25l\033[2J\033[H\033P7;1q#15!4~$#3@\033\\");
        fflush(stdout);
        for (int i=0;i<100;i++) {
            nanosleep(&(struct timespec){0,20000000},NULL);
            XImage *image=XGetImage(display,window,0,0,12,12,AllPlanes,ZPixmap);
            if (!image) return 24;
            int ok=XGetPixel(image,1,3)==0x33cc33 && XGetPixel(image,4,8)==0xab1256 &&
                   XGetPixel(image,5,8)==0x123456 && XGetPixel(image,1,9)==0x123456;
            XDestroyImage(image);
            if (ok) { XCloseDisplay(display); return 0; }
        }
        return 25;
    }
    if (argc==2 && !strcmp(argv[1],"opacity")) {
        XWindowAttributes a;
        XSizeHints hints;
        long flags;
        if (!XGetWindowAttributes(display,window,&a) || a.depth!=32 ||
            !XGetWMNormalHints(display,window,&hints,&flags) || hints.width_inc<1) return 41;
        int cw=hints.width_inc;
        printf("\033[?25l\033[H\033[48;2;18;52;86m \033[48;2;255;0;0m \033[0m ");
        fflush(stdout);
        for (int stage=0;stage<3;stage++) {
            if (stage) {
                printf("%s",stage==1 ? "\033]11;[0]#123456\a" : "\033]111\a");
                fflush(stdout);
            }
            int ok=0;
            for (int i=0;i<100 && !ok;i++) {
                nanosleep(&(struct timespec){0,20000000},NULL);
                XImage *image=XGetImage(display,window,0,0,3*cw,2,AllPlanes,ZPixmap);
                if (!image) return 42;
                unsigned long bg=stage==1 ? 0 : 0x80091a2b;
                ok=XGetPixel(image,0,0)==bg && XGetPixel(image,cw,0)==0xffff0000 &&
                   XGetPixel(image,2*cw,0)==bg;
                if (!ok && i==99) fprintf(stderr,"alpha stage %d: %lx %lx %lx\n",stage,
                    XGetPixel(image,0,0),XGetPixel(image,cw,0),XGetPixel(image,2*cw,0));
                XDestroyImage(image);
            }
            if (!ok) return 43+stage;
        }
        XCloseDisplay(display);
        return 0;
    }
    if (pixels) {
        XSizeHints hints;
        XWindowAttributes attrs;
        long supplied;
        int ok=XGetWMNormalHints(display,window,&hints,&supplied) &&
            (hints.flags & PResizeInc) && hints.width_inc>0 && hints.height_inc>0 &&
            XGetWindowAttributes(display,window,&attrs) && attrs.width==720 && attrs.height==400 &&
            size.ws_col==713/hints.width_inc && size.ws_row==389/hints.height_inc;
        XCloseDisplay(display);
        return ok ? 0 : 19;
    }
    int b=argc==2 && !strcmp(argv[1],"border") ? 3 : 0;
    if (b || (argc == 2 && !strcmp(argv[1], "padding"))) {
        XSizeHints hints;
        XWindowAttributes attrs;
        long supplied;
        if (!XGetWMNormalHints(display, window, &hints, &supplied) ||
            !(hints.flags & PResizeInc) || hints.base_width!=7+2*b || hints.base_height!=11+2*b ||
            !XGetWindowAttributes(display, window, &attrs) ||
            attrs.width!=93*hints.width_inc+7+2*b || attrs.height!=27*hints.height_inc+11+2*b) return 13;
        XResizeWindow(display, window, attrs.width+4, attrs.height+6);
        XFlush(display);
        printf("\033[?25l\033[H\033[48;2;255;0;0m  \033[0m");
        fflush(stdout);
        for (int i=0;i<100;++i) {
            nanosleep(&(struct timespec){0,20000000},NULL);
            XImage *image=XGetImage(display,window,0,0,12,12,AllPlanes,ZPixmap);
            if (!image) return 14;
            int aligned = XGetPixel(image,3+b,6+b)==0xff0000 &&
                          XGetPixel(image,2+b,6+b)==0x123456 && XGetPixel(image,3+b,5+b)==0x123456;
            for (int j=0;j<b;j++)
                aligned &= XGetPixel(image,j,8)==0x112233 && XGetPixel(image,8,j)==0x112233;
            XDestroyImage(image);
            if (aligned) {
                XResizeWindow(display,window,attrs.width+hints.width_inc,attrs.height+hints.height_inc);
                XSync(display,False);
                if (ioctl(STDIN_FILENO,TIOCGWINSZ,&size) || size.ws_col!=93 || size.ws_row!=27) return 16;
                for (int j=0;j<100;++j) {
                    nanosleep(&(struct timespec){0,20000000},NULL);
                    if (!ioctl(STDIN_FILENO,TIOCGWINSZ,&size) && size.ws_col==94 && size.ws_row==28) {
                        XCloseDisplay(display);
                        return 0;
                    }
                }
                return 17;
            }
        }
        return 15;
    }
    if (timer) {
        int ok=expect_title(display,window,"Timer active",0) &&
               expect_title(display,window,"Timer reloaded",0);
        XCloseDisplay(display);
        return ok ? 0 : 12;
    }
    int rgb30=argc==2 && !strcmp(argv[1],"rgb30");
    if (rgb30 && DefaultDepth(display,DefaultScreen(display))!=30) return 13;
    const int locked = argc == 2 && !strcmp(argv[1], "locked");
    printf("\033[22;2t\033]2;Nested program\a");
    fflush(stdout);
    if (!expect_title(display, window, locked ? "Termole configuration test" : "Nested program", locked)) return 8;
    printf("\033[23;2t");
    fflush(stdout);
    if (!expect_title(display, window, "Termole configuration test", 0)) return 9;
    printf("\033[2J\033[H\033[41;37mMMMM\033[0m");
    fflush(stdout);
    for (int i = 0; i < 100; ++i) {
        nanosleep(&(struct timespec){0, 20000000}, NULL);
        XImage *image = XGetImage(display, window, 0, 0, 100, 20, AllPlanes, ZPixmap);
        if (!image) return 5;
        int red = 0, white = 0, background = 0;
        for (int y = 0; y < 20; ++y) {
            for (int x = 0; x < 100; ++x) {
                unsigned long pixel = XGetPixel(image, x, y);
                if (rgb30) {
                    if (pixel==0x04834559) ++background;
                    if (pixel==0x33266599) ++red;
                    if ((pixel&1023)>542 && ((pixel>>10)&1023)>542) ++white;
                    continue;
                }
                if (pixel == 0x123456) ++background;
                if (pixel == 0xcc6666) ++red;
                if ((pixel & 255) > 135 && ((pixel >> 8) & 255) > 135) ++white;
            }
        }
        XDestroyImage(image);
        if (red > 50 && white > 10 && background > 50) {
            XCloseDisplay(display);
            return 0;
        }
    }
    return 6;
}
