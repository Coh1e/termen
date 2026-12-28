#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "latency_block.h"

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000.0+t.tv_nsec/1e6;
}

static int child(int check_grid)
{
    struct winsize grid={0};
    if (check_grid && (ioctl(STDIN_FILENO,TIOCGWINSZ,&grid) ||
                       grid.ws_col!=80 || grid.ws_row!=24)) return 8;
    struct termios mode;
    if (tcgetattr(0,&mode)) return 2;
    mode.c_lflag &= ~(ICANON|ECHO);
    mode.c_cc[VMIN]=1;
    mode.c_cc[VTIME]=0;
    if (tcsetattr(0,TCSANOW,&mode)) return 3;
    char key=0;
    printf("\033[?25l");
    for (int i=0;i<=22;++i) {
        const char *rgb=key=='a' ? "220;30;55" : key=='b' ? "30;220;55" : "30;55;220";
        printf("\033[H\033[0m\033[48;2;%smT21 %s\033[38;2;%sm",rgb,
               key=='a' ? "FRAME A" : key=='b' ? "FRAME B" : "READY",rgb);
        for (int row=2;row<=8;++row) printf("\033[%d;1HXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX",row);
        fflush(stdout);
        char expected=i<20 ? (i%2 ? 'b' : 'a') : "fgq"[i-20];
        if (read(0,&key,1)!=1) return 9;
        if (key!=expected) return 4;
        if (key=='f' || key=='g') {
            mode.c_oflag &= ~OPOST;
            if (tcsetattr(0,TCSANOW,&mode)) return 5;
            latency_block block;
            fill_latency_block(block);
            for (int j=0;j<100;++j)
                if (write(1,block,sizeof block)!=(ssize_t)sizeof block) return 6;
            key=key=='f' ? 'a' : 'b';
        }
    }
    return 0;
}

static int compare(const void *a,const void *b)
{
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}

static int key(Display *d,Window w,KeySym sym)
{
    XEvent e={0};
    e.xkey.window=w;
    e.xkey.root=DefaultRootWindow(d);
    e.xkey.same_screen=True;
    e.xkey.type=KeyPress;
    e.xkey.keycode=XKeysymToKeycode(d,sym);
    if (!XSendEvent(d,w,False,KeyPressMask,&e)) return 0;
    e.xkey.type=KeyRelease;
    int ok=XSendEvent(d,w,False,KeyReleaseMask,&e);
    XFlush(d);
    return ok;
}

// A closing client can invalidate a pending read. Preserve its exit status
// instead of letting Xlib terminate the probe before waitpid.
static int window_gone;
static int report_x_error(Display *d,XErrorEvent *e)
{
    (void)d;
    fprintf(stderr,"X error=%u request=%u resource=%lu\n",e->error_code,e->request_code,e->resourceid);
    window_gone=1;
    return 0;
}

static int hardware_ready(Display *d,Window w,const char *adapter,int wait)
{
    Atom atom=XInternAtom(d,"_TERMOLE_TEST_GL_RENDERER",False);
    double end=now()+5000;
    do {
        unsigned char *value=NULL;
        Atom type;
        int format;
        unsigned long count,rest;
        int rc=XGetWindowProperty(d,w,atom,0,256,False,XA_STRING,&type,&format,&count,&rest,&value);
        int present=rc==Success && type==XA_STRING && format==8 && value && count && !rest;
        int match=present && strstr((const char *)value,adapter);
        if (present && wait) printf("renderer=%s\n",value);
        if (value) XFree(value);
        if (!wait || present || window_gone) return match;
        nanosleep(&(struct timespec){0,2000000},NULL);
    } while (now()<end);
    return 0;
}

static int frame(Display *d,Window w,unsigned long rgb,double *read_ms)
{
    double end=now()+5000;
    do {
        double read_start=read_ms ? now() : 0;
        XImage *line=XGetImage(d,w,80,80,161,1,AllPlanes,ZPixmap);
        if (!line || window_gone) {
            if (line) XDestroyImage(line);
            return 0;
        }
        int ok=1;
        unsigned long pixel=rgb | (line->depth==32 ? 0xff000000ul : 0);
        for (int x=0;x<=160;x+=80) if (XGetPixel(line,x,0)!=pixel) ok=0;
        XDestroyImage(line);
        if (read_ms) *read_ms+=now()-read_start;
        if (ok) return 1;
        nanosleep(&(struct timespec){0,2000000},NULL);
    } while (now()<end);
    return 0;
}

// WSLg reparents clients without advertising _NET_CLIENT_LIST. Match the
// unique probe title and never direct keys to the focused window by default.
static Window find_window(Display *d,Window parent,const char *title,int depth)
{
    Window root,owner,*children=NULL,found=None;
    unsigned count=0;
    if (!XQueryTree(d,parent,&root,&owner,&children,&count)) return None;
    while (count && !found) {
        Window id=children[--count];
        char *name=NULL;
        XWindowAttributes a;
        if (XFetchName(d,id,&name) && name && !strcmp(name,title) &&
            XGetWindowAttributes(d,id,&a) && a.map_state==IsViewable) found=id;
        if (name) XFree(name);
        if (!found && depth>1) found=find_window(d,id,title,depth-1);
    }
    if (children) XFree(children);
    return found;
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--child")) return child(0);
    if (argc==2 && !strcmp(argv[1],"--grid-child")) return child(1);
    const char *adapter=argc==5 && !strcmp(argv[3],"--hybrid-80x24") && *argv[4] ? argv[4] : NULL;
    int live=adapter || (argc==4 && !strcmp(argv[3],"--live-80x24"));
    if (!live && (argc!=3 || !getenv("TERMOLE_TEST_PRIVATE_XVFB"))) return 5;
    char title[100];
    snprintf(title,sizeof title,"main.title=Termole-T21-%ld-%lld",(long)getpid(),(long long)(now()*1000));
    double start=now();
    pid_t pid=fork();
    if (!pid) {
        if (live)
            execl(argv[1],argv[1],"-c",argv[2],"-o",title,"-o","main.initial-window-size-chars=80x24",
                  "-e",argv[0],"--grid-child",(char *)NULL);
        else execl(argv[1],argv[1],"-c",argv[2],"-e",argv[0],"--child",(char *)NULL);
        _exit(127);
    }
    if (pid<0) return 6;
    Display *d=XOpenDisplay(NULL);
    if (!d) { kill(pid,SIGTERM); waitpid(pid,NULL,0); return 7; }
    Window w=None,root,parent,*windows=NULL;
    unsigned count;
    while (!w && now()-start<5000) {
        if (live) {
            w=find_window(d,DefaultRootWindow(d),title+strlen("main.title="),3);
            if (!w) nanosleep(&(struct timespec){0,2000000},NULL);
            continue;
        }
        if (!XQueryTree(d,DefaultRootWindow(d),&root,&parent,&windows,&count)) break;
        if (count==1) {
            XWindowAttributes a;
            if (XGetWindowAttributes(d,windows[0],&a) && a.map_state==IsViewable) w=windows[0];
        }
        if (windows) XFree(windows);
        if (!w) nanosleep(&(struct timespec){0,2000000},NULL);
    }
    XSetErrorHandler(report_x_error);
    int ok=w && frame(d,w,0x1e37dc,NULL);
    double observed=now();
    printf("startup_to_observed_frame_ms=%.3f ready=%d\n",observed-start,ok);
    RECORD_OBSERVATION(0,start,observed,ok);
    if (ok && adapter) {
        ok=hardware_ready(d,w,adapter,1) && frame(d,w,0x1e37dc,NULL);
        printf("first_hardware_ms=%.3f ready=%d\n",now()-start,ok);
    }
    double samples[20];
    for (int i=0;ok && i<20;++i) {
        double begin=now();
        ok=key(d,w,i%2 ? XK_b : XK_a) && frame(d,w,i%2 ? 0x1edc37 : 0xdc1e37,NULL);
        samples[i]=now()-begin;
        RECORD_OBSERVATION(i+1,begin,begin+samples[i],ok);
        printf("frame_sample=%d input_to_observed_frame_ms=%.3f observed=%d\n",i,samples[i],ok);
    }
    if (ok) {
        qsort(samples,20,sizeof(double),compare);
        printf("frame_min_ms=%.3f frame_median_ms=%.3f frame_p95_ms=%.3f frame_max_ms=%.3f\n",
               samples[0],(samples[9]+samples[10])/2,samples[18],samples[19]);
        sleep(1);
        for (int i=0;ok && i<2;++i) {
            double read_ms=0,begin=now();
            ok=key(d,w,i ? XK_g : XK_f) && frame(d,w,i ? 0x1edc37 : 0xdc1e37,&read_ms);
            observed=now();
            printf("batch=%d rows=10000 elapsed_ms=%.3f read_ms=%.3f observed=%d\n",
                   i,observed-begin,read_ms,ok);
            RECORD_OBSERVATION(21+i,begin,observed,ok);
        }
        if (ok && adapter) ok=hardware_ready(d,w,adapter,0);
        if (ok) ok=key(d,w,XK_q);
    }
    XCloseDisplay(d);
    int status=0;
    pid_t ended=0;
    if (window_gone) {
        for (int i=0;i<100 && !(ended=waitpid(pid,&status,WNOHANG));++i)
            nanosleep(&(struct timespec){0,10000000},NULL);
        ok=0;
    }
    if (!ended && !ok) kill(pid,SIGTERM);
    if (!ended) ended=waitpid(pid,&status,0);
    if (ended==pid && ok && WIFEXITED(status) && !WEXITSTATUS(status)) return 0;
    fprintf(stderr,"client_exit=%d signal=%d\n",WIFEXITED(status) ? WEXITSTATUS(status) : -1,
            WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    return 9;
}
