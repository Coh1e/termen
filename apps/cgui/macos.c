#include "tui_ipc.h"
#include "common/diagnostic.h"
#include "cli.h"
#include "posix_script.h"
#include "gui/software.h"
#include "gui/keyboard.h"
#include "gui/unicode_input.h"
#include "gui/link_mode.h"
#include "gui/paste.h"
#include "gui/wheel.h"
#include "gui/cursor.h"
#include <time.h>
#include <string.h>
#include "platform/posix_view.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdlib.h>
#include <math.h>

/* AppKit calls use the native ABI, including the x86-64 CGRect return convention. */
#define SEND(result, ...) ((result (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
#define CLASS(name) ((id)objc_getClass(name))
#define SEL_OF(name) sel_registerName(name)
#define GET(obj, name) SEND(id)((obj), SEL_OF(name))
#define CALL(obj, name) SEND(void)((obj), SEL_OF(name))

static CGRect object_rect(id view, SEL selector)
{
#if defined(__x86_64__)
    CGRect bounds;
    ((void (*)(CGRect *, id, SEL))objc_msgSend_stret)(&bounds, view, selector);
    return bounds;
#else
    return SEND(CGRect)(view, selector);
#endif
}

typedef struct {
    CTFontRef face;
    CGContextRef scratch;
    uint32_t *mask;
    termole_font font;
} mac_font;

static const uint32_t *cluster(void *, const termole_cell *, const uint32_t *, size_t, bool *);

static const uint32_t *glyph(void *context, const termole_cell *cell)
{
    bool colored;
    return cluster(context,cell,cell->codepoints,cell->codepoint_count,&colored);
}

static const uint32_t *cluster(void *context, const termole_cell *cell, const uint32_t *points,
                               size_t count, bool *colored)
{
    mac_font *f = context;
    *colored=false;
    CFStringRef string = CFStringCreateWithBytes(NULL, (const UInt8 *)points, count*sizeof(*points),
                                                 kCFStringEncodingUTF32LE, false);
    if (!string) return NULL;
    CTFontSymbolicTraits traits = 0;
    if (cell->attributes & TERMOLE_CELL_BOLD) traits |= kCTFontBoldTrait;
    if (cell->attributes & TERMOLE_CELL_ITALIC) traits |= kCTFontItalicTrait;
    CTFontRef variant = traits ? CTFontCreateCopyWithSymbolicTraits(f->face, 0, NULL,
                                                                   traits, traits) : NULL;
    const void *keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    const void *values[] = {variant ? variant : f->face, kCFBooleanTrue};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef run = CFAttributedStringCreate(NULL, string, attributes);
    CTLineRef line = CTLineCreateWithAttributedString(run);
    CGContextClearRect(f->scratch, CGRectMake(0, 0, f->font.width * 2, f->font.height));
    CGContextSetRGBFillColor(f->scratch, 1, 1, 1, 1);
    CGContextSetTextPosition(f->scratch,f->font.placement.dx,
                             f->font.height-f->font.placement.baseline-f->font.placement.dy);
    CTLineDraw(line, f->scratch);
    CGContextFlush(f->scratch);
    CFRelease(line);
    CFRelease(run);
    CFRelease(attributes);
    if (variant) CFRelease(variant);
    CFRelease(string);
    return f->mask;
}

static bool load_font(mac_font *f, CGColorSpaceRef rgb, const startup_config *config)
{
    CFStringRef name = CFStringCreateWithCString(NULL, config->family[0] ? config->family : "Menlo",
                                                kCFStringEncodingUTF8);
    if (!name) return false;
    CGFloat size = config_font_pixels(config,17);
    f->face = CTFontCreateWithName(name, size, NULL);
    CFRelease(name);
    if (!f->face) return false;
    const char *next = strchr(config->families, ',');
    if (next) {
        CFMutableArrayRef cascade = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        if (!cascade) return false;
        unsigned slot=0;
        while (next) {
            ++slot;
            const char *start = next + 1;
            next = strchr(start, ',');
            CFIndex length = next ? (CFIndex)(next - start) : (CFIndex)strlen(start);
            CFStringRef item = CFStringCreateWithBytes(NULL, (const UInt8 *)start, length,
                                                       kCFStringEncodingUTF8, false);
            if (!item) continue;
            CTFontDescriptorRef desc = CTFontDescriptorCreateWithNameAndSize(item,
                termole_face_em(&config->face_sizes,slot,config->zoom,96,size));
            CFRelease(item);
            if (desc) {
                CFArrayAppendValue(cascade, desc);
                CFRelease(desc);
            }
        }
        const void *keys[] = {kCTFontCascadeListAttribute};
        const void *values[] = {cascade};
        CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, values, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFRelease(cascade);
        if (!attrs) return false;
        CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
        CFRelease(attrs);
        if (!desc) return false;
        CTFontRef face = CTFontCreateCopyWithAttributes(f->face, size, NULL, desc);
        CFRelease(desc);
        if (!face) return false;
        CFRelease(f->face);
        f->face = face;
    }
    UniChar ch = 'M';
    CGGlyph g;
    if (!CTFontGetGlyphsForCharacters(f->face, &ch, &g, 1)) return false;
    int w = (int)ceil(CTFontGetAdvancesForGlyphs(f->face, kCTFontOrientationHorizontal, &g, NULL, 1));
    int h = (int)ceil(CTFontGetAscent(f->face)) + (int)ceil(CTFontGetDescent(f->face));
    if (w < 1 || h < 1 || w > 256 || h > 256) return false;
    glyph_placement placement;
    if (!font_measure(&config->face_sizes,config->zoom,96,size,&w,&h,
                      (int)ceil(CTFontGetAscent(f->face)),-CTFontGetUnderlinePosition(f->face),
                      CTFontGetUnderlineThickness(f->face),&placement)) return false;
    f->font = (termole_font){w, h, config->foreground, config->background, f, glyph, config->style, NULL, cluster, false, placement, NULL};
    f->scratch = CGBitmapContextCreate(NULL, 2*w, h, 8, 8*w, rgb,
        kCGBitmapByteOrder32Host | kCGImageAlphaPremultipliedFirst);
    if (!f->scratch) return false;
    f->mask = CGBitmapContextGetData(f->scratch);
    return f->mask != NULL;
}

static void keypress(posix_view *v, id event)
{
    int code;
    switch (SEND(unsigned short)(event, SEL_OF("keyCode"))) {
    case 82: code = SK_KP_0 + 0; break;
    case 83: code = SK_KP_0 + 1; break;
    case 84: code = SK_KP_0 + 2; break;
    case 85: code = SK_KP_0 + 3; break;
    case 86: code = SK_KP_0 + 4; break;
    case 87: code = SK_KP_0 + 5; break;
    case 88: code = SK_KP_0 + 6; break;
    case 89: code = SK_KP_0 + 7; break;
    case 91: code = SK_KP_0 + 8; break;
    case 92: code = SK_KP_0 + 9; break;
    case 65: code = SK_KP_DECIMAL; break;
    case 67: code = SK_KP_MULTIPLY; break;
    case 69: code = SK_KP_ADD; break;
    case 75: code = SK_KP_DIVIDE; break;
    case 76: code = SK_KP_ENTER; break;
    case 78: code = SK_KP_SUBTRACT; break;
    case 81: code = SK_KP_EQUAL; break;
    case 126: code = SK_UP; break;
    case 125: code = SK_DOWN; break;
    case 124: code = SK_RIGHT; break;
    case 123: code = SK_LEFT; break;
    case 119: code = SK_END; break;
    case 115: code = SK_HOME; break;
    case 114: code = SK_INSERT; break;
    case 117: code = SK_DELETE; break;
    case 116: code = SK_PAGE_UP; break;
    case 121: code = SK_PAGE_DOWN; break;
    case 48: code = SK_TAB; break;
    case 36: code = SK_ENTER; break;
    case 51: code = SK_BACKSPACE; break;
    case 53: code = SK_ESCAPE; break;
    case 122: code = SK_F1 + 0; break;
    case 120: code = SK_F1 + 1; break;
    case 99: code = SK_F1 + 2; break;
    case 118: code = SK_F1 + 3; break;
    case 96: code = SK_F1 + 4; break;
    case 97: code = SK_F1 + 5; break;
    case 98: code = SK_F1 + 6; break;
    case 100: code = SK_F1 + 7; break;
    case 101: code = SK_F1 + 8; break;
    case 109: code = SK_F1 + 9; break;
    case 103: code = SK_F1 + 10; break;
    case 111: code = SK_F1 + 11; break;
    default: {
        const char *seq = SEND(const char *)(GET(event, "characters"), SEL_OF("UTF8String"));
        if (seq) posix_send(v, seq, strlen(seq));
        return;
    }
    }
    unsigned long flags = SEND(unsigned long)(event, SEL_OF("modifierFlags"));
    unsigned mods = 0;
    if (flags & (1ul << 17)) mods |= KM_SHIFT;
    if (flags & (1ul << 18)) mods |= KM_CTRL;
    if (flags & (1ul << 19)) mods |= KM_ALT;
    if (flags & (1ul << 20)) mods |= KM_SUPER;
    char bytes[16];
    size_t n = encode_special_key(code, mods, posix_modes(v), 0, bytes, sizeof bytes);
    if (!n && code >= SK_KP_0) {
        const char *seq = SEND(const char *)(GET(event, "characters"), SEL_OF("UTF8String"));
        if (seq) posix_send(v, seq, strlen(seq));
        return;
    }
    if (n) posix_send(v, bytes, n);
}

static bool paint(id view, mac_font *f, CGColorSpaceRef rgb, termole_frame *frame,
                  int w, int h, bool focused)
{
    if (w <= 0 || h <= 0 || (size_t)w * h > 64000000) return false;
    CGContextRef surface = CGBitmapContextCreate(NULL, w, h, 8, 4*w, rgb,
        kCGBitmapByteOrder32Host | kCGImageAlphaNoneSkipFirst);
    if (!surface) return false;
    bool ok = termole_render(CGBitmapContextGetData(surface), w, h, &f->font, frame, focused);
    CGImageRef image = ok ? CGBitmapContextCreateImage(surface) : NULL;
    CGContextRelease(surface);
    if (!image) return false;
    id native = SEND(id, CGImageRef, CGSize)(GET(CLASS("NSImage"), "alloc"),
        SEL_OF("initWithCGImage:size:"), image, CGSizeMake(w, h));
    CGImageRelease(image);
    SEND(void, id)(view, SEL_OF("setImage:"), native);
    CALL(native, "release");
    return native != nil;
}

static void set_title(id window, const char *text)
{
    CFStringRef title = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (title) {
        SEND(void, id)(window, SEL_OF("setTitle:"), (id)title);
        CFRelease(title);
    }
}

static void release_font(mac_font *f)
{
    if (f->scratch) CGContextRelease(f->scratch);
    if (f->face) CFRelease(f->face);
}

int main(int argc, char **argv)
{
    int worker_status;
    if (tui_entry(argc,argv,&worker_status)) return worker_status;
    window_settings options = {0};
    cli_options invocation={.window=&options};
    int status = parse_cli(argc, argv, &invocation);
    if (invocation.disposition==CLI_FINISHED) return status;
    setenv("TERM", "xterm-256color", 1);
    /* Start the PTY before AppKit initializes background threads. */
    const int first=(int)invocation.request->first;
    bool configured = first == argc && options.config.shell[0] && !options.tui.path;
    posix_view *v = posix_open(argv + first,
                               argc - first, options.config.directory, invocation.environment, invocation.environment_count,
                               options.config.columns, options.config.rows,
                               invocation.request->pipe_io, invocation.request->pipe_error, &options.tui, options.config.width_policy,
                               options.config.disable_alternate_scroll, options.config.light, options.config.allow_focused_notifications,
                               options.config.scrollback_lines, config_cursor_code(&options.config), config_colors(&options.config),config_graphics(&options.config), options.host!=NULL, 0, 0, (termole_window_pixels){0}, false, NULL,
                               options.config.login_shell, configured ? options.config.shell : NULL);
    free(invocation.owned_environment);
    if (!v) { cli_release(invocation.request); script_close(options.host); return 1; }
    wheel_state wheel = {0};
    cursor_timer timer = {0};
    text_timer text_blink = {0};
    if (!posix_set_word_delimiters(v,config_word_delimiters(&options.config)) || !share_listen()) {
        posix_close(v);
        script_close(options.host);
        cli_release(invocation.request);
        return 1;
    }
    id pool = GET(CLASS("NSAutoreleasePool"), "new");
    id app = GET(CLASS("NSApplication"), "sharedApplication");
    SEND(BOOL, long)(app, SEL_OF("setActivationPolicy:"), 0);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    reload_window transaction={0};
    script_window endpoint={.pipe=invocation.request->pipe_io};
    mac_font font = {0};
    int code = 1;
    bool retained = false, completed = false;
    bell_state bell={0};
    if (!rgb || !load_font(&font, rgb, &options.config)) goto cleanup;
    CGRect rect = CGRectMake(0, 0, options.config.columns * font.font.width + grid_horizontal(options.config.layout),
                             options.config.rows * font.font.height + grid_vertical(options.config.layout));
    if (options.config.client_width) {
        rect.size=CGSizeMake(options.config.client_width,options.config.client_height);
        options.config.columns=grid_cells(options.config.client_width-grid_horizontal(options.config.layout),font.font.width);
        options.config.rows=grid_cells(options.config.client_height-grid_vertical(options.config.layout),font.font.height);
    }
    id window = SEND(id, CGRect, unsigned long, unsigned long, BOOL)(GET(CLASS("NSWindow"), "alloc"),
        SEL_OF("initWithContentRect:styleMask:backing:defer:"), rect, options.borderless ? 0 : 15, 2, NO);
    if (!window) goto cleanup;
    SEND(void, BOOL)(window, SEL_OF("setReleasedWhenClosed:"), NO);
    if (options.config.layout.snap)
        SEND(void, CGSize)(window, SEL_OF("setContentResizeIncrements:"), CGSizeMake(font.font.width, font.font.height));
    char shown_title[2049];
    strcpy(shown_title, options.config.title);
    set_title(window, shown_title);
    id view = SEND(id, CGRect)(GET(CLASS("NSImageView"), "alloc"), SEL_OF("initWithFrame:"), rect);
    SEND(void, id)(window, SEL_OF("setContentView:"), view);
    if (options.tui.path) SEND(void, BOOL)(window, SEL_OF("setAcceptsMouseMovedEvents:"), YES);
    CALL(window, "center");
    CALL(app, "finishLaunching");
    SEND(void, id)(window, SEL_OF("makeKeyAndOrderFront:"), nil);
    SEND(void, BOOL)(app, SEL_OF("activateIgnoringOtherApps:"), YES);
    if (options.config.initial_mode==START_FULLSCREEN)
        SEND(void,id)(window,SEL_OF("toggleFullScreen:"),nil);
    else if (options.config.initial_mode==START_MAXIMIZED)
        SEND(void,id)(window,SEL_OF("zoom:"),nil);
    termole_frame frame = {0};
    int grid_cols=options.config.columns, grid_rows=options.config.rows;
    uint64_t resize_due = 0;
    posix_resize(v,grid_cols,grid_rows,font.font.width,font.font.height);
    CGSize previous_screen=CGSizeZero;
    script_bind(options.host,&options.config);
    posix_emit(options.host,v,"ready",grid_cols,grid_rows);
    link_mode links={0};
    termole_unicode_input unicode_input={0};
    termole_find find={0};
    bool focused = false, visible = false;
    unsigned pointer_shape=TERMOLE_POINTER_COUNT;
    posix_configure_render(v,options.config.render_lower_ns,options.config.render_upper_ns);
    reload_attach(&transaction,options.path || options.config.file_loaded || options.config.override_count);
    while (SEND(BOOL)(window, SEL_OF("isVisible"))) {
        id iteration = GET(CLASS("NSAutoreleasePool"), "new");
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC,&now);
        unsigned shape;
        bool shown=!SEND(BOOL)(window,SEL_OF("isMiniaturized"));
        if (visible!=shown) posix_visibility(v,visible=shown);
        unsigned effects=posix_tick(options.host,&endpoint,v,grid_cols,grid_rows,&bell,&options.config,focused,
                                    visible,
                                    (uint64_t)now.tv_sec*1000+now.tv_nsec/1000000,NULL,NULL,&shape);
        initial_window_mode mode;
        if (script_window_closing(&endpoint)) {
            if (!retained) code=posix_running(v) ? 130 : posix_wait(v);
            break;
        }
        char *launch=script_window_launch(&endpoint);
        if (launch) {
            open_terminal(v,&bell,&options,launch);
            free(launch);
        }
        if (script_window_take(&endpoint,&mode)) {
            bool full=(SEND(unsigned long)(window,SEL_OF("styleMask")) & (1UL << 14))!=0;
            if (full!=(mode==START_FULLSCREEN)) SEND(void,id)(window,SEL_OF("toggleFullScreen:"),nil);
            if (mode!=START_FULLSCREEN && !!SEND(BOOL)(window,SEL_OF("isZoomed"))!=(mode==START_MAXIMIZED))
                SEND(void,id)(window,SEL_OF("zoom:"),nil);
        }
        if (effects&BELL_SOUND) { extern void NSBeep(void); NSBeep(); }
        if (effects&BELL_URGENT) SEND(long,long)(app,SEL_OF("requestUserAttention:"),10L);
        double wait=script_wait(options.host,16)/1000.0;
        uint64_t ticks=posix_render_wait(v);
        if (ticks) wait=fmin(wait,ticks/10000000.0);
        id until = SEND(id, double)(CLASS("NSDate"), SEL_OF("dateWithTimeIntervalSinceNow:"),wait);
        id event = SEND(id, unsigned long, id, id, BOOL)(app,
            SEL_OF("nextEventMatchingMask:untilDate:inMode:dequeue:"), ~0UL, until,
            (id)kCFRunLoopDefaultMode, YES);
        bool reloaded = false,manual_reload=false,entry_changed=false;
        unsigned zoom_action=0;
        if (event) {
            unsigned long flags = SEND(unsigned long)(event, SEL_OF("modifierFlags"));
            unsigned long kind = SEND(unsigned long)(event, SEL_OF("type"));
            if (focused && (kind==5 || pointer_shape!=shape)) {
                static const char *names[]={"IBeamCursor","arrowCursor","pointingHandCursor","arrowCursor",
                    "arrowCursor","arrowCursor","crosshairCursor","openHandCursor","operationNotAllowedCursor",
                    "resizeLeftRightCursor","resizeUpDownCursor","arrowCursor","arrowCursor"};
                SEND(void)(GET(CLASS("NSCursor"),names[shape]),SEL_OF("set"));
                pointer_shape=shape;
            }
            if ((kind==1 || kind==3) && !options.tui.path && !links.snapshot &&
                ((flags>>17)&15)==3) {
                CGPoint pt=SEND(CGPoint)(event,SEL_OF("locationInWindow"));
                bool copy=kind==3;
                termole_links *snapshot=posix_links(v,&options.config.style.url_letters,copy);
                const char *uri=link_pick(&links,snapshot,(int)pt.x-font.font.style.pad_x,
                    (int)(rect.size.height-1-pt.y)-font.font.style.pad_y,
                    font.font.width,font.font.height,copy);
                if (uri && copy) {
                    id str=SEND(id,const char *)(CLASS("NSString"),SEL_OF("stringWithUTF8String:"),uri);
                    if (str) {
                        id board=GET(CLASS("NSPasteboard"),"generalPasteboard");
                        SEND(long)(board,SEL_OF("clearContents"));
                        SEND(BOOL,id,id)(board,SEL_OF("setString:forType:"),str,(id)CFSTR("public.utf8-plain-text"));
                    }
                    link_close(&links);
                } else if (uri) entry_changed=true;
            }
            if (kind == 22 && !links.snapshot && !options.tui.path && !posix_modes(v).mouse_tracking) {
                double dy = SEND(double)(event, SEL_OF("scrollingDeltaY"));
                if (dy) {
                    int lines = wheel_accumulate(&wheel, posix_modes(v).alternate_screen ? WHEEL_ALTERNATE : WHEEL_PRIMARY,
                        (unsigned)flags, dy > 0 ? -120 : 120, options.config.scroll_multiplier);
                    if (lines) posix_scroll(v, lines);
                }
            }
            if (options.tui.path && ((kind >= 1 && kind <= 7) || kind == 22)) {
                const char *types[] = {"", "down", "up", "rightDown", "rightUp", "move", "move", "move"};
                const char *type = kind == 22 ?
                    (SEND(double)(event, SEL_OF("scrollingDeltaY")) > 0 ? "wheelUp" : "wheelDown") : types[kind];
                CGPoint pt = SEND(CGPoint)(event, SEL_OF("locationInWindow"));
                if (pt.y >= 0 && pt.y < rect.size.height)
                    posix_mouse(v, type, ((int)pt.x - font.font.style.pad_x) / font.font.width,
                        (int)(rect.size.height - 1 - pt.y - font.font.style.pad_y) / font.font.height);
            }
            if (SEND(unsigned long)(event, SEL_OF("type")) == 10 && !(flags & (1UL << 20))) {
                static const unsigned short function_codes[] = {122,120,99,118,96,97,98,100,101,109,103,111};
                unsigned identity=0;
                unsigned mods=((flags & (1UL<<17)) ? 1 : 0) | ((flags & (1UL<<18)) ? 4 : 0) |
                              ((flags & (1UL<<19)) ? 2 : 0);
                for (int i=0;i<12;++i)
                    if (SEND(unsigned short)(event, SEL_OF("keyCode")) == function_codes[i])
                        identity=112+i;
                unsigned short code=SEND(unsigned short)(event, SEL_OF("keyCode"));
                if (code==15) identity='R';
                if (code==31) identity='O';
                if (code==32) identity='U';
                if (code==45) identity='N';
                if (code==24) identity=187;
                if (code==27) identity=189;
                if (code==29) identity='0';
                if (code==69) identity=107;
                if (code==78) identity=109;
                if (code==82) identity=96;
                if (code==116 || code==121)
                    identity=code==116 ? 33 : 34;
                if (links.snapshot) {
                    id chars=GET(event,"charactersIgnoringModifiers");
                    uint32_t scalar=SEND(unsigned long)(chars,SEL_OF("length"))==1 ?
                        SEND(unsigned short,unsigned long)(chars,SEL_OF("characterAtIndex:"),0) : 0;
                    unsigned key=code==53 ? 27 : code==51 ? 8 : code==36 || code==76 ? 13 :
                        code==48 ? 9 : code==123 ? 37 : code==124 ? 39 :
                        scalar>='a' && scalar<='z' ? scalar-32 : scalar;
                    enum link_result result=link_press(&links,&options.config.shortcuts,key,mods,scalar,false,options.config.style.insert_uppercase);
                    if (result==LINK_OPEN || result==LINK_COPY || result==LINK_INSERT) {
                        id str=SEND(id,const char *)(CLASS("NSString"),SEL_OF("stringWithUTF8String:"),links.target);
                        if (str && result==LINK_OPEN) {
                            id url=SEND(id,id)(CLASS("NSURL"),SEL_OF("URLWithString:"),str);
                            if (url) SEND(BOOL,id)(GET(CLASS("NSWorkspace"),"sharedWorkspace"),SEL_OF("openURL:"),url);
                        } else if (str) {
                            id board=GET(CLASS("NSPasteboard"),"generalPasteboard");
                            SEND(long)(board,SEL_OF("clearContents"));
                            if (SEND(BOOL,id,id)(board,SEL_OF("setString:forType:"),str,(id)CFSTR("public.utf8-plain-text"))
                                && result==LINK_INSERT) {
                                size_t n=strlen(links.target),written;
                                char *out=malloc(n+12);
                                if (out && paste_encode(links.target,n,posix_modes(v).bracketed_paste,false,
                                                        out,n+12,&written)==PASTE_READY)
                                    posix_send(v,out,written);
                                free(out);
                            }
                        }
                    }
                    link_finish(&links,result);
                    entry_changed=true;
                } else if (unicode_input.active) {
                    static const unsigned char hex_keys[128]={
                        [0]='A',[11]='B',[8]='C',[2]='D',[14]='E',[3]='F',[5]='G',[12]='Q',
                        [18]='1',[19]='2',[20]='3',[21]='4',[23]='5',[22]='6',[26]='7',[28]='8',[25]='9',[29]='0',
                        [82]='0',[83]='1',[84]='2',[85]='3',[86]='4',[87]='5',[88]='6',[89]='7',[91]='8',[92]='9',
                        [36]=13,[76]=13,[49]=32,[51]=8,[53]=27};
                    char bytes[4];
                    size_t n=unicode_press(&unicode_input,code<128 ? hex_keys[code] : 0,(mods&4)!=0,bytes);
                    if (n && find.active) posix_find(v,&find,FIND_INSERT,bytes,n);
                    else if (n) posix_send(v,bytes,n);
                    entry_changed=true;
                } else if (find.active) {
                    static const unsigned char nav[128]={[36]=13,[76]=13,[51]=8,[53]=27,[117]=46,
                        [123]=37,[124]=39,[125]=40,[126]=38,[115]=36,[119]=35};
                    id chars=GET(event,"charactersIgnoringModifiers");
                    unsigned ch=SEND(unsigned long)(chars,SEL_OF("length"))==1 ?
                        SEND(unsigned short,unsigned long)(chars,SEL_OF("characterAtIndex:"),0) : 0;
                    unsigned key=code<128 && nav[code] ? nav[code] :
                        ch>='a' && ch<='z' ? ch-32 : ch>='A' && ch<='Z' ? ch : identity;
                    int op=find_binding(&options.config.shortcuts,key,mods);
                    if (op==MODE_UNICODE_INPUT) unicode_input=(termole_unicode_input){.active=1};
                    else if (op) posix_find(v,&find,op,NULL,0);
                    else if (!(mods&4) && ch<0xf700) {
                        const char *text=SEND(const char *)(GET(event,"characters"),SEL_OF("UTF8String"));
                        if (text && (unsigned char)*text>=32) posix_find(v,&find,FIND_INSERT,text,strlen(text));
                    }
                    entry_changed=true;
                } else {
                    unsigned action=script_shortcut(options.host,identity,mods) ? ACTION_NOOP :
                        termole_shortcut(&options.config.shortcuts,identity,mods);
                    if (termole_history_action(action) && posix_modes(v).alternate_screen) action=0;
                    int delta=termole_scroll_delta(action,frame.rows ? frame.rows : options.config.rows);
                    if (termole_pipe_action(action)) {
                        if (!SEND(BOOL)(event,SEL_OF("isARepeat"))) pipe_snapshot(v,&bell,&options.config,action);
                    } else if (action==ACTION_SEARCH_START) {
                        posix_find(v,&find,FIND_BEGIN,NULL,0);
                        entry_changed=true;
                    } else if (link_action(action)) {
                        links.action=action;
                        links.snapshot=posix_links(v,&options.config.style.url_letters,action==ACTION_URL_COPY);
                        entry_changed=true;
                    } else if (action==ACTION_UNICODE_INPUT) {
                        unicode_input=(termole_unicode_input){.active=1};
                        entry_changed=true;
                    } else if (action==ACTION_PROMPT_PREV || action==ACTION_PROMPT_NEXT)
                        posix_scroll_prompt(v,action==ACTION_PROMPT_PREV ? -1 : 1);
                    else if (delta) posix_scroll_history(v,delta);
                    else if (action>=TERMOLE_TEXT_ACTION) {
                        unsigned length=0;
                        const char *bytes=termole_shortcut_bytes(&options.config.shortcuts,action,&length);
                        if (bytes && !SEND(BOOL)(event, SEL_OF("isARepeat"))) posix_send(v,bytes,length);
                    } else if (action>=ACTION_THEME_TOGGLE && action!=ACTION_RELOAD) {
                        if (action == ACTION_QUIT) break;
                        if (action==ACTION_FULLSCREEN) {
                            if (!SEND(BOOL)(event,SEL_OF("isARepeat"))) SEND(void,id)(window,SEL_OF("toggleFullScreen:"),nil);
                        } else if (action==ACTION_MAXIMIZE || action==ACTION_MINIMIZE) {
                            if (!SEND(BOOL)(event,SEL_OF("isARepeat"))) {
                                if (action==ACTION_MAXIMIZE) SEND(void,id)(window,SEL_OF("zoom:"),nil);
                                else SEND(void,id)(window,SEL_OF("miniaturize:"),nil);
                            }
                        } else if (action==ACTION_SPAWN_TERMINAL) {
                            if (!SEND(BOOL)(event,SEL_OF("isARepeat"))) open_terminal(v,&bell,&options,NULL);
                        } else if (action>=ACTION_FONT_INCREASE) zoom_action=action;
                        if (!SEND(BOOL)(event, SEL_OF("isARepeat")) && config_theme_action(&options.config,action)) {
                            font.font.style = options.config.style;
                            posix_set_colors(v,config_colors(&options.config),config_graphics(&options.config));
                            posix_set_light_theme(v, options.config.light);
                            font.font.foreground = options.config.foreground;
                            font.font.background = options.config.background;
                            reloaded = true;
                        }
                    } else if (action==ACTION_RELOAD && !SEND(BOOL)(event, SEL_OF("isARepeat"))) {
                        manual_reload=true;
                    } else {
                        if (options.config.hide_when_typing && SEND(BOOL)(window,SEL_OF("isKeyWindow")))
                            SEND(void, BOOL)(CLASS("NSCursor"),SEL_OF("setHiddenUntilMouseMoves:"),YES);
                        keypress(v,event);
                    }
                }
            } else SEND(void, id)(app, SEL_OF("sendEvent:"), event);
        }
        startup_config next;
        enum script_update update=script_take(options.host,&next);
        bool remote=update==SCRIPT_NONE && reload_take(&transaction);
        if (manual_reload || remote) update=SCRIPT_RELOAD;
        if (zoom_action && update!=SCRIPT_RELOAD) {
            if (update==SCRIPT_NONE) next=options.config;
            if (config_zoom_action(&next,zoom_action,96,17)) update=SCRIPT_SETTINGS;
        }
        if (update!=SCRIPT_NONE) {
            mac_font candidate = {0};
            script_host *replacement=NULL;
            bool valid=(update==SCRIPT_SETTINGS || config_prepare_live(options.path,options.directory,&options.config,&next,options.host,&replacement)) &&
                load_font(&candidate, rgb, &next);
            if (remote ? reload_vote(&transaction,valid) : valid) {
                bool changed=candidate.font.width!=font.font.width || candidate.font.height!=font.font.height ||
                    grid_horizontal(next.layout)!=grid_horizontal(options.config.layout) ||
                    grid_vertical(next.layout)!=grid_vertical(options.config.layout);
                release_font(&font);
                font = candidate;
                font.font.context = &font;
                SEND(void, CGSize)(window, SEL_OF("setContentResizeIncrements:"),
                    next.layout.snap ? CGSizeMake(font.font.width, font.font.height) : CGSizeMake(1, 1));
                if (changed && next.resize_keep_grid && !SEND(BOOL)(window,SEL_OF("isZoomed")) &&
                    !(SEND(unsigned long)(window,SEL_OF("styleMask")) & (1UL << 14)))
                    SEND(void, CGSize)(window,SEL_OF("setContentSize:"),
                        CGSizeMake(grid_cols*font.font.width+grid_horizontal(next.layout),
                                   grid_rows*font.font.height+grid_vertical(next.layout)));
                if (memcmp(&options.config.width_policy, &next.width_policy, sizeof next.width_policy))
                    posix_set_width(v, next.width_policy);
                if (options.config.disable_alternate_scroll != next.disable_alternate_scroll)
                    posix_set_alternate_scroll(v, !next.disable_alternate_scroll);
                if (options.config.scroll_multiplier != next.scroll_multiplier) wheel = (wheel_state){0};
                if (!posix_set_word_delimiters(v,config_word_delimiters(&next)))
                    app_log(APP_ERROR,"termen: cannot reload word delimiters\n");
                posix_set_cursor_default(v,config_cursor_code(&next));
                posix_set_colors(v,config_colors(&next),config_graphics(&next));
                if (update==SCRIPT_SETTINGS) posix_set_light_theme(v,next.light);
                posix_allow_focused_notifications(v,next.allow_focused_notifications);
                if (options.config.hide_when_typing && !next.hide_when_typing)
                    SEND(void, BOOL)(CLASS("NSCursor"),SEL_OF("setHiddenUntilMouseMoves:"),NO);
                options.config = next;
                posix_configure_render(v,next.render_lower_ns,next.render_upper_ns);
                if (update!=SCRIPT_SETTINGS) {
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
                    posix_emit(options.host,v,"reload",grid_cols,grid_rows);
                }
                strcpy(shown_title, posix_title(v, next.title, next.locked_title));
                set_title(window, shown_title);
                if (remote) reload_done(&transaction,true);
                reloaded = true;
            } else {
                script_close(replacement);
                release_font(&candidate);
                if (remote) reload_done(&transaction,false);
            }
        }
        CGRect bounds = object_rect(view,SEL_OF("bounds"));
        bool fullscreen = (SEND(unsigned long)(window, SEL_OF("styleMask")) & (1UL << 14)) != 0;
        grid_layout active_grid=grid_active(options.config.layout,fullscreen,SEND(BOOL)(window, SEL_OF("isZoomed")));
        font.font.border=active_grid.border;
        grid_align(active_grid, &font.font.style, (int)bounds.size.width, (int)bounds.size.height,
                   font.font.width, font.font.height, fullscreen, SEND(BOOL)(window, SEL_OF("isZoomed")));
        id screen=GET(window,"screen");
        CGSize monitor=screen ? object_rect(screen,SEL_OF("frame")).size : CGSizeZero;
        if (!CGSizeEqualToSize(previous_screen,monitor) || !CGSizeEqualToSize(rect.size,bounds.size)) {
            previous_screen=monitor;
            posix_window_pixels(v,(termole_window_pixels){bounds.size.width,bounds.size.height,
                                                          monitor.width,monitor.height});
        }
        bool active = SEND(BOOL)(window, SEL_OF("isKeyWindow"));
        bool dirty = entry_changed || (effects&BELL_REDRAW) || reloaded || active != focused || !CGSizeEqualToSize(rect.size, bounds.size);
        if (active != focused) {
            posix_focus(v,active);
            posix_emit(options.host,v,active ? "focus" : "blur",grid_cols,grid_rows);
        }
        focused = active;
        bool changed_size = !CGSizeEqualToSize(rect.size, bounds.size);
        bool dragging = SEND(BOOL)(view, SEL_OF("inLiveResize"));
        uint64_t ms = (uint64_t)now.tv_sec*1000 + now.tv_nsec/1000000;
        if (changed_size) {
            rect = bounds;
            resize_due = ms + (dragging ? options.config.layout.delay_ms : 0);
        }
        if (reloaded || (resize_due && (!dragging || ms >= resize_due))) {
            resize_due = 0;
            dirty = true;
            int cols = (int)fmin(1000, fmax(1, (bounds.size.width - grid_horizontal(active_grid)) / font.font.width));
            int rows = (int)fmin(1000, fmax(1, (bounds.size.height - grid_vertical(active_grid)) / font.font.height));
            if (posix_resize(v,cols,rows,font.font.width,font.font.height) && (cols!=grid_cols || rows!=grid_rows)) {
                grid_cols=cols;
                grid_rows=rows;
                posix_emit(options.host,v,"resize",cols,rows);
            }
        }
        if (find.active) posix_find(v,&find,FIND_REFRESH,NULL,0);
        if (posix_refresh(v, &frame)) {
            const char *title = posix_title(v, options.config.title, options.config.locked_title);
            if (strcmp(title, shown_title)) {
                strcpy(shown_title, title);
                set_title(window, shown_title);
            }
            dirty = true;
        }
        struct timespec tick;
        clock_gettime(CLOCK_MONOTONIC,&tick);
        if (text_update(&text_blink,&frame,font.font.style.dim_amount,dirty,
                        (uint64_t)tick.tv_sec*1000 + tick.tv_nsec/1000000)) dirty = true;
        if (cursor_update(&timer,&frame,&font.font.style,focused,
                          (uint64_t)tick.tv_sec*1000 + tick.tv_nsec/1000000)) dirty = true;
        if (dirty && frame.cells) {
            termole_frame shown = frame;
            if (find.active) { shown.find=&find; shown.cursor_visible=0; }
            shown.unicode_input=unicode_input;
            if (links.snapshot && !link_draw(&links,&font.font.style,&shown)) link_close(&links);
            if (bell.flash_until) shown.flash_argb=config_flash(&options.config);
            if (timer.hidden) shown.cursor_visible = 0;
            shown.text_dim = text_blink.dim;
            paint(view, &font, rgb, &shown, (int)rect.size.width, (int)rect.size.height, focused);
        }
        CALL(app, "updateWindows");
        CALL(iteration, "drain");
        if (!retained && !posix_running(v)) {
            code = posix_wait(v);
            completed = true;
            if (options.retention==CLOSE_ON_EXIT || (options.retention==KEEP_FAILED && !code)) break;
            retained = true;
        }
    }
    if (!completed && !invocation.request->pipe_io && !options.tui.path) {
        SEND(void, id)(window, SEL_OF("orderOut:"), (id)0);
        code=posix_hangup(v);
    }
    link_close(&links);
    CALL(view, "release");
    CALL(window, "release");
cleanup:
    reload_detach(&transaction);
    bell_close(&bell);
    script_close(options.host);
    cli_release(invocation.request);
    release_font(&font);
    if (rgb) CGColorSpaceRelease(rgb);
    CALL(pool, "drain");
    script_window_close(&endpoint);
    share_stop();
    posix_close(v);
    return code;
}
