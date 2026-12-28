#include "gui/cview_layout.h"
#include "gui/touch.h"
#include "core/utf8_encode.h"

#include "gui/gdi_render.h"
#include "common/render_trace.h"
#include "session/view_notify.h"
#include "session/paint_frame.h"
#include "gui/keyboard.h"
#include "gui/wheel.h"
#include "gui/cursor.h"
#include "gui/mouse.h"
#include "gui/mouse_bindings.h"
#include "gui/paste.h"
#include "gui/unicode_input.h"
#include "gui/link_mode.h"
#include <shellapi.h>
#include "gui/win_clipboard.h"
#include "gui/win_confirmation.h"
#include <limits.h>
#include <wchar.h>
#include <windowsx.h>
#include <imm.h>
#include <dwmapi.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TERMOLE_CVIEW_CLASS L"TermoleViewWindow"
#define TERMOLE_CVIEW_TIMER 1
#define TERMOLE_EDGE_TIMER 2

struct termole_cview {
    HWND window;
#ifdef TERMOLE_GPU_GLYPHS
    HGDIOBJ window_bitmap;
#endif
    termole_session* session;
    termole_gdi_renderer* renderer;
    termole_paint_cache *paint_cache;
    background_effect effect;
    bool standalone_effect,composed,blur_requested,backdrop_active,backdrop_initialized;
    bool paste_indicator;
    uint16_t columns;
    uint16_t rows;
    termole_document_state document;
    wheel_state wheel[2]; /* Each axis retains its fractional detents. */
    touch_state touch;
    uint32_t touch_delay,contact_delay;
    LPARAM last_touch;
    float scroll_multiplier;
    bool hide_when_typing,pointer_hidden;
    unsigned pointer_shape;
    POINT pointer_origin;
    int scroll_offset;
    termole_shortcuts shortcuts;
    termole_key_handler key_handler;
    uint32_t flash_argb;
    void *key_data;
    osc52_policy osc52;
    termole_selection_target selection_target;
    char *primary_text;
    size_t primary_size;
    int selection_active;
    int selection_drag;
    int edge_active;
    LPARAM edge_point;
    int selection_block;
    int selection_unit;
    int64_t unit_pivot;
    mouse_clicks clicks;
    mouse_bindings mouse;
    cview_menu_fn menu;
    void *menu_context;
    cview_launch_fn launch;
    void *launch_context;
    const char *launch_pattern;
    const wchar_t *url_program,*launcher_program,*command_program;
    const regex_rules *rules;
    bool menu_pending;
    int last_button;
    unsigned last_mods;
    mouse_capture held;
    LPARAM held_point;
    WPARAM held_flags;
    int tui;
    int shift_down;
    unsigned sent_modifiers, sent_pipe_key;
    unsigned prompt_key, prompt_translations, prompt_serial;
    uint16_t high_surrogate;
    HIMC detached_ime;
    int composing;
    paste_prompt paste;
    clipboard_readback *script_read;
    DWORD script_sequence;
    const wchar_t *paste_program,*clipboard_program,*primary_program;
    win_confirmation *dialog;
    bool link_dialog;
    termole_unicode_input unicode_input;
    termole_find find;
    link_mode links;
    unsigned char local_keys[TERMOLE_COMMAND_BASE];
    termole_style style;
    grid_layout layout, logical_layout;
    termole_cview_options logical;
    termole_zoom zoom,renderer_zoom;
    termole_face_sizes face_sizes;
    UINT font_dpi;
    wchar_t family[256];
    cursor_timer timer;
    text_timer text;
    DWORD last_resize_tick;
    ULONGLONG resize_due;
    bool sizing;
    bool resize_pending, painted_cursor_visible;
    uint16_t grid_cell_width, grid_cell_height;
    uint16_t painted_columns, painted_rows;
    int selection_anchor_row;
    int selection_anchor_column;
    int selection_focus_row;
    int selection_focus_column;
    uint64_t paint_count;
};

#ifdef TERMOLE_TEST_POINTER
bool probe_selection_dragging(const termole_cview *view)
{
    return view->selection_drag != 0;
}

bool probe_primary_matches(const termole_cview *view,const char *expected)
{
    return view->primary_text && view->primary_size==strlen(expected) &&
           !memcmp(view->primary_text,expected,view->primary_size);
}

bool probe_pointer_position(HWND window,POINT *screen);
void probe_set_pointer(HCURSOR cursor);
#define set_pointer probe_set_pointer
#else
#define set_pointer SetCursor
#endif

static bool client_pointer(termole_cview *view,POINT *screen)
{
#ifdef TERMOLE_TEST_POINTER
    if (!probe_pointer_position(view->window,screen)) return false;
#else
    if (!GetCursorPos(screen) || WindowFromPoint(*screen)!=view->window) return false;
#endif
    POINT local=*screen;
    RECT bounds;
    return ScreenToClient(view->window,&local) && GetClientRect(view->window,&bounds) && PtInRect(&bounds,local);
}

static void hide_pointer(termole_cview *view)
{
    if (!view->hide_when_typing || view->pointer_hidden || GetFocus()!=view->window ||
        !client_pointer(view,&view->pointer_origin)) return;
    view->pointer_hidden=true;
    set_pointer(NULL);
}

static HCURSOR pointer_cursor(unsigned shape)
{
    static const unsigned ids[]={32513,32512,32649,32651,32650,32514,32515,32646,32648,32644,32645,32642,32643};
    _Static_assert(ARRAYSIZE(ids)==TERMOLE_POINTER_COUNT,"missing system pointer");
    return LoadCursorW(NULL,MAKEINTRESOURCEW(ids[shape]));
}

void termole_cview_set_pointer(termole_cview *view,unsigned shape)
{
    if (!view || shape>=TERMOLE_POINTER_COUNT || view->pointer_shape==shape) return;
    view->pointer_shape=shape;
    POINT p;
    if (!view->pointer_hidden && client_pointer(view,&p)) set_pointer(pointer_cursor(shape));
}

static void restore_pointer(termole_cview *view)
{
    if (!view->pointer_hidden) return;
    view->pointer_hidden=false;
    POINT screen;
    if (client_pointer(view,&screen)) set_pointer(pointer_cursor(view->pointer_shape));
}

void termole_cview_hide_when_typing(termole_cview *view,int enabled)
{
    if (!view) return;
    view->hide_when_typing=enabled!=0;
    if (!enabled) restore_pointer(view);
}

static void sync_document(termole_cview* view);

static void publish_selection(termole_cview*,termole_selection_target);

static void sync_ime(termole_cview *view);

static void find_event(termole_cview *view,int op,const char *text,size_t size)
{
    sync_document(view);
    bool was_active=view->find.active;
    if (!termole_session_find(view->session,&view->find,op,text,size,view->scroll_offset)) return;
    if (was_active!=view->find.active) sync_ime(view);
    const termole_search_result *r=&view->find.hit;
    view->scroll_offset=(int)r->scroll_offset;
    view->selection_unit=view->selection_block=0;
    view->selection_active=r->first>=0 && view->document.columns;
    if (view->selection_active) {
        int cols=view->document.columns;
        view->selection_anchor_row=(int)(r->first/cols);
        view->selection_anchor_column=(int)(r->first%cols);
        view->selection_focus_row=(int)(r->last/cols);
        view->selection_focus_column=(int)(r->last%cols);
    }
    if (op==MODE_COMMIT && view->selection_active) publish_selection(view,TERMOLE_SELECTION_PRIMARY);
    if (op!=FIND_REFRESH) InvalidateRect(view->window,NULL,FALSE);
}

static void send_codepoint(termole_cview* view, uint32_t codepoint)
{
    hide_pointer(view);
    if (codepoint > 0x10FFFF) codepoint = 0xFFFD;
    char bytes[4];
    const size_t length = termole_utf8_encode(codepoint, bytes);
    if (view->find.active) find_event(view,FIND_INSERT,bytes,length);
    else (void)termole_session_write(view->session, bytes, length);
}

static void send_utf16_unit(termole_cview* view, uint32_t unit)
{
    if (view->high_surrogate) {
        uint32_t high = view->high_surrogate;
        view->high_surrogate = 0;
        if (unit >= 0xdc00 && unit <= 0xdfff) {
            send_codepoint(view, 0x10000 + ((high - 0xd800) << 10) + unit - 0xdc00);
            return;
        }
        send_codepoint(view, 0xfffd);
    }
    if (unit >= 0xd800 && unit <= 0xdbff) view->high_surrogate = (uint16_t)unit;
    else send_codepoint(view, unit >= 0xdc00 && unit <= 0xdfff ? 0xfffd : unit);
}

static unsigned key_modifiers(void)
{
    unsigned mods = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= KM_SHIFT;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= KM_CTRL;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= KM_ALT;
    if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) mods |= KM_SUPER;
    return mods;
}

static int special_code(WPARAM key, LPARAM flags, int kitty);
static void paste_key(termole_cview *view, WPARAM key);
static void paste_primary(termole_cview *view)
{
    termole_cview_paste_text(view,view->primary_text,view->primary_size);
}

static termole_status paste_clipboard(termole_cview *view);
static void copy_selection(termole_cview *view);

int termole_cview_paste_pending(const termole_cview *view)
{
    return view && view->paste.text;
}

static void perform_shortcut(termole_cview* view,unsigned action)
{
    int delta=termole_scroll_delta(action,view->rows);
    if ((action==ACTION_MAXIMIZE || action==ACTION_FULLSCREEN) && view->standalone_effect) {
        /* Only the terminal host owns the saved pre-fullscreen placement. */
        PostMessageW(GetAncestor(view->window,GA_ROOT),TERMOLE_CVIEW_ACTION,action,0);
    } else if (action==ACTION_MAXIMIZE || action==ACTION_MINIMIZE) {
        HWND root=GetAncestor(view->window,GA_ROOT);
        ShowWindow(root,action==ACTION_MINIMIZE ? SW_MINIMIZE : IsZoomed(root) ? SW_RESTORE : SW_MAXIMIZE);
    } else if (action==ACTION_SEARCH_START) {
        view->high_surrogate=0;
        find_event(view,FIND_BEGIN,NULL,0);
    } else if (link_action(action) || termole_regex_action(action)) {
        link_request q=link_request_for(view->rules,action);
        if (!q.action) return;
        sync_document(view);
        link_begin(&view->links,session_match_links(view->session,view->scroll_offset,
            &view->style.url_letters,q.action==ACTION_URL_COPY,q.pattern,q.urls),q);
        sync_ime(view);
        InvalidateRect(view->window,NULL,FALSE);
    } else if (action==ACTION_UNICODE_INPUT) {
        view->unicode_input=(termole_unicode_input){.active=1};
        sync_ime(view);
        InvalidateRect(view->window,NULL,FALSE);
    } else if (action==ACTION_PROMPT_PREV || action==ACTION_PROMPT_NEXT) {
        sync_document(view);
        (void)termole_session_prompt_offset(view->session,view->scroll_offset,
            action==ACTION_PROMPT_PREV ? -1 : 1,&view->scroll_offset);
        InvalidateRect(view->window,NULL,FALSE);
    } else if (delta) {
        sync_document(view);
        int64_t offset=(int64_t)view->scroll_offset-delta;
        view->scroll_offset=offset<0 ? 0 : offset>view->document.history ? (int)view->document.history : (int)offset;
        InvalidateRect(view->window,NULL,FALSE);
    } else if (action>=TERMOLE_TEXT_ACTION) {
        unsigned length=0;
        const char *bytes=termole_shortcut_bytes(&view->shortcuts,action,&length);
        if (bytes) (void)termole_session_write(view->session,bytes,length);
    } else if (action==TERMOLE_SHORTCUT_COPY) copy_selection(view);
    else if (action==TERMOLE_SHORTCUT_PRIMARY) paste_primary(view);
    else if (action==TERMOLE_SHORTCUT_PASTE) paste_clipboard(view);
    else if (action!=ACTION_NOOP) PostMessageW(view->window,TERMOLE_CVIEW_ACTION,action,0);
}

static uint32_t layout_char(const MSG *msg, BYTE state[256])
{
    WCHAR units[4];
    int len = ToUnicodeEx((UINT)msg->wParam, (msg->lParam >> 16) & 255, state, units, 4,
                          4, GetKeyboardLayout(0));
    return layout_scalar(units,len);
}

static unsigned shortcut_key(WPARAM key,LPARAM flags)
{
    if (key>255) return 0;
    bool extended=(flags & (1L<<24))!=0;
    bool navigation=key==VK_CLEAR || (key>=VK_PRIOR && key<=VK_DOWN) ||
        key==VK_INSERT || key==VK_DELETE;
    bool keypad=key==VK_RETURN ? extended : navigation && !extended && (flags & 0xff0000);
    return (unsigned)key+(keypad ? TERMOLE_KEYPAD_BASE : 0);
}

/* Consume printable keypad and protocol keys before TranslateMessage can
   enqueue another WM_CHAR. Ordinary text (including AltGr) stays with Windows. */
static bool write_clipboard(termole_cview *view,const char *text,size_t size);

static void prepare_link(termole_cview *view)
{
    link_mode *mode=&view->links;
    const char *preview=link_prepare(mode,view->launch_pattern);
    if (!preview) return;
    bool custom=mode->launcher.line!=NULL;
    const wchar_t *path=mode->command?view->command_program:custom?view->launcher_program:view->url_program;
    view->dialog=win_confirmation_open(view->window,path,
        mode->command?CONFIRM_COMMAND:custom?CONFIRM_LAUNCHER:CONFIRM_URL,preview,strlen(preview),
        &view->logical,&view->face_sizes,view->zoom,view->font_dpi);
    view->link_dialog=view->dialog!=NULL;
    win_confirmation_show(view->dialog);
}

static void launch_link(termole_cview *view)
{
    link_mode *mode=&view->links;
    if (mode->launcher.line) {
        if (view->launch) view->launch(view->launch_context,&mode->launcher);
        return;
    }
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,mode->target,-1,NULL,0);
    WCHAR *uri=n ? malloc((size_t)n*sizeof *uri) : NULL;
    if (uri && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,mode->target,-1,uri,n))
        ShellExecuteW(view->window,L"open",uri,NULL,NULL,SW_SHOWNORMAL);
    free(uri);
}

static void link_key(termole_cview *view,const MSG *msg,unsigned mods)
{
    BYTE state[256]={0};
    GetKeyboardState(state);
    bool altgr=(mods&KM_CTRL) && (state[VK_RMENU]&0x80);
    link_mode *mode=&view->links;
    bool had_target=mode->target!=NULL;
    enum link_result result=link_press(mode,&view->shortcuts,(unsigned)msg->wParam,mods,layout_char(msg,state),
                                       altgr,view->style.insert_uppercase);
    if (result==LINK_COPY || result==LINK_INSERT) {
        size_t length=strlen(mode->target);
        if (write_clipboard(view,mode->target,length) && result==LINK_INSERT)
            termole_cview_paste_text(view,mode->target,length);
    } else if (result==LINK_OPEN) launch_link(view);
    else if (result==LINK_WAIT && mode->target && !had_target) prepare_link(view);
    link_finish(mode,result);
    sync_ime(view);
    InvalidateRect(view->window,NULL,FALSE);
}

int termole_cview_filter_key(termole_cview *view, const MSG *msg)
{
    int up = msg->message == WM_KEYUP || msg->message == WM_SYSKEYUP;
    if (!view || msg->hwnd != view->window ||
        (!up && msg->message != WM_KEYDOWN && msg->message != WM_SYSKEYDOWN)) return 0;
    /* IME owns composed text, but a modifier pressed before composition
       must still reach applications requesting Kitty release events. */
    if (view->composing && (!up || (msg->wParam!=VK_SHIFT && msg->wParam!=VK_CONTROL &&
        msg->wParam!=VK_MENU && msg->wParam!=VK_LWIN && msg->wParam!=VK_RWIN))) return 0;
    if (up && msg->wParam==VK_SHIFT) view->shift_down=0;
    unsigned identity=shortcut_key(msg->wParam,msg->lParam);
    if (identity && view->local_keys[identity]) {
        if (up || !(msg->lParam & (1L << 30))) view->local_keys[identity] = 0;
        if (up || (msg->lParam & (1L << 30))) return 1;
    }
    if (view->dialog) return 1;
    if (view->paste.text) {
        if (msg->message == WM_SYSKEYDOWN && msg->wParam == VK_F4) return 0;
        if (!up && !(msg->lParam & (1L << 30))) {
            if (msg->wParam < 256) view->local_keys[identity] = 1;
            paste_key(view, msg->wParam);
        }
        return 1;
    }
    WPARAM key = msg->wParam;
    int numeric = key >= VK_NUMPAD0 && key <= VK_DIVIDE;
    unsigned mods = key_modifiers();
    /* Posted key chords do not change the thread keyboard state. Match the
       Shift-down already dispatched to this view until key-up or focus loss. */
    if (key==VK_INSERT && view->shift_down) mods|=KM_SHIFT;
    if (key == VK_PROCESSKEY) return 0;
    if (!up && view->menu && view->selection_active &&
        ((key==VK_APPS && !mods) || (key==VK_F10 && mods==KM_SHIFT))) {
        if (identity) view->local_keys[identity]=1;
        PostMessageW(view->window,WM_CONTEXTMENU,(WPARAM)view->window,-1);
        return 1;
    }
    if (view->links.snapshot) {
        if (!up && msg->message==WM_SYSKEYDOWN && key==VK_F4) return 0;
        if (!up) {
            if (identity) view->local_keys[identity]=1;
            link_key(view,msg,mods);
        }
        return 1;
    }
    if (!up && view->unicode_input.active) {
        if (msg->message==WM_SYSKEYDOWN && key==VK_F4) return 0;
        if (identity) view->local_keys[identity]=1;
        char bytes[4];
        size_t n=unicode_press(&view->unicode_input,(unsigned)key,(mods&KM_CTRL)!=0,bytes);
        if (!view->unicode_input.active) sync_ime(view);
        if (n) {
            hide_pointer(view);
            if (view->find.active) find_event(view,FIND_INSERT,bytes,n);
            else (void)termole_session_write(view->session,bytes,n);
        }
        InvalidateRect(view->window,NULL,FALSE);
        return 1;
    }
    if (view->find.active) {
        if (up) return 1;
        if (msg->message==WM_SYSKEYDOWN && key==VK_F4) return 0;
        if ((mods&KM_CTRL) && (GetKeyState(VK_RMENU)&0x8000)) return 0;
        int op=find_binding(&view->shortcuts,identity,mods);
        if (!op) return (mods&(KM_ALT|KM_CTRL|KM_SUPER))!=0;
        if (op==MODE_CLIPBOARD_PASTE) paste_clipboard(view);
        else if (op==MODE_PRIMARY_PASTE) paste_primary(view);
        else if (op==MODE_UNICODE_INPUT) perform_shortcut(view,ACTION_UNICODE_INPUT);
        else find_event(view,op,NULL,0);
        if (!view->find.active) {
            view->high_surrogate=0;
            view->local_keys[identity]=1;
        }
        return 1;
    }
    if (!up && view->key_handler && !((mods & KM_CTRL) && (GetKeyState(VK_RMENU)&0x8000)) &&
        view->key_handler(view->key_data,identity,mods)) {
        view->local_keys[identity]=1;
        return 1;
    }
    termole_modes modes = {0};
    (void)termole_session_get_modes(view->session, &modes);
    unsigned shortcut=termole_shortcut(&view->shortcuts,identity,mods);
    if (modes.alternate_screen && termole_history_action(shortcut)) shortcut=0;
    if (!up && shortcut && !((mods & KM_CTRL) && (GetKeyState(VK_RMENU)&0x8000))) {
        view->local_keys[identity] = 1;
        if (!(msg->lParam & (1L << 30))) perform_shortcut(view,shortcut);
        return 1;
    }
    char bytes[64];
    size_t n = 0;
    int code = special_code(key, msg->lParam, modes.kitty_flags);
    if (!code && !numeric && (GetKeyState(VK_RMENU) & 0x8000)) return 0;
    if (modes.kitty_flags) {
        if (numeric) code = SK_KP_0 + (int)(key - VK_NUMPAD0);
        BYTE state[256];
        if (!GetKeyboardState(state)) return 0;
        state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = 0;
        state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
        uint32_t text = !code || numeric ? layout_char(msg, state) : 0;
        state[VK_SHIFT] = state[VK_LSHIFT] = state[VK_RSHIFT] = state[VK_CAPITAL] = 0;
        uint32_t active = code ? 0 : layout_char(msg, state);
        uint32_t base = key >= 'A' && key <= 'Z' ? (uint32_t)key + 32 : active;
        if (GetKeyState(VK_CAPITAL) & 1) mods |= 64;
        if (GetKeyState(VK_NUMLOCK) & 1) mods |= 128;
        enum key_action action = up ? KEY_RELEASE : (msg->lParam & (1L << 30)) ? KEY_REPEAT : KEY_PRESS;
        UINT count = LOWORD(msg->lParam);
        do {
            n = code ? encode_kitty_key(code, mods, text, modes.kitty_flags, action, bytes, sizeof bytes)
                     : encode_kitty_text(active, base, text, mods, modes.kitty_flags, action, bytes, sizeof bytes);
            if (!n) return 0;
            if (!up && code<SK_LSHIFT) hide_pointer(view);
            (void)termole_session_write(view->session, bytes, n);
            action = KEY_REPEAT;
        } while (!up && count > 1 && --count);
        return 1;
    }
    if (up) return 0;
    if (numeric) {
        n = encode_special_key(SK_KP_0 + (int)(key - VK_NUMPAD0), mods, modes,
                               GetKeyState(VK_NUMLOCK) & 1, bytes, sizeof bytes);
    } else if (key == VK_SPACE && mods == KM_CTRL && modes.modify_other_keys != 2) {
        /* TranslateMessage can return an ordinary space for Ctrl+Space. */
        bytes[0] = 0;
        n = 1;
    } else if (mods && modes.modify_other_keys == 2) {
        BYTE state[256];
        if (!GetKeyboardState(state)) return 0;
        state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = 0;
        state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
        n = encode_modified_text(layout_char(msg, state), mods, modes, bytes, sizeof bytes);
    }
    if (!n) return 0;
    hide_pointer(view);
    UINT repeat = LOWORD(msg->lParam);
    do { (void)termole_session_write(view->session, bytes, n); } while (repeat > 1 && --repeat);
    return 1;
}

static int special_code(WPARAM key, LPARAM flags, int kitty)
{
    int code;
    int extended = (flags & (1L << 24)) != 0;
    if (kitty) switch (key) {
    case VK_SHIFT: return ((flags >> 16) & 255) == 0x36 ? SK_RSHIFT : SK_LSHIFT;
    case VK_CONTROL: return extended ? SK_RCTRL : SK_LCTRL;
    case VK_MENU: return extended ? SK_RALT : SK_LALT;
    case VK_LWIN: return SK_LSUPER;
    case VK_RWIN: return SK_RSUPER;
    case VK_CAPITAL: return SK_CAPS;
    case VK_NUMLOCK: return SK_NUM;
    case VK_SCROLL: return SK_SCROLL;
    case VK_SNAPSHOT: return SK_PRINT;
    case VK_PAUSE: return SK_PAUSE;
    case VK_APPS: return SK_MENU;
    case VK_VOLUME_MUTE: return SK_MUTE;
    case VK_VOLUME_DOWN: return SK_VOLUME_DOWN;
    case VK_VOLUME_UP: return SK_VOLUME_UP;
    case VK_MEDIA_NEXT_TRACK: return SK_NEXT;
    case VK_MEDIA_PREV_TRACK: return SK_PREVIOUS;
    case VK_MEDIA_STOP: return SK_STOP;
    case VK_MEDIA_PLAY_PAUSE: return SK_PLAY_PAUSE;
    }
    switch (key) {
    case VK_UP: code = SK_UP; break;
    case VK_DOWN: code = SK_DOWN; break;
    case VK_RIGHT: code = SK_RIGHT; break;
    case VK_LEFT: code = SK_LEFT; break;
    case VK_CLEAR: code = SK_CENTER; break;
    case VK_END: code = SK_END; break;
    case VK_HOME: code = SK_HOME; break;
    case VK_INSERT: code = SK_INSERT; break;
    case VK_DELETE: code = SK_DELETE; break;
    case VK_PRIOR: code = SK_PAGE_UP; break;
    case VK_NEXT: code = SK_PAGE_DOWN; break;
    case VK_TAB: code = SK_TAB; break;
    case VK_RETURN: code = (flags & (1L << 24)) ? SK_KP_ENTER : SK_ENTER; break;
    case VK_BACK: code = SK_BACKSPACE; break;
    case VK_ESCAPE: code = SK_ESCAPE; break;
    default:
        if (key < VK_F1 || key > VK_F24) return 0;
        code = SK_F1 + (int)key - VK_F1;
    }
    if (kitty && !extended && code <= SK_PAGE_DOWN)
        return (int[]){SK_KP_UP, SK_KP_DOWN, SK_KP_RIGHT, SK_KP_LEFT, SK_KP_BEGIN, SK_KP_END,
                       SK_KP_HOME, SK_KP_INSERT, SK_KP_DELETE, SK_KP_PAGE_UP, SK_KP_PAGE_DOWN}[code - SK_UP];
    return code;
}

static int send_key(termole_cview* view, WPARAM key, LPARAM flags)
{
    int code = special_code(key, flags, 0);
    unsigned mods = key_modifiers();
    termole_modes modes = {0};
    (void)termole_session_get_modes(view->session, &modes);
    char bytes[16];
    size_t n = encode_special_key(code, mods, modes, GetKeyState(VK_NUMLOCK) & 1, bytes, sizeof bytes);
    if (n) {
        hide_pointer(view);
        (void)termole_session_write(view->session, bytes, n);
    }
    return n != 0;
}

static void sync_ime(termole_cview* view)
{
    termole_modes modes = {0};
    if (termole_session_get_modes(view->session, &modes) != TERMOLE_STATUS_OK) return;
    bool disabled=(modes.ime_disabled && !view->find.active) ||
                  view->unicode_input.active || view->links.snapshot;
    if (disabled && !view->detached_ime) {
        view->composing = 0;
        view->detached_ime = ImmAssociateContext(view->window, NULL);
    } else if (!disabled && view->detached_ime) {
        HIMC context = view->detached_ime;
        view->detached_ime = NULL;
        ImmAssociateContext(view->window, context);
    }
}

static void position_ime(termole_cview* view)
{
    POINT anchor;
    if (view->find.active) {
        UpdateWindow(view->window);
        if (!termole_gdi_search_anchor(view->renderer,&anchor)) return;
    }
    HIMC context = ImmGetContext(view->window);
    if (!context) return;
    COMPOSITIONFORM form;
    memset(&form, 0, sizeof(form));
    form.dwStyle = CFS_POINT;
    uint16_t col = 0, row = 0;
    int visible = 0;
    (void)termole_session_get_cursor(view->session, &col, &row, &visible);
    LONG w = (LONG)termole_gdi_cell_width(view->renderer);
    LONG h = (LONG)termole_gdi_cell_height(view->renderer);
    LONG x = view->find.active ? anchor.x : view->style.pad_x + col * w;
    LONG y = view->find.active ? anchor.y : view->style.pad_y + row * h;
    form.ptCurrentPos = (POINT){x, y};
    ImmSetCompositionWindow(context, &form);
    CANDIDATEFORM candidate = {0};
    candidate.dwStyle = CFS_EXCLUDE;
    candidate.ptCurrentPos = form.ptCurrentPos;
    candidate.rcArea = (RECT){x, y, x + w, y + h};
    ImmSetCandidateWindow(context, &candidate);
    ImmReleaseContext(view->window, context);
}

static void commit_ime(termole_cview* view, LPARAM flags)
{
    if ((flags & GCS_RESULTSTR) == 0) return;
    HIMC context = ImmGetContext(view->window);
    if (!context) return;
    const LONG bytes = ImmGetCompositionStringW(context, GCS_RESULTSTR, NULL, 0);
    if (bytes > 0) {
        wchar_t* text = (wchar_t*)malloc((size_t)bytes + sizeof(wchar_t));
        if (text) {
            if (ImmGetCompositionStringW(context, GCS_RESULTSTR, text, bytes) != bytes) {
                free(text);
                ImmReleaseContext(view->window, context);
                return;
            }
            text[bytes / (LONG)sizeof(wchar_t)] = L'\0';
            const int utf8_bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
            if (utf8_bytes > 1) {
                char* utf8 = (char*)malloc((size_t)utf8_bytes);
                if (utf8) {
                    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, utf8_bytes, NULL, NULL);
                    if (view->find.active) find_event(view,FIND_INSERT,utf8,(size_t)utf8_bytes-1);
                    else (void)termole_session_write(view->session, utf8, (size_t)utf8_bytes - 1);
                    free(utf8);
                }
            }
            free(text);
        }
    }
    ImmReleaseContext(view->window, context);
}
static bool osc52_current(termole_cview *v,uint64_t epoch)
{
    return v->window && GetFocus()==v->window && v->osc52!=OSC52_DISABLED &&
           session_osc52_check(v->session,epoch,NULL,0);
}

void cview_osc52_policy(termole_cview *v,osc52_policy policy)
{
    if (!v) return;
    v->osc52=v->tui ? OSC52_DISABLED : policy;
    session_osc52_set(v->session,v->window && GetFocus()==v->window ? v->osc52 : OSC52_DISABLED);
    if (v->paste.osc52_target) {
        paste_clear(&v->paste);
        InvalidateRect(v->window,NULL,FALSE);
    }
}

char *cview_osc52_read(HWND hwnd,size_t *size)
{
    *size=0;
    if (!win_clipboard.open(hwnd)) return NULL;
    HANDLE data=win_clipboard.get(CF_UNICODETEXT);
    const wchar_t *s=data ? GlobalLock(data) : NULL;
    char *result=NULL;
    if (s) {
        size_t limit=GlobalSize(data)/sizeof *s;
        const wchar_t *end=wmemchr(s,0,limit>65537 ? 65537 : limit);
        if (end) {
            int n=(int)(end-s);
            int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,n,NULL,0,NULL,NULL);
            if ((!n || bytes>0) && bytes<=65536) {
                result=malloc((size_t)bytes+1);
                if (result && bytes && WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,n,result,bytes,NULL,NULL)!=bytes) {
                    free(result);
                    result=NULL;
                }
                if (result) result[bytes]='\0';
                *size=(size_t)bytes;
            }
        }
        GlobalUnlock(data);
    }
    win_clipboard.close();
    return result;
}

static void osc52_confirm(termole_cview *v)
{
    char target=v->paste.osc52_target;
    uint64_t epoch=v->paste.osc52_epoch;
    bool bell=v->paste.osc52_bell;
    clipboard_readback *script=v->script_read;
    v->script_read=NULL;
    if (script) script->state=CLIP_DONE;
    paste_clear(&v->paste);
    InvalidateRect(v->window,NULL,FALSE);
    if (!osc52_current(v,epoch) || (script && win_clipboard.sequence()!=v->script_sequence)) return;
    size_t size=v->primary_size,n;
    // GetClipboardData may dispatch owner messages. Never change sources after consent.
    char *system=target=='c' ? cview_osc52_read(v->window,&size) : NULL;
    if (script) {
        if (win_clipboard.sequence && win_clipboard.sequence()==v->script_sequence && osc52_current(v,epoch))
            script->text=system;
        else free(system);
        return;
    }
    if (target=='c' && !system) return;
    char *reply=osc52_reply(target,bell,system ? system : v->primary_text,size,&n);
    free(system);
    if (reply && v->window && GetFocus()==v->window)
        session_osc52_check(v->session,epoch,reply,n);
    free(reply);
}

void cview_script_read(termole_cview *v,clipboard_readback *r)
{
    if (v->script_read && (!v->paste.osc52_target || r->state!=CLIP_CONFIRM)) {
        v->script_read=NULL;
        r->state=CLIP_DONE;
    }
    if (r->state==CLIP_DONE && r->text && !osc52_current(v,r->epoch)) {
        free(r->text);
        r->text=NULL;
    }
    if (r->state!=CLIP_REQUEST) return;
    if (!win_clipboard.sequence || !v->window || v->dialog || v->paste.text || v->find.active || v->links.snapshot ||
        v->composing || GetFocus()!=v->window || (v->osc52!=OSC52_PASTE && v->osc52!=OSC52_ENABLED)) {
        r->state=CLIP_DONE;
        return;
    }
    v->script_read=r;
}

bool cview_script_copy(void *context,const char *text,size_t size)
{
    termole_cview *v=context;
    return v->window && !v->dialog && !v->paste.text && GetFocus()==v->window &&
           (v->osc52==OSC52_COPY || v->osc52==OSC52_ENABLED) && write_clipboard(v,text,size);
}

void cview_osc52_pump(termole_cview *v)
{
    if (!v || v->dialog || v->osc52==OSC52_DISABLED || !v->window || GetFocus()!=v->window) return;
    osc52_batch batch={0};
    session_osc52_take(v->session,&batch);
    if (v->paste.osc52_target && v->paste.osc52_epoch!=batch.epoch) {
        paste_clear(&v->paste);
        InvalidateRect(v->window,NULL,FALSE);
    }
    if (v->script_read && v->script_read->state==CLIP_REQUEST) {
        clipboard_readback *r=v->script_read;
        v->script_read=NULL;
        r->state=CLIP_DONE;
        const char *message="Allow the window script to read clipboard text?";
        char *copy=osc52_current(v,batch.epoch) ? _strdup(message) : NULL;
        if (copy) {
            v->script_read=r;
            v->script_sequence=win_clipboard.sequence();
            r->state=CLIP_CONFIRM;
            r->epoch=batch.epoch;
            v->paste=(paste_prompt){.text=copy,.size=strlen(message),.osc52_target='c',.osc52_epoch=batch.epoch};
            v->dialog=win_confirmation_open(v->window,v->clipboard_program,CONFIRM_CLIPBOARD,NULL,0,
                &v->logical,&v->face_sizes,v->zoom,v->font_dpi);
            win_confirmation_show(v->dialog);
            InvalidateRect(v->window,NULL,FALSE);
        }
    }
    for (size_t i=0;i<batch.count && !v->paste.text && !v->script_read;++i) {
        const osc52_request *r=&batch.items[i];
        if (!osc52_current(v,batch.epoch)) break;
        if (r->query) {
            if (v->find.active || v->links.snapshot || v->composing) break;
            char target=r->target;
            if (r->alternate) {
                bool system=win_clipboard.available(CF_UNICODETEXT)!=0;
                if (!system && !v->primary_text) continue;
                if (target=='c' ? !system : !v->primary_text) target=r->alternate;
            }
            const char *msg=target=='c' ? "Send clipboard text to the running program?" :
                                         "Send primary selection to the running program?";
            char *copy=malloc(strlen(msg)+1);
            if (!copy) break;
            strcpy(copy,msg);
            v->paste=(paste_prompt){.text=copy,.size=strlen(msg),.osc52_target=target,
                                    .osc52_bell=r->bell,.osc52_epoch=batch.epoch};
            const wchar_t *path=target=='c'?v->clipboard_program:v->primary_program;
            v->dialog=win_confirmation_open(v->window,path,target=='c'?CONFIRM_CLIPBOARD:CONFIRM_PRIMARY,NULL,0,
                &v->logical,&v->face_sizes,v->zoom,v->font_dpi);
            win_confirmation_show(v->dialog);
            InvalidateRect(v->window,NULL,FALSE);
            break;
        }
        char *next=NULL;
        if (r->target!='c' || r->alternate) {
            next=malloc(r->size+1);
            if (!next) break;
            memcpy(next,r->text,r->size+1);
        }
        if ((r->target=='c' || r->alternate) && !write_clipboard(v,r->text,r->size)) {
            free(next);
            break;
        }
        if (next) {
            if (!osc52_current(v,batch.epoch)) { free(next); break; }
            termole_free(v->primary_text);
            v->primary_text=next;
            v->primary_size=r->size;
        }
    }
    osc52_release(&batch);
}

void cview_osc52_programs(termole_cview *view,const wchar_t *clipboard,const wchar_t *primary)
{
    view->clipboard_program=clipboard;
    view->primary_program=primary;
}

void cview_paste_program(termole_cview *view,const wchar_t *path)
{
    view->paste_program=path;
}

static void finish_paste(termole_cview *view, bool confirmed)
{
    if (view->paste.osc52_target) {
        if (confirmed) osc52_confirm(view);
        return;
    }
    paste_prompt *p = &view->paste;
    termole_modes modes = {0};
    char *out = malloc(p->size + 12);
    size_t written = 0;
    if (out && termole_session_get_modes(view->session, &modes) == TERMOLE_STATUS_OK) {
        enum paste_result result = paste_encode(p->text, p->size, modes.bracketed_paste,
                                                confirmed, out, p->size + 12, &written);
        if (result == PASTE_CONFIRM) {
            free(out);
            view->dialog=win_confirmation_open(view->window,view->paste_program,CONFIRM_PASTE,p->text,p->size,
                &view->logical,&view->face_sizes,view->zoom,view->font_dpi);
            win_confirmation_show(view->dialog);
            InvalidateRect(view->window, NULL, FALSE);
            return;
        }
        if (result == PASTE_READY && written)
            (void)termole_session_write(view->session, out, written);
    }
    free(out);
    paste_clear(p);
    InvalidateRect(view->window, NULL, FALSE);
}

void termole_cview_paste_text(termole_cview *view, const char *text, size_t size)
{
    if (!view || !text || !size || size > SIZE_MAX - 12 || view->paste.text) return;
    if (view->find.active) { find_event(view,FIND_INSERT,text,size); return; }
    view->paste.text = malloc(size);
    if (!view->paste.text) return;
    memcpy(view->paste.text, text, size);
    view->paste.size = size;
    finish_paste(view, false);
}

static termole_status paste_clipboard(termole_cview* view)
{
    if (!win_clipboard.open(view->window)) return TERMOLE_STATUS_SYSTEM_ERROR;
    HANDLE data = win_clipboard.get(CF_UNICODETEXT);
    char *utf8 = NULL;
    int bytes = 0;
    if (data) {
        size_t limit = GlobalSize(data) / sizeof(wchar_t);
        const wchar_t *text = GlobalLock(data);
        if (text) {
            const wchar_t *end = wmemchr(text, 0, limit);
            if (end && end > text && end - text <= INT_MAX) {
                int length = (int)(end - text);
                bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, length, NULL, 0, NULL, NULL);
                if (bytes > 0 && (utf8 = malloc((size_t)bytes)))
                    bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, length, utf8, bytes, NULL, NULL);
            }
            GlobalUnlock(data);
        }
    }
    win_clipboard.close();
    if (bytes>0 && !utf8) return TERMOLE_STATUS_OUT_OF_MEMORY;
    if (bytes > 0) termole_cview_paste_text(view, utf8, (size_t)bytes);
    free(utf8);
    return bytes>0 ? TERMOLE_STATUS_OK : TERMOLE_STATUS_EMPTY;
}

static void paste_key(termole_cview *view, WPARAM key)
{
    paste_prompt *p = &view->paste;
    switch (key) {
    case VK_TAB: case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        p->accept = !p->accept;
        break;
    case VK_HOME: p->page=0; p->pressed=0; break;
    case VK_NEXT: case VK_PRIOR: paste_page(p, key == VK_NEXT); break;
    case VK_RETURN:
        if (p->accept && p->button && (view->rows >= 3 || p->osc52_target)) { finish_paste(view, true); return; }
        paste_clear(p);
        break;
    case VK_ESCAPE: paste_clear(p); break;
    }
    InvalidateRect(view->window, NULL, FALSE);
}

static int send_mouse(termole_cview* view, int button, int action, WPARAM flags, LPARAM point)
{
    POINT pt = {GET_X_LPARAM(point), GET_Y_LPARAM(point)};
    if (button >= 64 && button <= 67 && !ScreenToClient(view->window,&pt)) return 0;
    termole_mouse_event event = {0};
    event.x = pt.x - (int)view->style.pad_x;
    event.y = pt.y - (int)view->style.pad_y;
    event.cell_width = (uint16_t)termole_gdi_cell_width(view->renderer);
    event.cell_height = (uint16_t)termole_gdi_cell_height(view->renderer);
    event.button = (uint8_t)button;
    event.action = (uint8_t)action;
    if (GetFocus() == view->window) {
        if (flags & MK_SHIFT) event.modifiers |= 4;
        if (GetKeyState(VK_MENU) & 0x8000) event.modifiers |= 8;
        if (flags & MK_CONTROL) event.modifiers |= 16;
    }
    return termole_session_report_mouse(view->session, &event);
}

static void document_cell_at(termole_cview* view, LPARAM point, int* out_row, int* out_column)
{
    size_t history = 0;
    (void)termole_session_get_scrollback_line_count(view->session, &history);
    const int column = (int)((GET_X_LPARAM(point) - view->style.pad_x) / termole_gdi_cell_width(view->renderer));
    const int row = (int)((GET_Y_LPARAM(point) - view->style.pad_y) / termole_gdi_cell_height(view->renderer));
    const int viewport_rows = view->rows > 0 ? view->rows : 1;
    int local_row = row < 0 ? 0 : row >= viewport_rows ? viewport_rows - 1 : row;
    int document_row = (int)history - view->scroll_offset + local_row;
    if (document_row < 0) document_row = 0;
    const int total_rows = (int)history + viewport_rows;
    if (document_row >= total_rows) document_row = total_rows - 1;
    *out_row = document_row;
    *out_column = column < 0 || !view->columns ? 0 : column >= view->columns ? view->columns - 1 : column;
}

static void stop_edge_scroll(termole_cview* view)
{
    if (view->edge_active) KillTimer(view->window,TERMOLE_EDGE_TIMER);
    view->edge_active=0;
}

static int edge_lines(termole_cview* view, LPARAM point)
{
    int lines=selection_scroll_lines(GET_Y_LPARAM(point)-(int)view->style.pad_y,
                                    (int)termole_gdi_cell_height(view->renderer),view->rows);
    if (lines<0 && (uint32_t)view->scroll_offset>=view->document.history) return 0;
    if (lines>0 && !view->scroll_offset) return 0;
    return lines;
}

static void extend_drag(termole_cview* view, LPARAM point)
{
    document_cell_at(view, point, &view->selection_focus_row, &view->selection_focus_column);
    if (view->selection_unit && view->columns) {
        int64_t first,last;
        const int cols=view->columns;
        const int64_t tip=(int64_t)view->selection_focus_row*cols+view->selection_focus_column;
        view->selection_active=termole_session_unit_range(view->session,view->unit_pivot,tip,
            view->selection_unit,&first,&last)==TERMOLE_STATUS_OK;
        if (view->selection_active) {
            view->selection_anchor_row=(int)(first/cols);
            view->selection_anchor_column=(int)(first%cols);
            view->selection_focus_row=(int)(last/cols);
            view->selection_focus_column=(int)(last%cols);
        }
        return;
    }
    if (view->selection_focus_row != view->selection_anchor_row ||
        view->selection_focus_column != view->selection_anchor_column)
        view->selection_active = 1;
}

static void sync_document(termole_cview* view)
{
    termole_document_state next;
    if (termole_session_document_state(view->session, &next) != TERMOLE_STATUS_OK) return;
    const termole_document_state old = view->document;
    view->document = next;
    const uint64_t removed = next.evicted - old.evicted;
    const bool changed = next.generation != old.generation;
    if (changed) {
        view->scroll_offset = 0;
        memset(view->wheel,0,sizeof view->wheel);
    }
    if (view->scroll_offset > 0) {
        const int top = (int)old.history - view->scroll_offset;
        const int row = top <= 0 || removed >= (uint64_t)top ? 0 : top - (int)removed;
        view->scroll_offset = row < (int)next.history ? (int)next.history - row : 0;
    }
    if (!view->selection_active && !view->selection_drag) return;
    if (changed || removed > (uint64_t)view->selection_anchor_row ||
        removed > (uint64_t)view->selection_focus_row) {
        view->selection_active = 0;
        if (view->selection_drag && GetCapture() == view->window) ReleaseCapture();
        view->selection_drag = 0;
    } else {
        if (view->selection_unit) view->unit_pivot-=(int64_t)removed*view->columns;
        view->selection_anchor_row -= (int)removed;
        view->selection_focus_row -= (int)removed;
    }
}

void cview_regex_rules(termole_cview *view,const regex_rules *rules,const wchar_t *command)
{
    view->rules=rules;
    view->command_program=command;
}

void cview_url_programs(termole_cview *view,const wchar_t *url,const wchar_t *launcher)
{
    view->url_program=url;
    view->launcher_program=launcher;
}

void cview_url_handler(termole_cview *view,cview_launch_fn fn,void *context,const char *pattern)
{
    view->launch=fn;
    view->launch_context=context;
    view->launch_pattern=pattern;
}

void cview_selection_menu(termole_cview *view,cview_menu_fn fn,void *context)
{
    view->menu=fn;
    view->menu_context=context;
    view->menu_pending=false;
}

static bool write_clipboard(termole_cview* view,const char* text,size_t size)
{
    return cview_write_clipboard(view->window,text,size);
}

bool cview_write_clipboard(HWND window,const char *text,size_t size)
{
    const int length = size && size <= INT_MAX ?
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)size, NULL, 0) : 0;
    if (length > 0 || (text && !size)) {
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, ((size_t)length + 1) * sizeof(wchar_t));
        if (!memory) return false;
        wchar_t *target = GlobalLock(memory);
        if (target) {
            int converted = size ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)size,
                                                        target, length) : 0;
            target[length] = L'\0';
            GlobalUnlock(memory);
            /* Keep the previous clipboard intact if conversion or allocation fails. */
            if (converted == length && win_clipboard.open(window)) {
                if (win_clipboard.empty() && win_clipboard.set(CF_UNICODETEXT, memory)) memory = NULL;
                win_clipboard.close();
            }
        }
        if (!memory) return true;
        GlobalFree(memory);
    }
    return false;
}

static void publish_selection(termole_cview* view,termole_selection_target target)
{
    if (!target || !view->selection_active) return;
    char *text=NULL;
    size_t size=0;
    if (termole_cview_get_selection_text(view,&text,&size)!=TERMOLE_STATUS_OK) return;
    if ((target & TERMOLE_SELECTION_CLIPBOARD) && !write_clipboard(view,text,size)) {
        termole_free(text);
        return;
    }
    if (target & TERMOLE_SELECTION_PRIMARY) {
        termole_free(view->primary_text);
        view->primary_text=text;
        view->primary_size=size;
    } else termole_free(text);
}

static void copy_selection(termole_cview* view)
{
    publish_selection(view,TERMOLE_SELECTION_CLIPBOARD);
}
static void resize_grid(termole_cview* view, int width, int height)
{
    if (!view->renderer || width <= 0 || height <= 0) return;
    if (view->resize_due) {
        if (GetTickCount64() < view->resize_due) return;
        view->resize_due = 0;
        view->last_resize_tick = 0;
    }
    HWND parent = GetParent(view->window);
    bool fullscreen = false;
    if (view->layout.align >= GRID_FULLSCREEN || view->layout.border.width) {
        MONITORINFO info = {0};
        RECT bounds;
        info.cbSize = sizeof info;
        fullscreen = !IsZoomed(parent) && GetWindowRect(parent, &bounds) &&
            GetMonitorInfoW(MonitorFromWindow(parent, MONITOR_DEFAULTTONEAREST), &info) &&
            EqualRect(&bounds, &info.rcMonitor);
    }
    grid_layout active=grid_active(view->layout,fullscreen,IsZoomed(parent));
    active.border.open_top=active.caption!=0;
    grid_align(active, &view->style, width, height,
               (int)termole_gdi_cell_width(view->renderer), (int)termole_gdi_cell_height(view->renderer),
               fullscreen, IsZoomed(parent));
    termole_gdi_style(view->renderer, &view->style);
    termole_gdi_border(view->renderer,active.border);
    width -= grid_horizontal(active);
    height -= grid_vertical(active);
    int columns = grid_cells(width,(int)termole_gdi_cell_width(view->renderer));
    int rows = grid_cells(height,(int)termole_gdi_cell_height(view->renderer));
    view->resize_pending = false;
    uint16_t cw=(uint16_t)termole_gdi_cell_width(view->renderer);
    uint16_t ch=(uint16_t)termole_gdi_cell_height(view->renderer);
    if (columns == view->columns && rows == view->rows &&
        cw == view->grid_cell_width && ch == view->grid_cell_height) return;
    const DWORD now = GetTickCount();
    if (!view->sizing && view->last_resize_tick != 0 && now - view->last_resize_tick < 80) {
        view->resize_pending = true;
        return;
    }
    view->last_resize_tick = now;
    if (termole_session_resize_grid(view->session,(uint16_t)columns,(uint16_t)rows,cw,ch)
        != TERMOLE_STATUS_OK) return;
    view->columns = (uint16_t)columns;
    view->rows = (uint16_t)rows;
    view->grid_cell_width = cw;
    view->grid_cell_height = ch;
}

/* Compare against the last painted frame. Input can sync the document
   before WM_PAINT, and a timer tick must not consume an unpainted phase. */
static bool repaint_due(const termole_cview *view)
{
    if (view->resize_due && GetTickCount64() >= view->resize_due) return true;
    if (!view->paint_count || view->resize_pending) return true;
    termole_document_state next;
    if (termole_session_document_state(view->session,&next)!=TERMOLE_STATUS_OK) return false;
    if (next.output_serial!=view->timer.serial) return true;
    if (next.columns!=view->painted_columns || next.rows!=view->painted_rows) return true;
    uint64_t now=GetTickCount64();
    termole_frame frame={0};
    frame.cursor_visible=view->painted_cursor_visible;
    frame.cursor_code=next.cursor_code;
    frame.output_serial=next.output_serial;
    cursor_timer cursor=view->timer;
    text_timer text=view->text;
    return cursor_update(&cursor,&frame,&view->style,GetFocus()==view->window,now) ||
           text_update(&text,&frame,view->style.dim_amount,false,now);
}

void cview_background(termole_cview *view,background_effect effect)
{
    view->standalone_effect=true;
    view->effect=effect;
    InvalidateRect(view->window,NULL,FALSE);
}

void cview_background_changed(termole_cview *view)
{
    if (!view || !view->standalone_effect) return;
    view->backdrop_initialized=false;
    InvalidateRect(view->window,NULL,FALSE);
}

static void compose_background(termole_cview *view,const termole_dynamic_colors *colors)
{
    if (!view->standalone_effect) return;
    HWND root=GetAncestor(view->window,GA_ROOT);
    bool enabled=background_opacity(view->effect,colors)<1;
    bool blur=background_blur(view->effect,colors,enabled);
    bool reset_alpha=enabled && !view->backdrop_initialized;
    if (!view->backdrop_initialized || view->blur_requested!=blur) {
        DWORD effects=1,size=sizeof effects;
        if (blur && RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                                L"EnableTransparency",RRF_RT_REG_DWORD,NULL,&effects,&size)!=ERROR_SUCCESS)
            effects=1;
        /* DWMWA_SYSTEMBACKDROP_TYPE on Windows 11. Older DWM versions
           retain per-pixel composition without an acrylic backdrop. */
        /* Setting NONE after enabling per-pixel composition can make
           transparent surfaces opaque. Configure the backdrop first. */
        /* Remote DWM may accept the acrylic attribute but substitute an
           opaque fill. Preserve the configured background alpha there. */
        bool acrylic=blur && effects && !GetSystemMetrics(SM_REMOTESESSION);
        if (!view->backdrop_initialized || acrylic!=view->backdrop_active) {
            DWORD backdrop=acrylic ? 3 : 1;
            if (SUCCEEDED(DwmSetWindowAttribute(root,38,&backdrop,sizeof backdrop))) {
                view->backdrop_active=acrylic;
                reset_alpha=enabled;
            }
        }
        view->backdrop_initialized=true;
        view->blur_requested=blur;
    }
    if (reset_alpha || enabled!=view->composed) {
        HRGN region=enabled ? CreateRectRgn(-1,-1,0,0) : NULL;
        DWM_BLURBEHIND opt={.dwFlags=DWM_BB_ENABLE | (enabled ? DWM_BB_BLURREGION : 0),
                            .fEnable=enabled,.hRgnBlur=region};
        if ((!enabled || region) && SUCCEEDED(DwmEnableBlurBehindWindow(root,&opt)))
            view->composed=enabled;
        if (region) DeleteObject(region);
    }
    termole_gdi_effect(view->renderer,view->composed ? &view->effect : NULL);
}

static void paint(termole_cview* view, HWND target, HDC hdc,bool incremental)
{
    RECT client;
    if (!GetClientRect(view->window, &client)) return;
    resize_grid(view, client.right - client.left, client.bottom - client.top);

    if (view->find.active) find_event(view,FIND_REFRESH,NULL,0);
    else sync_document(view);
    termole_frame frame;
    int state = termole_session_paint(view->session,view->scroll_offset,&view->paint_cache,&frame);
    if (state != PAINT_NEW) {
        if (!incremental) termole_gdi_present(view->renderer,target,hdc,NULL,0,client.right,client.bottom);
        return;
    }
    compose_background(view,&frame.colors);
    uint16_t session_columns=frame.columns, session_rows=frame.rows;
    if (view->selection_active) {
        size_t history = frame.history_rows;
        const bool forward = view->selection_anchor_row < view->selection_focus_row ||
            (view->selection_anchor_row == view->selection_focus_row &&
             view->selection_anchor_column <= view->selection_focus_column);
        const int first_row = forward ? view->selection_anchor_row : view->selection_focus_row;
        const int last_row = forward ? view->selection_focus_row : view->selection_anchor_row;
        const int first_column = forward ? view->selection_anchor_column : view->selection_focus_column;
        const int last_column = forward ? view->selection_focus_column : view->selection_anchor_column;
        for (uint16_t row = 0; row < session_rows; ++row) {
            const int document_row = (int)history - view->scroll_offset + row;
            if (document_row < first_row || document_row > last_row) continue;
            const int begin = view->selection_block ?
                (first_column < last_column ? first_column : last_column) :
                document_row == first_row ? first_column : 0;
            const int end = view->selection_block ?
                (first_column > last_column ? first_column : last_column) :
                document_row == last_row ? last_column : session_columns - 1;
            for (uint16_t column = 0; column < session_columns; ++column) {
                if ((int)column < begin || (int)column > end) continue;
                const size_t index = (size_t)row * session_columns + column;
                size_t head=index;
                while (head>index-column && frame.cells[head].continuation) --head;
                frame.cells[index].selected=1;
                for (size_t j=0;j<frame.cells[head].width && head+j<index-column+session_columns;++j)
                    frame.cells[head+j].selected=1;
            }
        }
    }
    if (view->paste.text) frame.scroll_offset=0;
    bool focused = GetFocus() == view->window;
    frame.output_serial = view->document.output_serial;
    frame.cursor_code = view->document.cursor_code;
    frame.colors = view->document.colors;
    cursor_update(&view->timer,&frame,&view->style,focused,GetTickCount64());
    view->painted_columns = frame.columns;
    view->painted_rows = frame.rows;
    view->painted_cursor_visible = frame.cursor_visible;
    if (view->timer.hidden) frame.cursor_visible = 0;
    text_update(&view->text,&frame,view->style.dim_amount,true,GetTickCount64());
    frame.text_dim = view->text.dim;
    frame.flash_argb = view->flash_argb;
    if (view->find.active) { frame.find=&view->find; frame.cursor_visible=0; }
    if (!view->paste.text) frame.unicode_input=view->unicode_input;
    if (!view->link_dialog && view->links.snapshot && (view->paste.text || !link_draw(&view->links,&view->style,&frame))) {
        link_close(&view->links);
        sync_ime(view);
    }
    if (!view->dialog) paste_draw(&view->paste, &frame, &view->style);
    /* Preserve the standalone window probe for inline paste confirmation.
       Never use this externally visible property to authorize input. */
    bool inline_paste=view->paste.text && !view->paste.osc52_target && !view->dialog;
    if (view->standalone_effect && view->paste_indicator!=inline_paste) {
        HWND root=GetAncestor(view->window,GA_ROOT);
        if (inline_paste) SetPropW(root,L"Termole.Confirmation",(HANDLE)4);
        else RemovePropW(root,L"Termole.Confirmation");
        view->paste_indicator=inline_paste;
    }
    if (incremental) termole_gdi_update(view->renderer,target,hdc,&frame,focused,client.right,client.bottom);
    else termole_gdi_present(view->renderer,target,hdc,&frame,focused,client.right,client.bottom);
}

static bool apply_style(termole_cview *view, const termole_cview_options *options, UINT dpi, UINT font_dpi,
                        const grid_layout *layout,const termole_face_sizes *sizes,termole_gdi_renderer **prepared,
                        bool (*approve)(void *),void *context)
{
    grid_layout logical = layout ? *layout : (grid_layout){
        options->style.pad_x, options->style.pad_y, options->style.pad_x, options->style.pad_y};
    grid_layout scaled;
    if (!grid_scale(logical, dpi, &scaled)) return false;
    const wchar_t *family = options->font_family ? options->font_family : L"Consolas";
    if (wcslen(family) >= sizeof(view->family) / sizeof(*view->family)) return false;
    int size = options->font_size > 0 ? options->font_size : 20;
    double base = options->font_points ? options->font_points*96.0/72 : size;
    double pixels = termole_font_pixels(view->zoom,base,font_dpi);
    /* Depth and blending change the output, not the measured faces. Compare
       the remaining fields conservatively. A padding mismatch only costs a rebuild. */
    termole_face_sizes comparable=sizes ? *sizes : (termole_face_sizes){0};
    comparable.surface_depth=view->face_sizes.surface_depth;
    comparable.gamma_correct=view->face_sizes.gamma_correct;
    bool reuse=view->renderer && !prepared && view->font_dpi==font_dpi &&
        view->logical.font_size==options->font_size && view->logical.font_points==options->font_points &&
        view->logical.foreground==options->foreground && view->logical.background==options->background &&
        view->logical.theme==options->theme && !wcscmp(family,view->family) &&
        !memcmp(&view->renderer_zoom,&view->zoom,sizeof view->zoom) &&
        !memcmp(&view->face_sizes,&comparable,sizeof comparable);
    termole_gdi_renderer *next = reuse ? view->renderer : prepared && *prepared ? *prepared :
        termole_gdi_create_sized(family,pixels,options->theme,sizes,view->zoom,font_dpi);
    if (prepared) *prepared=NULL;
    if (!next) return false;
    if (approve && !approve(context)) {
        if (!reuse) termole_gdi_destroy(next);
        return false;
    }
    view->face_sizes=sizes ? *sizes : (termole_face_sizes){0};
    view->renderer_zoom=view->zoom;
    if (reuse) termole_gdi_precision(next,view->face_sizes.surface_depth,view->face_sizes.gamma_correct);
    view->logical = *options;
    if (family != view->family) wcscpy(view->family, family);
    view->logical.font_family = view->family;
    view->style = options->style;
    view->style.cursor_dpi = dpi;
    view->font_dpi=font_dpi;
    view->resize_due = 0;
    view->logical_layout = logical;
    view->layout = scaled;
    view->style.pad_x = scaled.left+scaled.border.width;
    view->style.pad_y = scaled.top+scaled.border.width;
    termole_gdi_border(next,scaled.border);
    termole_gdi_style(next, &view->style);
    termole_gdi_colors(next, options->foreground, options->background);
    if (!reuse) termole_gdi_destroy(view->renderer);
    view->renderer = next;
    view->last_resize_tick = 0;
    return true;
}

static void refresh_dpi(termole_cview *view,UINT dpi)
{
    if (!view || !dpi) return;
    UINT font_dpi=termole_gdi_font_dpi(GetParent(view->window),dpi,&view->face_sizes);
    if (view->style.cursor_dpi==dpi && view->font_dpi==font_dpi) return;
    if (!apply_style(view,&view->logical,dpi,font_dpi,&view->logical_layout,&view->face_sizes,NULL,NULL,NULL)) return;
    RECT area;
    if (GetClientRect(view->window,&area)) resize_grid(view,area.right,area.bottom);
    InvalidateRect(view->window,NULL,FALSE);
}

void cview_monitor_changed(termole_cview *view)
{
    if (view && view->face_sizes.dpi_aware)
        refresh_dpi(view,GetDpiForWindow(GetParent(view->window)));
}

static unsigned mouse_modifiers(termole_cview *view,WPARAM flags)
{
    return (key_modifiers()&(KM_ALT|KM_SUPER|KM_SHIFT)) |
           ((flags&MK_CONTROL) ? KM_CTRL : 0) |
           (view->shift_down || (flags&MK_SHIFT) ? KM_SHIFT : 0);
}

static int mouse_button(UINT message,WPARAM flags)
{
    switch (message) {
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: return 0;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: return 1;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: return 2;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: return GET_XBUTTON_WPARAM(flags)==XBUTTON1 ? 128 : 129;
    default: return -1;
    }
}

static void local_mouse_action(termole_cview *view,unsigned action)
{
    termole_modes modes={0};
    if (termole_history_action(action) &&
        termole_session_get_modes(view->session,&modes)==TERMOLE_STATUS_OK && modes.alternate_screen) return;
    if (action==MOUSE_MAXIMIZE || action==MOUSE_MINIMIZE)
        perform_shortcut(view,action==MOUSE_MAXIMIZE ? ACTION_MAXIMIZE : ACTION_MINIMIZE);
    else if (action==MOUSE_UP || action==MOUSE_DOWN)
        perform_shortcut(view,action==MOUSE_UP ? ACTION_SCROLL_UP_LINE : ACTION_SCROLL_DOWN_LINE);
    else perform_shortcut(view,action);
}

void cview_touch_delay(termole_cview *view,uint32_t ms)
{
    if (view) view->touch_delay=ms;
}

static void release_reported_buttons(termole_cview *view)
{
    /* Detach first. Cancel mode can also trigger WM_CAPTURECHANGED. */
    mouse_capture held=view->held;
    view->held.count=0;
    for (unsigned i=0;i<held.count;i++)
        send_mouse(view,held.buttons[i],TERMOLE_MOUSE_RELEASE,view->held_flags,view->held_point);
}

static void cancel_touch(termole_cview *view)
{
    bool drag=view->touch.mode==TOUCH_DRAG;
    view->touch=(touch_state){0};
    if (!drag) return;
    if (view->held.count)
        SendMessageW(view->window,WM_LBUTTONUP,0,view->last_touch);
    else if (GetCapture()==view->window) ReleaseCapture();
}

void cview_touch_contact(termole_cview *view,UINT msg,const POINTER_INFO *p)
{
    HWND w=view->window;
    touch_state *t=&view->touch;
    POINT pt=p->ptPixelLocation;
    if (p->pointerFlags&POINTER_FLAG_CANCELED || !ScreenToClient(w,&pt)) {
        if (t->id==p->pointerId) cancel_touch(view);
        return;
    }
    if (msg==WM_POINTERDOWN) {
        if (!t->id && !view->held.count && !view->selection_drag && (p->pointerFlags&POINTER_FLAG_PRIMARY)) {
            view->contact_delay=view->touch_delay;
            *t=(touch_state){p->pointerId,p->dwTime,pt.x,pt.y,TOUCH_HELD};
        }
        return;
    }
    if (!t->id || p->pointerId!=t->id) return;
    touch_state old=*t;
    LPARAM at=MAKELPARAM(pt.x,pt.y),origin=MAKELPARAM(old.x,old.y);
    if (msg==WM_POINTERUP) {
        *t=(touch_state){0};
        if (old.mode==TOUCH_SCROLL) return;
        if (old.mode==TOUCH_HELD) {
            SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,origin);
            at=origin;
        }
        SendMessageW(w,WM_LBUTTONUP,0,at);
        return;
    }
    int cols,rows;
    view->last_touch=at;
    touch_move(t,p->dwTime,view->contact_delay,pt.x,pt.y,termole_gdi_cell_width(view->renderer),
               termole_gdi_cell_height(view->renderer),&cols,&rows);
    if (t->mode==TOUCH_DRAG) {
        if (old.mode==TOUCH_HELD) SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,origin);
        SendMessageW(w,WM_MOUSEMOVE,MK_LBUTTON,at);
    } else {
        LPARAM screen=MAKELPARAM(p->ptPixelLocation.x,p->ptPixelLocation.y);
        if (rows) SendMessageW(w,WM_MOUSEWHEEL,MAKEWPARAM(0,rows*WHEEL_DELTA),screen);
        if (cols) SendMessageW(w,WM_MOUSEHWHEEL,MAKEWPARAM(0,-cols*WHEEL_DELTA),screen);
    }
}

/* A host using TranslateMessage can post scanless Enter/Escape pairs with
   lParam=0 even on key-up. Both messages then enqueue WM_CHAR. Expire the
   guard behind the translated characters, including when a host skips
   translation entirely. Physical keys are handled by scan code below. */
#define END_PROMPT_KEY (WM_USER + 0x341)
static bool prompt_translation(termole_cview *view, UINT message, WPARAM key, LPARAM flags)
{
    if (message == END_PROMPT_KEY) {
        if (key == view->prompt_serial) view->prompt_translations = 0;
        return true;
    }
    if ((key != VK_RETURN && key != VK_ESCAPE) || (flags & 0xff0000)) return false;
    bool pending = view->prompt_translations && key == view->prompt_key;
    if (message == WM_CHAR && pending) {
        --view->prompt_translations;
        return true;
    }
    if ((message == WM_KEYDOWN && view->paste.text) ||
        (message == WM_KEYUP && pending && !(flags & (1u << 31)))) {
        if (PostMessageW(view->window, END_PROMPT_KEY, view->prompt_serial + 1u, 0)) {
            ++view->prompt_serial;
            view->prompt_key = (unsigned)key;
            view->prompt_translations = pending ? view->prompt_translations + 1 : 1;
        }
    }
    return false;
}

static LRESULT CALLBACK view_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    termole_cview* view = (termole_cview*)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (view && prompt_translation(view,message,wparam,lparam)) return 0;
    if (view && view->pointer_hidden) {
        if (message==WM_MOUSEMOVE || message==WM_SETCURSOR) {
            POINT p;
            if (!client_pointer(view,&p) || p.x!=view->pointer_origin.x || p.y!=view->pointer_origin.y)
                restore_pointer(view);
            else if (message==WM_SETCURSOR && LOWORD(lparam)==HTCLIENT) {
                set_pointer(NULL);
                return TRUE;
            }
        } else if (message==WM_KILLFOCUS || message==WM_NCDESTROY ||
                   (message>=WM_LBUTTONDOWN && message<=WM_MOUSELAST)) restore_pointer(view);
    }
    if (view && message==WM_SETCURSOR && LOWORD(lparam)==HTCLIENT) {
        set_pointer(pointer_cursor(view->pointer_shape));
        return TRUE;
    }
    const bool double_click=message==WM_LBUTTONDBLCLK || message==WM_RBUTTONDBLCLK ||
                            message==WM_MBUTTONDBLCLK || message==WM_XBUTTONDBLCLK;
    if (message==WM_LBUTTONDBLCLK) message=WM_LBUTTONDOWN;
    if (message==WM_RBUTTONDBLCLK) message=WM_RBUTTONDOWN;
    if (message==WM_MBUTTONDBLCLK) message=WM_MBUTTONDOWN;
    if (message==WM_XBUTTONDBLCLK) message=WM_XBUTTONDOWN;
    if (view && message == WM_APPCOMMAND) {
        int command = GET_APPCOMMAND_LPARAM(lparam);
        if (command>0 && command<=APPCOMMAND_MEDIA_CHANNEL_DOWN) {
            unsigned identity=command<=APPCOMMAND_LAUNCH_APP2 ? VK_BROWSER_BACK+command-1 :
                command==APPCOMMAND_MEDIA_PLAY ? VK_MEDIA_PLAY_PAUSE : TERMOLE_COMMAND_BASE+command;
            if (GetFocus() != window) return FALSE;
            if (view->paste.text) return TRUE;
            unsigned flags=GET_KEYSTATE_LPARAM(lparam);
            unsigned mods=(key_modifiers() & (KM_ALT|KM_SUPER)) |
                ((flags & MK_CONTROL) ? KM_CTRL : 0) | ((flags & MK_SHIFT) ? KM_SHIFT : 0);
            if (view->find.active) {
                int op=find_binding(&view->shortcuts,identity,mods);
                if (op==MODE_CLIPBOARD_PASTE) paste_clipboard(view);
                else if (op) find_event(view,op,NULL,0);
                return TRUE;
            }
            if (view->key_handler && view->key_handler(view->key_data,identity,mods)) return TRUE;
            unsigned action=termole_shortcut(&view->shortcuts,identity,mods);
            if (!action) return FALSE;
            perform_shortcut(view,action);
            return TRUE;
        }
    }
    if (view && (view->unicode_input.active || view->links.snapshot) &&
        (message==WM_CHAR || message==WM_SYSCHAR || message==WM_IME_COMPOSITION)) return 0;
    if (view && view->find.active && !view->unicode_input.active) {
        if (message==WM_CHAR || message==WM_SYSCHAR) {
            if (wparam>=32 && wparam!=127) send_utf16_unit(view,(uint32_t)wparam);
            return 0;
        }
        if ((message==WM_KEYDOWN || message==WM_SYSKEYDOWN) && !view->composing &&
            wparam!=VK_PROCESSKEY && wparam!=VK_F4) return 0;
        if (message>=WM_MOUSEFIRST && message<=WM_MOUSELAST && !view->selection_drag) {
            if (message==WM_LBUTTONDOWN || message==WM_MBUTTONDOWN ||
                message==WM_RBUTTONDOWN || message==WM_XBUTTONDOWN) {
                int button=mouse_button(message,wparam);
                if (mouse_lookup(&view->mouse,button,mouse_modifiers(view,wparam),1)==TERMOLE_SHORTCUT_PRIMARY)
                    paste_primary(view);
            }
            return 0;
        }
    }
    if (view && (view->link_dialog || view->paste.text)) {
        if (view->dialog && ((message>=WM_KEYFIRST && message<=WM_KEYLAST) ||
            (message>=WM_MOUSEFIRST && message<=WM_MOUSELAST) || message==WM_IME_COMPOSITION)) return 0;
        if (message == WM_KEYDOWN) { if (!(lparam & (1L<<30))) paste_key(view, wparam); return 0; }
        if (message == WM_CHAR || message == WM_SYSCHAR || message == WM_IME_COMPOSITION) return 0;
        if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
            if (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP) {
                int hit = paste_pointer(&view->paste,
                    (GET_X_LPARAM(lparam) - view->style.pad_x) / termole_gdi_cell_width(view->renderer),
                    (GET_Y_LPARAM(lparam) - view->style.pad_y) / termole_gdi_cell_height(view->renderer),message==WM_LBUTTONDOWN);
                if (hit > 0 && (view->rows >= 3 || view->paste.osc52_target)) finish_paste(view, true);
                else if (hit < 0) paste_key(view, VK_ESCAPE);
            }
            return 0;
        }
    }
    if (view && !view->held.count && !view->selection_drag &&
        message>=WM_MOUSEFIRST && message<=WM_MOUSELAST) {
        if (view->links.snapshot) return 0;
        if (!view->tui && view->session && view->renderer &&
            (message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) &&
            (wparam & (MK_CONTROL|MK_SHIFT))==(MK_CONTROL|MK_SHIFT) &&
            !(GetKeyState(VK_MENU)&0x8000)) {
            sync_document(view);
            bool copy=message==WM_RBUTTONDOWN;
            const char *pattern=view->rules?regex_value(view->rules,view->rules->url):NULL;
            termole_links *snapshot=session_match_links(view->session,view->scroll_offset,
                                                        &view->style.url_letters,copy,pattern,true);
            const char *uri=link_pick(&view->links,snapshot,GET_X_LPARAM(lparam)-view->style.pad_x,
                GET_Y_LPARAM(lparam)-view->style.pad_y,termole_gdi_cell_width(view->renderer),
                termole_gdi_cell_height(view->renderer),copy);
            if (uri) {
                view->clicks.count=0;
                if (copy) {
                    write_clipboard(view,uri,strlen(uri));
                    link_close(&view->links);
                } else {
                    SetFocus(window);
                    prepare_link(view);
                    sync_ime(view);
                    InvalidateRect(window,NULL,FALSE);
                }
                return 0;
            }
        }
    }
    if (view && view->tui && message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
        POINT pt = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        const char *type = NULL;
        switch (message) {
        case WM_LBUTTONDOWN: type = "down"; SetFocus(window); SetCapture(window); break;
        case WM_LBUTTONUP: type = "up"; ReleaseCapture(); break;
        case WM_RBUTTONDOWN: type = "rightDown"; break;
        case WM_RBUTTONUP: type = "rightUp"; break;
        case WM_MOUSEMOVE: type = "move"; break;
        case WM_MOUSEWHEEL:
            ScreenToClient(window, &pt);
            type = GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? "wheelUp" : "wheelDown";
            break;
        }
        if (type) termole_session_mouse(view->session, type,
            (int)((pt.x - view->style.pad_x) / termole_gdi_cell_width(view->renderer)),
            (int)((pt.y - view->style.pad_y) / termole_gdi_cell_height(view->renderer)));
        return 0;
    }
    switch (message) {
    case WM_NCCREATE: {
        CREATESTRUCTW* create = (CREATESTRUCTW*)lparam;
        view = (termole_cview*)create->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)view);
        if (view) view->window = window;
        return TRUE;
    }
    case WM_NCDESTROY:
        if (view) {
            if (view->paste_indicator) RemovePropW(GetAncestor(window,GA_ROOT),L"Termole.Confirmation");
            termole_view_notify(view->session,window,VIEW_DETACH);
            view->window=NULL;
            SetWindowLongPtrW(window,GWLP_USERDATA,0);
        }
        return DefWindowProcW(window,message,wparam,lparam);
    case TERMOLE_VIEW_OUTPUT:
        // Request a coalesced paint without discarding the client's valid pixels.
        // A real exposure retains its own update region and always wins.
        if (view && (!IsWindowVisible(window) || IsIconic(GetAncestor(window,GA_ROOT)) ||
            !RedrawWindow(window,NULL,NULL,RDW_INTERNALPAINT|RDW_NOCHILDREN)))
            InvalidateRect(window,NULL,FALSE);
        return 0;
    case WM_DPICHANGED:
    case WM_DPICHANGED_AFTERPARENT: {
        UINT dpi = message == WM_DPICHANGED ? LOWORD(wparam) : GetDpiForWindow(window);
        refresh_dpi(view,dpi);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
#ifdef TERMOLE_GPU_GLYPHS
        if (view) {
            HDC dc=GetDC(window);
            view->window_bitmap=dc ? GetCurrentObject(dc,OBJ_BITMAP) : NULL;
            if (dc) ReleaseDC(window,dc);
        }
#endif
        if (view && view->paste.text) {
            view->paste.pressed=view->paste.button=0;
            view->paste.accept=false;
        }
        if (view && view->sizing) {
            view->resize_due = view->layout.delay_ms && !IsZoomed(GetParent(window)) ?
                GetTickCount64() + view->layout.delay_ms : 0;
            view->resize_pending = false;
            if (!view->resize_due) resize_grid(view, LOWORD(lparam), HIWORD(lparam));
        }
        if (view && view->links.snapshot) { link_close(&view->links); sync_ime(view); }
        if (view) InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_TIMER:
        if (view && view->dialog && wparam==TERMOLE_CVIEW_TIMER) {
            bool grant=false;
            bool authorization=view->paste.osc52_target!=0;
            if ((view->link_dialog ? !view->links.target : !view->paste.text) ||
                (authorization && !session_osc52_check(view->session,view->paste.osc52_epoch,NULL,0)) ||
                !win_confirmation_poll(view->dialog,&grant)) {
                win_confirmation *dialog=view->dialog;
                win_confirmation_close(dialog);
                view->dialog=NULL;
                if (authorization && GetFocus()!=view->window)
                    session_osc52_set(view->session,OSC52_DISABLED);
                int running=0;
                grant=grant && view->window &&
                    termole_session_is_running(view->session,&running)==TERMOLE_STATUS_OK && running;
                if (view->link_dialog) {
                    view->link_dialog=false;
                    if (grant && view->links.target) launch_link(view);
                    link_finish(&view->links,grant?LINK_OPEN:LINK_CANCEL);
                    sync_ime(view);
                } else if (grant) finish_paste(view,true);
                else paste_clear(&view->paste);
                if (view->window) InvalidateRect(view->window,NULL,FALSE);
            }
        }
        if (view && view->session && wparam==TERMOLE_EDGE_TIMER) {
            sync_document(view);
            int lines=edge_lines(view,view->edge_point);
            if (!view->edge_active || !view->selection_drag || GetCapture()!=window || !lines) {
                stop_edge_scroll(view);
                return 0;
            }
            view->scroll_offset-=lines;
            if (view->scroll_offset<0) view->scroll_offset=0;
            if ((uint32_t)view->scroll_offset>view->document.history)
                view->scroll_offset=(int)view->document.history;
            extend_drag(view,view->edge_point);
            if (!edge_lines(view,view->edge_point)) stop_edge_scroll(view);
            InvalidateRect(window,NULL,FALSE);
            return 0;
        }
        if (view && view->session) {
            sync_ime(view);
            if (repaint_due(view)) InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_PRINTCLIENT:
        if (view && wparam) {
            /* A pending WM_PAINT may contain new text or a new selection.
               A hidden host can request a frame without ever painting. */
            TRACE_TIME(now);
            TRACE_SPAN("printclient",now,now,lparam);
            RECT area;
            if (!IsWindowVisible(window) || !GetClientRect(window, &area) ||
                !termole_gdi_replay(view->renderer, (HDC)wparam, area.right, area.bottom))
                paint(view, NULL, (HDC)wparam,false);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT state;
        HDC hdc = BeginPaint(window, &state);
        if (view) {
            termole_view_notify(view->session,window,VIEW_PAINT);
            /* PrintWindow redirects a synchronous WM_PAINT to its own DC.
               Presenting the swap chain here bypasses the caller's bitmap. */
            HWND target=(InSendMessageEx(NULL)&ISMEX_SEND) ? NULL : window;
#ifdef TERMOLE_GPU_GLYPHS
            // A host printing its own child redirects even GetDC(window)
            // without ISMEX_SEND. Standalone windows can change backing
            // bitmap during DWM effect setup and are printed cross-process.
            if (target && !view->standalone_effect && !IsRectEmpty(&state.rcPaint) &&
                view->window_bitmap!=GetCurrentObject(hdc,OBJ_BITMAP)) {
                TRACE_TIME(now);
                TRACE_SPAN("redirect",now,now,1);
                target=NULL;
            }
#endif
            // BeginPaint returns an empty clip for RDW_INTERNALPAINT alone.
            bool internal=target && IsRectEmpty(&state.rcPaint);
            HDC update=internal ? GetDC(window) : NULL;
            if (internal && !update) InvalidateRect(window,NULL,FALSE);
            else paint(view,target,update ? update : hdc,internal);
            if (update) ReleaseDC(window,update);
            ++view->paint_count;
        }
        EndPaint(window, &state);
        return 0;
    }
    case WM_CONTEXTMENU:
        if (view && view->menu) {
            char *text=NULL;
            size_t size=0;
            POINT point={GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam)};
            if (termole_cview_get_selection_text(view,&text,&size)==TERMOLE_STATUS_OK && size)
                view->menu(view->menu_context,window,point,text,size);
            termole_free(text);
            return 0;
        }
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_POINTERDOWN: case WM_POINTERUPDATE: case WM_POINTERUP: {
        POINTER_INFO p;
        UINT id=GET_POINTERID_WPARAM(wparam);
        if (view && id && view->touch.id==id && (HIWORD(wparam)&POINTER_MESSAGE_FLAG_CANCELED)) {
            cancel_touch(view);
            return 0;
        }
        if (view && GetPointerInfo(id,&p) && p.pointerType==PT_TOUCH) {
            cview_touch_contact(view,message,&p);
            return 0;
        }
        if (view && view->touch.id==id && id) cancel_touch(view);
        return DefWindowProcW(window,message,wparam,lparam);
    }
    case WM_POINTERCAPTURECHANGED:
        if (view && view->touch.id==GET_POINTERID_WPARAM(wparam)) cancel_touch(view);
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_CANCELMODE:
        if (view) {
            cancel_touch(view);
            release_reported_buttons(view);
        }
        return DefWindowProcW(window,message,wparam,lparam);
    case WM_CAPTURECHANGED:
        if (view) {
            view->touch=(touch_state){0};
            view->paste.pressed=0;
            view->menu_pending=false;
            release_reported_buttons(view);
            stop_edge_scroll(view);
            view->selection_drag = 0;
        }
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP: {
        if (!view) return 0;
        bool down=message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN ||
                  message==WM_MBUTTONDOWN || message==WM_XBUTTONDOWN;
        view->held_point=lparam;
        view->held_flags=wparam;
        int b=mouse_button(message,wparam);
        unsigned flag=b==0 ? MK_LBUTTON : b==1 ? MK_MBUTTON : b==2 ? MK_RBUTTON :
                      b==128 ? MK_XBUTTON1 : MK_XBUTTON2;
        if (!down) {
            if (b==2 && view->menu_pending) {
                view->menu_pending=false;
                ReleaseCapture();
                POINT p={GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam)};
                ClientToScreen(window,&p);
                PostMessageW(window,WM_CONTEXTMENU,(WPARAM)window,MAKELPARAM(p.x,p.y));
                return 0;
            }
            if (mouse_release(&view->held,b)) send_mouse(view,b,TERMOLE_MOUSE_RELEASE,wparam,lparam);
            else if (view->selection_drag==flag) {
                sync_document(view);
                if (view->selection_drag) {
                    extend_drag(view,lparam);
                    view->selection_drag=0;
                    publish_selection(view,view->selection_target);
                }
                InvalidateRect(window,NULL,FALSE);
            }
            if (!view->held.count && !view->selection_drag) ReleaseCapture();
            return b>=128;
        }
        bool focused=GetFocus()==window;
        if (!b) SetFocus(window);
        unsigned mods=mouse_modifiers(view,wparam);
        if ((view->held.count || !mouse_bypass(&view->mouse,mods)) &&
            send_mouse(view,b,TERMOLE_MOUSE_PRESS,focused ? wparam : 0,lparam)) {
            mouse_hold(&view->held,b);
            if (GetCapture()!=window) SetCapture(window);
            return b>=128;
        }
        if (view->held.count || view->selection_drag) return b>=128;
        if (view->menu_pending) return 0;
        if (view->menu && b==2 && !mods && view->selection_active) {
            view->menu_pending=true;
            SetCapture(window);
            return 0;
        }
        if (view->last_button!=b || view->last_mods!=mods) view->clicks.count=0;
        view->last_button=b;
        view->last_mods=mods;
        unsigned count=mouse_press_count(&view->clicks,(uint32_t)GetMessageTime(),
            GET_X_LPARAM(lparam),GET_Y_LPARAM(lparam),GetDoubleClickTime(),
            GetSystemMetrics(SM_CXDOUBLECLK)/2,GetSystemMetrics(SM_CYDOUBLECLK)/2,double_click);
        unsigned action=mouse_lookup(&view->mouse,b,mods,count);
        if (!action) return b>=128;
        if (action<MOUSE_BEGIN || action>MOUSE_EXTEND_CELL) {
            local_mouse_action(view,action);
            return b>=128;
        }
        sync_document(view);
        if (action==MOUSE_EXTEND || action==MOUSE_EXTEND_CELL) {
            if (!view->selection_active || !view->columns ||
                (view->selection_block && action==MOUSE_EXTEND_CELL)) return 0;
            int row,col;
            document_cell_at(view,lparam,&row,&col);
            const int cols=view->columns;
            const int64_t pivot=selection_pivot(
                (int64_t)view->selection_anchor_row*cols+view->selection_anchor_column,
                (int64_t)view->selection_focus_row*cols+view->selection_focus_column,
                (int64_t)row*cols+col,cols,view->selection_block);
            if (action==MOUSE_EXTEND_CELL) view->selection_unit=0;
            else if (view->selection_unit==TERMOLE_DRAG_QUOTE) view->selection_unit=TERMOLE_DRAG_WORD;
            view->unit_pivot=pivot;
            view->selection_anchor_row=(int)(pivot/cols);
            view->selection_anchor_column=(int)(pivot%cols);
            extend_drag(view,lparam);
        } else {
            document_cell_at(view,lparam,&view->selection_anchor_row,&view->selection_anchor_column);
            view->selection_focus_row=view->selection_anchor_row;
            view->selection_focus_column=view->selection_anchor_column;
            view->selection_active=0;
            view->selection_unit=action==MOUSE_WORD ? TERMOLE_DRAG_WORD :
                action==MOUSE_TOKEN ? TERMOLE_DRAG_TOKEN : action==MOUSE_ROW ? TERMOLE_DRAG_ROW :
                action==MOUSE_QUOTE ? TERMOLE_DRAG_QUOTE : 0;
            view->selection_block=action==MOUSE_BLOCK;
            if (view->selection_unit) {
                view->unit_pivot=(int64_t)view->selection_anchor_row*view->columns+view->selection_anchor_column;
                if (view->selection_unit==TERMOLE_DRAG_QUOTE) {
                    view->selection_unit=TERMOLE_RANGE_INNER;
                    extend_drag(view,lparam);
                    if (view->selection_active) view->selection_unit=TERMOLE_DRAG_QUOTE;
                    else {
                        view->selection_unit=TERMOLE_DRAG_ROW;
                        extend_drag(view,lparam);
                    }
                } else extend_drag(view,lparam);
            }
        }
        stop_edge_scroll(view);
        view->selection_drag=flag;
        if (GetCapture()!=window) SetCapture(window);
        InvalidateRect(window,NULL,FALSE);
        return b>=128;
    }
    case WM_MOUSEMOVE:
        if (view) {
            if (view->selection_drag) sync_document(view);
            if (!view->selection_drag && (view->held.count || !mouse_bypass(&view->mouse,mouse_modifiers(view,wparam)))) {
                view->held_point=lparam;
                view->held_flags=wparam;
                send_mouse(view,mouse_first(&view->held),TERMOLE_MOUSE_MOTION,wparam,lparam);
            } else if (view->selection_drag && (wparam & view->selection_drag) != 0) {
                view->edge_point=lparam;
                if (!edge_lines(view,lparam)) stop_edge_scroll(view);
                else {
                    view->clicks.count=0;
                    if (!view->edge_active)
                        view->edge_active=SetTimer(window,TERMOLE_EDGE_TIMER,SELECTION_SCROLL_MS,NULL)!=0;
                }
                extend_drag(view, lparam);
                InvalidateRect(window, NULL, FALSE);
            }
        }
        return 0;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        if (view) {
            view->clicks.count=0;
            sync_document(view);
            termole_modes modes={0};
            if (termole_session_get_modes(view->session,&modes)!=TERMOLE_STATUS_OK) return 0;
            unsigned mods=mouse_modifiers(view,wparam);
            int delta=GET_WHEEL_DELTA_WPARAM(wparam);
            bool horizontal=message==WM_MOUSEHWHEEL;
            unsigned button=horizontal ? (delta>0 ? 67 : 66) : (delta>0 ? 64 : 65);
            bool tracking=modes.mouse_tracking && !mouse_bypass(&view->mouse,mods);
            unsigned action=tracking ? 0 : mouse_lookup(&view->mouse,button,mods,1);
            bool scroll=action==MOUSE_UP || action==MOUSE_DOWN;
            enum wheel_target target=tracking ? WHEEL_TRACKING : !scroll ? WHEEL_BINDING :
                                     modes.alternate_screen ? WHEEL_ALTERNATE : WHEEL_PRIMARY;
            int lines=wheel_accumulate(&view->wheel[horizontal],target,mods,delta,
                                       scroll ? view->scroll_multiplier : 1);
            if (!scroll) {
                for (int n=abs(lines);n;--n) {
                    if (tracking) send_mouse(view,button,TERMOLE_MOUSE_PRESS,wparam,lparam);
                    else if (action) local_mouse_action(view,action);
                }
                return 0;
            }
            lines=action==MOUSE_UP ? abs(lines) : -abs(lines);
            if (!lines || termole_session_alternate_scroll(view->session, -lines)) return 0;
            size_t history = view->document.history;
            view->scroll_offset += lines;
            if (view->scroll_offset < 0) view->scroll_offset = 0;
            if ((size_t)view->scroll_offset > history) view->scroll_offset = (int)history;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_SETFOCUS:
        if (view) {
            if (view->osc52 && !(view->dialog && view->paste.osc52_target)) cview_osc52_policy(view,view->osc52);
            termole_session_focus(view->session, 1);
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_KILLFOCUS:
        if (view) {
            view->paste.pressed=0;
            view->clicks.count=0;
            if (view->osc52 && !(view->dialog && view->paste.osc52_target)) {
                session_osc52_set(view->session,OSC52_DISABLED);
                if (view->paste.osc52_target) paste_clear(&view->paste);
            }
            termole_session_focus(view->session, 0);
            InvalidateRect(window, NULL, FALSE);
            view->composing = 0;
            view->shift_down = 0;
            view->sent_modifiers = view->sent_pipe_key = 0;
            memset(view->local_keys, 0, sizeof view->local_keys);
            view->high_surrogate = 0;
        }
        return 0;
    case WM_KEYUP:
        if (view && wparam == VK_SHIFT) view->shift_down = 0;
        if (view) {
            if (wparam==VK_CONTROL) view->sent_modifiers&=~KM_CTRL;
            if (wparam==VK_SHIFT) view->sent_modifiers&=~KM_SHIFT;
            if (wparam==view->sent_pipe_key) view->sent_pipe_key=0;
        }
        return 0;
    case WM_SYSKEYDOWN:
        if (!view || (wparam == VK_F4 && (GetKeyState(VK_MENU) & 0x8000)))
            return DefWindowProcW(window, message, wparam, lparam);
        if (wparam != VK_F10 && !(GetKeyState(VK_MENU) & 0x8000))
            return DefWindowProcW(window, message, wparam, lparam);
        /* fall through */
    case WM_KEYDOWN:
        if (view) {
            if (view->composing || wparam == VK_PROCESSKEY)
                return DefWindowProcW(window, message, wparam, lparam);
            if (wparam == VK_SHIFT) view->shift_down = 1;

            unsigned shortcut=wparam==VK_INSERT ? termole_shortcut(&view->shortcuts,
                shortcut_key(wparam,lparam),key_modifiers()|(view->shift_down ? KM_SHIFT : 0)) : 0;
            /* ShowWindow can dispatch function keys before the host filter runs. */
            if (view->standalone_effect && !view->find.active && wparam>=VK_F1 && wparam<=VK_F24) {
                unsigned action=termole_shortcut(&view->shortcuts,shortcut_key(wparam,lparam),
                                                 key_modifiers()|(view->shift_down ? KM_SHIFT : 0));
                if (action==ACTION_FULLSCREEN || action==ACTION_MAXIMIZE || action==ACTION_MINIMIZE)
                    shortcut=action;
            }
            /* Directly sent keys bypass the host message loop and do not
               update GetKeyState. Keep these modifiers local to sent keys. */
            if (InSendMessageEx(NULL)&ISMEX_SEND) {
                if (wparam==VK_CONTROL) view->sent_modifiers|=KM_CTRL;
                if (wparam==VK_SHIFT) view->sent_modifiers|=KM_SHIFT;
                view->sent_pipe_key=0;
                unsigned action=termole_shortcut(&view->shortcuts,shortcut_key(wparam,lparam),
                                                 key_modifiers()|view->sent_modifiers);
                if (termole_target_action(action)) {
                    shortcut=action;
                    view->sent_pipe_key=(unsigned)wparam;
                }
            }
            termole_modes current={0};
            if (termole_history_action(shortcut) &&
                termole_session_get_modes(view->session,&current)==TERMOLE_STATUS_OK && current.alternate_screen)
                shortcut=0;
            if (shortcut) {
                if (!(lparam & (1L << 30))) perform_shortcut(view,shortcut);
                return 0;
            }

            UINT repeat = LOWORD(lparam);
            do {
                if (!send_key(view, wparam, lparam) && message == WM_SYSKEYDOWN)
                    return DefWindowProcW(window, message, wparam, lparam);
            } while (repeat > 1 && --repeat);
        }
        return 0;
    case WM_IME_STARTCOMPOSITION:
        if (view && !view->detached_ime) {
            view->composing = 1;
            position_ime(view);
        }
        return 0;
    case WM_IME_COMPOSITION:
        if (view) {
            if (lparam&GCS_RESULTSTR) hide_pointer(view);
            commit_ime(view, lparam);
            position_ime(view);
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        if (view) view->composing = 0;
        return 0;
    case WM_SYSCHAR:
        /* Preserve the system menu and leave non-Alt system input alone. */
        if (!view || wparam == VK_SPACE || !(lparam & (1L << 29)))
            return DefWindowProcW(window, message, wparam, lparam);
        if (wparam >= 0x20) {
            termole_modes modes = {0};
            (void)termole_session_get_modes(view->session, &modes);
            UINT repeat = LOWORD(lparam);
            do {
                if (!modes.meta_mode && !(view->high_surrogate && wparam >= 0xdc00 && wparam <= 0xdfff))
                    send_codepoint(view, 27);
                uint32_t unit = (uint32_t)wparam;
                if (modes.meta_mode == 1 && unit < 128) unit |= 128;
                send_utf16_unit(view, unit);
            } while (repeat > 1 && --repeat);
        }
        return 0;
    case WM_CHAR:
        if (view) {
            TRACE_TIME(received);
            TRACE_SPAN("char_dispatch",received,received,0);
            if (view->sent_pipe_key && (InSendMessageEx(NULL)&ISMEX_SEND)) {
                unsigned key=view->sent_pipe_key;
                view->sent_pipe_key=0;
                if (wparam==key || (key>='A' && key<='Z' &&
                    (wparam==key+32 || (view->sent_modifiers&KM_CTRL && wparam==key-'A'+1)))) return 0;
            }
            if ((wparam==0x03 || wparam==0x16) && key_modifiers()==(KM_SHIFT|KM_CTRL)) {
                send_codepoint(view,(uint32_t)wparam);
            } else if (wparam == 0x03) {
                if (view->selection_active) copy_selection(view);
                else (void)termole_session_send_key(view->session, TERMOLE_KEY_CTRL_C);
            } else if (wparam == 0x16) {
                if (!(lparam & (1L << 30))) paste_clipboard(view);
            } else {
                /* Ctrl+H/I/M/[ share character values with physical keys
                   already sent on keydown. Only suppress the physical keys. */
                UINT key = MapVirtualKeyW((lparam >> 16) & 0xff, MAPVK_VSC_TO_VK);
                if (key == VK_BACK || key == VK_TAB || key == VK_RETURN || key == VK_ESCAPE)
                    return 0;
                UINT repeat = LOWORD(lparam);
                /* Host-injected Backspace lacks a scan code. BS can
                   trigger Ctrl+H (delete word) in PSReadLine. */
                do {
                    if (wparam == '\b' && !(lparam & 0xff0000) && !(key_modifiers() & KM_CTRL))
                        (void)termole_session_send_key(view->session, TERMOLE_KEY_BACKSPACE);
                    else
                        send_utf16_unit(view, (uint32_t)wparam);
                } while (repeat > 1 && --repeat);
            }
        }
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

termole_status termole_cview_create(HWND parent, termole_session* session,
                                    const termole_cview_options* options,
                                    termole_cview** out_view)
{
    // The original ABI 1 structure ended at theme. Never read its tail as
    // style data, even when the caller allocated a full-size object nearby.
    termole_cview_options extended=TERMOLE_CVIEW_OPTIONS_INIT;
    if (options && options->size==offsetof(termole_cview_options,tui)) {
        memcpy(&extended,options,options->size);
        extended.size=sizeof extended;
        options=&extended;
    }
    return cview_create_layout(parent, session, options, NULL, NULL, NULL, out_view);
}

termole_status cview_create_layout(HWND parent, termole_session *session,
                                    const termole_cview_options *options,
                                    const grid_layout *layout, const termole_face_sizes *sizes,
                                    termole_gdi_renderer **prepared, termole_cview **out_view)
{
    if (!parent || !session || !out_view) return TERMOLE_STATUS_INVALID_ARGUMENT;
    *out_view = NULL;
    if (options && (options->size < sizeof(termole_cview_options) || options->abi_version != 1u))
        return TERMOLE_STATUS_ABI_MISMATCH;

    WNDCLASSEXW window_class;
    memset(&window_class, 0, sizeof(window_class));
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    window_class.lpfnWndProc = view_proc;
    window_class.hInstance = GetModuleHandleW(NULL);
    window_class.hCursor = LoadCursorW(NULL, IDC_IBEAM);
    window_class.lpszClassName = TERMOLE_CVIEW_CLASS;
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return TERMOLE_STATUS_SYSTEM_ERROR;

    termole_cview* view = calloc(1, sizeof(*view));
    if (!view) return TERMOLE_STATUS_OUT_OF_MEMORY;
    termole_status retained=termole_retain_view_session(session,&view->session);
    if (retained!=TERMOLE_STATUS_OK) {
        free(view);
        return retained;
    }
    /* Hosts can send mouse input before the first paint sizes the grid. */
    termole_document_state initial={0};
    if (termole_session_document_state(view->session,&initial)==TERMOLE_STATUS_OK) {
        view->columns=initial.columns;
        view->rows=initial.rows;
    }
    /* An embedded view has no configuration file until the host installs its bindings. */
    view->shortcuts.replaced=ACTION_RELOAD;
    view->mouse=(mouse_bindings)MOUSE_DEFAULTS;
    view->selection_target=TERMOLE_SELECTION_PRIMARY;
    view->touch_delay = 400;
    view->scroll_multiplier = 3;
    view->tui = options && options->tui;
    termole_cview_options defaults = TERMOLE_CVIEW_OPTIONS_INIT;
    UINT dpi = GetDpiForWindow(parent);
    if (!apply_style(view, options ? options : &defaults, dpi, termole_gdi_font_dpi(parent,dpi,sizes), layout, sizes,prepared,NULL,NULL)) {
        termole_release_view_session(view->session);
        free(view);
        return TERMOLE_STATUS_OUT_OF_MEMORY;
    }

    if (options) {
        if (options->columns && options->rows) {
            RECT rect = {0, 0, options->columns * (int)termole_gdi_cell_width(view->renderer),
                         options->rows * (int)termole_gdi_cell_height(view->renderer)};
            rect.right += grid_horizontal(view->layout);
            rect.bottom += grid_window_height(view->layout);
            if (AdjustWindowRectExForDpi(&rect, (DWORD)GetWindowLongPtrW(parent, GWL_STYLE), FALSE,
                                   (DWORD)GetWindowLongPtrW(parent, GWL_EXSTYLE), dpi))
                SetWindowPos(parent, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    view->window = CreateWindowExW(0, TERMOLE_CVIEW_CLASS, L"", WS_CHILD | WS_VISIBLE,
                                   0, 0, 0, 0, parent, NULL, GetModuleHandleW(NULL), view);
    if (!view->window) {
        termole_gdi_destroy(view->renderer);
        termole_release_view_session(view->session);
        free(view);
        return TERMOLE_STATUS_SYSTEM_ERROR;
    }
    RECT parent_client = { 0, 0, 0, 0 };
    if (GetClientRect(parent, &parent_client)) {
        MoveWindow(view->window, 0, 0, parent_client.right, parent_client.bottom, TRUE);
    }
    termole_view_notify(view->session,view->window,VIEW_ATTACH);
    SetTimer(view->window, TERMOLE_CVIEW_TIMER, 33, NULL);
    *out_view = view;
    return TERMOLE_STATUS_OK;
}

void termole_cview_destroy(termole_cview* view)
{
    if (!view) return;
    if (view->window) {
        stop_edge_scroll(view);
        KillTimer(view->window, TERMOLE_CVIEW_TIMER);
        if (view->detached_ime) ImmAssociateContext(view->window, view->detached_ime);
        DestroyWindow(view->window);
    }
    win_confirmation_close(view->dialog);
    termole_gdi_destroy(view->renderer);
    paste_clear(&view->paste);
    termole_free(view->primary_text);
    link_close(&view->links);
    termole_paint_free(view->paint_cache);
    termole_release_view_session(view->session);
    free(view);
}

HWND termole_cview_hwnd(const termole_cview* view)
{
    return view ? view->window : NULL;
}

void termole_cview_set_flash(termole_cview *view,uint32_t argb)
{
    if (!view || view->flash_argb==argb) return;
    view->flash_argb=argb;
    InvalidateRect(view->window,NULL,FALSE);
}

void termole_cview_set_key_handler(termole_cview *view,termole_key_handler handler,void *data)
{
    if (!view) return;
    view->key_handler=handler;
    view->key_data=data;
}

void cview_mouse_bindings(termole_cview *view,const mouse_bindings *map)
{
    if (!view || !map) return;
    view->mouse=*map;
    view->clicks.count=0;
    memset(view->wheel,0,sizeof view->wheel);
}

void termole_cview_set_shortcuts(termole_cview* view,const termole_shortcuts* shortcuts)
{
    if (view && shortcuts) view->shortcuts=*shortcuts;
}

void termole_cview_set_selection_target(termole_cview* view,termole_selection_target target)
{
    if (view && (unsigned)target<=TERMOLE_SELECTION_BOTH) view->selection_target=target;
}

void termole_cview_set_scroll_multiplier(termole_cview* view, float multiplier)
{
    if (view && multiplier >= 0 && multiplier <= 1000 && view->scroll_multiplier != multiplier) {
        view->scroll_multiplier = multiplier;
        memset(view->wheel,0,sizeof view->wheel);
    }
}

void termole_cview_set_selection(termole_cview* view, int32_t start_row, int32_t start_column,
                                 int32_t end_row, int32_t end_column)
{
    if (!view) return;
    sync_document(view);
    view->selection_unit = 0;
    view->selection_block = 0;
    view->selection_anchor_row = start_row;
    view->selection_anchor_column = start_column;
    view->selection_focus_row = end_row;
    view->selection_focus_column = end_column;
    view->selection_active = 1;
    stop_edge_scroll(view);
    view->selection_drag = 0;
    InvalidateRect(view->window, NULL, FALSE);
}

int termole_cview_select_visible(termole_cview* view, const int *coords, int block)
{
    if (!view) return 0;
    if (!coords) {
        termole_cview_clear_selection(view);
        return 1;
    }
    sync_document(view);
    for (int i=0;i<4;++i)
        if (coords[i]<0 || coords[i]>=(i%2 ? view->document.rows : view->document.columns)) return 0;
    int top=(int)view->document.history-view->scroll_offset;
    termole_cview_set_selection(view,top+coords[1],coords[0],top+coords[3],coords[2]);
    view->selection_block=!!block;
    return 1;
}

void termole_cview_clear_selection(termole_cview* view)
{
    if (!view) return;
    view->selection_active = 0;
    stop_edge_scroll(view);
    view->selection_drag = 0;
    InvalidateRect(view->window, NULL, FALSE);
}

int termole_cview_scroll_offset(termole_cview* view)
{
    if (!view) return 0;
    sync_document(view);
    return view->scroll_offset;
}

termole_status cview_legacy_selection(termole_cview *view,char **text,size_t *size)
{
    sync_document(view);
    if (!view->selection_active) return TERMOLE_STATUS_INVALID_STATE;
    if (view->selection_block) return termole_cview_get_selection_text(view,text,size);
    return session_legacy_selection(view->session,view->selection_anchor_row,view->selection_anchor_column,
                                    view->selection_focus_row,view->selection_focus_column,text,size);
}

termole_status termole_cview_get_selection_text(termole_cview* view, char** out_text,
                                                size_t* out_size)
{
    if (!view || !out_text || !out_size) return TERMOLE_STATUS_INVALID_ARGUMENT;
    sync_document(view);
    if (!view->selection_active) return TERMOLE_STATUS_INVALID_STATE;
    if (!view->selection_block && view->selection_anchor_row >= (int)view->document.history) {
        termole_status status = termole_painted_text(view->paint_cache, view->document.output_serial,
            view->selection_anchor_row - (int)view->document.history, view->selection_anchor_column,
            view->selection_focus_row - (int)view->document.history, view->selection_focus_column,
            out_text, out_size);
        if (status != TERMOLE_STATUS_EMPTY) return status;
    }
    return (view->selection_block ? termole_session_get_block_text :
            termole_session_get_selection_text)(view->session, view->selection_anchor_row,
                                              view->selection_anchor_column,
                                              view->selection_focus_row,
                                              view->selection_focus_column, out_text, out_size);
}
uint64_t termole_cview_paint_count(const termole_cview* view)
{
    return view ? view->paint_count : 0;
}

termole_status termole_cview_restyle(termole_cview *view, const termole_cview_options *options)
{
    if (!view || !options) return TERMOLE_STATUS_INVALID_ARGUMENT;
    return termole_cview_scale(view,options,view->zoom,0);
}

termole_status termole_cview_scale(termole_cview *view, const termole_cview_options *options,
                                   termole_zoom zoom, int keep_grid)
{
    if (!view || !options) return TERMOLE_STATUS_INVALID_ARGUMENT;
    return cview_scale_layout(view, options, NULL, NULL, zoom, keep_grid);
}

void cview_sizing(termole_cview *view, bool active)
{
    if (!view) return;
    view->sizing = active;
    if (!active && view->resize_due) {
        RECT client;
        view->resize_due = 0;
        view->last_resize_tick = 0;
        if (GetClientRect(view->window, &client))
            resize_grid(view, client.right, client.bottom);
        InvalidateRect(view->window, NULL, FALSE);
    }
}

bool cview_snap_rect(termole_cview *view, HWND parent, WPARAM edge, RECT *rect)
{
    if (!view || !rect || !view->layout.snap || IsZoomed(parent) || edge < WMSZ_LEFT || edge > WMSZ_BOTTOMRIGHT)
        return false;
    RECT frame = {0, 0, grid_horizontal(view->layout), grid_window_height(view->layout)};
    if (!AdjustWindowRectExForDpi(&frame, (DWORD)GetWindowLongPtrW(parent, GWL_STYLE), FALSE,
                                  (DWORD)GetWindowLongPtrW(parent, GWL_EXSTYLE), GetDpiForWindow(parent)))
        return false;
    int w = grid_snap_extent(rect->right - rect->left, frame.right - frame.left,
                             (int)termole_gdi_cell_width(view->renderer));
    int h = grid_snap_extent(rect->bottom - rect->top, frame.bottom - frame.top,
                             (int)termole_gdi_cell_height(view->renderer));
    if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT)
        rect->left = rect->right - w;
    if (edge == WMSZ_RIGHT || edge == WMSZ_TOPRIGHT || edge == WMSZ_BOTTOMRIGHT)
        rect->right = rect->left + w;
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
        rect->top = rect->bottom - h;
    if (edge == WMSZ_BOTTOM || edge == WMSZ_BOTTOMLEFT || edge == WMSZ_BOTTOMRIGHT)
        rect->bottom = rect->top + h;
    return true;
}

termole_gdi_renderer *cview_renderer(termole_cview *view)
{
    return view->renderer;
}

termole_status cview_scale_layout(termole_cview *view, const termole_cview_options *options,
                                   const grid_layout *layout, const termole_face_sizes *sizes, termole_zoom zoom, int keep_grid)
{
    return cview_commit_layout(view,options,layout,sizes,zoom,keep_grid,NULL,NULL);
}

termole_status cview_commit_layout(termole_cview *view, const termole_cview_options *options,
                                   const grid_layout *layout, const termole_face_sizes *sizes, termole_zoom zoom, int keep_grid,
                                   bool (*approve)(void *),void *context)
{
    if (!view || !options) return TERMOLE_STATUS_INVALID_ARGUMENT;
    int old_w=termole_gdi_cell_width(view->renderer);
    int old_h=termole_gdi_cell_height(view->renderer);
    grid_layout old_layout=view->layout;
    termole_zoom previous=view->zoom;
    view->zoom=zoom;
    UINT dpi=GetDpiForWindow(view->window);
    if (!apply_style(view,options,dpi,termole_gdi_font_dpi(GetParent(view->window),dpi,sizes),layout,sizes,NULL,approve,context)) {
        view->zoom=previous;
        return TERMOLE_STATUS_OUT_OF_MEMORY;
    }
    HWND parent=GetParent(view->window);
    int changed=old_w!=(int)termole_gdi_cell_width(view->renderer) ||
                old_h!=(int)termole_gdi_cell_height(view->renderer) ||
                grid_horizontal(old_layout)!=grid_horizontal(view->layout) ||
                grid_window_height(old_layout)!=grid_window_height(view->layout);
    if (changed && keep_grid && parent && !IsZoomed(parent) && !IsIconic(parent) && view->columns && view->rows) {
        RECT rect={0,0,view->columns*(int)termole_gdi_cell_width(view->renderer)+grid_horizontal(view->layout),
                       view->rows*(int)termole_gdi_cell_height(view->renderer)+grid_window_height(view->layout)};
        if (AdjustWindowRectExForDpi(&rect,(DWORD)GetWindowLongPtrW(parent,GWL_STYLE),FALSE,
                                     (DWORD)GetWindowLongPtrW(parent,GWL_EXSTYLE),dpi))
            SetWindowPos(parent,NULL,0,0,rect.right-rect.left,rect.bottom-rect.top,
                         SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    /* Hidden windows can defer WM_PAINT indefinitely. The PTY must still
       see the new font metrics before the next input event. */
    RECT client;
    if (GetClientRect(view->window,&client)) resize_grid(view,client.right,client.bottom);
    InvalidateRect(view->window, NULL, TRUE);
    return TERMOLE_STATUS_OK;
}

/* The public View ABI and the standalone window share a single C renderer. */
struct termole_view { termole_cview *child; };

static termole_status view_style(termole_cview_options *style,const wchar_t *family,
                                 uint32_t size,uint32_t theme)
{
    if ((size && (size<8 || size>96)) || theme>TERMOLE_THEME_LIGHT)
        return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    *style=(termole_cview_options)TERMOLE_CVIEW_OPTIONS_INIT;
    style->font_family=family;
    style->font_size=size ? (int)size : 16;
    style->theme=theme==TERMOLE_THEME_LIGHT;
    style->style.unfocused_cursor=1;
    return TERMOLE_STATUS_OK;
}

termole_status TERMOLE_CALL termole_view_create(termole_session *session,HWND parent,
                                                const termole_view_options *options,termole_view **out)
{
    if (out) *out=NULL;
    if (!out || !options || !session || !IsWindow(parent) ||
        GetWindowThreadProcessId(parent,NULL)!=GetCurrentThreadId())
        return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    if (options->size<sizeof *options || options->abi_version!=TERMOLE_ABI_VERSION)
        return termole_view_status(TERMOLE_STATUS_ABI_MISMATCH);
    termole_cview_options style;
    termole_status status=view_style(&style,options->font_family,options->font_size_dip,options->theme);
    if (status) return status;
    termole_view *v=calloc(1,sizeof *v);
    if (!v) return termole_view_status(TERMOLE_STATUS_OUT_OF_MEMORY);
    status=termole_cview_create(parent,session,&style,&v->child);
    if (status) free(v);
    else *out=v;
    return termole_view_status(status);
}

void TERMOLE_CALL termole_view_destroy(termole_view *v)
{
    if (v) termole_cview_destroy(v->child);
    free(v);
}

HWND TERMOLE_CALL termole_view_hwnd(termole_view *v)
{
    return v ? termole_cview_hwnd(v->child) : NULL;
}

termole_status TERMOLE_CALL termole_view_focus(termole_view *v)
{
    HWND hwnd=termole_view_hwnd(v);
    if (!hwnd) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    SetFocus(hwnd);
    return termole_view_status(GetFocus()==hwnd ? TERMOLE_STATUS_OK : TERMOLE_STATUS_SYSTEM_ERROR);
}

termole_status TERMOLE_CALL termole_view_set_appearance(termole_view *v,const termole_appearance *a)
{
    if (!termole_view_hwnd(v) || !a) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    if (a->size<sizeof *a || a->abi_version!=TERMOLE_ABI_VERSION)
        return termole_view_status(TERMOLE_STATUS_ABI_MISMATCH);
    termole_cview_options style;
    termole_status status=view_style(&style,a->font_family,a->font_size_dip,a->theme);
    if (status) return status;
    return termole_view_status(termole_cview_restyle(v->child,&style));
}

termole_status TERMOLE_CALL termole_view_scroll(termole_view *v,int32_t lines)
{
    if (!termole_view_hwnd(v)) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    termole_cview *c=v->child;
    sync_document(c);
    int64_t next=lines ? (int64_t)c->scroll_offset+lines : 0;
    c->scroll_offset=next<0 ? 0 : next>c->document.history ? (int)c->document.history : (int)next;
    InvalidateRect(c->window,NULL,FALSE);
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_set_selection(termole_view *v,int32_t r,int32_t x,int32_t end_r,int32_t end_x)
{
    if (!termole_view_hwnd(v)) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    termole_cview *c=v->child;
    sync_document(c);
    int row=(int)c->document.history+c->document.rows-1,col=c->document.columns-1;
    if (row<0 || col<0) return termole_view_status(TERMOLE_STATUS_INVALID_STATE);
    termole_cview_set_selection(c,r<0 ? 0 : r>row ? row : r,x<0 ? 0 : x>col ? col : x,
        end_r<0 ? 0 : end_r>row ? row : end_r,end_x<0 ? 0 : end_x>col ? col : end_x);
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_clear_selection(termole_view *v)
{
    if (!termole_view_hwnd(v)) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    termole_cview_clear_selection(v->child);
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_get_selection_text(termole_view *v,char **out,size_t *size)
{
    if (out) *out=NULL;
    if (size) *size=0;
    if (!v || !out) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    size_t ignored;
    termole_status status=termole_cview_get_selection_text(v->child,out,size ? size : &ignored);
    /* The ABI 3 wrapper returns owned empty text after clear. Internal
       callers still distinguish a missing selection from an empty one. */
    if (status==TERMOLE_STATUS_INVALID_STATE && !v->child->selection_active) {
        *out=calloc(1,1);
        status=*out ? TERMOLE_STATUS_OK : TERMOLE_STATUS_OUT_OF_MEMORY;
    }
    return termole_view_status(status);
}

termole_status TERMOLE_CALL termole_view_get_text(termole_view *v,char **out,size_t *size)
{
    if (!v) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    int offset = termole_cview_scroll_offset(v->child);
    termole_status status = termole_painted_text(v->child->paint_cache,
        v->child->document.output_serial, -1,0,0,0,out,size);
    if (status != TERMOLE_STATUS_EMPTY) return status;
    return termole_session_get_text_at(v->child->session,offset,out,size);
}

termole_status TERMOLE_CALL termole_view_get_cell_metrics(termole_view *v,float *width,float *height)
{
    if (!termole_view_hwnd(v) || !width || !height) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    *width=termole_gdi_cell_width(v->child->renderer);
    *height=termole_gdi_cell_height(v->child->renderer);
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_get_cell_metrics_dip(termole_view *v,float *width,float *height)
{
    if (!termole_view_hwnd(v) || !width || !height) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    /* Use the DPI that produced the current raster, including host-forwarded changes. */
    UINT dpi=v->child->style.cursor_dpi;
    if (!dpi) return termole_view_status(TERMOLE_STATUS_SYSTEM_ERROR);
    *width=96.0f*termole_gdi_cell_width(v->child->renderer)/dpi;
    *height=96.0f*termole_gdi_cell_height(v->child->renderer)/dpi;
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_get_paint_count(termole_view *v,uint64_t *count)
{
    if (!v || !count) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    *count=termole_cview_paint_count(v->child);
    return termole_view_status(TERMOLE_STATUS_OK);
}

termole_status TERMOLE_CALL termole_view_copy_selection(termole_view *v)
{
    if (!termole_view_hwnd(v)) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    char *text=NULL;
    size_t size=0;
    termole_status status=termole_view_status(termole_cview_get_selection_text(v->child,&text,&size));
    if (status) return status;
    bool ok=write_clipboard(v->child,text,size);
    termole_free(text);
    return termole_view_status(ok ? TERMOLE_STATUS_OK : TERMOLE_STATUS_SYSTEM_ERROR);
}

termole_status TERMOLE_CALL termole_view_paste(termole_view *v)
{
    if (!termole_view_hwnd(v)) return termole_view_status(TERMOLE_STATUS_INVALID_ARGUMENT);
    return termole_view_status(paste_clipboard(v->child));
}
