#define _POSIX_C_SOURCE 200809L
#include "platform/posix_view.h"
#include "cli.h"
#include "gui/software.h"
#include "gui/keyboard.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    FT_Library library;
    FT_Face face;
    int ascent;
    uint32_t *mask;
    termole_font font;
} typeface;

static const uint32_t *glyph(void *ctx, const termole_cell *cell)
{
    typeface *f = ctx;
    int width = f->font.width * 2, height = f->font.height;
    memset(f->mask, 0, (size_t)width * height * sizeof(*f->mask));
    for (int i = 0; i < cell->codepoint_count; ++i) {
        if (FT_Load_Char(f->face, cell->codepoints[i], FT_LOAD_NO_BITMAP)) continue;
        FT_GlyphSlot slot = f->face->glyph;
        if (cell->attributes & TERMOLE_CELL_BOLD) FT_GlyphSlot_Embolden(slot);
        if (cell->attributes & TERMOLE_CELL_ITALIC) FT_GlyphSlot_Oblique(slot);
        if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL)) continue;
        FT_Bitmap *b = &slot->bitmap;
        if (b->pixel_mode != FT_PIXEL_MODE_GRAY) continue;
        for (int y = 0; y < (int)b->rows; ++y) {
            int dy = f->ascent - slot->bitmap_top + y;
            if (dy < 0 || dy >= height) continue;
            for (int x = 0; x < (int)b->width; ++x) {
                int dx = slot->bitmap_left + x;
                if (dx < 0 || dx >= width) continue;
                unsigned a = b->buffer[y * b->pitch + x];
                uint32_t *dest = f->mask + dy * width + dx;
                if (*dest < a) *dest = a;
            }
        }
    }
    return f->mask;
}

static bool load_font(typeface *f, const startup_config *config)
{
    if (FT_Init_FreeType(&f->library)) return false;
    FcPattern *pattern = FcNameParse((const FcChar8 *)(config->family[0] ? config->family : "monospace"));
    if (!pattern) return false;
    FcConfigSubstitute(NULL, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    FcPattern *match = FcFontMatch(NULL, pattern, &result);
    FcPatternDestroy(pattern);
    if (!match) return false;
    FcChar8 *file = NULL;
    int index = 0;
    FcPatternGetInteger(match, FC_INDEX, 0, &index);
    bool ok = FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch &&
              !FT_New_Face(f->library, (char *)file, index, &f->face);
    FcPatternDestroy(match);
    if (!ok || FT_Set_Pixel_Sizes(f->face, 0, config->pixels ? config->pixels : 18)) return false;
    FT_Size_Metrics m = f->face->size->metrics;
    f->ascent = (int)(m.ascender >> 6);
    int w = (int)(m.max_advance >> 6), h = (int)((m.ascender - m.descender) >> 6);
    if (w < 1 || h < 1 || w > 256 || h > 256) return false;
    f->font = (termole_font){w, h, config->foreground, config->background, f, glyph, config->style};
    f->mask = calloc(2 * w * h, sizeof(*f->mask));
    return f->mask != NULL;
}

static void keypress(posix_view *v, XIC ic, XKeyEvent *event)
{
    char bytes[128];
    KeySym key = NoSymbol;
    Status status = 0;
    int n = ic ? Xutf8LookupString(ic, event, bytes, sizeof(bytes), &key, &status)
               : XLookupString(event, bytes, sizeof(bytes), &key, NULL);
    if (status == XBufferOverflow) return;
    int code = SK_NONE;
    switch (key) {
    case XK_Up: code = SK_UP; break;
    case XK_Down: code = SK_DOWN; break;
    case XK_Right: code = SK_RIGHT; break;
    case XK_Left: code = SK_LEFT; break;
    case XK_KP_Begin: code = SK_CENTER; break;
    case XK_End: code = SK_END; break;
    case XK_Home: code = SK_HOME; break;
    case XK_Insert: code = SK_INSERT; break;
    case XK_Delete: code = SK_DELETE; break;
    case XK_Page_Up: code = SK_PAGE_UP; break;
    case XK_Page_Down: code = SK_PAGE_DOWN; break;
    case XK_Tab: code = SK_TAB; break;
    case XK_Return: code = SK_ENTER; break;
    case XK_BackSpace: code = SK_BACKSPACE; break;
    case XK_Escape: code = SK_ESCAPE; break;
    case XK_ISO_Left_Tab: code = SK_TAB; break;
    default:
        if (key >= XK_F1 && key <= XK_F24) code = SK_F1 + (int)(key - XK_F1);
    }
    unsigned mods = 0;
    if (event->state & ShiftMask || key == XK_ISO_Left_Tab) mods |= KM_SHIFT;
    if (event->state & ControlMask) mods |= KM_CTRL;
    if (event->state & Mod1Mask) mods |= KM_ALT;
    if (event->state & Mod4Mask) mods |= KM_SUPER;
    if (code) {
        n = (int)encode_special_key(code, mods, posix_modes(v).application_cursor, bytes, sizeof bytes);
    } else if (n > 0 && (mods & KM_ALT)) {
        char prefixed[sizeof bytes + 1] = {27};
        memcpy(prefixed + 1, bytes, (size_t)n);
        posix_send(v, prefixed, (size_t)n + 1);
        return;
    }
    if (n > 0) posix_send(v, bytes, (size_t)n);
}

static int cells(int pixels, int advance)
{
    int n = pixels / advance;
    return n < 1 ? 1 : n > 1000 ? 1000 : n;
}

static void release_font(typeface *f)
{
    if (f->face) FT_Done_Face(f->face);
    if (f->library) FT_Done_FreeType(f->library);
    free(f->mask);
}

static void set_title(Display *d, Window win, const char *title)
{
    XStoreName(d, win, title);
    XChangeProperty(d, win, XInternAtom(d, "_NET_WM_NAME", False),
                    XInternAtom(d, "UTF8_STRING", False), 8, PropModeReplace,
                    (const unsigned char *)title, (int)strlen(title));
}

int main(int argc, char **argv)
{
    cli_options options = {0};
    int status = parse_cli(argc, argv, &options);
    if (status >= 0) return status;
    setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");
    Display *d = XOpenDisplay(NULL);
    if (!d) { fputs("termole: cannot open X display\n", stderr); return 1; }
    int screen = DefaultScreen(d), code = 1;
    Visual *visual = DefaultVisual(d, screen);
    typeface f = {0};
    if (visual->red_mask != 0xff0000 || visual->green_mask != 0xff00 ||
        visual->blue_mask != 255 || !load_font(&f, &options.config)) {
        fputs("termole: unsupported visual or font unavailable\n", stderr);
        goto cleanup;
    }
    int cols = options.config.columns, rows = options.config.rows;
    int w = cols * f.font.width + 2 * f.font.style.pad_x, h = rows * f.font.height + 2 * f.font.style.pad_y;
    Window win = XCreateSimpleWindow(d, RootWindow(d, screen), 0, 0, w, h, 0, 0, f.font.background);
    char shown_title[2049];
    strcpy(shown_title, options.config.title);
    set_title(d, win, shown_title);
    if (options.borderless) {
        Atom hints = XInternAtom(d, "_MOTIF_WM_HINTS", False);
        unsigned long values[5] = {2, 0, 0, 0, 0};
        XChangeProperty(d, win, hints, hints, 32, PropModeReplace, (unsigned char *)values, 5);
    }
    XSelectInput(d, win, ExposureMask | KeyPressMask | StructureNotifyMask | FocusChangeMask |
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
    Atom close = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, win, &close, 1);
    XIM im = XOpenIM(d, NULL, NULL, NULL);
    XIC ic = im ? XCreateIC(im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                            XNClientWindow, win, NULL) : NULL;
    XMapWindow(d, win);
    XFlush(d);
    setenv("TERM", "xterm-256color", 1);
    char *shell[] = {"/bin/sh", "-c", options.config.shell};
    bool configured = options.first == argc && options.config.shell[0] && !options.tui.path;
    posix_view *v = posix_open(configured ? shell : argv + options.first,
                               configured ? 3 : argc - options.first, cols, rows,
                               options.pipe_io, options.pipe_error, &options.tui);
    termole_frame frame = {0};
    XImage *image = NULL;
    bool focused = false, dirty = true, ime_disabled = false;
    if (!v || !share_listen()) goto done;
    while (v) {
        bool disabled = posix_modes(v).ime_disabled != 0;
        if (ic && disabled != ime_disabled) {
            if (disabled) {
                char *uncommitted = Xutf8ResetIC(ic);
                if (uncommitted) XFree(uncommitted);
                XUnsetICFocus(ic);
            } else if (focused) XSetICFocus(ic);
            ime_disabled = disabled;
        }
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (!ime_disabled && XFilterEvent(&e, None)) continue;
            if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == close) goto done;
            if (e.type == KeyPress && (e.xkey.state & ControlMask) &&
                (e.xkey.state & ShiftMask) && XLookupKeysym(&e.xkey, 0) == XK_F5) {
                startup_config next;
                if (!config_prepare(options.path, options.script, &options.config, &next)) continue;
                typeface candidate = {0};
                if (!load_font(&candidate, &next)) {
                    release_font(&candidate);
                    fputs("termole: could not reload font\n", stderr);
                    continue;
                }
                int c = cells(w - 2 * candidate.font.style.pad_x, candidate.font.width), r = cells(h - 2 * candidate.font.style.pad_y, candidate.font.height);
                if ((c != cols || r != rows) && !posix_resize(v, c, r)) {
                    release_font(&candidate);
                    continue;
                }
                cols = c;
                rows = r;
                release_font(&f);
                f = candidate;
                f.font.context = &f;
                options.config = next;
                XSetWindowBackground(d, win, f.font.background);
                strcpy(shown_title, posix_title(v, next.title, next.locked_title));
                set_title(d, win, shown_title);
                dirty = true;
                continue;
            }
            if (e.type == KeyPress) keypress(v, ime_disabled ? NULL : ic, &e.xkey);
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
            if (e.type == FocusIn || e.type == FocusOut) {
                focused = e.type == FocusIn;
                if (ic && focused && !ime_disabled) XSetICFocus(ic);
                if (ic && !focused) XUnsetICFocus(ic);
                dirty = true;
            }
            if (e.type == Expose) dirty = true;
            if (e.type == ConfigureNotify) {
                w = e.xconfigure.width;
                h = e.xconfigure.height;
                int c = cells(w - 2 * f.font.style.pad_x, f.font.width), r = cells(h - 2 * f.font.style.pad_y, f.font.height);
                if ((c != cols || r != rows) && posix_resize(v, c, r)) { cols = c; rows = r; }
                dirty = true;
            }
        }
        if (posix_refresh(v, &frame)) {
            const char *title = posix_title(v, options.config.title, options.config.locked_title);
            if (strcmp(title, shown_title)) {
                strcpy(shown_title, title);
                set_title(d, win, shown_title);
            }
            dirty = true;
        }
        if (dirty && frame.cells) {
            if (!image || image->width != w || image->height != h) {
                if (image) XDestroyImage(image);
                image = XCreateImage(d, visual, DefaultDepth(d, screen), ZPixmap, 0, NULL, w, h, 32, 0);
                if (!image || image->bits_per_pixel != 32 || image->bytes_per_line != 4*w ||
                    (size_t)w * h > 64000000 || !(image->data = calloc(h, image->bytes_per_line)))
                    goto done;
            }
            if (!termole_render((uint32_t *)image->data, w, h, &f.font, &frame, focused)) goto done;
            XPutImage(d, win, DefaultGC(d, screen), image, 0, 0, 0, 0, w, h);
            XFlush(d);
            dirty = false;
        }
        if (!posix_running(v)) { code = posix_wait(v); break; }
        struct pollfd fd = {ConnectionNumber(d), POLLIN, 0};
        poll(&fd, 1, 16);
    }
done:
    share_stop();
    posix_close(v);
    if (image) XDestroyImage(image);
    if (ic) XDestroyIC(ic);
    if (im) XCloseIM(im);
    XDestroyWindow(d, win);
cleanup:
    release_font(&f);
    XCloseDisplay(d);
    return code;
}
