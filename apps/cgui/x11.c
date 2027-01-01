#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "tui_ipc.h"
#include "common/diagnostic.h"
#include "common/render_trace.h"
#include "platform/posix_view.h"
#include "cli.h"
#include "terminal_spawn.h"
#include "posix_script.h"
#include "desktop.h"
#include "gui/software.h"
#ifdef TERMOLE_GPU_GLYPHS
#include <pthread.h>
#include <stdatomic.h>
#include "gui/gl_glyph.h"
#include "gui/gpu_retry.h"
#endif
#include "gui/surface.h"
#include "gui/keyboard.h"
#include "gui/wheel.h"
#include "gui/cursor.h"
#include "gui/mouse.h"
#include "gui/paste.h"
#include "gui/unicode_input.h"
#include "gui/link_mode.h"
#include <X11/Xatom.h>
#include "core/utf8_encode.h"
#include "core/unicode.h"
#include <X11/Xlib.h>
#ifdef TERMOLE_XRANDR
#include <X11/extensions/Xrandr.h>
#endif
#include <X11/Xutil.h>
#ifdef TERMOLE_XRENDER
#include <X11/extensions/Xrender.h>
#endif
#include <X11/cursorfont.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/XF86keysym.h>
#include <xkbcommon/xkbcommon.h>
#include "ft_font.h"
#include "x11_confirmation.h"
#include <locale.h>
#include <poll.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void deliver_paste(posix_view *view, paste_prompt *p, bool confirmed)
{
    size_t written;
    char *out = malloc(p->size + 12);
    if (out) {
        enum paste_result result = paste_encode(p->text, p->size, posix_modes(view).bracketed_paste,
                                                confirmed, out, p->size + 12, &written);
        if (result == PASTE_READY && written && !posix_send(view, out, written))
            app_log(APP_ERROR,"termen: PTY rejected paste input\n");
        free(out);
        if (result == PASTE_CONFIRM) return;
    }
    paste_clear(p);
}

static bool prepare_link(Display *d,Window win,link_mode *links,x11_confirmation *dialog,
                         const window_settings *options,const termole_font *font,Atom close)
{
    const char *preview=link_prepare(links,options->config.url_launch);
    if (!preview || options->tui.path) return false;
    confirmation_request q={links->command?CONFIRM_COMMAND:links->launcher.line?CONFIRM_LAUNCHER:CONFIRM_URL,
                            preview,strlen(preview)};
    x11_confirmation_start(d,win,dialog,options->config.confirmations[q.kind],&q,font,close);
    return dialog->app!=NULL;
}

static void launch_link(bell_state *children,link_mode *links)
{
    char *args[]={"/usr/bin/xdg-open",(char *)links->target,NULL};
    bool ok=links->launcher.line ? launch_prepared(children,&links->launcher) :
                                  gui_spawn_process(children,args[0],args);
    if (!ok) app_log(APP_ERROR,"termen: cannot launch URL handler\n");
}

static void request_paste(Display *d,Window win,posix_view *v,paste_prompt *paste,
                          x11_confirmation *dialog,const window_settings *options,const termole_font *font,Atom close)
{
    deliver_paste(v,paste,false);
    if (paste->text && !options->tui.path) {
        confirmation_request question={CONFIRM_PASTE,paste->text,paste->size};
        x11_confirmation_start(d,win,dialog,options->config.confirmations[CONFIRM_PASTE],&question,font,close);
    }
}

/* A separate requestor prevents a late selection reply from completing a
   newer paste. INCR chunks are opaque bytes until the zero-length terminator. */
typedef struct {
    Window window;
    Atom selection, property, utf8, incr;
    bool streaming,osc52;
    char *bytes;
    size_t used, capacity;
    time_t last;
} selection_reader;

enum { selection_limit = 16 * 1024 * 1024 };

static int64_t monotonic_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (int64_t)now.tv_sec*1000+now.tv_nsec/1000000;
}

static time_t monotonic_seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec;
}

typedef struct {
    Atom atom;
    char *data;
    size_t length;
} selection_owner;

static bool own_selection(Display *d,Window win,selection_owner *owner,Time time,char *bytes,size_t length)
{
    XSetSelectionOwner(d,owner->atom,win,time);
    if (XGetSelectionOwner(d,owner->atom)!=win) {
        free(bytes);
        return false;
    }
    free(owner->data);
    owner->data=bytes;
    owner->length=length;
    return true;
}

static void publish_selection(Display *d,Window win,posix_view *v,selection_owner *primary,
                              selection_owner *clipboard,termole_selection_target target,Time time)
{
    if (target==TERMOLE_SELECTION_NONE) return;
    size_t length=0;
    char *bytes=posix_selected_text(v,&length);
    if (!bytes) return;
    if (target==TERMOLE_SELECTION_BOTH) {
        char *copy=malloc(length+1);
        if (!copy) { free(bytes); return; }
        memcpy(copy,bytes,length+1);
        if (!own_selection(d,win,clipboard,time,copy,length)) { free(bytes); return; }
    }
    own_selection(d,win,target==TERMOLE_SELECTION_CLIPBOARD ? clipboard : primary,time,bytes,length);
}

enum { selection_chunk=4096, transfer_count=4 };
typedef struct {
    Window target;
    Atom property,type;
    char *data;
    size_t length,offset;
    long mask;
    time_t last;
} selection_transfer;

/* An external requestor can disappear between SelectionRequest and the
   property write. Trap only errors for that window on this display thread. */
static _Thread_local Window writing_window;
static XErrorHandler saved_handler;
static _Thread_local bool write_failed;
static int selection_error(Display *d,XErrorEvent *error)
{
    if (writing_window && error->error_code==BadWindow && error->resourceid==writing_window) {
        write_failed=true;
        return 0;
    }
    return saved_handler(d,error);
}

static void begin_write(Window target)
{
    writing_window=target;
    write_failed=false;
}

static bool end_write(Display *d)
{
    XSync(d,False);
    writing_window=None;
    return !write_failed;
}

static void finish_transfer(Display *d,selection_transfer *t,bool destroyed)
{
    if (!destroyed) {
        begin_write(t->target);
        XSelectInput(d,t->target,t->mask);
        end_write(d);
    }
    free(t->data);
    *t=(selection_transfer){0};
}

static bool continue_transfer(Display *d,selection_transfer *list,XEvent *e)
{
    for (int i=0;i<transfer_count;++i) {
        selection_transfer *t=&list[i];
        if (!t->target) continue;
        if (e->type==DestroyNotify && e->xdestroywindow.window==t->target) {
            finish_transfer(d,t,true);
            return true;
        }
        if (e->type!=PropertyNotify || e->xproperty.window!=t->target ||
            e->xproperty.atom!=t->property || e->xproperty.state!=PropertyDelete) continue;
        size_t n=t->length-t->offset;
        if (n>selection_chunk) n=selection_chunk;
        begin_write(t->target);
        XChangeProperty(d,t->target,t->property,t->type,8,PropModeReplace,
                        (const unsigned char *)t->data+t->offset,(int)n);
        bool ok=end_write(d);
        t->offset+=n;
        t->last=monotonic_seconds();
        if (!ok || !n) finish_transfer(d,t,!ok);
        return true;
    }
    return false;
}

static void serve_selection(Display *d,Window win,selection_owner *owner,XSelectionRequestEvent *r,
                            selection_transfer *list)
{
    XEvent response={0};
    response.xselection=(XSelectionEvent){.type=SelectionNotify,.requestor=r->requestor,
        .selection=r->selection,.target=r->target,.time=r->time,.property=None};
    Atom property=r->property==None ? r->target : r->property;
    Atom targets=XInternAtom(d,"TARGETS",False),utf8=XInternAtom(d,"UTF8_STRING",False);
    Atom mime=XInternAtom(d,"text/plain;charset=utf-8",False);
    begin_write(r->requestor);
    if (owner->data && r->owner==win && r->selection==owner->atom &&
        XGetSelectionOwner(d,r->selection)==win) {
        if (r->target==targets) {
            Atom types[]={targets,utf8,mime};
            XChangeProperty(d,r->requestor,property,XA_ATOM,32,PropModeReplace,
                            (const unsigned char *)types,3);
            response.xselection.property=property;
        } else if (r->target==utf8 || r->target==mime) {
            if (owner->length<=selection_chunk) {
                XChangeProperty(d,r->requestor,property,r->target,8,PropModeReplace,
                                (const unsigned char *)owner->data,(int)owner->length);
                response.xselection.property=property;
            } else {
                selection_transfer *t=NULL;
                for (int i=0;i<transfer_count;++i) {
                    if (list[i].target==r->requestor) { t=NULL; break; }
                    if (!list[i].target) t=&list[i];
                }
                XWindowAttributes a;
                if (t && XGetWindowAttributes(d,r->requestor,&a) && (t->data=malloc(owner->length))) {
                    memcpy(t->data,owner->data,owner->length);
                    t->target=r->requestor;
                    t->property=property;
                    t->type=r->target;
                    t->length=owner->length;
                    t->mask=a.your_event_mask;
                    t->last=monotonic_seconds();
                    XSelectInput(d,t->target,t->mask|PropertyChangeMask|StructureNotifyMask);
                    unsigned long total=t->length;
                    XChangeProperty(d,t->target,property,XInternAtom(d,"INCR",False),32,
                                    PropModeReplace,(unsigned char *)&total,1);
                    response.xselection.property=property;
                }
            }
        }
    }
    XSendEvent(d,r->requestor,False,0,&response);
    end_write(d);
}

static void selection_cancel(Display *d, selection_reader *s)
{
    if (s->window) XDestroyWindow(d, s->window);
    free(s->bytes);
    *s = (selection_reader){0};
}

static void selection_start(Display *d, selection_reader *s, Atom source, Time when)
{
    if (s->window) return;
    s->window = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
    s->selection = source;
    s->property = XInternAtom(d, "TERMOLE_PASTE", False);
    s->utf8 = XInternAtom(d, "UTF8_STRING", False);
    s->incr = XInternAtom(d, "INCR", False);
    s->last = monotonic_seconds();
    XSelectInput(d, s->window, PropertyChangeMask);
    XConvertSelection(d, source, s->utf8, s->property, s->window, when);
}

typedef struct {
    Window owner;
    uint64_t epoch;
    char target;
    bool bell;
    clipboard_readback *script;
} selection_grant;

static bool osc_focused(Display *d,Window win)
{
    Window focus;
    int revert;
    XGetInputFocus(d,&focus,&revert);
    return focus==win;
}

typedef struct {
    Display *display;
    Window window;
    selection_owner *owner;
    const startup_config *config;
    const paste_prompt *paste;
} script_selection;

static bool script_copy(void *context,const char *text,size_t size)
{
    script_selection *s=context;
    osc52_policy policy=s->config->osc52;
    if ((policy!=OSC52_COPY && policy!=OSC52_ENABLED) || s->paste->text ||
        !osc_focused(s->display,s->window)) return false;
    char *copy=strdup(text);
    return copy && own_selection(s->display,s->window,s->owner,CurrentTime,copy,size);
}

static void osc_policy(Display *d,posix_view *v,osc52_policy policy,paste_prompt *p,selection_reader *s)
{
    posix_osc52_set(v,policy);
    if (p->osc52_target) paste_clear(p);
    if (s->osc52) selection_cancel(d,s);
}

static void osc_pump(Display *d,Window win,posix_view *v,selection_owner *primary,selection_owner *clip,
                     selection_reader *s,paste_prompt *p,selection_grant *grant,bool busy,bool *dirty,clipboard_readback *script)
{
    osc52_batch batch={0};
    posix_osc52_take(v,&batch);
    if (grant->epoch!=batch.epoch) {
        if (p->osc52_target) { paste_clear(p); *dirty=true; }
        if (s->osc52) selection_cancel(d,s);
    }
    if (script->state==CLIP_REQUEST) {
        script->state=CLIP_DONE;
        if (!busy && !p->text && !s->window && osc_focused(d,win) && posix_osc52_check(v,batch.epoch,NULL,0)) {
            Window owner=XGetSelectionOwner(d,clip->atom);
            char *msg=owner ? strdup("Allow the window script to read clipboard text?") : NULL;
            if (msg) {
                script->state=CLIP_CONFIRM;
                script->epoch=batch.epoch;
                *grant=(selection_grant){owner,batch.epoch,'c',false,script};
                *p=(paste_prompt){.text=msg,.size=strlen(msg),.osc52_target='c'};
                *dirty=true;
            }
        }
    }
    for (size_t i=0;i<batch.count && !p->text && !s->osc52 && !grant->script;++i) {
        const osc52_request *r=&batch.items[i];
        if (!osc_focused(d,win) || !posix_osc52_check(v,batch.epoch,NULL,0)) break;
        if (r->query) {
            if (busy || s->window) break;
            char target=r->target;
            Window owner=XGetSelectionOwner(d,target=='c' ? clip->atom : XA_PRIMARY);
            if (!owner && r->alternate) {
                target=r->alternate;
                owner=XGetSelectionOwner(d,target=='c' ? clip->atom : XA_PRIMARY);
            }
            if (!owner) continue;
            char *msg=strdup(target=='c' ? "Send clipboard text to the running program?" :
                                           "Send primary selection to the running program?");
            if (!msg) break;
            *grant=(selection_grant){owner,batch.epoch,target,r->bell,NULL};
            *p=(paste_prompt){.text=msg,.size=strlen(msg),.osc52_target=target};
            *dirty=true;
            break;
        }
        char *data=strdup(r->text);
        if (!data) break;
        if (r->alternate) {
            char *copy=strdup(r->text);
            if (!copy || !own_selection(d,win,clip,CurrentTime,copy,r->size)) {
                free(data);
                break;
            }
        }
        own_selection(d,win,!r->alternate && r->target=='c' ? clip : primary,CurrentTime,data,r->size);
    }
    osc52_release(&batch);
}

static void confirm_selection(Display *d,Window win,posix_view *v,Atom clipboard,selection_reader *s,
                              paste_prompt *p,selection_grant grant)
{
    if (!p->osc52_target) { deliver_paste(v,p,true); return; }
    paste_clear(p);
    Atom source=grant.target=='c' ? clipboard : XA_PRIMARY;
    if (s->window || !osc_focused(d,win) || XGetSelectionOwner(d,source)!=grant.owner ||
        !posix_osc52_check(v,grant.epoch,NULL,0)) return;
    selection_start(d,s,source,CurrentTime);
    s->osc52=true;
}

static void osc_finish(Display *d,Window win,posix_view *v,Atom clipboard,paste_prompt *p,selection_grant grant)
{
    Atom source=grant.target=='c' ? clipboard : XA_PRIMARY;
    const char *text=p->text;
    size_t left=p->size,n;
    termole_utf8_decoder decoder={0};
    uint32_t cp;
    while (termole_utf8_next(&decoder,&text,&left,&cp))
        if (!cp || decoder.malformed) goto done;
    if (!decoder.remaining && osc_focused(d,win) && XGetSelectionOwner(d,source)==grant.owner) {
        if (grant.script) {
            if (grant.script->state==CLIP_CONFIRM && posix_osc52_check(v,grant.epoch,NULL,0)) {
                grant.script->text=strndup(p->text ? p->text : "",p->size);
                grant.script->state=CLIP_DONE;
            }
            goto done;
        }
        char *reply=osc52_reply(grant.target,grant.bell,p->text,p->size,&n);
        if (reply) posix_osc52_check(v,grant.epoch,reply,n);
        free(reply);
    }
done:
    paste_clear(p);
}

static bool selection_read(Display *d, selection_reader *s, XEvent *e, paste_prompt *p)
{
    if (!s->window) return false;
    if (s->streaming) {
        if (e->type != PropertyNotify || e->xproperty.window != s->window ||
            e->xproperty.atom != s->property || e->xproperty.state != PropertyNewValue) return false;
    } else {
        if (e->type != SelectionNotify || e->xselection.requestor != s->window ||
            e->xselection.target != s->utf8 || e->xselection.selection != s->selection) return false;
        if (e->xselection.property != s->property) { selection_cancel(d,s); return false; }
    }
    Atom type;
    int format;
    unsigned long count, after;
    unsigned char *data = NULL;
    bool ready = false;
    const size_t limit=s->osc52 ? 65536 : selection_limit;
    if (XGetWindowProperty(d, s->window, s->property, 0, limit / 4, True,
                           AnyPropertyType, &type, &format, &count, &after, &data) != Success ||
        after || p->text) goto end;
    if (!s->streaming && type == s->incr && format == 32 && count == 1) {
        if (*(unsigned long *)data > limit) goto end;
        s->streaming = true;
    } else {
        if (type != s->utf8 || format != 8 || count > limit - s->used) goto end;
        if (s->used + count > s->capacity) {
            size_t capacity = s->capacity ? s->capacity : 4096;
            while (capacity < s->used + count) capacity *= 2;
            char *next = realloc(s->bytes, capacity);
            if (!next) goto end;
            s->bytes = next;
            s->capacity = capacity;
        }
        if (count) memcpy(s->bytes + s->used, data, count);
        s->used += count;
        if (!s->streaming || !count) {
            p->text = s->bytes;
            p->size = s->used;
            s->bytes = NULL;
            ready = s->osc52 || p->size != 0;
            goto end;
        }
    }
    s->last = monotonic_seconds();
    XFree(data);
    XFlush(d);
    return false;
end:
    if (data) XFree(data);
    selection_cancel(d,s);
    return ready;
}

static uint32_t key_scalar(KeySym key)
{
    return xkb_keysym_to_utf32((xkb_keysym_t)key);
}

static XIC create_input_context(XIM im,Window win,XFontSet *preedit_font)
{
    if (!im) return NULL;
    XIMStyles *styles=NULL;
    XIMStyle spot=XIMPreeditPosition | XIMStatusNothing;
    bool supported=false;
    if (!XGetIMValues(im,XNQueryInputStyle,&styles,NULL) && styles) {
        for (unsigned i=0;i<styles->count_styles;++i)
            if (styles->supported_styles[i]==spot) supported=true;
        XFree(styles);
    }
    if (supported) {
        /* XIMPreeditPosition requires a font set as well as a spot.
           Its lifetime must cover the input context. */
        char **missing=NULL, *replacement=NULL;
        int count=0;
        XFontSet font=XCreateFontSet(XDisplayOfIM(im),"fixed",&missing,&count,&replacement);
        if (missing) XFreeStringList(missing);
        XPoint origin={0};
        XVaNestedList preedit=font ? XVaCreateNestedList(0,XNSpotLocation,&origin,XNFontSet,font,NULL) : NULL;
        if (preedit) {
            XIC ic=XCreateIC(im,XNInputStyle,spot,XNClientWindow,win,
                             XNPreeditAttributes,preedit,NULL);
            XFree(preedit);
            if (ic) { *preedit_font=font; return ic; }
        }
        if (font) XFreeFontSet(XDisplayOfIM(im),font);
    }
    return XCreateIC(im,XNInputStyle,XIMPreeditNothing | XIMStatusNothing,
                     XNClientWindow,win,NULL);
}

static void sync_input_context(XIC ic, bool focused, bool *disabled, bool block)
{
    if (!ic || *disabled == block) return;
    if (block) {
        char *uncommitted = Xutf8ResetIC(ic);
        if (uncommitted) XFree(uncommitted);
        XUnsetICFocus(ic);
    } else if (focused) XSetICFocus(ic);
    *disabled = block;
}

static void update_input_spot(XIC ic,XPoint *previous,int x,int y)
{
    if (x<0 || y<0 || x>32767 || y>32767 || (previous->x==x && previous->y==y)) return;
    XPoint point={(short)x,(short)y};
    XVaNestedList preedit=XVaCreateNestedList(0,XNSpotLocation,&point,NULL);
    if (preedit) {
        if (!XSetICValues(ic,XNPreeditAttributes,preedit,NULL)) *previous=point;
        XFree(preedit);
    }
}

static bool keypress(posix_view *v, XIC ic, XKeyEvent *event, enum key_action action)
{
    char bytes[128];
    KeySym key = NoSymbol;
    Status status = 0;
    if (action == KEY_RELEASE) ic = NULL;
    int n = ic ? Xutf8LookupString(ic, event, bytes, sizeof(bytes), &key, &status)
               : XLookupString(event, bytes, sizeof(bytes), &key, NULL);
    if (status == XBufferOverflow) {
        // Retry the same event before consulting its keysym. A long XIM commit
        // is text, and must reach the writer as one unit, including any Meta prefix.
        int prefix=(event->state & Mod1Mask) && !posix_modes(v).meta_mode;
        if (n<=0 || n>POSIX_INPUT_QUEUE_LIMIT-prefix) return false;
        char *commit=malloc((size_t)n+prefix);
        if (!commit) return false;
        if (prefix) commit[0]=27;
        int count=Xutf8LookupString(ic,event,commit+prefix,n,&key,&status);
        bool sent=(status==XLookupChars || status==XLookupBoth) && count>0 && count<=n &&
                  posix_send(v,commit,(size_t)count+prefix);
        free(commit);
        return sent;
    }
    int code = SK_NONE;
    switch (key) {
    case XK_KP_Enter: code = SK_KP_ENTER; break;
    case XK_KP_Equal: code = SK_KP_EQUAL; break;
    case XK_KP_Up: case XK_Up: code = SK_UP; break;
    case XK_KP_Down: case XK_Down: code = SK_DOWN; break;
    case XK_KP_Right: case XK_Right: code = SK_RIGHT; break;
    case XK_KP_Left: case XK_Left: code = SK_LEFT; break;
    case XK_KP_Begin: code = SK_CENTER; break;
    case XK_KP_End: case XK_End: code = SK_END; break;
    case XK_KP_Home: case XK_Home: code = SK_HOME; break;
    case XK_KP_Insert: case XK_Insert: code = SK_INSERT; break;
    case XK_KP_Delete: case XK_Delete: code = SK_DELETE; break;
    case XK_KP_Page_Up: case XK_Page_Up: code = SK_PAGE_UP; break;
    case XK_KP_Page_Down: case XK_Page_Down: code = SK_PAGE_DOWN; break;
    case XK_Tab: code = SK_TAB; break;
    case XK_Return: code = SK_ENTER; break;
    case XK_BackSpace: code = SK_BACKSPACE; break;
    case XK_Escape: code = SK_ESCAPE; break;
    case XK_ISO_Left_Tab: code = SK_TAB; break;
    default:
        if (key >= XK_KP_0 && key <= XK_KP_9) code = SK_KP_0 + (int)(key - XK_KP_0);
        if (key >= XK_KP_Multiply && key <= XK_KP_Divide) code = SK_KP_MULTIPLY + (int)(key - XK_KP_Multiply);
        if (key >= XK_F1 && key <= XK_F24) code = SK_F1 + (int)(key - XK_F1);
    }
    unsigned mods = 0;
    if (event->state & ShiftMask || key == XK_ISO_Left_Tab) mods |= KM_SHIFT;
    if (event->state & ControlMask) mods |= KM_CTRL;
    if (event->state & Mod1Mask) mods |= KM_ALT;
    if (event->state & Mod4Mask) mods |= KM_SUPER;
    termole_modes modes = posix_modes(v);
    size_t encoded = 0;
    if (modes.kitty_flags) {
        switch (key) {
        case XK_KP_Left: code = SK_KP_LEFT; break;
        case XK_KP_Right: code = SK_KP_RIGHT; break;
        case XK_KP_Up: code = SK_KP_UP; break;
        case XK_KP_Down: code = SK_KP_DOWN; break;
        case XK_KP_Begin: code = SK_KP_BEGIN; break;
        case XK_KP_Home: code = SK_KP_HOME; break;
        case XK_KP_End: code = SK_KP_END; break;
        case XK_KP_Page_Up: code = SK_KP_PAGE_UP; break;
        case XK_KP_Page_Down: code = SK_KP_PAGE_DOWN; break;
        case XK_KP_Insert: code = SK_KP_INSERT; break;
        case XK_KP_Delete: code = SK_KP_DELETE; break;
        case XK_Shift_L: code = SK_LSHIFT; break;
        case XK_Shift_R: code = SK_RSHIFT; break;
        case XK_Control_L: code = SK_LCTRL; break;
        case XK_Control_R: code = SK_RCTRL; break;
        case XK_Alt_L: code = SK_LALT; break;
        case XK_Alt_R: code = SK_RALT; break;
        case XK_Super_L: code = SK_LSUPER; break;
        case XK_Super_R: code = SK_RSUPER; break;
        case XK_Caps_Lock: code = SK_CAPS; break;
        case XK_Num_Lock: code = SK_NUM; break;
        case XK_Scroll_Lock: code = SK_SCROLL; break;
        case XK_Print: code = SK_PRINT; break;
        case XK_Pause: code = SK_PAUSE; break;
        case XK_Menu: code = SK_MENU; break;
        case XF86XK_AudioMute: code = SK_MUTE; break;
        case XF86XK_AudioLowerVolume: code = SK_VOLUME_DOWN; break;
        case XF86XK_AudioRaiseVolume: code = SK_VOLUME_UP; break;
        case XF86XK_AudioNext: code = SK_NEXT; break;
        case XF86XK_AudioPrev: code = SK_PREVIOUS; break;
        case XF86XK_AudioStop: code = SK_STOP; break;
        case XF86XK_AudioPlay: code = SK_PLAY_PAUSE; break;
        }
        if (code >= SK_LSHIFT) {
            unsigned bit = (unsigned[]){KM_SHIFT,KM_CTRL,KM_ALT,KM_SUPER}[(code - SK_LSHIFT) % 4];
            if (action == KEY_RELEASE) mods &= ~bit;
            else mods |= bit;
        }
        KeySym active = NoSymbol;
        unsigned consumed;
        XkbLookupKeySym(event->display, event->keycode, event->state & ~(ShiftMask | LockMask),
                        &consumed, &active);
        KeySym base = XkbKeycodeToKeysym(event->display, event->keycode, 0, 0);
        unsigned locks = (event->state & LockMask) ? 64 : 0;
        if (event->state & XkbKeysymToModifiers(event->display, XK_Num_Lock)) locks |= 128;
        if (code) encoded = encode_kitty_key(code, mods | locks, n == 1 ? (unsigned char)bytes[0] : 0,
                                             modes.kitty_flags, action, bytes, sizeof bytes);
        else encoded = encode_kitty_text(key_scalar(active), key_scalar(base), key_scalar(key),
                                    mods | locks, modes.kitty_flags, action, bytes, sizeof bytes);
        if (encoded) {
            posix_send(v, bytes, encoded);
            return action!=KEY_RELEASE && !IsModifierKey(key);
        }
    }
    if (action == KEY_RELEASE || (modes.kitty_flags && code >= SK_KP_0)) {
        if (action != KEY_RELEASE && n > 0) posix_send(v, bytes, (size_t)n);
        return action!=KEY_RELEASE && n>0;
    }
    if (code) {
        unsigned num_lock = XkbKeysymToModifiers(event->display, XK_Num_Lock);
        encoded = encode_special_key(code, mods, modes, event->state & num_lock, bytes, sizeof bytes);
    } else if (mods && modes.modify_other_keys == 2) {
        /* XIM can return both a keysym and unrelated composed text. Keep
           multi-scalar commits intact. Ctrl may already have folded a key
           into a control byte, in which case recover it from the keysym. */
        if (ic && status==XLookupBoth && n>0 &&
            !(n==1 && ((unsigned char)bytes[0]<32 || bytes[0]==127)))
            encoded = encode_modified_utf8(bytes,(size_t)n,mods,modes,bytes,sizeof bytes);
        else
            encoded = encode_modified_text(key_scalar(key), mods, modes, bytes, sizeof bytes);
    }
    if (encoded) n = (int)encoded;
    else if (n == 1 && (mods & KM_ALT) && modes.meta_mode == 1 && (unsigned char)bytes[0] < 128) {
        n = (int)termole_utf8_encode((unsigned char)bytes[0] | 128, bytes);
    } else if (n > 0 && (mods & KM_ALT) && !modes.meta_mode) {
        char prefixed[sizeof bytes + 1] = {27};
        memcpy(prefixed + 1, bytes, (size_t)n);
        posix_send(v, prefixed, (size_t)n + 1);
        return true;
    }
    if (n > 0) posix_send(v, bytes, (size_t)n);
    return n>0;
}

static Cursor shape_cursor(Display *d,unsigned shape)
{
    static const unsigned ids[]={XC_xterm,XC_left_ptr,XC_hand2,XC_question_arrow,XC_watch,XC_watch,
        XC_crosshair,XC_fleur,XC_X_cursor,XC_sb_h_double_arrow,XC_sb_v_double_arrow,
        XC_top_left_corner,XC_top_right_corner};
    _Static_assert(sizeof ids/sizeof *ids==TERMOLE_POINTER_COUNT,"missing X11 pointer");
    return XCreateFontCursor(d,ids[shape]);
}

static Cursor blank_cursor(Display *d, Window win)
{
    Pixmap mask=XCreateBitmapFromData(d,win,"",1,1);
    if (!mask) return None;
    XColor color={0};
    Cursor cursor=XCreatePixmapCursor(d,mask,mask,&color,&color,0,0);
    XFreePixmap(d,mask);
    return cursor;
}

static void grid_hints(Display *d, Window win, grid_layout p, const termole_font *font)
{
    XSizeHints hints = {0};
    if (p.snap) {
        hints.flags = PBaseSize | PResizeInc | PMinSize;
        hints.base_width = grid_horizontal(p);
        hints.base_height = grid_vertical(p);
        hints.width_inc = font->width;
        hints.height_inc = font->height;
        hints.min_width = hints.base_width + font->width;
        hints.min_height = hints.base_height + font->height;
    }
    XSetWMNormalHints(d, win, &hints);
}

static void frame_hints(Display *d,Window win,bool borderless,const startup_config *cfg,bool maximized)
{
    Atom hints=XInternAtom(d,"_MOTIF_WM_HINTS",False);
    if (borderless || cfg->decorations==FRAME_NONE || (maximized && cfg->layout.hide_maximized)) {
        unsigned long values[5]={2,0,0,0,0};
        XChangeProperty(d,win,hints,hints,32,PropModeReplace,(unsigned char *)values,5);
    } else XDeleteProperty(d,win,hints);
}

static void grid_state(Display *d, Window win, Atom state, bool *fullscreen, bool *maximized)
{
    Atom type;
    int format;
    unsigned long count, remaining;
    unsigned char *data = NULL;
    *fullscreen = *maximized = false;
    if (XGetWindowProperty(d, win, state, 0, 128, False, XA_ATOM, &type, &format,
                           &count, &remaining, &data) != Success) return;
    if (type == XA_ATOM && format == 32) {
        Atom full = XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False);
        Atom horz = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
        Atom vert = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_VERT", False);
        bool x = false, y = false;
        for (unsigned long i = 0; i < count; ++i) {
            Atom a = ((Atom *)data)[i];
            if (a == full) *fullscreen = true;
            if (a == horz) x = true;
            if (a == vert) y = true;
        }
        *maximized = x && y;
    }
    if (data) XFree(data);
}

static void set_app_id(Display *d, Window win, char *id)
{
    if (*id) {
        XClassHint hint = {"termen", id};
        XSetClassHint(d,win,&hint);
    } else XDeleteProperty(d,win,XA_WM_CLASS);
}

static void set_title(Display *d, Window win, const char *title)
{
    XStoreName(d, win, title);
    XChangeProperty(d, win, XInternAtom(d, "_NET_WM_NAME", False),
                    XInternAtom(d, "UTF8_STRING", False), 8, PropModeReplace,
                    (const unsigned char *)title, (int)strlen(title));
}

static termole_window_pixels window_pixels(Display *d,Window win,int w,int h)
{
    int screen=DefaultScreen(d);
    termole_window_pixels p={w,h,DisplayWidth(d,screen),DisplayHeight(d,screen)};
#if defined(TERMOLE_XRANDR) && (RANDR_MAJOR>1 || RANDR_MINOR>=5)
    int major,minor,x,y,n=0;
    Window child,root=RootWindow(d,screen);
    if (!XRRQueryVersion(d,&major,&minor) || (major==1 && minor<5) ||
        !XTranslateCoordinates(d,win,root,0,0,&x,&y,&child)) return p;
    XRRMonitorInfo *monitors=XRRGetMonitors(d,root,True,&n);
    int64_t largest=0;
    for (int i=0;monitors && i<n;++i) {
        const XRRMonitorInfo *m=&monitors[i];
        int right=m->x+m->width,bottom=m->y+m->height;
        int dx=(right<x+w ? right : x+w)-(x>m->x ? x : m->x);
        int dy=(bottom<y+h ? bottom : y+h)-(y>m->y ? y : m->y);
        if (dx>0 && dy>0 && (int64_t)dx*dy>largest) {
            largest=(int64_t)dx*dy;
            p.monitor_width=m->width;
            p.monitor_height=m->height;
        }
    }
    if (monitors) XRRFreeMonitors(monitors);
#else
    (void)win;
#endif
    return p;
}

static unsigned font_dpi(Display *d,int screen,const startup_config *cfg)
{
    if (!cfg->face_sizes.dpi_aware) return 96;
    int mm=DisplayHeightMM(d,screen);
    unsigned physical=mm>0 ? (unsigned)(DisplayHeight(d,screen)*25.4/mm+0.5) : 0;
    return termole_font_dpi(1,96,physical);
}

static bool owner_alive(bool pipe_io, pid_t caller)
{
    // Hosted windows follow their client connection, not the server's parent.
    return hosted_mode ? hosted_mode->alive(hosted_mode->context) : !pipe_io || getppid() == caller;
}

#ifdef TERMOLE_GPU_GLYPHS
typedef struct {
    pthread_t thread;
    Window window;
    bool pending;
    atomic_bool ready;
} gl_startup;

static void *prepare_gl(void *arg)
{
    gl_startup *job=arg;
    gl_glyph *prepared=gl_glyph_prepare(job->window);
    atomic_store(&job->ready,true);
    return prepared;
}

static gl_glyph *finish_gl(gl_startup *job)
{
    void *result=NULL;
    pthread_join(job->thread,&result);
    job->pending=false;
    return result;
}
#endif

static int window_entry(int argc, char **argv)
{
    const pid_t caller = getppid();
    window_settings options = {0};
    cli_options invocation={.window=&options};
    int status = parse_cli(argc, argv, &invocation);
    if (invocation.disposition==CLI_FINISHED) return status;
    Display *d = XOpenDisplay(NULL);
    if (!d) { if (!hosted_mode) cli_release(invocation.request); free(invocation.owned_environment); script_close(options.host); app_log(APP_ERROR,"termen: cannot open X display\n"); return 1; }
    int screen = DefaultScreen(d), code = 1;
    bool retained = false, user_close = false;
    Visual *visual = DefaultVisual(d, screen);
    typeface f = {0};
    bool rgb30=DefaultDepth(d,screen)==30 && visual->red_mask==0x3ff00000 &&
               visual->green_mask==0xffc00 && visual->blue_mask==1023;
    bool rgb24=visual->red_mask==0xff0000 && visual->green_mask==0xff00 && visual->blue_mask==255;
    if ((!rgb30 && !rgb24) || !load_font(&f, &options.config,font_dpi(d,screen,&options.config))) {
        app_log(APP_ERROR,"termen: unsupported visual or font unavailable\n");
        goto cleanup;
    }
    if (options.config.face_sizes.surface_depth && options.config.face_sizes.surface_depth!=(rgb30 ? 10u : 8u))
        app_log(APP_WARNING,"termen: X11 default visual uses %u bits per channel\n",rgb30 ? 10u : 8u);
    int cols = options.config.columns, rows = options.config.rows;
    int w = cols * f.font.width + grid_horizontal(options.config.layout), h = rows * f.font.height + grid_vertical(options.config.layout);
    if (options.config.client_width) {
        w=options.config.client_width;
        h=options.config.client_height;
        cols=grid_cells(w-grid_horizontal(options.config.layout),f.font.width);
        rows=grid_cells(h-grid_vertical(options.config.layout),f.font.height);
    }
    if (w > 65535 || h > 65535) {
        app_log(APP_ERROR,"termen: initial grid exceeds X11 window dimensions\n");
        goto cleanup;
    }
    Window root=RootWindow(d,screen),win;
    Colormap cmap=None;
    GC gc=DefaultGC(d,screen);
    bool blur=false;
#ifdef TERMOLE_XRENDER
    char selection[48];
    snprintf(selection,sizeof selection,"_NET_WM_CM_S%d",screen);
    XVisualInfo info;
    if (rgb24 && XGetSelectionOwner(d,XInternAtom(d,selection,False))!=None &&
        XMatchVisualInfo(d,screen,32,TrueColor,&info)) {
        XRenderPictFormat *format=XRenderFindVisualFormat(d,info.visual);
        if (format && format->type==PictTypeDirect && format->direct.alpha==24 &&
            format->direct.alphaMask==255 && info.red_mask==0xff0000 &&
            info.green_mask==0xff00 && info.blue_mask==255) {
            visual=info.visual;
            cmap=XCreateColormap(d,root,visual,AllocNone);
        }
    }
#endif
    if (cmap) {
        XSetWindowAttributes attr={.colormap=cmap,.background_pixel=0,.border_pixel=0};
        win=XCreateWindow(d,root,0,0,w,h,0,32,InputOutput,visual,
                          CWColormap|CWBackPixel|CWBorderPixel,&attr);
        gc=XCreateGC(d,win,0,NULL);
    } else {
        win=XCreateSimpleWindow(d,root,0,0,w,h,0,0,rgb30 ? xrgb_to_rgb30(f.font.background) : f.font.background);
    }
    unsigned pointer_shape=TERMOLE_POINTER_TEXT;
    Cursor blank=None,shown_pointer=shape_cursor(d,pointer_shape);
    XDefineCursor(d,win,shown_pointer);
    bool pointer_hidden=false;
    bool app_override=false;
    if (options.config.app_id[0]) set_app_id(d,win,options.config.app_id);
    char shown_title[2049];
    strcpy(shown_title, options.config.title);
    set_title(d, win, shown_title);
    unsigned char held[256] = {0};
    XkbSetDetectableAutoRepeat(d, True, NULL);
    Atom state = XInternAtom(d, "_NET_WM_STATE", False);
    bool fullscreen = false, maximized = false;
    Atom full=XInternAtom(d,"_NET_WM_STATE_FULLSCREEN",False);
    if (options.config.initial_mode!=START_WINDOWED) {
        fullscreen=options.config.initial_mode==START_FULLSCREEN;
        maximized=!fullscreen;
        Atom modes[2]={fullscreen ? full : XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_HORZ",False),
                       XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_VERT",False)};
        XChangeProperty(d,win,state,XA_ATOM,32,PropModeReplace,(unsigned char *)modes,fullscreen ? 1 : 2);
    }
    frame_hints(d,win,options.borderless,&options.config,maximized);
    grid_layout active_grid=grid_active(options.config.layout,fullscreen,maximized);
    grid_align(active_grid,&f.font.style,w,h,f.font.width,f.font.height,fullscreen,maximized);
    grid_hints(d, win, active_grid, &f.font);
    XSelectInput(d, win, PropertyChangeMask | ExposureMask | KeyPressMask | KeyReleaseMask | StructureNotifyMask | FocusChangeMask |
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask | LeaveWindowMask);
    Atom protocols = XInternAtom(d, "WM_PROTOCOLS", False);
    Atom close = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, win, &close, 1);
    XIM im = XOpenIM(d, NULL, NULL, NULL);
    XFontSet preedit_font=NULL;
    XPoint spot={-1,-1};
    XIC ic=create_input_context(im,win,&preedit_font);
    XMapWindow(d, win);
    XFlush(d);
    const int first=(int)invocation.request->first;
    bool configured = first == argc && options.config.shell[0] && !options.tui.path;
    // A client can exit while configuration scripts or fonts are loading.
    bool connected = owner_alive(invocation.request->pipe_io, caller);
    posix_view *v = connected ? posix_open(argv + first,
                               argc - first, options.config.directory, invocation.environment, invocation.environment_count, cols, rows,
                               invocation.request->pipe_io, invocation.request->pipe_error, &options.tui, options.config.width_policy,
                               options.config.disable_alternate_scroll, options.config.light, options.config.allow_focused_notifications,
                               options.config.scrollback_lines, config_cursor_code(&options.config), config_colors(&options.config),config_graphics(&options.config), options.host!=NULL, f.font.width, f.font.height,
                               window_pixels(d,win,w,h), hosted_mode && hosted_mode->detach_ready,
                               hosted_mode ? hosted_mode->streams : NULL,
                               options.config.login_shell, configured ? options.config.shell : NULL) : NULL;
    if (hosted_mode && hosted_mode->streams) hosted_mode->inherited(hosted_mode->context);
    wheel_state wheel = {0};
    cursor_timer timer = {0};
    text_timer text_blink = {0};
    mouse_capture capture = {0};
    paste_prompt paste = {0};
    x11_confirmation dialog={0};
    link_mode links={0};
    bool link_dialog=false;
    termole_unicode_input unicode_input={0};
    termole_find find={0};
    Atom clipboard = XInternAtom(d, "CLIPBOARD", False);
    selection_reader request = {0};
    selection_grant grant={0};
    selection_owner primary={.atom=XA_PRIMARY}, copied={.atom=clipboard};
    unsigned dragging=0;
    int edge_x=0,edge_y=0;
    int64_t edge_due=0, resize_due=active_grid.border.width!=grid_border_width(options.config.layout) ? monotonic_ms() : 0;
    mouse_clicks clicks={0};
    unsigned last_button=0,last_mods=0;
    selection_transfer transfers[transfer_count]={0};
    unsigned char consumed[256] = {0};
    termole_frame frame = {0};
    XImage *image = NULL;
    uint32_t *xrgb=NULL;
    render_cache cache={0};
#ifdef TERMOLE_GPU_GLYPHS
    gl_glyph *gpu=NULL;
    gl_startup startup={.window=win};
    bool first_software=false,first_gl=false;
    draw_list scene={0};
    gpu_retry retry={0};
#endif
    reload_window transaction={0};
    script_selection script_clip={d,win,&copied,&options.config,&paste};
    script_window endpoint={.pipe=invocation.request->pipe_io,.clipboard_context=&script_clip,
                            .clipboard_write=options.tui.path ? NULL : script_copy};
    bool exposed=true;
    bell_state bell={0};
    desktop_state desktop={.view=v,.display=d,.window=win,.children=&bell,
                           .config=&options.config,.title=shown_title};
    bool urgent=false,mapped=false;
    bool focused = false, dirty = true, ime_disabled = false;
    if (!v || !posix_set_word_delimiters(v,config_word_delimiters(&options.config)) || (!hosted_mode && !share_listen())) goto done;
    reload_attach(&transaction,options.path || options.config.file_loaded || options.config.override_count);
    script_bind(options.host,&options.config);
    posix_emit(options.host,v,"ready",cols,rows);
    app_log(APP_INFO,"termen: %s started\n",invocation.request->pipe_io ? "pipe" : "terminal");
    if (hosted_mode && hosted_mode->detach_ready) hosted_mode->detach_ready(hosted_mode->context);
    posix_configure_render(v,options.config.render_lower_ns,options.config.render_upper_ns);
    struct pollfd events[] = {{ConnectionNumber(d), POLLIN, 0}, {posix_output_fd(v), POLLIN, 0},
                              {-1, POLLIN, 0}, {-1, POLLIN, 0}};
    while (v) {
        if (!owner_alive(invocation.request->pipe_io, caller)) break;
        for (int i=0;i<transfer_count;++i)
            if (transfers[i].target && monotonic_seconds()-transfers[i].last>=10)
                finish_transfer(d,&transfers[i],false);
        if (request.window && monotonic_seconds() - request.last >= 10) selection_cancel(d, &request);
        bool terminal_blocks_ime = posix_modes(v).ime_disabled;
        sync_input_context(ic, focused, &ime_disabled, dialog.app || links.snapshot ||
                           unicode_input.active || (!find.active && terminal_blocks_ime));
        desktop.host=options.host;
        desktop.cols=cols;
        desktop.rows=rows;
        desktop.now=monotonic_ms();
        unsigned shape;
        clipboard_readback *readback=&endpoint.readback;
        if (grant.script && !paste.osc52_target && !request.osc52) {
            if (readback->state==CLIP_CONFIRM) readback->state=CLIP_DONE;
            grant.script=NULL;
        }
        if (readback->text && (!mapped || !osc_focused(d,win) ||
            !posix_osc52_check(v,readback->epoch,NULL,0))) {
            free(readback->text);
            readback->text=NULL;
        }
        unsigned effects=posix_tick(options.host,&endpoint,v,cols,rows,&bell,&options.config,focused,mapped,
                                    desktop.now,desktop_update,&desktop,&shape);
        initial_window_mode mode;
        if (script_window_closing(&endpoint)) {
            user_close=true;
            if (!retained) code=posix_running(v) ? 130 : posix_wait(v);
            goto done;
        }
        char *launch=script_window_launch(&endpoint);
        if (launch) {
            open_terminal(v,&bell,&options,launch);
            free(launch);
        }
        if (script_window_take(&endpoint,&mode)) {
            Atom horizontal=XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_HORZ",False);
            Atom vertical=XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_VERT",False);
            // Remove incompatible states first. ADD/REMOVE are idempotent,
            // even if the WM has not acknowledged the previous command.
            for (int i=0;i<2;i++) {
                bool fs=mode==START_FULLSCREEN ? i==1 : i==0;
                long enable=fs ? mode==START_FULLSCREEN : mode==START_MAXIMIZED;
                XEvent req={0};
                req.xclient=(XClientMessageEvent){.type=ClientMessage,.display=d,.window=win,
                    .message_type=state,.format=32,.data.l={enable,(long)(fs ? full : horizontal),
                        (long)(fs ? None : vertical),1,0}};
                XSendEvent(d,DefaultRootWindow(d),False,SubstructureRedirectMask|SubstructureNotifyMask,&req);
            }
            XFlush(d);
        }
        char id[sizeof options.config.app_id];
        if (posix_take_app_id(v,id)) {
            app_override=*id!=0;
            set_app_id(d,win,app_override ? id : options.config.app_id);
        }
        if (pointer_shape!=shape) {
            Cursor next_pointer=shape_cursor(d,shape);
            if (!pointer_hidden) XDefineCursor(d,win,next_pointer);
            if (shown_pointer) XFreeCursor(d,shown_pointer);
            shown_pointer=next_pointer;
            pointer_shape=shape;
        }
        desktop_poll(&desktop,&options.config,focused,mapped);
        if (effects&BELL_SOUND) XBell(d,0);
        if (effects&BELL_REDRAW) dirty=true;
        if ((effects&BELL_URGENT) || (urgent && focused)) {
            XWMHints *hints=XGetWMHints(d,win);
            if (!hints) hints=XAllocWMHints();
            if (hints) {
                urgent=!focused;
                if (urgent) hints->flags|=XUrgencyHint;
                else hints->flags&=~XUrgencyHint;
                XSetWMHints(d,win,hints);
                XFree(hints);
            }
        }
        startup_config next;
        enum script_update update=script_take(options.host,&next);
        bool pending_reload=update==SCRIPT_NONE && reload_take(&transaction);
        if (pending_reload) update=SCRIPT_RELOAD;
        while (update!=SCRIPT_NONE || XPending(d)) {
            bool remote=pending_reload;
            pending_reload=false;
            bool reload_requested=update!=SCRIPT_NONE;
            bool settings=update==SCRIPT_SETTINGS;
            update=SCRIPT_NONE;
            XEvent e={0};
            if (!reload_requested) {
                XNextEvent(d, &e);
                /* XIM delivers commits and acknowledgements via its own
                   communication window, including while focus is changing. */
                if (e.type!=KeyPress && e.type!=KeyRelease && XFilterEvent(&e,None)) continue;
                if (x11_confirmation_event(d,&dialog,&e,close)) {
                    /* Apply the new TUI layout before a queued click can
                       reach buttons at their old coordinates. */
                    if (e.type==ConfigureNotify) break;
                    continue;
                }
                if (e.xany.window!=win && (e.type==FocusIn || e.type==FocusOut ||
                    e.type==ConfigureNotify || e.type==ClientMessage)) continue;
                if (pointer_hidden && (e.type==MotionNotify || e.type==ButtonPress ||
                    e.type==LeaveNotify || e.type==FocusOut || e.type==UnmapNotify)) {
                    XDefineCursor(d,win,shown_pointer);
                    pointer_hidden=false;
                }
                if (e.type==KeyPress || e.type==KeyRelease) {
                    /* A preceding event in this same batch may have opened local search. */
                    bool block = dialog.app || links.snapshot || unicode_input.active ||
                                 (!find.active && terminal_blocks_ime);
                    sync_input_context(ic, focused, &ime_disabled, block);
                    if (!block && XFilterEvent(&e,None)) continue;
                }
                if (e.type == ClientMessage && e.xclient.window == win &&
                    e.xclient.message_type == protocols && e.xclient.format == 32 &&
                    (Atom)e.xclient.data.l[0] == close) {
                    user_close=true;
                    goto done;
                }
                if (e.type == PropertyNotify && e.xproperty.window == win && e.xproperty.atom == state) {
                    bool was_maximized=maximized;
                    grid_state(d, win, state, &fullscreen, &maximized);
                    grid_layout updated=grid_active(options.config.layout,fullscreen,maximized);
                    if (updated.border.width!=active_grid.border.width) {
                        active_grid=updated;
                        grid_hints(d,win,active_grid,&f.font);
                        resize_due=monotonic_ms();
                    }
                    if (maximized!=was_maximized && options.config.layout.hide_maximized)
                        frame_hints(d,win,options.borderless,&options.config,maximized);
                    grid_align(options.config.layout, &f.font.style, w,h,f.font.width,f.font.height,fullscreen,maximized);
                    dirty = true;
                    continue;
                }
                if (continue_transfer(d,transfers,&e)) continue;
                if (e.type==SelectionRequest) {
                    serve_selection(d,win,e.xselectionrequest.selection==clipboard ? &copied : &primary,
                                    &e.xselectionrequest,transfers);
                    continue;
                }
                if (e.type==SelectionClear) {
                    selection_owner *owner=e.xselectionclear.selection==clipboard ? &copied : &primary;
                    if (XGetSelectionOwner(d,owner->atom)!=win) {
                        free(owner->data);
                        owner->data=NULL;
                        owner->length=0;
                    }
                    continue;
                }
                bool answering=request.osc52;
                if (selection_read(d, &request, &e, &paste)) {
                    if (answering) osc_finish(d,win,v,clipboard,&paste,grant);
                    else if (find.active) {
                        posix_find(v,&find,FIND_INSERT,paste.text,paste.size);
                        paste_clear(&paste);
                    } else request_paste(d,win,v,&paste,&dialog,&options,&f.font,close);
                    dirty = true;
                    continue;
                }
            }
            unsigned dispatch=0;
            if (e.type == KeyPress || e.type == KeyRelease) {
                unsigned k = e.xkey.keycode & 255;
                if (e.type == KeyRelease && consumed[k]) {
                    consumed[k] = held[k] = 0;
                    continue;
                }
                if (e.type==KeyRelease && find.active) { held[k]=0; continue; }
                /* XIM commits use keycode zero and have no matching release. */
                if (e.type == KeyPress && k && consumed[k] && !find.active) continue;
                KeySym sym = XLookupKeysym(&e.xkey, 0);
                if (paste.text && e.type == KeyPress) {
                    consumed[k] = 1;
                    if (sym == XK_Escape) paste_clear(&paste);
                    else if (sym == XK_Return || sym == XK_KP_Enter) {
                        if (paste.accept && paste.button) confirm_selection(d,win,v,clipboard,&request,&paste,grant);
                        else paste_clear(&paste);
                    } else if (sym == XK_Tab || sym == XK_Left || sym == XK_Right ||
                               sym == XK_Up || sym == XK_Down) paste.accept = !paste.accept;
                    else if (sym==XK_Home) { paste.page=0; paste.pressed=0; }
                    else if (sym==XK_Next || sym==XK_Prior) paste_page(&paste,sym==XK_Next);
                    dirty = true;
                    continue;
                }
                unsigned mask = e.xkey.state & (ControlMask | ShiftMask | Mod1Mask | Mod4Mask);
                if (e.type==KeyPress && (find.active || links.snapshot || unicode_input.active || !(e.xkey.state & Mod5Mask))) {
                    KeySym binding=sym;
                    if (sym>=XK_KP_Space && sym<=XK_KP_Equal) {
                        unsigned used;
                        XkbLookupKeySym(d,e.xkey.keycode,e.xkey.state,&used,&binding);
                    }
                    unsigned mods=(mask & ControlMask ? KM_CTRL : 0) | (mask & ShiftMask ? KM_SHIFT : 0) |
                        (mask & Mod1Mask ? KM_ALT : 0) | (mask & Mod4Mask ? KM_SUPER : 0);
                    unsigned key=config_key(XKeysymToString(binding),&mods);
                    if (links.snapshot) {
                        KeySym active=binding;
                        unsigned used;
                        XkbLookupKeySym(d,e.xkey.keycode,e.xkey.state,&used,&active);
                        if (key==TERMOLE_KEYPAD_BASE+13) key=13;
                        bool had_target=links.target!=NULL;
                        enum link_result result=link_press(&links,&options.config.shortcuts,key,mods,key_scalar(active),
                            (e.xkey.state&Mod5Mask)!=0,options.config.style.insert_uppercase);
                        if (result==LINK_COPY || result==LINK_INSERT) {
                            char *copy=strdup(links.target);
                            size_t n=strlen(links.target);
                            if (copy && own_selection(d,win,&copied,e.xkey.time,copy,n) &&
                                result==LINK_INSERT && (paste.text=strdup(links.target))) {
                                paste.size=n;
                                request_paste(d,win,v,&paste,&dialog,&options,&f.font,close);
                            }
                        } else if (result==LINK_OPEN) launch_link(&bell,&links);
                        else if (!had_target && result==LINK_WAIT && links.target)
                            link_dialog=prepare_link(d,win,&links,&dialog,&options,&f.font,close);
                        link_finish(&links,result);
                        dirty=true;
                        consumed[k]=1;
                        continue;
                    }
                    if (unicode_input.active) {
                        char bytes[4];
                        if (key==TERMOLE_KEYPAD_BASE+13) key=13;
                        size_t n=unicode_press(&unicode_input,key,(mods&KM_CTRL)!=0,bytes);
                        if (n && find.active) posix_find(v,&find,FIND_INSERT,bytes,n);
                        else if (n) posix_send(v,bytes,n);
                        dirty=true;
                        consumed[k]=1;
                        continue;
                    }
                    if (find.active) {
                        consumed[k]=1;
                        int op=(e.xkey.state & Mod5Mask) ? 0 : find_binding(&options.config.shortcuts,key,mods);
                        if (op==MODE_CLIPBOARD_PASTE || op==MODE_PRIMARY_PASTE)
                            selection_start(d,&request,op==MODE_CLIPBOARD_PASTE ? clipboard : XA_PRIMARY,e.xkey.time);
                        else if (op==MODE_UNICODE_INPUT) unicode_input=(termole_unicode_input){.active=1};
                        else if (op) {
                            posix_find(v,&find,op,NULL,0);
                            if (op==MODE_COMMIT && find.hit.first>=0)
                                publish_selection(d,win,v,&primary,&copied,TERMOLE_SELECTION_PRIMARY,e.xkey.time);
                            if (!find.active) selection_cancel(d,&request);
                        } else if (!(mods&(KM_CTRL|KM_ALT|KM_SUPER)) || (e.xkey.state&Mod5Mask)) {
                            char buf[FIND_CAP];
                            Status status;
                            KeySym typed;
                            int n=ic && !ime_disabled ?
                                Xutf8LookupString(ic,&e.xkey,buf,sizeof buf,&typed,&status) :
                                XLookupString(&e.xkey,buf,sizeof buf,&typed,NULL);
                            if (n>0 && n<=(int)sizeof buf && (unsigned char)buf[0]>=32 && buf[0]!=127)
                                posix_find(v,&find,FIND_INSERT,buf,(size_t)n);
                        }
                        dirty=true;
                        continue;
                    }
                    if (script_shortcut(options.host,key,mods)) {
                        consumed[k]=1;
                        continue;
                    }
                    unsigned action=termole_shortcut(&options.config.shortcuts,key,mods);
                    if (termole_history_action(action) && posix_modes(v).alternate_screen) action=0;
                    if (action && !(options.tui.path && action==TERMOLE_SHORTCUT_COPY)) {
                        consumed[k]=1;
                        dispatch=action;
                    }
                }
            }
            if (paste.text && (e.type == ButtonPress || e.type == ButtonRelease || e.type == MotionNotify)) {
                if (e.type!=MotionNotify && e.xbutton.button==Button1) {
                    int hit = paste_pointer(&paste, (e.xbutton.x - f.font.style.pad_x) / f.font.width,
                                          (e.xbutton.y - f.font.style.pad_y) / f.font.height,e.type==ButtonPress);
                    if (hit > 0) confirm_selection(d,win,v,clipboard,&request,&paste,grant);
                    if (hit < 0) paste_clear(&paste);
                    dirty = true;
                }
                continue;
            }
            if (!options.tui.path && (e.type == ButtonPress || e.type == ButtonRelease || e.type == MotionNotify)) {
                bool motion = e.type == MotionNotify;
                bool release = e.type == ButtonRelease;
                unsigned state = motion ? e.xmotion.state : e.xbutton.state;
                unsigned raw = motion ? 0 : e.xbutton.button;
                unsigned button = motion ? mouse_first(&capture) : raw <= 3 ? raw - 1 :
                                  raw <= 7 ? raw + 60 : raw + 120;
                if (links.snapshot && !capture.count && !dragging) continue;
                bool owned = release && mouse_release(&capture,button);
                unsigned mods=(state&ControlMask ? KM_CTRL : 0) | (state&ShiftMask ? KM_SHIFT : 0) |
                    (state&Mod1Mask ? KM_ALT : 0) | (state&Mod4Mask ? KM_SUPER : 0);
                if (find.active && !capture.count && !dragging) {
                    if (!motion && !release &&
                        mouse_lookup(&options.config.mouse,button,mods,1)==TERMOLE_SHORTCUT_PRIMARY)
                        selection_start(d,&request,XA_PRIMARY,e.xbutton.time);
                    continue;
                }
                bool bypass=mouse_bypass(&options.config.mouse,mods);
                bool local=!motion && !release && !capture.count && !dragging &&
                    (bypass || !posix_modes(v).mouse_tracking);
                if (local) {
                    bool is_wheel=raw>=4 && raw<=7;
                    if (is_wheel || last_button!=raw || last_mods!=mods) clicks.count=0;
                    last_button=raw;
                    last_mods=mods;
                    unsigned count=is_wheel ? 1 : mouse_press_count(&clicks,(uint32_t)e.xbutton.time,
                        e.xbutton.x,e.xbutton.y,400,2,2,-1);
                    dispatch=mouse_lookup(&options.config.mouse,button,mods,count);
                    if (termole_history_action(dispatch) && posix_modes(v).alternate_screen) dispatch=0;
                }
                bool begin=local && dispatch>=MOUSE_BEGIN && dispatch<=MOUSE_EXTEND_CELL;
                if (begin || (dragging && (motion || (release && raw==dragging)))) {
                    int x=(motion ? e.xmotion.x : e.xbutton.x)-f.font.style.pad_x;
                    int y=(motion ? e.xmotion.y : e.xbutton.y)-f.font.style.pad_y;
                    if (begin && (raw==Button1 || raw==Button3) && !dragging &&
                        (state & (ControlMask|ShiftMask|Mod1Mask|Mod4Mask))==(ControlMask|ShiftMask)) {
                        bool copy=raw==Button3;
                        const regex_rules *rules=&options.config.rules;
                        termole_links *snapshot=posix_match_links(v,&options.config.style.url_letters,copy,
                                                                  regex_value(rules,rules->url),true);
                        const char *uri=link_pick(&links,snapshot,x,y,f.font.width,f.font.height,copy);
                        if (uri) {
                            clicks.count=0;
                            if (copy) {
                                char *bytes=strdup(uri);
                                if (bytes) own_selection(d,win,&copied,e.xbutton.time,bytes,strlen(uri));
                                link_close(&links);
                            } else link_dialog=prepare_link(d,win,&links,&dialog,&options,&f.font,close);
                            dirty=true;
                            continue;
                        }
                    }
                    int action=TERMOLE_DRAG_UPDATE;
                    if (begin) {
                        static const int drags[]={TERMOLE_DRAG_BEGIN,TERMOLE_DRAG_BLOCK,
                            TERMOLE_DRAG_WORD,TERMOLE_DRAG_TOKEN,TERMOLE_DRAG_QUOTE,TERMOLE_DRAG_ROW,
                            TERMOLE_DRAG_EXTEND,TERMOLE_DRAG_EXTEND_CELL};
                        action=drags[dispatch-MOUSE_BEGIN];
                    }
                    bool valid=posix_drag(v,y/f.font.height,x/f.font.width,action);
                    if (!valid || release) dragging=0;
                    else if (begin) dragging=raw;
                    if (motion && dragging && selection_scroll_lines(y,f.font.height,rows)) {
                        clicks.count=0;
                        edge_x=x;
                        edge_y=y;
                        if (!edge_due) edge_due=monotonic_ms()+SELECTION_SCROLL_MS;
                    } else edge_due=0;
                    if (valid && release) {
                        posix_drag(v,0,0,TERMOLE_DRAG_END);
                        publish_selection(d,win,v,&primary,&copied,options.config.selection_target,e.xbutton.time);
                    }
                    continue;
                }
                if (!local && raw <= 9 && (owned || (!release && (!bypass || capture.count)))) {
                    termole_mouse_event event = {0};
                    event.x = (motion ? e.xmotion.x : e.xbutton.x) - (int)f.font.style.pad_x;
                    event.y = (motion ? e.xmotion.y : e.xbutton.y) - (int)f.font.style.pad_y;
                    event.cell_width = f.font.width;
                    event.cell_height = f.font.height;
                    event.button = button;
                    event.action = motion ? TERMOLE_MOUSE_MOTION : release ? TERMOLE_MOUSE_RELEASE : TERMOLE_MOUSE_PRESS;
                    if (focused) event.modifiers = (state & ShiftMask ? 4 : 0) |
                        (state & Mod1Mask ? 8 : 0) | (state & ControlMask ? 16 : 0);
                    if (posix_report_mouse(v,&event)) {
                        if (!motion && !release) mouse_hold(&capture,button);
                        if (raw >= 4 && raw <= 7) wheel = (wheel_state){0};
                        continue;
                    }
                }
            }
            if (dispatch==MOUSE_UP || dispatch==MOUSE_DOWN) {
                termole_modes modes=posix_modes(v);
                int lines=wheel_accumulate(&wheel,modes.alternate_screen ? WHEEL_ALTERNATE : WHEEL_PRIMARY,
                    e.xbutton.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask),
                    dispatch==MOUSE_UP ? -120 : 120, options.config.scroll_multiplier);
                if (lines) posix_scroll(v,lines);
                continue;
            }
            if (dispatch) {
                unsigned action=dispatch;
                Time event_time=e.type==KeyPress ? e.xkey.time : e.xbutton.time;
                if (action==ACTION_SEARCH_START) {
                    selection_cancel(d,&request);
                    posix_find(v,&find,FIND_BEGIN,NULL,0);
                    dirty=true;
                    continue;
                }
                if (link_action(action) || termole_regex_action(action)) {
                    link_request q=link_request_for(&options.config.rules,action);
                    if (!q.action) continue;
                    link_begin(&links,posix_match_links(v,&options.config.style.url_letters,
                               q.action==ACTION_URL_COPY,q.pattern,q.urls),q);
                    dirty=true;
                    continue;
                }
                if (action==ACTION_UNICODE_INPUT) {
                    unicode_input=(termole_unicode_input){.active=1};
                    dirty=true;
                    continue;
                }
                if (action==MOUSE_MINIMIZE || action==ACTION_MINIMIZE) { XIconifyWindow(d,win,screen); continue; }
                if (action==ACTION_FULLSCREEN || action==MOUSE_MAXIMIZE || action==ACTION_MAXIMIZE) {
                    Atom a=action==ACTION_FULLSCREEN ? full : XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_HORZ",False);
                    Atom b=action==ACTION_FULLSCREEN ? None : XInternAtom(d,"_NET_WM_STATE_MAXIMIZED_VERT",False);
                    XEvent request_mode={0};
                    request_mode.xclient=(XClientMessageEvent){.type=ClientMessage,.display=d,.window=win,
                        .message_type=state,.format=32,.data.l={2,(long)a,(long)b,1,0}};
                    XSendEvent(d,DefaultRootWindow(d),False,SubstructureRedirectMask|SubstructureNotifyMask,&request_mode);
                    continue;
                }
                if (action==ACTION_QUIT) { user_close=true; goto done; }
                if (termole_pipe_action(action)) {
                    pipe_snapshot(v,&bell,&options.config,action);
                    continue;
                }
                if (action==ACTION_SPAWN_TERMINAL) {
                    open_terminal(v,&bell,&options,NULL);
                    continue;
                }
                int delta=termole_scroll_delta(action,rows);
                if (action==ACTION_PROMPT_PREV || action==ACTION_PROMPT_NEXT)
                    posix_scroll_prompt(v,action==ACTION_PROMPT_PREV ? -1 : 1);
                else if (delta) posix_scroll_history(v,delta);
                else if (action>=TERMOLE_TEXT_ACTION) {
                    unsigned length=0;
                    const char *bytes=termole_shortcut_bytes(&options.config.shortcuts,action,&length);
                    if (bytes) posix_send(v,bytes,length);
                } else if (action==TERMOLE_SHORTCUT_COPY)
                    publish_selection(d,win,v,&primary,&copied,TERMOLE_SELECTION_CLIPBOARD,event_time);
                else if (action==TERMOLE_SHORTCUT_PRIMARY || action==TERMOLE_SHORTCUT_PASTE)
                    selection_start(d,&request,action==TERMOLE_SHORTCUT_PASTE ? clipboard : XA_PRIMARY,event_time);
                else if (config_theme_action(&options.config,action)) {
                    f.font.style=options.config.style;
                    grid_align(options.config.layout, &f.font.style, w,h,f.font.width,f.font.height,fullscreen,maximized);
                    posix_set_colors(v,config_colors(&options.config),config_graphics(&options.config));
                    posix_set_light_theme(v,options.config.light);
                    f.font.foreground=options.config.foreground;
                    f.font.background=options.config.background;
                    XSetWindowBackground(d,win,cmap ? 0 : rgb30 ? xrgb_to_rgb30(f.font.background) : f.font.background);
                    dirty=true;
                }
                if (action!=ACTION_RELOAD) {
                    next=options.config;
                    if (!config_zoom_action(&next,action,font_dpi(d,screen,&next),18)) continue;
                    settings=true;
                }
                reload_requested=true;
            }
            if (reload_requested) {
                script_host *replacement=NULL;
                if (!settings && !config_prepare_live(options.path,options.directory,&options.config,&next,options.host,&replacement)) {
                    if (remote) { reload_vote(&transaction,false); reload_done(&transaction,false); }
                    continue;
                }
                typeface candidate = {0};
                bool valid=load_font(&candidate,&next,font_dpi(d,screen,&next));
                if (remote ? !reload_vote(&transaction,valid) : !valid) {
                    script_close(replacement);
                    release_font(&candidate);
                    if (remote) reload_done(&transaction,false);
                    if (!valid) app_log(APP_ERROR,"termen: reload failed (FontMetrics)\n");
                    continue;
                }
                grid_layout next_grid=grid_active(next.layout,fullscreen,maximized);
                int c = grid_cells(w - grid_horizontal(next_grid), candidate.font.width), r = grid_cells(h - grid_vertical(next_grid), candidate.font.height);
                int new_width=0,new_height=0;
                if (next.resize_keep_grid && !fullscreen && !maximized &&
                    (candidate.font.width != f.font.width || candidate.font.height != f.font.height ||
                     grid_horizontal(next.layout)!=grid_horizontal(options.config.layout) ||
                     grid_vertical(next.layout)!=grid_vertical(options.config.layout))) {
                    int width=cols*candidate.font.width+grid_horizontal(next.layout);
                    int height=rows*candidate.font.height+grid_vertical(next.layout);
                    if (width<=65535 && height<=65535) {
                        new_width=width;
                        new_height=height;
                        c=cols;
                        r=rows;
                    }
                }
                bool resize=c!=cols || r!=rows || candidate.font.width!=f.font.width || candidate.font.height!=f.font.height;
                bool resized=!resize || posix_resize(v,c,r,candidate.font.width,candidate.font.height);
                if (remote ? !reload_grid_ready(resized) : !resized) {
                    if (resize && resized && !posix_resize(v,cols,rows,f.font.width,f.font.height))
                        app_log(APP_ERROR,"termen: could not restore PTY grid\n");
                    script_close(replacement);
                    release_font(&candidate);
                    if (remote) reload_done(&transaction,false);
                    continue;
                }
                if (new_width) {
                    // A GLX drawable can resize before ConfigureNotify.
                    exposed=true;
                    XResizeWindow(d,win,new_width,new_height);
                }
                cols = c;
                rows = r;
                render_cache_reset(&cache);
                release_font(&f);
                resize_due = 0;
                f = candidate;
                f.font.context = &f;
                frame_hints(d,win,options.borderless,&next,maximized);
                active_grid=next_grid;
                grid_hints(d, win, active_grid, &f.font);
                grid_align(next.layout, &f.font.style, w,h,f.font.width,f.font.height,fullscreen,maximized);
                if (memcmp(&options.config.width_policy, &next.width_policy, sizeof next.width_policy))
                    posix_set_width(v, next.width_policy);
                if (options.config.disable_alternate_scroll != next.disable_alternate_scroll)
                    posix_set_alternate_scroll(v, !next.disable_alternate_scroll);
                if (options.config.scroll_multiplier != next.scroll_multiplier) wheel = (wheel_state){0};
                if (!posix_set_word_delimiters(v,config_word_delimiters(&next)))
                    app_log(APP_ERROR,"termen: cannot reload word delimiters\n");
                posix_set_cursor_default(v,config_cursor_code(&next));
                posix_set_colors(v,config_colors(&next),config_graphics(&next));
                if (settings) posix_set_light_theme(v,next.light);
                posix_allow_focused_notifications(v,next.allow_focused_notifications);
                if (pointer_hidden && !next.hide_when_typing) {
                    XDefineCursor(d,win,shown_pointer);
                    pointer_hidden=false;
                }
                if (!app_override && strcmp(options.config.app_id,next.app_id)) set_app_id(d,win,next.app_id);
                if (desktop.helper.active && !notice_same_backend(&options.config,&next))
                    desktop_clear(&desktop,true);
                options.config = next;
                osc_policy(d,v,focused && mapped ? next.osc52 : OSC52_DISABLED,&paste,&request);
                posix_configure_render(v,next.render_lower_ns,next.render_upper_ns);
                if (!settings) {
                    if (!desktop.helper.active) desktop_clear(&desktop,true);
                    else desktop.scripted=false;
                    script_close(options.host);
                    options.host=replacement;
                    script_clear_shared(options.host);
                    if (hosted_mode) {
                        if (remote) reload_clear_once(script_clear_server);
                        else if (endpoint.id) script_clear_server(endpoint.id);
                    }
                    script_bind(options.host,&options.config);
                    posix_reset_shell_events(v,options.host!=NULL);
                    // Keep immediate replies to the theme report in the new event queue.
                    posix_set_light_theme(v,next.light);
                    posix_emit(options.host,v,"reload",cols,rows);
                }
                XSetWindowBackground(d, win, cmap ? 0 : rgb30 ? xrgb_to_rgb30(f.font.background) : f.font.background);
                strcpy(shown_title, posix_title(v, next.title, next.locked_title));
                set_title(d, win, shown_title);
                if (remote) reload_done(&transaction,true);
                dirty = true;
                continue;
            }
            if (e.type == KeyPress || e.type == KeyRelease) {
                unsigned k = e.xkey.keycode & 255;
                enum key_action action = e.type == KeyRelease ? KEY_RELEASE : held[k] ? KEY_REPEAT : KEY_PRESS;
                held[k] = k && e.type == KeyPress;
                if (keypress(v,ime_disabled ? NULL : ic,&e.xkey,action) && focused &&
                    options.config.hide_when_typing && !pointer_hidden) {
                    Window root,child;
                    int rx,ry,x,y;
                    unsigned state;
                    if (XQueryPointer(d,win,&root,&child,&rx,&ry,&x,&y,&state) &&
                        x>=0 && y>=0 && x<w && y<h && child==None) {
                        if (!blank) blank=blank_cursor(d,win);
                        if (blank) {
                            XDefineCursor(d,win,blank);
                            pointer_hidden=true;
                        }
                    }
                }
            }
            if (options.tui.path && e.type == MotionNotify)
                posix_mouse(v, "move", (e.xmotion.x - f.font.style.pad_x) / f.font.width, (e.xmotion.y - f.font.style.pad_y) / f.font.height);
            if (options.tui.path && (e.type == ButtonPress || e.type == ButtonRelease)) {
                bool down = e.type == ButtonPress;
                const char *type = NULL;
                switch (e.xbutton.button) {
                case Button1: type = down ? "down" : "up"; break;
                case Button3: type = down ? "rightDown" : "rightUp"; break;
                case Button4: if (down) type = "wheelUp"; break;
                case Button5: if (down) type = "wheelDown"; break;
                }
                if (type) posix_mouse(v, type, (e.xbutton.x - f.font.style.pad_x) / f.font.width, (e.xbutton.y - f.font.style.pad_y) / f.font.height);
            }
            if ((e.type==MapNotify && e.xmap.window==win) ||
                (e.type==UnmapNotify && e.xunmap.window==win)) {
                mapped=e.type==MapNotify;
                if (mapped) exposed=dirty=true;
                posix_visibility(v,mapped);
                osc_policy(d,v,focused && mapped ? options.config.osc52 : OSC52_DISABLED,&paste,&request);
            }
            if (e.type == FocusIn || e.type == FocusOut) {
                if (e.xfocus.mode == NotifyGrab || e.xfocus.mode == NotifyUngrab ||
                    e.xfocus.detail == NotifyInferior) continue;
                if (e.type==FocusOut && dialog.authorization && dialog.window && osc_focused(d,dialog.window))
                    continue;
                if (focused != (e.type == FocusIn)) {
                    osc_policy(d,v,e.type==FocusIn && mapped ? options.config.osc52 : OSC52_DISABLED,&paste,&request);
                    posix_focus(v,e.type==FocusIn);
                    posix_emit(options.host,v,focused ? "blur" : "focus",cols,rows);
                }
                focused = e.type == FocusIn;
                if (!focused) {
                    paste.pressed=0;
                    dragging=0;
                    clicks.count=0;
                    edge_due=0;
                    memset(held, 0, sizeof held);
                    memset(consumed, 0, sizeof consumed);
                    selection_cancel(d, &request);
                }
                if (ic && focused && !ime_disabled) XSetICFocus(ic);
                if (ic && !focused) XUnsetICFocus(ic);
                dirty = true;
            }
            if (e.type == Expose && e.xexpose.window==win) exposed=dirty=true;
            if (e.type == ConfigureNotify) {
                if (w != e.xconfigure.width || h != e.xconfigure.height) {
                    exposed=true;
                    paste.pressed=paste.button=0;
                    paste.accept=false;
                    uint32_t delay = fullscreen || maximized ? 0 : options.config.layout.delay_ms;
                    resize_due = monotonic_ms() + delay;
                }
                w = e.xconfigure.width;
                h = e.xconfigure.height;
                grid_align(options.config.layout, &f.font.style, w,h,f.font.width,f.font.height,fullscreen,maximized);
                posix_window_pixels(v,window_pixels(d,win,w,h));
                dirty = true;
            }
        }
        if (dialog.app) {
            bool allowed=false;
            if (link_dialog && !links.target) dialog.cancelled=true;
            if (dialog.authorization && (!paste.osc52_target || !mapped ||
                !posix_osc52_check(v,grant.epoch,NULL,0) ||
                XGetSelectionOwner(d,grant.target=='c'?clipboard:XA_PRIMARY)!=grant.owner ||
                (!osc_focused(d,win) && !(dialog.window && osc_focused(d,dialog.window)))))
                dialog.cancelled=true;
            if (!x11_confirmation_poll(d,&dialog,&f.font,&allowed)) {
                x11_confirmation_close(d,win,&dialog);
                if (focused && !osc_focused(d,win)) {
                    focused=false;
                    osc_policy(d,v,OSC52_DISABLED,&paste,&request);
                    posix_focus(v,false);
                    posix_emit(options.host,v,"blur",cols,rows);
                }
                allowed=allowed && !retained && posix_running(v);
                if (link_dialog) {
                    link_dialog=false;
                    if (allowed && links.target) launch_link(&bell,&links);
                    link_finish(&links,allowed?LINK_OPEN:LINK_CANCEL);
                } else if (allowed)
                    confirm_selection(d,win,v,clipboard,&request,&paste,grant);
                else paste_clear(&paste);
                dirty=true;
            }
        }
        if (resize_due && monotonic_ms() >= resize_due) {
            resize_due = 0;
            int c = grid_cells(w - grid_horizontal(active_grid), f.font.width);
            int r = grid_cells(h - grid_vertical(active_grid), f.font.height);
            if ((c != cols || r != rows) && posix_resize(v, c, r, f.font.width, f.font.height)) {
                link_close(&links);
                cols=c;
                rows=r;
                posix_emit(options.host,v,"resize",cols,rows);
                // ConfigureNotify can trigger a swap with the old grid while
                // the PTY resize is pending. The first settled grid must
                // repaint even when its visible instances compare equal.
                exposed = dirty = true;
            }
        }
        if (edge_due && monotonic_ms()>=edge_due) {
            int lines=selection_scroll_lines(edge_y,f.font.height,rows);
            if (dragging && lines && posix_drag(v,lines,edge_x/f.font.width,TERMOLE_DRAG_SCROLL))
                edge_due=monotonic_ms()+SELECTION_SCROLL_MS;
            else edge_due=0;
        }
        if (readback->state==CLIP_REQUEST && (!focused || !mapped || dialog.app ||
            (options.config.osc52!=OSC52_PASTE && options.config.osc52!=OSC52_ENABLED)))
            readback->state=CLIP_DONE;
        if (focused && mapped && options.config.osc52 && !dialog.app) {
            bool pending=paste.osc52_target!=0;
            osc_pump(d,win,v,&primary,&copied,&request,&paste,&grant,
                     find.active || links.snapshot || unicode_input.active,&dirty,readback);
            if (!pending && paste.osc52_target && !options.tui.path) {
                confirmation_request question={paste.osc52_target=='c'?CONFIRM_CLIPBOARD:CONFIRM_PRIMARY,NULL,0};
                x11_confirmation_start(d,win,&dialog,options.config.confirmations[question.kind],&question,&f.font,close);
            }
        }
        if (find.active) posix_find(v,&find,FIND_REFRESH,NULL,0);
        if (posix_refresh(v, &frame)) {
            const char *title = posix_title(v, options.config.title, options.config.locked_title);
            if (strcmp(title, shown_title)) {
                strcpy(shown_title, title);
                set_title(d, win, shown_title);
            }
            dirty = true;
        }
        struct timespec tick;
        clock_gettime(CLOCK_MONOTONIC,&tick);
        if (text_update(&text_blink,&frame,f.font.style.dim_amount,dirty,
                        (uint64_t)tick.tv_sec*1000 + tick.tv_nsec/1000000)) dirty = true;
        if (cursor_update(&timer,&frame,&f.font.style,focused,
                          (uint64_t)tick.tv_sec*1000 + tick.tv_nsec/1000000)) dirty = true;
#ifdef TERMOLE_GPU_GLYPHS
        // A static prompt may never request another frame. Schedule one full
        // repaint at each bounded retry deadline, even without new PTY data.
        if (!rgb30 && !gpu && !startup.pending && retry.failures && gpu_ready(&retry,monotonic_ms()))
            exposed=dirty=true;
        if (startup.pending && atomic_load(&startup.ready)) {
            gpu=finish_gl(&startup);
            // Order the last software copy before presentation on the GL connection.
            XSync(d,False);
            if (gl_glyph_activate(gpu)) {
                render_cache_reset(&cache);
                exposed=dirty=true;
            } else {
                gl_glyph_close(gpu);
                gpu=NULL;
                gpu_lost(&retry,monotonic_ms());
            }
        }
#endif
        if (dirty && frame.cells) {
            if (preedit_font && !ime_disabled)
                update_input_spot(ic,&spot,f.font.style.pad_x+frame.cursor_column*f.font.width,
                                  f.font.style.pad_y+(frame.cursor_row+1)*f.font.height);
            if (!image || image->width != w || image->height != h) {
                render_cache_reset(&cache);
                if (image) XDestroyImage(image);
                free(xrgb);
                xrgb=NULL;
                image = XCreateImage(d, visual, cmap ? 32 : DefaultDepth(d, screen), ZPixmap, 0, NULL, w, h, 32, 0);
                if (!image || image->bits_per_pixel != 32 || image->bytes_per_line != 4*w ||
                    (size_t)w * h > 64000000 || !(image->data = calloc(h, image->bytes_per_line)) ||
                    (rgb30 && !(xrgb=calloc(h,image->bytes_per_line))))
                    goto done;
            }
            termole_frame shown = frame;
            if (find.active) { shown.find=&find; shown.cursor_visible=0; }
            if (!paste.text) shown.unicode_input=unicode_input;
            if (!link_dialog && links.snapshot && (paste.text || !link_draw(&links,&f.font.style,&shown)))
                link_close(&links);
            if (bell.flash_until) shown.flash_argb=config_flash(&options.config);
            if (timer.hidden) shown.cursor_visible = 0;
            shown.text_dim = text_blink.dim;
            if (paste.text && !dialog.app) {
                size_t bytes = (size_t)frame.columns * frame.rows * sizeof(termole_cell);
                shown.cells = malloc(bytes);
                if (!shown.cells) goto done;
                memcpy(shown.cells, frame.cells, bytes);
                shown.scroll_offset = 0;
                paste_draw(&paste, &shown, &f.font.style);
            }
            f.font.argb=cmap!=None;
            f.font.effect=options.config.effect;
            bool want_blur=background_blur(f.font.effect,&shown.colors,cmap!=None);
            if (want_blur!=blur) {
                Atom region=XInternAtom(d,"_KDE_NET_WM_BLUR_BEHIND_REGION",False);
                if (want_blur) XChangeProperty(d,win,region,XA_CARDINAL,32,PropModeReplace,NULL,0);
                else XDeleteProperty(d,win,region);
                blur=want_blur;
            }
            f.font.border=active_grid.border;
#ifdef TERMOLE_GPU_GLYPHS
            f.font.scene=NULL;
            f.font.defer_pixels=true;
            if (!rgb30 && gpu) {
                if (scene.pixels || draw_list_init(&scene,2048)) f.font.scene=&scene;
                else {
                    gl_glyph_close(gpu);
                    gpu=NULL;
                    gpu_lost(&retry,monotonic_ms());
                }
            }
#endif
#ifdef TERMOLE_RENDER_TRACE
            f.mask_loads=0;
#endif
            TRACE_TIME(compose_start);
            bool rendered = render_cached(&cache,rgb30 ? xrgb : (uint32_t *)image->data, w, h, &f.font, &shown, focused);
            TRACE_TIME(composed);
            TRACE_SPAN("compose",compose_start,composed,shown.serial);
            TRACE_SPAN("mask_loads",composed,composed,f.mask_loads);
            if (!rendered) {
                if (paste.text && shown.cells != frame.cells) free(shown.cells);
                goto done;
            }
            if (rgb30 && cache.bottom>cache.top) {
                size_t offset=(size_t)cache.top*w;
                surface_convert(xrgb+offset,(uint32_t *)image->data+offset,w,cache.bottom-cache.top,
                                10,true,f.font.placement.workers);
            }
            // The backing image survives exposure, but the window contents
            // may not. A fresh image and cache invalidation also cover all rows.
            int top=exposed ? 0 : cache.top;
            int bottom=exposed ? h : cache.bottom;
#ifdef TERMOLE_GPU_GLYPHS
            if (f.font.scene) {
                f.font.scene=NULL;
                if (gl_glyph_present(gpu,&scene,exposed)) {
                    if (!first_gl) {
                        first_gl=true;
#ifdef TERMOLE_GL_PROBE
                        gl_glyph_signal(gpu);
#endif
                        TRACE_TIME(presented);
                        TRACE_SPAN("gl_first",presented,presented,0);
                    }
                    gpu_presented(&retry);
                    bottom=top;
                } else {
                    if (scene.valid) {
                        gl_glyph_close(gpu);
                        gpu=NULL;
                        gpu_lost(&retry,monotonic_ms());
                    }
                    // The image is scratch between hardware frames. Restore
                    // every pixel from this exact snapshot, including paste UI.
                    render_cache_reset(&cache);
                    rendered=termole_render((uint32_t *)image->data,w,h,&f.font,&shown,focused);
                    top=0;
                    bottom=h;
                }
            }
#endif
            if (paste.text && shown.cells != frame.cells) free(shown.cells);
            if (!rendered) goto done;
            if (bottom>top) {
#ifdef TERMOLE_GL_PROBE
                if (first_gl) {
                    XDeleteProperty(d,win,XInternAtom(d,"_TERMOLE_TEST_GL_RENDERER",False));
                }
#endif
                TRACE_TIME(upload_start);
                XPutImage(d,win,gc,image,0,top,0,top,w,bottom-top);
                TRACE_TIME(upload_end);
                XFlush(d);
                TRACE_SPAN("xput",upload_start,upload_end,(uint64_t)image->bytes_per_line*(bottom-top));
                TRACE_SPAN("xflush",upload_end,render_ticks(),0);
            }
#ifdef TERMOLE_GPU_GLYPHS
            if (!rgb30 && !gpu && !startup.pending && bottom>top && gpu_ready(&retry,monotonic_ms())) {
                if (!first_software) {
                    XSync(d,False);
                    first_software=true;
                    TRACE_TIME(visible);
                    TRACE_SPAN("soft_first",visible,visible,0);
                }
                atomic_store(&startup.ready,false);
                startup.pending=!gpu_fault("create") &&
                    pthread_create(&startup.thread,NULL,prepare_gl,&startup)==0;
                if (!startup.pending) gpu_lost(&retry,monotonic_ms());
            }
#endif
            exposed=false;
            dirty = false;
        }
        if (!retained && !posix_running(v)) {
            code = posix_wait(v);
            if (options.retention==CLOSE_ON_EXIT || (options.retention==KEEP_FAILED && !code)) break;
            retained = true;
        }
        if (XPending(d)) continue;
        int timeout=script_wait(options.host,16);
        if (resize_due) {
            int64_t remaining = resize_due - monotonic_ms();
            if (remaining < timeout) timeout = remaining <= 0 ? 0 : (int)remaining;
        }
        if (edge_due) {
            int64_t remaining=edge_due-monotonic_ms();
            if (remaining<timeout) timeout=remaining<=0 ? 0 : (int)remaining;
        }
        uint64_t wait=posix_render_wait(v);
        struct timespec delay={0,(long)(wait*100)};
        events[2].fd=posix_app_fd(v,false);
        events[3].fd=posix_app_fd(v,true);
        int ready=wait && wait<(uint64_t)timeout*10000 ? ppoll(events,4,&delay,NULL) : poll(events,4,timeout);
        if (ready>0 && (events[1].revents & POLLIN)) {
            uint64_t count;
            ssize_t drained = read(events[1].fd, &count, sizeof count);
            (void)drained;
        }
    }
done:
    reload_detach(&transaction);
    script_window_close(&endpoint);
    x11_confirmation_close(d,win,&dialog);
    link_close(&links);
    desktop_close(&desktop);
    bell_close(&bell);
    for (int i=0;i<transfer_count;++i) free(transfers[i].data);
    free(primary.data);
    free(copied.data);
    selection_cancel(d, &request);
    paste_clear(&paste);
    if (!hosted_mode) share_stop();
    if (user_close && !retained && !invocation.request->pipe_io && !options.tui.path) {
        XUnmapWindow(d,win);
        XFlush(d);
        code=posix_hangup(v);
    }
    posix_close(v);
    render_cache_reset(&cache);
    free(xrgb);
    if (image) XDestroyImage(image);
    if (ic) XDestroyIC(ic);
    if (preedit_font) XFreeFontSet(d,preedit_font);
    if (im) XCloseIM(im);
    if (shown_pointer) XFreeCursor(d,shown_pointer);
    if (blank) XFreeCursor(d,blank);
    if (cmap) XFreeGC(d,gc);
#ifdef TERMOLE_GPU_GLYPHS
    if (startup.pending) gl_glyph_close(finish_gl(&startup));
    gl_glyph_close(gpu);
    draw_list_destroy(&scene);
#endif
    XDestroyWindow(d, win);
    if (cmap) XFreeColormap(d,cmap);
cleanup:
    free(invocation.owned_environment);
    script_close(options.host);
    if (!hosted_mode) cli_release(invocation.request);
    release_font(&f);
    XCloseDisplay(d);
    return code;
}

int hosted_window(int argc,cli_char **argv,const hosted_io *io)
{
    hosted_mode=io;
    config_client_directory(io->client_directory);
    tui_set_host(io);
    int result=window_entry(argc,argv);
    tui_set_host(NULL);
    config_client_directory(NULL);
    hosted_mode=NULL;
    return result;
}

int main(int argc,char **argv)
{
    int worker_status;
    if (tui_entry(argc,argv,&worker_status)) return worker_status;
    if (!XInitThreads()) return 1;
    saved_handler=XSetErrorHandler(selection_error);
    setlocale(LC_CTYPE,"");
    XSetLocaleModifiers("");
    setenv("TERM", "xterm-256color", 1);
    int result=window_entry(argc,argv);
    // Fontconfig is process-wide. All hosted window workers have returned here.
    FcFini();
    return result;
}
