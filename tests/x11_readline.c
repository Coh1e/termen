#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <string.h>
#include <termios.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static void delay(void)
{
    nanosleep(&(struct timespec){0, 20000000}, NULL);
}

static int send_event(Display *display, Window target, KeySym symbol, unsigned state, int type)
{
    XEvent event = {0};
    event.xkey.type = type;
    event.xkey.display = display;
    event.xkey.root = DefaultRootWindow(display);
    event.xkey.window = target;
    event.xkey.same_screen = True;
    event.xkey.state = state;
    event.xkey.keycode = XKeysymToKeycode(display, symbol);
    return event.xkey.keycode && XSendEvent(display, target, False, type == KeyPress ? KeyPressMask : KeyReleaseMask, &event);
}

static int send_key(Display *display, Window target, KeySym symbol, unsigned state)
{
    return send_event(display, target, symbol, state, KeyPress);
}

static void type_keys(Display *d,Window win,const char *s)
{
    for (;*s;++s) {
        KeySym sym=*s=='>' ? XK_period : *s=='\n' ? XK_Return :
                   *s==18 ? XK_r : *s==7 ? XK_g : (KeySym)*s;
        unsigned state=*s=='>' ? ShiftMask : (*s==18 || *s==7) ? ControlMask : 0;
        send_key(d,win,sym,state);
        send_event(d,win,sym,state,KeyRelease);
    }
    XFlush(d);
}

/* In canonical mode the tty can consume Ctrl+R as VREPRINT before ZLE
   takes over. Wait for the next editor instance, not a shell command. */
static int wait_zle(const char *path, int prompt)
{
    struct stat st;
    for (int i=0;i<50;++i) {
        if (!stat(path,&st) && st.st_size>=prompt) return 1;
        delay();
    }
    fprintf(stderr,"ZLE prompt %d not ready\n",prompt);
    return 0;
}

// Readline emits PS1 with the tty in editing mode. Sending Ctrl+R while
// Bash still owns a canonical tty can instead trigger the VREPRINT control.
static int wait_title(Display *d,Window win,const char *title)
{
    for (int i=0;i<100;i++) {
        char *name=NULL;
        if (XFetchName(d,win,&name)) {
            int ready=!strcmp(name,title);
            XFree(name);
            if (ready) return 1;
        }
        delay();
    }
    fprintf(stderr,"Missing terminal title %s\n",title);
    return 0;
}

static int wait_readline(Display *d,Window win,int prompt)
{
    char title[48];
    snprintf(title,sizeof title,"readline-%d",prompt);
    return wait_title(d,win,title);
}

enum { bulk_size = 1024 * 1024 };
static unsigned char pattern(size_t offset)
{
    return (unsigned char)"a中文b"[offset % 8];
}

static int incr_chunks(Display *d, Window target, Atom prop, Atom utf8)
{
    /* Odd chunk boundaries deliberately split UTF-8 code points. */
    unsigned char chunk[65533];
    for (size_t offset = 0; ; ) {
        XEvent event;
        int ready = 0;
        for (int j = 0; j < 50 && !ready; ++j) {
            delay();
            while (XCheckWindowEvent(d,target,PropertyChangeMask,&event))
                if (event.type == PropertyNotify && event.xproperty.atom == prop &&
                    event.xproperty.state == PropertyDelete) ready = 1;
        }
        if (!ready) return 0;
        size_t size = bulk_size - offset;
        if (size > sizeof chunk) size = sizeof chunk;
        for (size_t k = 0; k < size; ++k) chunk[k] = pattern(offset + k);
        XChangeProperty(d,target,prop,utf8,8,PropModeReplace,chunk,(int)size);
        XFlush(d);
        if (!size) return 1;
        offset += size;
    }
}

/* Own selections only on the private Xvfb display created for this test. */
static void paste_probe(Display *d, Window win)
{
    if (!getenv("TERMOLE_TEST_PRIVATE_XVFB")) return;
    Window owner = XCreateSimpleWindow(d, DefaultRootWindow(d),0,0,1,1,0,0,0);
    Atom clipboard = XInternAtom(d, "CLIPBOARD", False);
    Atom utf8 = XInternAtom(d, "UTF8_STRING", False);
    const char *texts[] = {"cancel\n","x\r\ny\033[201~","中文","!"};
    for (int i = 0; i < 6; ++i) {
        Atom selection = i < 2 || i >= 4 ? clipboard : XA_PRIMARY;
        XSetSelectionOwner(d, selection, owner, CurrentTime);
        if (i != 3) {
            KeySym key = i == 2 ? XK_Insert : XK_v;
            unsigned state = ShiftMask | (i == 2 ? 0 : ControlMask);
            send_key(d, win, key, state);
            send_event(d, win, key, state, KeyRelease);
        } else {
            XEvent click = {0};
            click.xbutton.type = ButtonPress;
            click.xbutton.window = win;
            click.xbutton.button = Button2;
            XSendEvent(d, win, False, ButtonPressMask, &click);
        }
        XFlush(d);
        XEvent request;
        int ready = 0;
        for (int j = 0; j < 40 && !ready; ++j) {
            delay();
            ready = XCheckTypedEvent(d, SelectionRequest, &request);
        }
        if (!ready || request.xselectionrequest.selection != selection ||
            request.xselectionrequest.target != utf8) break;
        Atom property = request.xselectionrequest.property;
        Window target = request.xselectionrequest.requestor;
        if (i >= 4) {
            unsigned long hint = i == 4 ? 16777217UL : bulk_size;
            XSelectInput(d,target,PropertyChangeMask);
            XChangeProperty(d,target,property,XInternAtom(d,"INCR",False),32,PropModeReplace,
                            (const unsigned char *)&hint,1);
        } else XChangeProperty(d, target, property, utf8, 8, PropModeReplace,
                        (const unsigned char *)texts[i], (int)strlen(texts[i]));
        XEvent reply = {0};
        reply.xselection = (XSelectionEvent){.type=SelectionNotify, .requestor=target,
            .selection=selection, .target=utf8, .property=property, .time=request.xselectionrequest.time};
        XSendEvent(d, target, False, 0, &reply);
        XFlush(d);
        if (i == 5 && !incr_chunks(d,target,property,utf8)) break;
        for (int j = 0; j < 5; ++j) delay();
        if (i == 1) {
            send_key(d,win,XK_Tab,0);
            send_event(d,win,XK_Tab,0,KeyRelease);
        }
        if (i < 2) {
            send_key(d,win,XK_Return,0);
            send_event(d,win,XK_Return,0,KeyRelease);
        }
    }
    XDestroyWindow(d,owner);
}

int main(int argc, char **argv)
{
    int compose = (argc == 4 && !strcmp(argv[3], "--compose")) ||
                  (argc == 2 && !strcmp(argv[1], "compose-child"));
    int layout = (argc == 4 && !strcmp(argv[3], "--layout")) ||
                 (argc == 2 && !strcmp(argv[1], "layout-child"));
    if (argc == 1 || ((layout || compose) && argc == 2)) {
        struct termios mode;
        if (tcgetattr(0, &mode)) return 8;
        cfmakeraw(&mode);
        if (tcsetattr(0, TCSANOW, &mode)) return 9;
        if (layout) {
            static const char enable[] = "\033[?1004h\033[>31u\033]2;layout-ready\a";
            if (write(1, enable, sizeof enable - 1) != sizeof enable - 1) return 10;
            static const char sequence[] = "\033[O\033[I\033[O\033[I\033[1092::97;;1092u\033[1092::97;1:3u"
                "\033[1092:1060:97;2;1060u\033[1092:1060:97;2:3u\033[97;;97u";
            for (size_t i = 0; i < sizeof sequence - 1; ++i) {
                char ch;
                if (read(0, &ch, 1) != 1 || ch != sequence[i]) {
                    fprintf(stderr, "layout byte %zu mismatch\n", i);
                    return 11;
                }
            }
            return 37;
        }
        struct winsize grid;
        if (ioctl(0,TIOCGWINSZ,&grid) || grid.ws_col!=93 || grid.ws_row!=27) return 60;
        static const char sizes[]="\033[16t\033[14t\033[?2048h\033[?2048l\033[14;2t\033[15t\033[19t";
        if (write(1,sizes,sizeof sizes-1)!=sizeof sizes-1) return 61;
        char reports[128]={0};
        int ends=0;
        for (size_t n=0; n+1<sizeof reports && ends<6; ++n) {
            if (read(0,reports+n,1)!=1) return 62;
            if (reports[n]=='t') ++ends;
        }
        unsigned h,w,ph,pw,r,c,rh,rw,ch,cw,mh,mw,mr,mc;
        if (ends!=6 || sscanf(reports,"\033[6;%u;%ut\033[4;%u;%ut\033[48;%u;%u;%u;%ut"
                              "\033[4;%u;%ut\033[5;%u;%ut\033[9;%u;%ut",
                              &h,&w,&ph,&pw,&r,&c,&rh,&rw,&ch,&cw,&mh,&mw,&mr,&mc)!=14 ||
            !h || !w || r!=grid.ws_row || c!=grid.ws_col || ph!=r*h || pw!=c*w ||
            rh!=ph || rw!=pw || ch<ph || cw<pw || !mh || !mw || mr!=mh/h || mc!=mw/w) return 63;
        Display *display=XOpenDisplay(NULL);
        if (!display || mw!=(unsigned)DisplayWidth(display,DefaultScreen(display)) ||
            mh!=(unsigned)DisplayHeight(display,DefaultScreen(display))) return 64;
        XCloseDisplay(display);
        static const char query[] = "\033[?1h\033[H©︎©️👩🏽‍💻!\033[6n\033[?2027$p\033=\033[?1035l\033]2;raw-ready\a";
        if (write(1, query, sizeof query - 1) != sizeof query - 1) return 10;
        static const char expected[] =
            "\033[1;7R\033[?2027;1$y"
            "\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f"
            "\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\0\x1b\x1c\x1d"
            "\033OP\033OQ\033OR\033OS\033[15~\033[17~\033[18~\033[19~\033[20~\033[21~\033[23~\033[24~"
            "\033[1;2P\033[1;2P\033[1;2Q\033[1;2Q\033[1;2R\033[1;2R\033[1;2S\033[1;2S"
            "\033[15;2~\033[15;2~\033[17;2~\033[17;2~\033[18;2~\033[18;2~\033[19;2~\033[19;2~"
            "\033[20;2~\033[20;2~\033[21;2~\033[21;2~\033[23;2~\033[23;2~\033[24;2~\033[24;2~"
            "\033[1;5D\033[Z\033OH\033OF\033OA\033OA\033x\033Or\033Ok\033OM\r\033O8o\033O8o.";
        for (size_t i = 0; i < sizeof expected - 1; ++i) {
            char ch;
            if (read(0, &ch, 1) != 1 || ch != expected[i]) return (int)i + 100;
        }
        const char *commands[] = {
            "\033[>4;2m\033]2;extended\a", "\033[>4n\033[?1036l\033]2;high-bit\a",
            "\033[?1034l\033]2;plain\a", "\033[?1036h\033]2;escape\a",
            "\033[>4;2m\033[>31u\033]2;kitty\a",
            "\033[<u\033[?1l\033]2;reset\a",
            "\033[?1049h\033[?1007h\033]2;wheel-down\a",
            "\033[?1h\033]2;wheel-up\a",
            "\033[?1007l\033]2;wheel-off\a",
            "\033[?1002;1006h\033]2;tracking\a",
            "\033[?1002;1006l\033[?1049l\033[?2004h\033]2;paste\a"
        };
        const char *responses[] = {"\033[27;5;97~\033[27;5;9~\033[27;2;65~!\033[27;4;33~", "\xc3\xa1", "a", "\033a",
                                   "\033[98;5u\033[98;5:2u\033[98;5:3u\033[98:66;2;66u"
                                   "\033[57441;2u\033[57441;1:3u\033[13~\033[13;1:3~\033[57402;129;51u\033[57402;129:3u", "\033[A",
                                   "\033[B\033[B\033[B", "\033OA\033OA\033OA", ".",
                                   "\033[<0;1;1M\033[<32;1;1M\033[<0;1;1m\033[<64;1;1M",
                                   "\033[200~x\ny[201~\033[201~\033[200~中文\033[201~\033[200~!\033[201~"};
        if (compose) responses[0]="\033[27;5;97~\033[27;5;9~\033[27;2;65~!\033[27;4;33~aa🙂\033[27;2;90~";
        for (int i = 0; i < 11; ++i) {
            size_t size = strlen(commands[i]);
            if (write(1, commands[i], size) != (ssize_t)size) return 11;
            for (const char *p = responses[i]; *p; ++p) {
                char ch=0;
                if (read(0, &ch, 1) != 1 || ch != *p) {
                    fprintf(stderr,"\033]2;Mismatch stage %d byte %td expected %02x got %02x\a",
                            i,p-responses[i],(unsigned char)*p,(unsigned char)ch);
                    for (int k=0;k<10;k++) delay();
                    return 12 + i;
                }
            }
        }
        unsigned char bytes[8192];
        for (size_t pos = 0; pos < bulk_size + 12;) {
            ssize_t n = read(0,bytes,sizeof bytes);
            if (n < 1) return 23;
            for (ssize_t j = 0; j < n; ++j, ++pos) {
                if (pos >= bulk_size + 12) return 24;
                unsigned char expected_byte = pos < 6 ? "\033[200~"[pos] :
                    pos < bulk_size + 6 ? pattern(pos - 6) : "\033[201~"[pos - bulk_size - 6];
                if (bytes[j] != expected_byte) return 25;
            }
        }
        return 37;
    }
    int zsh = argc == 5 && !strcmp(argv[4], "--zsh");
    if (argc != 4 && !zsh) return 1;
    int raw = layout || compose || !strcmp(argv[3], "--raw");
    char dir[] = "/tmp/termole-readline-XXXXXX";
    if (!mkdtemp(dir)) return 2;
    char setup[128],ready[128];
    snprintf(setup,sizeof setup,"%s/setup",dir);
    snprintf(ready,sizeof ready,"%s/ready",dir);
    if (zsh) {
        FILE *f=fopen(setup,"w");
        if (!f) { rmdir(dir); return 2; }
        fputs("zle-line-init() { print -n x >>ready }\nzle -N zle-line-init\n",f);
        if (fclose(f)) { unlink(setup); rmdir(dir); return 2; }
    }
    /* Xvfb's default evdev map assigns media keys to the physical F13–F24
       slots. Give the private server a real extended keyboard before startup. */
    Display *keymap=NULL;
    if (raw && !layout && !compose) {
        if (!getenv("TERMOLE_TEST_PRIVATE_XVFB") || !(keymap=XOpenDisplay(NULL))) return 65;
        KeySym extended[12];
        for (int i=0;i<12;++i) extended[i]=XK_F13+i;
        XChangeKeyboardMapping(keymap,191,1,extended,12);
        XSync(keymap,False);
    }
    pid_t child = fork();
    if (child == 0) {
        if (chdir(dir) || setenv("HOME", dir, 1) || setenv("HISTFILE", "/dev/null", 1) ||
            setenv("INPUTRC", "/dev/null", 1) || setenv("PS1", "Ready> ", 1)) _exit(126);
        if (raw) {
            if (layout) execl(argv[1], argv[1], "-c", argv[2], "-e", argv[0], "layout-child", (char *)NULL);
            else if (compose) execl(argv[1], argv[1], "-c", argv[2], "-e", argv[0], "compose-child", (char *)NULL);
            else execl(argv[1], argv[1], "-c", argv[2], "-e", argv[0], (char *)NULL);
            _exit(127);
        }
        if (!zsh && setenv("PS1","\\[\\e]2;readline-\\#\\a\\]Ready> ",1)) _exit(126);
        if (zsh) {
            if (setenv("ZDOTDIR",dir,1) || setenv("EDITOR","emacs",1) ||
                setenv("VISUAL","emacs",1)) _exit(126);
            execl(argv[1],argv[1],"-c",argv[2],"-e",argv[3],"-f","-i",(char *)NULL);
        } else execl(argv[1], argv[1], "-c", argv[2], "-e", argv[3], "--noprofile", "--norc", "-i",
                     (char *)NULL);
        _exit(127);
    }
    if (child < 0) { if (zsh) unlink(setup); rmdir(dir); return 3; }
    int prompts_ok=1;
    Display *d = XOpenDisplay(NULL);
    Window win = None;
    if (d) {
        Window root = DefaultRootWindow(d), parent, *children;
        for (int i = 0; !win && i < 100; ++i) {
            unsigned count = 0;
            delay();
            if (XQueryTree(d, root, &root, &parent, &children, &count)) {
                if (count == 1) win = children[0];
                if (children) XFree(children);
            }
        }
    }
    if (win && layout) {
        for (int i = 0; i < 100; ++i) {
            char *name = NULL;
            delay();
            if (!XFetchName(d, win, &name)) continue;
            int ready = !strcmp(name, "layout-ready");
            XFree(name);
            if (ready) break;
        }
        XSetInputFocus(d,win,RevertToParent,CurrentTime);
        XSetInputFocus(d,DefaultRootWindow(d),RevertToParent,CurrentTime);
        XSetInputFocus(d,win,RevertToParent,CurrentTime);
        unsigned ru = XkbBuildCoreState(0, 1);
        send_key(d, win, XK_a, ru);
        send_event(d, win, XK_a, ru, KeyRelease);
        send_key(d, win, XK_a, ru | ShiftMask);
        send_event(d, win, XK_a, ru | ShiftMask, KeyRelease);
        send_key(d, win, XK_a, 0);
        XFlush(d);
    } else if (win && raw) {
        prompts_ok &= wait_title(d,win,"raw-ready");
        for (int key = XK_a; key <= XK_z; ++key) {
            send_key(d, win, key, ControlMask);
            send_event(d, win, key, ControlMask, KeyRelease);
        }
        send_key(d, win, XK_space, ControlMask);
        send_key(d, win, XK_bracketleft, ControlMask);
        send_key(d, win, XK_backslash, ControlMask);
        send_key(d, win, XK_bracketright, ControlMask);
        for (int key = XK_F1; key <= XK_F12; ++key) {
            send_key(d, win, key, 0);
            send_event(d, win, key, 0, KeyRelease);
        }
        for (int key=XK_F13;key<=XK_F24;++key) {
            send_key(d,win,key,0);
            send_key(d,win,key,0);
            send_event(d,win,key,0,KeyRelease);
        }
        send_key(d, win, XK_Left, ControlMask);
        send_key(d, win, XK_Tab, ShiftMask);
        send_key(d, win, XK_Home, 0);
        send_key(d, win, XK_End, 0);
        send_key(d, win, XK_Up, 0);
        send_key(d, win, XK_Up, 0);
        send_event(d, win, XK_Up, 0, KeyRelease);
        send_key(d, win, XK_x, Mod1Mask);
        send_key(d, win, XK_KP_2, Mod2Mask);
        send_key(d, win, XK_KP_Add, 0);
        send_key(d, win, XK_KP_Enter, 0);
        send_key(d, win, XK_Return, 0);
        send_key(d, win, XK_KP_Divide, ControlMask | Mod1Mask | ShiftMask);
        send_key(d, win, XK_KP_Divide, ControlMask | Mod1Mask | ShiftMask);
        send_event(d, win, XK_KP_Divide, 0, KeyRelease);
        send_key(d, win, XK_period, 0);
        XFlush(d);
        const char *stages[] = {"extended", "high-bit", "plain", "escape", "kitty", "reset", "wheel-down", "wheel-up", "wheel-off", "tracking", "paste"};
        for (int i = 0; i < 11; ++i) {
            int ready = 0;
            for (int j = 0; j < 40 && !ready; ++j) {
                delay();
                char *name = NULL;
                if (XFetchName(d, win, &name)) {
                    ready = !strcmp(name, stages[i]);
                    if (!strncmp(name,"Mismatch ",9)) {
                        fprintf(stderr,"%s\n",name);
                        XFree(name);
                        break;
                    }
                    XFree(name);
                }
            }
            if (!ready) break;
            if (i == 10) paste_probe(d,win);
            else if (i == 9) {
                XEvent e = {0};
                e.xbutton.window = win;
                e.xbutton.type = ButtonPress;
                e.xbutton.button = Button1;
                XSendEvent(d,win,False,ButtonPressMask,&e);
                e.xmotion.type = MotionNotify;
                e.xmotion.state = Button1Mask;
                e.xmotion.is_hint = NotifyNormal;
                XSendEvent(d,win,False,PointerMotionMask,&e);
                XSendEvent(d,win,False,PointerMotionMask,&e);
                e.xbutton.type = ButtonRelease;
                e.xbutton.button = Button1;
                XSendEvent(d,win,False,ButtonReleaseMask,&e);
                e.xbutton.type = ButtonPress;
                e.xbutton.button = Button4;
                e.xbutton.state = 0;
                XSendEvent(d,win,False,ButtonPressMask,&e);
            }
            else if (i >= 6) {
                XEvent wheel = {0};
                wheel.xbutton.type = ButtonPress;
                wheel.xbutton.window = win;
                wheel.xbutton.button = i == 6 ? Button5 : Button4;
                XSendEvent(d,win,False,ButtonPressMask,&wheel);
                if (i == 8) send_key(d,win,XK_period,0);
            }
            else if (i == 5) send_key(d, win, XK_Up, 0);
            else if (i == 4) {
                send_key(d, win, XK_b, ControlMask);
                send_key(d, win, XK_b, ControlMask);
                send_event(d, win, XK_b, ControlMask, KeyRelease);
                send_key(d, win, XK_b, ShiftMask);
                send_key(d, win, XK_Shift_L, 0);
                send_event(d, win, XK_Shift_L, ShiftMask, KeyRelease);
                send_key(d, win, XK_F3, 0);
                send_event(d, win, XK_F3, 0, KeyRelease);
                send_key(d, win, XK_KP_3, Mod2Mask);
                send_event(d, win, XK_KP_3, Mod2Mask, KeyRelease);
            } else send_key(d, win, XK_a, i == 0 ? ControlMask : Mod1Mask);
            if (!i) {
                send_key(d,win,XK_Tab,ControlMask);
                send_key(d,win,XK_a,ShiftMask);
                send_key(d,win,XK_1,ShiftMask);
                send_key(d,win,XK_1,ShiftMask|Mod1Mask);
                if (compose) for (int k=XK_a;k<=XK_c;k++) {
                    send_key(d,win,XK_grave,0);
                    send_key(d,win,k,ShiftMask);
                }
            }
            XFlush(d);
        }
    } else if (win) {
        /* Seed an isolated interactive history. Only a successful reverse
           search can return the sentinel exit status. */
        if (zsh) { for (int i=0;i<15;i++) delay(); }
        else prompts_ok &= wait_readline(d,win,1);
        char keys[192];
        long id=(long)getpid();
        if (zsh) type_keys(d,win,"source setup\n");
        snprintf(keys,sizeof keys,"echo termole%ld >>log\n",id);
        type_keys(d,win,keys);
        prompts_ok &= zsh ? wait_zle(ready,2) : wait_readline(d,win,2);
        snprintf(keys,sizeof keys,"\022termole%ld\007echo cancel >>log\n",id);
        type_keys(d,win,keys);
        prompts_ok &= zsh ? wait_zle(ready,3) : wait_readline(d,win,3);
        snprintf(keys,sizeof keys,"\022termole%ld\necho done >>log\n",id);
        type_keys(d,win,keys);
        for (const char *p = zsh ? "print -s exit 37" : "history -s exit 37"; *p; ++p)
            send_key(d, win, (KeySym)*p, 0);
        send_key(d, win, XK_Return, 0);
        XFlush(d);
        if (zsh) prompts_ok &= wait_zle(ready,6);
        else prompts_ok &= wait_readline(d,win,6);
        send_key(d, win, XK_r, ControlMask);
        send_key(d, win, XK_3, 0);
        send_key(d, win, XK_7, 0);
        send_key(d, win, XK_Return, 0);
        XFlush(d);
    }
    int status = 0;
    pid_t done = 0;
    for (int i = 0; !done && i < 150; ++i) {
        delay();
        done = waitpid(child, &status, WNOHANG);
    }
    if (!done) {
        kill(child, SIGTERM);
        waitpid(child, &status, 0);
    }
    if (d) XCloseDisplay(d);
    if (keymap) XCloseDisplay(keymap);
    if (!raw) {
        char path[128],actual[128]={0},expected[128];
        snprintf(path,sizeof path,"%s/log",dir);
        snprintf(expected,sizeof expected,"termole%ld\ncancel\ntermole%ld\ndone\n",
                 (long)getpid(),(long)getpid());
        FILE *f=fopen(path,"r");
        size_t n=f ? fread(actual,1,sizeof actual-1,f) : 0;
        if (f) fclose(f);
        unlink(path);
        if (n!=strlen(expected) || strcmp(actual,expected)) {
            fprintf(stderr,"%s history execution order mismatch: %s\n",zsh ? "Zsh" : "Bash",actual);
            done=-1;
        }
    }
    if (zsh) { unlink(setup); unlink(ready); }
    rmdir(dir);
    if (prompts_ok && done == child && WIFEXITED(status) && WEXITSTATUS(status) == 37) return 0;
    fprintf(stderr, "%s failed (wait status %d)\n", raw ? "PTY keys" : zsh ? "ZLE reverse search" : "Readline reverse search", status);
    return 4;
}
