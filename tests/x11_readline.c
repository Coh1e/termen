#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void delay(void)
{
    nanosleep(&(struct timespec){0, 20000000}, NULL);
}

static int send_key(Display *display, Window target, KeySym symbol, unsigned state)
{
    XEvent event = {0};
    event.xkey.type = KeyPress;
    event.xkey.display = display;
    event.xkey.root = DefaultRootWindow(display);
    event.xkey.window = target;
    event.xkey.same_screen = True;
    event.xkey.state = state;
    event.xkey.keycode = XKeysymToKeycode(display, symbol);
    return event.xkey.keycode && XSendEvent(display, target, False, KeyPressMask, &event);
}

int main(int argc, char **argv)
{
    if (argc != 4) return 1;
    char dir[] = "/tmp/termole-readline-XXXXXX";
    if (!mkdtemp(dir)) return 2;
    pid_t child = fork();
    if (child == 0) {
        if (chdir(dir) || setenv("HOME", dir, 1) || setenv("HISTFILE", "/dev/null", 1) ||
            setenv("INPUTRC", "/dev/null", 1) || setenv("PS1", "Ready> ", 1)) _exit(126);
        execl(argv[1], argv[1], "-c", argv[2], "-e", argv[3], "--noprofile", "--norc", "-i",
              (char *)NULL);
        _exit(127);
    }
    if (child < 0) { rmdir(dir); return 3; }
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
    if (win) {
        /* Seed an isolated interactive history. Only a successful reverse
           search can return the sentinel exit status. */
        for (int i = 0; i < 15; ++i) delay();
        for (const char *p = "history -s exit 37"; *p; ++p)
            send_key(d, win, (KeySym)*p, 0);
        send_key(d, win, XK_Return, 0);
        XFlush(d);
        for (int i = 0; i < 8; ++i) delay();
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
    rmdir(dir);
    if (done == child && WIFEXITED(status) && WEXITSTATUS(status) == 37) return 0;
    fprintf(stderr, "Readline reverse search failed (wait status %d)\n", status);
    return 4;
}
