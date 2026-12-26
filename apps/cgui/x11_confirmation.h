#pragma once
#include "confirmation.h"
#include "gui/software.h"
#include <X11/Xlib.h>

typedef struct {
    Window window;
    termole_vt *vt;
    tui_program *app;
    XImage *image;
    int width,height,cw,ch;
    uint64_t revision;
    bool dirty,cancelled,authorization;
} x11_confirmation;

void x11_confirmation_start(Display *d,Window owner,x11_confirmation *dialog,const char *path,
                            const confirmation_request *request,const termole_font *font,Atom close);
bool x11_confirmation_event(Display *d,x11_confirmation *dialog,XEvent *event,Atom close);
bool x11_confirmation_poll(Display *d,x11_confirmation *dialog,const termole_font *font,bool *allow);
void x11_confirmation_close(Display *d,Window owner,x11_confirmation *dialog);
