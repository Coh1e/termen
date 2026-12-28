#include <termole/cview.h>
#include <stdio.h>
#include <imm.h>
#include <shellapi.h>
#include <wchar.h>
#include "gui/win_clipboard.h"
#include "gui/cview_layout.h"
#include "legacy_window.h"
#include "launch.h"
#include "windows_input_desktop.h"

static HGLOBAL block;
static HWND delayed_focus, delayed_owner;
static int delayed_mode,rendered;
static int seed_clipboard(const wchar_t *value);
static LRESULT CALLBACK owner_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    if (msg!=WM_RENDERFORMAT || w!=CF_UNICODETEXT) return DefWindowProcW(hwnd,msg,w,l);
    if (delayed_mode==2) {
        SetFocus(NULL);
        SetFocus(delayed_focus);
    }
    if (seed_clipboard(L"延迟🦀")) ++rendered;
    delayed_mode=0;
    return 0;
}
static int opened, reads, writes, denied, invalid;
static BOOL WINAPI clip_open(HWND hwnd)
{
    if (!hwnd || opened) invalid = 1;
    if (denied) return FALSE;
    opened = 1;
    return TRUE;
}
static HANDLE WINAPI clip_get(UINT format)
{
    if (!opened || format != CF_UNICODETEXT) invalid = 1;
    ++reads;
    if (delayed_mode) SendMessageW(delayed_owner,WM_RENDERFORMAT,format,0);
    return block;
}
static BOOL WINAPI clip_empty(void)
{
    if (!opened) invalid = 1;
    if (block) GlobalFree(block);
    block = NULL;
    return TRUE;
}
static HANDLE WINAPI clip_set(UINT format, HANDLE data)
{
    if (!opened || format != CF_UNICODETEXT || block || !data) invalid = 1;
    ++writes;
    return block = data;
}
static BOOL WINAPI clip_close(void)
{
    if (!opened) invalid = 1;
    opened = 0;
    return TRUE;
}

static BOOL WINAPI clip_available(UINT format) { return format==CF_UNICODETEXT && block!=NULL; }
static DWORD WINAPI clip_sequence(void) { return (DWORD)(1+writes); }
const win_clipboard_api win_clipboard = {clip_open,clip_get,clip_empty,clip_set,clip_close,clip_available,clip_sequence};

static int seed_clipboard(const wchar_t *value)
{
    if (block) GlobalFree(block);
    size_t bytes = (wcslen(value) + 1) * sizeof(wchar_t);
    block = GlobalAlloc(GMEM_MOVEABLE,bytes);
    void *p = block ? GlobalLock(block) : NULL;
    if (!p) return 0;
    memcpy(p,value,bytes);
    GlobalUnlock(block);
    return 1;
}

static int test_plugins,menu_count,menu_id;

static BOOL WINAPI track_menu(HMENU menu,UINT flags,int x,int y,int reserved,HWND owner,const RECT *rect)
{
    (void)x; (void)y; (void)reserved; (void)rect;
    wchar_t label[128];
    if (!owner || !(flags&TPM_RETURNCMD) || GetMenuItemCount(menu)!=3 ||
        !GetMenuStringW(menu,1,label,128,MF_BYCOMMAND) || wcscmp(label,L"Copy") ||
        !GetMenuStringW(menu,2,label,128,MF_BYCOMMAND) || wcscmp(label,L"复制为 Markdown 引用") ||
        !GetMenuStringW(menu,3,label,128,MF_BYCOMMAND) || wcscmp(label,L"Reject && preserve"))
        invalid=1;
    ++menu_count;
    return menu_id;
}

static int check_plugins(termole_cview *view,HWND hwnd)
{
    static startup_config config;
    static legacy_profile p;
    if (!load_legacy_profile(L"plugins.toml",NULL,&p,&config) || p.plugins.count!=2 || config.columns!=90) return 0;
    p.plugins.track=track_menu;
    cview_selection_menu(view,plugins_menu,&p.plugins);
    int before=writes;
    menu_id=2;
    SendMessageW(hwnd,WM_RBUTTONDOWN,MK_RBUTTON,0);
    SendMessageW(hwnd,WM_RBUTTONUP,0,0);
    MSG message;
    if (PeekMessageW(&message,hwnd,WM_CONTEXTMENU,WM_CONTEXTMENU,PM_REMOVE)) DispatchMessageW(&message);
    int ok=menu_count==1 && writes==before+1;
    menu_id=3;
    SendMessageW(hwnd,WM_CONTEXTMENU,(WPARAM)hwnd,-1);
    menu_id=0;
    MSG key={hwnd,WM_KEYDOWN,VK_APPS,1};
    if (!termole_cview_filter_key(view,&key)) ok=0;
    key.message=WM_KEYUP;
    termole_cview_filter_key(view,&key);
    if (PeekMessageW(&message,hwnd,WM_CONTEXTMENU,WM_CONTEXTMENU,PM_REMOVE)) DispatchMessageW(&message);
    const wchar_t *value=block ? GlobalLock(block) : NULL;
    if (!value || wcscmp(value,L"> X") || writes!=before+1 || menu_count!=3) ok=0;
    if (value) GlobalUnlock(block);
    menu_id=1;
    SendMessageW(hwnd,WM_CONTEXTMENU,(WPARAM)hwnd,-1);
    value=block ? GlobalLock(block) : NULL;
    if (!value || wcscmp(value,L"X") || writes!=before+2) ok=0;
    if (value) GlobalUnlock(block);
    termole_cview_clear_selection(view);
    SendMessageW(hwnd,WM_CONTEXTMENU,(WPARAM)hwnd,-1);
    if (menu_count!=4) ok=0;
    cview_selection_menu(view,NULL,NULL);
    plugins_close(&p.plugins);
    if (!ok) fprintf(stderr,"plugin selection menu count=%d writes=%d\n",menu_count,writes-before);
    return ok;
}

static void drag_text(HWND hwnd,int x,int y,int w,int from,int to)
{
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x+w*from,y));
    SendMessageW(hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+w*to,y));
}

static int clipboard_probe(termole_cview *view,int w)
{
    HWND hwnd = termole_cview_hwnd(view);
    BYTE original[256], keys[256] = {0};
    if (!GetKeyboardState(original) || !seed_clipboard(L"中文🙂")) return 0;
    int ok = 1;
    LPARAM paste = (LPARAM)(APPCOMMAND_PASTE | FAPPCOMMAND_MOUSE) << 16;
    HWND old = SetFocus(NULL);
    if (SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, paste) || reads) ok = 0;
    SetFocus(hwnd);
    SetKeyboardState(keys);
    int x=MulDiv(7,GetDpiForWindow(hwnd),96)+1;
    int y=MulDiv(5,GetDpiForWindow(hwnd),96)+1;
    drag_text(hwnd,x,y,w,6,12);
    SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(x+w*12,y));
    if (!SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, paste)) ok = 0;
    if (SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, paste | MK_SHIFT)) ok = 0;
    denied = 1;
    SendMessageW(hwnd, WM_CHAR, 0x16, 1);
    denied = 0;
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    MSG v = {hwnd, WM_KEYDOWN, 'V', (MapVirtualKeyW('V', MAPVK_VK_TO_VSC) << 16) | 1};
    if (termole_cview_filter_key(view, &v)) ok = 0;
    else {
        TranslateMessage(&v);
        DispatchMessageW(&v);
        MSG ch;
        while (PeekMessageW(&ch, hwnd, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&ch);
    }
    SendMessageW(hwnd, WM_CHAR, 0x16, (1L << 30) | 1);
    keys[VK_SHIFT] = 0x80;
    for (int i = 0; i < 2; ++i) {
        if (i) keys[VK_CONTROL] = 0;
        SetKeyboardState(keys);
        if (!i) {
            MSG reload={hwnd,WM_KEYDOWN,VK_F5,1};
            if (termole_cview_filter_key(view,&reload)) ok=0;
        }
        MSG key = {hwnd, WM_KEYDOWN, i ? VK_INSERT : 'V', 1};
        if (!termole_cview_filter_key(view, &key)) ok = 0;
        key.lParam |= 1L << 30;
        if (!termole_cview_filter_key(view, &key)) ok = 0;
        key.message = WM_KEYUP;
        if (!termole_cview_filter_key(view, &key)) ok = 0;
    }
    termole_shortcuts shortcuts={0};
    shortcuts.replaced=TERMOLE_SHORTCUT_PASTE;
    shortcuts.assigned[1][VK_INSERT]=TERMOLE_SHORTCUT_PASTE;
    termole_cview_set_shortcuts(view,&shortcuts);
    /* Mirror the historical PostMessage Shift+Insert chord. */
    keys[VK_SHIFT]=0;
    SetKeyboardState(keys);
    SendMessageW(hwnd,WM_KEYDOWN,VK_SHIFT,0);
    MSG insert={hwnd,WM_KEYDOWN,VK_INSERT,1 | (1L<<24)};
    if (!termole_cview_filter_key(view,&insert)) ok=0;
    insert.message=WM_KEYUP;
    if (!termole_cview_filter_key(view,&insert)) ok=0;
    shortcuts.replaced=TERMOLE_SHORTCUT_PRIMARY;
    SendMessageW(hwnd,WM_KEYUP,VK_SHIFT,0);
    keys[VK_SHIFT]=0x80;
    SetKeyboardState(keys);
    shortcuts.assigned[1][VK_INSERT]=0;
    termole_cview_set_shortcuts(view,&shortcuts);
    insert.message=WM_KEYDOWN;
    if (termole_cview_filter_key(view,&insert)) ok=0;
    else DispatchMessageW(&insert);
    shortcuts.replaced=0;
    shortcuts.assigned[0][VK_RETURN]=TERMOLE_SHORTCUT_PASTE;
    shortcuts.assigned[0][TERMOLE_KEYPAD_BASE+VK_RETURN]=TERMOLE_SHORTCUT_PRIMARY;
    shortcuts.assigned[1][VK_OEM_2]=TERMOLE_SHORTCUT_PRIMARY;
    shortcuts.assigned[0][VK_F24]=TERMOLE_SHORTCUT_PRIMARY;
    shortcuts.assigned[0][VK_MEDIA_NEXT_TRACK]=TERMOLE_SHORTCUT_PRIMARY;
    termole_cview_set_shortcuts(view,&shortcuts);
    const UINT bound[]={VK_OEM_2,VK_RETURN,VK_RETURN,VK_F24};
    for (int i=0;i<4;++i) {
        keys[VK_SHIFT]=i==0 ? 0x80 : 0;
        SetKeyboardState(keys);
        MSG key={hwnd,WM_KEYDOWN,bound[i],i==2 ? (1L<<24)|1 : 1};
        if (!termole_cview_filter_key(view,&key)) ok=0;
        key.message=WM_KEYUP;
        if (!termole_cview_filter_key(view,&key)) ok=0;
    }
    if (!SendMessageW(hwnd,WM_APPCOMMAND,(WPARAM)hwnd,(LPARAM)APPCOMMAND_MEDIA_NEXTTRACK<<16)) ok=0;
    shortcuts=(termole_shortcuts){0};
    termole_cview_set_shortcuts(view,&shortcuts);
    SendMessageW(hwnd, WM_MBUTTONDOWN, MK_MBUTTON, 0);
    SendMessageW(hwnd, WM_MBUTTONUP, 0, 0);
    if (reads != 5) fprintf(stderr,"unexpected reads %d\n",reads);
    if (reads != 5 || !seed_clipboard(L"cancel\r\n")) ok = 0;
    SendMessageW(hwnd, WM_CHAR, 0x16, 1);
    if (!termole_cview_paste_pending(view)) ok = 0;
    SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, paste);
    SendMessageW(hwnd, WM_KEYDOWN, VK_ESCAPE, 1);
    if (reads != 6 || termole_cview_paste_pending(view)) ok = 0;
    termole_cview_set_selection(view, 2, 3, 2, 3);
    SendMessageW(hwnd, WM_CHAR, 3, 1);
    const wchar_t *copied = block ? GlobalLock(block) : NULL;
    if (!copied || wcscmp(copied, L"X") || writes != 1) {
        fprintf(stderr, "copy mismatch first=%x\n",copied ? copied[0] : 0);
        ok = 0;
    }
    if (copied) GlobalUnlock(block);
    SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, (LPARAM)APPCOMMAND_COPY << 16);
    keys[VK_SHIFT] = keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    MSG copy = {hwnd, WM_KEYDOWN, 'C', 1};
    if (!termole_cview_filter_key(view, &copy) || writes != 3) ok = 0;
    copy.message = WM_KEYUP;
    if (!termole_cview_filter_key(view, &copy)) ok = 0;
    memset(keys,0,sizeof keys);
    SetKeyboardState(keys);
    if (test_plugins && !check_plugins(view,hwnd)) ok=0;
    for (int target=0;target<=3;++target) for (int reverse=0;reverse<=1;++reverse) {
        termole_cview_set_selection_target(view,TERMOLE_SELECTION_PRIMARY);
        drag_text(hwnd,x,y,w,6,12);
        SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(x+w*12,y));
        if (!seed_clipboard(L"clipboard")) return 0;
        int before=writes;
        termole_cview_set_selection_target(view,(termole_selection_target)target);
        drag_text(hwnd,x,y,w,reverse ? 4 : 0,reverse ? 0 : 4);
        if (GetCapture()!=hwnd || writes!=before) ok=0;
        SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(x+w*(reverse ? 0 : 4),y));
        const wchar_t *after=block ? GlobalLock(block) : NULL;
        if (GetCapture()==hwnd || !after || wcscmp(after,target & TERMOLE_SELECTION_CLIPBOARD ?
            L"hello" : L"clipboard")) ok=0;
        if (after) GlobalUnlock(block);
        termole_cview_clear_selection(view);
        SendMessageW(hwnd,WM_MBUTTONDOWN,MK_MBUTTON,0);
        SendMessageW(hwnd,WM_MBUTTONUP,0,0);
    }
    denied=1;
    drag_text(hwnd,x,y,w,6,12);
    SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(x+w*12,y));
    denied=0;
    SendMessageW(hwnd,WM_MBUTTONDOWN,MK_MBUTTON,0);
    SendMessageW(hwnd,WM_MBUTTONUP,0,0);
    termole_cview_clear_selection(view);
    if (block) GlobalFree(block);
    block = NULL;
    SetKeyboardState(original);
    SetFocus(old);
    if (!ok || invalid || opened)
        fprintf(stderr,"isolated clipboard: reads=%d writes=%d invalid=%d open=%d\n",reads,writes,invalid,opened);
    return ok && !invalid && !opened;
}

static int layout_child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    const char plain[] = "\033[>1u";
    const char kitty[] = "\033[>31u";
    DWORD n;
    if (!SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
        !WriteFile(out, plain, sizeof plain - 1, &n, NULL)) return 2;
    for (const wchar_t *p = L".,"; *p; ++p) {
        wchar_t ch;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return 15;
    }
    if (!WriteFile(out, kitty, sizeof kitty - 1, &n, NULL)) return 16;
    const wchar_t *expected =
        L"\033[97;;97u\033[57409;129;46u\033[57409;129:2;46u\033[57409;129:3u"
        L"\033[1092::97;;1092u\033[57409;129;44u\033[57409;129:2;44u\033[57409;129:3u"
        L"\033[1092:1060:97;2;1060u\033[97;;97u.";
    for (int i = 0; expected[i]; ++i) {
        wchar_t ch;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != expected[i]) return 100 + i;
    }
    return 0;
}

static int wait_kitty_flags(termole_session *s, unsigned flags)
{
    termole_modes modes = {0};
    for (int i = 0; i < 200; ++i) {
        if (termole_session_get_modes(s, &modes) == TERMOLE_STATUS_OK && modes.kitty_flags == flags)
            return 1;
        Sleep(10);
    }
    return 0;
}

static const struct { UINT vk, id; } system_keys[] = {
    {VK_PAUSE,57362}, {VK_SNAPSHOT,57361}, {VK_APPS,57363},
    {VK_VOLUME_MUTE,57440}, {VK_VOLUME_DOWN,57438}, {VK_VOLUME_UP,57439},
    {VK_MEDIA_NEXT_TRACK,57435}, {VK_MEDIA_PREV_TRACK,57436},
    {VK_MEDIA_STOP,57432}, {VK_MEDIA_PLAY_PAUSE,57430}
};

static int system_child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    if (!SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
    const char *modes[] = {"\033[>11u", "\033[<u"};
    for (unsigned stage = 0; stage < 2; ++stage) {
        if (!WriteFile(out, modes[stage], (DWORD)strlen(modes[stage]), &n, NULL)) return 3;
        if (!stage) for (unsigned i = 0; i < ARRAYSIZE(system_keys); ++i) {
            wchar_t expected[64];
            unsigned id = system_keys[i].id;
            swprintf(expected, ARRAYSIZE(expected), L"\033[%u;5u\033[%u;5:2u\033[%u;5:3u", id, id, id);
            for (int j = 0; expected[j]; ++j) {
                wchar_t ch;
                if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != expected[j]) return 30 + i;
            }
        }
        wchar_t end;
        if (!ReadConsoleW(in, &end, 1, &n, NULL) || n != 1 || end != '.') return 4;
    }
    return 0;
}

static int input_child_exit(termole_session *s)
{
    for (int i = 0; i < 200; ++i) {
        int32_t code = -1;
        if (termole_session_get_exit_code(s, &code) == TERMOLE_STATUS_OK) return (int)code;
        Sleep(10);
    }
    return 11;
}

static int system_window(termole_session *s, termole_cview *view)
{
    HWND hwnd = termole_cview_hwnd(view);
    BYTE original[256], state[256] = {0};
    if (!GetKeyboardState(original)) return 5;
    int result = 0;
    for (unsigned stage = 0; stage < 2 && !result; ++stage) {
        state[VK_CONTROL] = stage ? 0 : 0x80;
        if (!wait_kitty_flags(s, stage ? 0 : 11) || !SetKeyboardState(state)) {
            result = 7;
            break;
        }
        for (unsigned i = 0; i < ARRAYSIZE(system_keys); ++i) {
            UINT vk = system_keys[i].vk;
            UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
            MSG key = {hwnd, WM_KEYDOWN, vk, 1 | ((scan & 255) << 16) | (scan > 255 ? 1 << 24 : 0)};
            for (int action = 0; action < 3; ++action) {
                if (action == 1) key.lParam |= 1L << 30;
                if (action == 2) {
                    key.message = WM_KEYUP;
                    key.lParam |= 0x80000000u;
                }
                int handled = termole_cview_filter_key(view, &key);
                if (!!handled != !stage) {
                    fprintf(stderr, "stage=%u vk=%u action=%d handled=%d\n", stage, vk, action, handled);
                    result = 8;
                }
                if (!handled) {
                    TranslateMessage(&key);
                    DispatchMessageW(&key);
                }
            }
        }
        SendMessageW(hwnd, WM_CHAR, '.', 1);
    }
    if (!SetKeyboardState(original)) return 10;
    if (result) return result;
    return input_child_exit(s);
}

static int layout_window(termole_session *s, termole_cview *view)
{
    if (!wait_kitty_flags(s, 1)) return 3;
    BYTE original[256];
    if (!GetKeyboardState(original)) return 4;
    HKL initial = GetKeyboardLayout(0);
    HKL ru = LoadKeyboardLayoutW(L"00000419", 0);
    if (!ru || ru == initial) return 5;
    HWND hwnd = termole_cview_hwnd(view);
    MSG a = {hwnd, WM_KEYDOWN, 'A', 0x001e0001};
    int result = 0;
    /* With disambiguation alone, TranslateMessage owns keypad text. */
    for (int i = 0; i < 2; ++i) {
        BYTE state[256] = {0};
        state[VK_NUMLOCK] = 1;
        MSG decimal = {hwnd, WM_KEYDOWN, VK_DECIMAL, 0x00530001};
        if (!ActivateKeyboardLayout(i ? ru : initial, 0) || !SetKeyboardState(state) ||
            termole_cview_filter_key(view, &decimal) || !TranslateMessage(&decimal)) {
            result = 17;
            break;
        }
        DispatchMessageW(&decimal);
        while (PeekMessageW(&decimal, hwnd, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&decimal);
    }
    if (!result && !wait_kitty_flags(s, 31)) result = 18;
    for (int i = 0; !result && i < 4; ++i) {
        HKL target = i == 1 || i == 2 ? ru : initial;
        BYTE state[256] = {0};
        if (i == 2) state[VK_SHIFT] = 0x80;
        if (!ActivateKeyboardLayout(target, 0) || GetKeyboardLayout(0) != target ||
            !SetKeyboardState(state) || !termole_cview_filter_key(view, &a)) {
            result = 6 + i;
            break;
        }
        if (i < 2) {
            state[VK_NUMLOCK] = 1;
            MSG decimal = {hwnd, WM_KEYDOWN, VK_DECIMAL, 0x00530001};
            if (!SetKeyboardState(state) || !termole_cview_filter_key(view, &decimal)) result = 12;
            decimal.lParam |= 1L << 30;
            if (!termole_cview_filter_key(view, &decimal)) result = 13;
            decimal.message = WM_KEYUP;
            decimal.lParam = (LPARAM)0xc0530001u;
            if (!termole_cview_filter_key(view, &decimal)) result = 14;
            if (result) break;
        }
    }
    if (!ActivateKeyboardLayout(initial, 0)) result = 10;
    if (!SetKeyboardState(original)) return 10;
    if (result) return result;
    SendMessageW(hwnd, WM_CHAR, '.', 1);
    return input_child_exit(s);
}


static int child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (!SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT)) return 2;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD written;
    const char pos[] = "\033[?1h\033[?66h\033[?1035l\033[Hhello primary\033[2;1Hhttps://termole.invalid\033[5;1H\033[38;2;255;0;0m\033]66;w=7;        X\a\033[0m\033[3;4HX\033[?25l";
    if (!SetConsoleMode(out, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
        !WriteFile(out, pos, sizeof pos - 1, &written, NULL)) return 5;
    static const wchar_t expected[] = L"\xd83d\xde0d丈\0a" L"\x12\x01\x05\x08\x09\r"
        L"\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f"
        L"\x10\x11\x12\x13\x14\x15\x17\x18\x19\x1a\0\x1b\x1c\x1d\rxx\xd83d\xde00!"
        L"\033OP\033OQ\033OR\033OS\033[15~\033[17~\033[18~\033[19~\033[20~\033[21~\033[23~\033[24~"
        L"\033[1;2P\033[1;2P\033[1;2Q\033[1;2Q\033[1;2R\033[1;2R\033[1;2S\033[1;2S"
        L"\033[15;2~\033[15;2~\033[17;2~\033[17;2~\033[18;2~\033[18;2~\033[19;2~\033[19;2~"
        L"\033[20;2~\033[20;2~\033[21;2~\033[21;2~\033[23;2~\033[23;2~\033[24;2~\033[24;2~"
        L"\033OH\033OF\033OA\033OA\033[1;5D\033[Z\033x\033Or\033Or\033Ok\033OM\r\033O8o\033O8o.";
    wchar_t units[ARRAYSIZE(expected) - 1];
    for (DWORD i = 0; i < ARRAYSIZE(units);) {
        DWORD n;
        if (!ReadConsoleW(in, units + i, ARRAYSIZE(units) - i, &n, NULL) || !n) return 3;
        i += n;
    }
    for (size_t i = 0; i < ARRAYSIZE(units); ++i)
        if (units[i] != expected[i]) return (int)((i+1)*65536 + units[i]);
    const char protocol[] = "\033[>4;2m";
    if (!WriteFile(out, protocol, sizeof protocol - 1, &written, NULL)) return 6;
    static const wchar_t modified[] = L"\033[27;5;97~\033[27;5;9~!";
    for (size_t i = 0; i < ARRAYSIZE(modified) - 1; ++i) {
        wchar_t ch;
        DWORD n;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != modified[i]) return (int)i + 7;
    }
    const char kitty[] = "\033[>31u";
    if (!WriteFile(out, kitty, sizeof kitty - 1, &written, NULL)) return 40;
    static const wchar_t events[] = L"\033[98;5u\033[98;5:2u\033[98;5:3u\033[98:66;2;66u"
                                    L"\033[57441;2u\033[57441;1:3u\033[13~\033[13;1:3~\033[57402;129;51u\033[57402;129:3u";
    for (size_t i = 0; i < ARRAYSIZE(events) - 1; ++i) {
        wchar_t ch;
        DWORD n;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != events[i]) return (int)i + 41;
    }
    const char reset[] = "\033[<u\033[?1l";
    if (!WriteFile(out, reset, sizeof reset - 1, &written, NULL)) return 200;
    for (const wchar_t *p = L"\033[A\033[27;5;118~"; *p; ++p) {
        wchar_t ch;
        DWORD n;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return 201;
    }
    /* Switch Meta modes in the child so the window must observe PTY output
       before encoding each group of system characters. */
    const char *meta_modes[] = {"\033[>4n\033[?1036l", "\033[?1034l", "\033[?1036h"};
    const wchar_t *meta_text[] = {
        L"\u00e1\u4e2da!", L"a\u4e2d\U0001f642a!", L"\033a\033\u4e2d\033\U0001f642a!"
    };
    for (unsigned i = 0; i < ARRAYSIZE(meta_modes); ++i) {
        if (!WriteFile(out, meta_modes[i], (DWORD)strlen(meta_modes[i]), &written, NULL)) return 240 + i;
        for (const wchar_t *p = meta_text[i]; *p; ++p) {
            wchar_t ch;
            DWORD n;
            if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return 243 + i;
        }
    }
    const char bracket[] = "\033[?1034h\033[?1004h\033[?2004h";
    if (!WriteFile(out, bracket, sizeof bracket - 1, &written, NULL)) return 202;
    for (const wchar_t *p = L"\033[O\033[I"; *p; ++p) {
        wchar_t ch = 0;
        DWORD n;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return 1000 + ch;
    }
    for (int i = 0; i < 14; ++i) {
        if (i==4) {
            for (const wchar_t *p=L"\033[200~中文🙂\033[201~\033[2;2~"
                    L"\033[200~primary\033[201~\033[200~中文🙂\033[201~"
                    L"\033[200~primary\033[201~\033[200~primary\033[201~\033[200~primary\033[201~";*p;++p) {
                wchar_t ch=0;
                DWORD n;
                if (!ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=*p) return 5000+ch;
            }
        }
        const wchar_t *expected_clip = i<3 ? L"\033[200~中文🙂\033[201~" :
            (i==7 || i==8 || i>=11) ? L"\033[200~hello\033[201~" : L"\033[200~primary\033[201~";
        for (const wchar_t *p = expected_clip; *p; ++p) {
            wchar_t ch = 0;
            DWORD n;
            if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return (int)((i * 100 + p - expected_clip + 1) * 65536 + ch);
        }
    }
    for (const wchar_t *p = L"\033[Oq\rq\033\033[200~x\ny[201~\033[201~!"; *p; ++p) {
        wchar_t ch;
        DWORD n;
        if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *p) return 203;
    }
    for (int i = 0; i < 2; ++i) {
        const char *seq = i ? "\033[?1049l" : "\033[?1049hALT";
        if (!WriteFile(out, seq, (DWORD)strlen(seq), &written, NULL)) return 204;
        wchar_t ch;
        DWORD n;
        const wchar_t *expected = i ? L"#" : L"\033[5;2~\033[A\033[A\033[A\033[B\033[B\033[B\033[A\033[B\033[B#";
        for (; *expected; ++expected) {
            if (!ReadConsoleW(in, &ch, 1, &n, NULL) || n != 1 || ch != *expected) return 205 + ch;
        }
    }
    const char tracking[] = "\r\n\033]133;C\aSESSION-OUT\033]133;D;0\a\r\033]133;A\aOVERWRITTEN\033[?1002h\033[?1006h";
    if (!WriteFile(out,tracking,sizeof tracking-1,&written,NULL)) return 210;
    /* The left click restores focus while DEC 1004 is still enabled. */
    const wchar_t *reports = L"\033[I\033[<0;1;1M\033[<32;1;1M\033[<0;1;1m"
        L"\033[<0;1;1M\033[<2;1;1M\033[<32;1;1M\033[<0;1;1m\033[<34;1;1M\033[<2;1;1m"
        L"\033[<0;1;1M\033[<2;1;1M\033[<32;1;1M\033[<2;1;1m\033[<32;1;1M\033[<0;1;1m"
        L"\033[<1;1;1M\033[<128;1;1M\033[<1;1;1m\033[<128;1;1m\033[<64;1;1M#";
    const wchar_t *start_reports=reports;
    for (; *reports; ++reports) {
        wchar_t ch = 0;
        DWORD n;
        if (!ReadConsoleW(in,&ch,1,&n,NULL) || n != 1 || ch != *reports) return 1000*(int)(reports-start_reports)+ch;
    }
    return 0;
}

static const struct { const char *sequence; int disabled; } ime_steps[]={
    {"\033[?737769l",1}, {"\033[!p",0},
    {"\033[?737769s\033[?1034;737769l",1}, {"\033[?737769;1034r",0},
    {"\033[?7377690l\033[?99999999999999999999l\033[?737769:0l",0},
    {"\033[?737769l",1}, {"\033c",0},
    {"https://a.org",0}, {"\033[?737769l",1}, {"\033[?737769h",0}, {"\033c",0}
};

static int ime_child(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    wchar_t key;
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 246;
    for (unsigned i=0;i<ARRAYSIZE(ime_steps);++i) {
        for (const char *p=ime_steps[i].sequence;*p;++p)
            if (!WriteFile(out,p,1,&n,NULL) || n!=1) return 247;
        char title[32];
        int len=snprintf(title,sizeof title,"\033]2;ime-%u\a",i);
        if (!WriteFile(out,title,len,&n,NULL) || n!=(DWORD)len ||
            !ReadConsoleW(in,&key,1,&n,NULL) || n!=1 || key!='0'+i) return 248;
    }
    return child();
}

static int hint_key(termole_cview *view,unsigned key,int shift,int ctrl);

static int ime_context(HWND hwnd,HIMC expected)
{
    HIMC current=ImmGetContext(hwnd);
    if (current) ImmReleaseContext(hwnd,current);
    return current==expected;
}

static int ime_reset(termole_session *session,termole_cview *view)
{
    HWND hwnd=termole_cview_hwnd(view);
    static startup_config cfg;
    BYTE original[256];
    if (!GetKeyboardState(original) || !config_read_text(
        "[key-bindings]\nregex-copy='[domain] F6'\nshow-urls-copy='F8'\n"
        "[search-bindings]\nunicode-input='F7'\n['regex:domain']\nregex='(a[.]org)'",&cfg)) return 0;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    cview_regex_rules(view,&cfg.rules,NULL);
    HIMC owned=ImmCreateContext();
    if (!owned) return 0;
    HIMC previous=ImmAssociateContext(hwnd,owned);
    int ok=1;
    for (unsigned stage=0;stage<ARRAYSIZE(ime_steps) && ok;++stage) {
        termole_modes modes={0};
        char expected[32],ack=(char)('0'+stage);
        snprintf(expected,sizeof expected,"ime-%u",stage);
        int ready=0;
        for (int i=0;i<200;++i) {
            char *title=NULL;
            ready=termole_session_get_title(session,&title,NULL)==TERMOLE_STATUS_OK &&
                  title && !strcmp(title,expected);
            termole_free(title);
            if (ready) break;
            Sleep(10);
        }
        SendMessageW(hwnd,WM_TIMER,1,0);
        ok=ready && termole_session_get_modes(session,&modes)==TERMOLE_STATUS_OK &&
           modes.ime_disabled==ime_steps[stage].disabled &&
           ime_context(hwnd,ime_steps[stage].disabled || stage==9 ? NULL : owned);
        if (ok && stage==0) {
            ok=hint_key(view,'R',1,1) && ime_context(hwnd,owned);
            SendMessageW(hwnd,WM_TIMER,1,0);
            ok=ok && ime_context(hwnd,owned) && hint_key(view,VK_ESCAPE,0,0) && ime_context(hwnd,NULL);
        }
        if (ok && stage==4) SendMessageW(hwnd,WM_IME_STARTCOMPOSITION,0,0);
        if (ok && stage==6) ok=hint_key(view,VK_F8,0,0) && ime_context(hwnd,owned);
        if (ok && stage==7) ok=hint_key(view,VK_F8,0,0) && ime_context(hwnd,NULL);
        if (ok && stage==8) ok=hint_key(view,VK_ESCAPE,0,0) && ime_context(hwnd,NULL) &&
            hint_key(view,VK_F6,0,0) && ime_context(hwnd,NULL);
        if (ok && stage==9) ok=hint_key(view,VK_ESCAPE,0,0) && ime_context(hwnd,owned) &&
            hint_key(view,'R',1,1) && hint_key(view,VK_F7,0,0) && ime_context(hwnd,NULL) &&
            hint_key(view,VK_ESCAPE,0,0) && ime_context(hwnd,owned) &&
            hint_key(view,VK_ESCAPE,0,0) && ime_context(hwnd,owned);
        if (!ok) fprintf(stderr,"IME stage %u ready=%d disabled=%d restored=%d\n",stage,ready,modes.ime_disabled,ime_context(hwnd,owned));
        else ok=termole_session_write(session,&ack,1)==TERMOLE_STATUS_OK;
    }
    SetKeyboardState(original);
    termole_cview_set_shortcuts(view,&(termole_shortcuts){.replaced=ACTION_RELOAD});
    cview_regex_rules(view,NULL,NULL);
    ImmAssociateContext(hwnd,previous);
    ImmDestroyContext(owned);
    return ok;
}

static int osc_child(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
    static const struct { const wchar_t *input; const char *output; } steps[]={
        {L"0","\033]52;pc;?\a\033]52;c;YQ==\a\033]52;pc;?\a"},
        {L"\033]52;c;YQ==\a:","\033]52;cs;Yg==\a\033]52;spc;?\a"},
        {L"\033]52;s;Yg==\a;","\033]52;p;5Lit5paH\a\033]52;c;YQ==\a\033]52;pc;?\033\\"},
        {L"\033]52;p;5Lit5paH\033\\1","\033]52;cp;?\a"},
        {L"\033]52;c;5bu26L+f8J+mgA==\a2","\033]52;c;?\a"},
        {L"3","\033]52;c;?\a"},
        {L"4","\033]52;c;?\a"},
        {L"5","\033]52;cp;Yg==\a\033[9;9H"},
        {L"6","\033]52;s;?\a"},
        {L"\033]52;s;5Lit5paH\a7","\033]52;p;?\a"},
        {L"8","\033[!p\033[7;7H"},
        {L"9",NULL}
    };
    for (size_t i=0;i<ARRAYSIZE(steps);++i) {
        DWORD n;
        for (const wchar_t *p=steps[i].input;*p;++p) {
            wchar_t ch=0;
            if (!ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=*p) return (int)i+10;
        }
        if (steps[i].output && !WriteFile(out,steps[i].output,(DWORD)strlen(steps[i].output),&n,NULL)) return 3;
    }
    return 0;
}

static int osc_limits(HWND hwnd)
{
    static wchar_t sample[65538];
    wmemset(sample,L'a',65532);
    sample[65532]=0xd83e;
    sample[65533]=0xdd80;
    if (!seed_clipboard(sample)) return 0;
    size_t size,n;
    char *text=cview_osc52_read(hwnd,&size);
    if (!text || size!=65536 || text[size] || memcmp(text+65532,"🦀",4)) return 0;
    char *reply=osc52_reply('c',0,text,size,&n);
    if (!reply || n!=9+4*((65536+2)/3) || memcmp(reply+n-10,"8J+mgA==\033\\",10)) return 0;
    free(reply);
    free(text);
    sample[65534]=L'x';
    if (!seed_clipboard(sample) || cview_osc52_read(hwnd,&size)) return 0;
    wmemset(sample,L'x',65537);
    if (!seed_clipboard(sample) || cview_osc52_read(hwnd,&size)) return 0;
    return 1;
}

static bool script_permissions(termole_cview *v,HWND hwnd,HDC mem)
{
    const char text[]="中文 🦀\r\nsecond";
    cview_osc52_policy(v,OSC52_DISABLED);
    if (cview_script_copy(v,text,sizeof text-1)) return false;
    cview_osc52_policy(v,OSC52_COPY);
    if (!cview_script_copy(v,text,sizeof text-1)) return false;
    clipboard_readback request={.state=CLIP_REQUEST};
    cview_script_read(v,&request);
    if (request.state!=CLIP_DONE || request.text || reads) return false;
    cview_osc52_policy(v,OSC52_PASTE);
    if (cview_script_copy(v,"",0)) return false;
    for (int i=0;i<5;i++) {
        request=(clipboard_readback){.state=CLIP_REQUEST};
        int before=reads;
        cview_script_read(v,&request);
        cview_osc52_pump(v);
        SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)mem,PRF_CLIENT);
        if (request.state!=CLIP_CONFIRM || !termole_cview_paste_pending(v) || reads!=before) return false;
        if (i==1) { SetFocus(NULL); SetFocus(hwnd); }
        else if (i==2) cview_osc52_policy(v,OSC52_PASTE);
        else {
            if (i==3) ++writes; /* clipboard owner changed during confirmation */
            if (i) SendMessageW(hwnd,WM_KEYDOWN,VK_TAB,1);
            SendMessageW(hwnd,WM_KEYDOWN,VK_RETURN,1);
        }
        cview_script_read(v,&request);
        if (request.state!=CLIP_DONE || termole_cview_paste_pending(v)) return false;
        if (i==4) {
            if (!request.text || strcmp(request.text,text)) return false;
            free(request.text);
        } else if (request.text || reads!=before) return false;
    }
    if (invalid || opened || reads!=1 || writes!=2) return false;
    // Restore the empty provider expected by the first OSC 52 fallback case.
    GlobalFree(block);
    block=NULL;
    reads=writes=0;
    return true;
}

static int scripted_osc;
static int osc_window(termole_session *s,termole_cview *v,HWND hwnd)
{
    WNDCLASSW wc={.lpfnWndProc=owner_proc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"TermoleDelayedOwner"};
    if (!RegisterClassW(&wc)) return 1;
    delayed_owner=CreateWindowW(wc.lpszClassName,L"",WS_POPUP,0,0,1,1,NULL,NULL,wc.hInstance,NULL);
    if (!delayed_owner) return 1;
    delayed_focus=hwnd;
    SetFocus(hwnd);
    if (GetFocus()!=hwnd) { fprintf(stderr,"OSC52 probe did not acquire focus\n"); return 1; }
    HDC dc=GetDC(hwnd),mem=CreateCompatibleDC(dc);
    RECT area;
    if (!GetClientRect(hwnd,&area)) return 1;
    int px=MulDiv(7,GetDpiForWindow(hwnd),96);
    int py=MulDiv(5,GetDpiForWindow(hwnd),96);
    int cw=(area.right-2*px)/80,ch=(area.bottom-2*py)/24;
    HBITMAP bmp=CreateCompatibleBitmap(dc,area.right,area.bottom);
    HGDIOBJ old=SelectObject(mem,bmp);
    int ok=1;
    if (!scripted_osc && !script_permissions(v,hwnd,mem)) {
        fprintf(stderr,"script clipboard permission failure reads=%d writes=%d\n",reads,writes);
        return 1;
    }
    cview_osc52_policy(v,OSC52_ENABLED);
    for (int i=-2;i<=9 && ok;++i) {
        char key=i==-2 ? '0' : i==-1 ? ':' : i==0 ? ';' : (char)('0'+i);
        int before=reads;
        denied=i==5;
        if (termole_session_write(s,&key,1)!=TERMOLE_STATUS_OK) return 1;
        if (i==9) break;
        bool marker=i==5 || i==8;
        bool ready=false;
        for (int j=0;j<150 && !ready;++j) {
            Sleep(10);
            if (scripted_osc) SendMessageW(hwnd,WM_TIMER,1,0);
            cview_osc52_pump(v);
            uint16_t x=0,y=0;
            int visible;
            termole_session_get_cursor(s,&x,&y,&visible);
            ready=marker ? x==y && x==(i==5 ? 8 : 6) : termole_cview_paste_pending(v);
        }
        if (!ready) { fprintf(stderr,"OSC52 timeout step %d reads=%d writes=%d\n",i,reads,writes); return 1; }
        if (marker) { ok=!termole_cview_paste_pending(v); continue; }
        SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)mem,PRF_CLIENT);
        if (reads!=before) {
            fprintf(stderr,"OSC52 read before approval at %d\n",i);
            return 1;
        }
        HWND input=scripted_osc ? GetFocus() : hwnd;
        if (scripted_osc && (!input || GetWindow(input,GW_OWNER)!=GetAncestor(hwnd,GA_ROOT))) {
            fprintf(stderr,"Missing OSC dialog at %d\n",i);
            return 1;
        }
        if (i==-2 && !scripted_osc) {
            int bottom=py+24*ch-1;
            if (GetPixel(mem,px+50*cw,bottom)!=RGB(10,130,30) ||
                GetPixel(mem,px+64*cw,bottom)!=RGB(64,80,96)) {
                fprintf(stderr,"OSC52 authorization colors or position differ\n");
                return 1;
            }
        }
        if (i==7) continue;
        if (i==2) {
            SetFocus(NULL);
            if (scripted_osc) SendMessageW(hwnd,WM_TIMER,1,0);
            SetFocus(hwnd);
        }
        else {
            if (i==1 || i==4) {
                if (block) GlobalFree(block);
                block=NULL;
                delayed_mode=i==1 ? 1 : 2;
            }
            if (i!=3) SendMessageW(input,WM_KEYDOWN,VK_TAB,1);
            SendMessageW(input,WM_KEYDOWN,VK_RETURN,1);
            if (scripted_osc) SendMessageW(hwnd,WM_TIMER,1,0);
        }
        ok=!termole_cview_paste_pending(v);
    }
    int running=1;
    for (int i=0;i<100 && running;++i) {
        Sleep(10);
        termole_session_is_running(s,&running);
    }
    int32_t code=-1;
    termole_session_get_exit_code(s,&code);
    if (!ok || code || running || invalid || opened || reads!=3 || writes!=3 || delayed_mode || rendered!=2) {
        fprintf(stderr,"OSC52 ok=%d code=%d reads=%d writes=%d\n",ok,(int)code,reads,writes);
        ok=0;
    }
    DestroyWindow(delayed_owner);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    if (!osc_limits(hwnd)) { fprintf(stderr,"OSC52 size limits failed\n"); ok=0; }
    SelectObject(mem,old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd,dc);
    if (block) GlobalFree(block);
    return !ok;
}

static bool open_test_url(void *context,const launch_command *cmd)
{
    (void)context;
    return launch_prepared(NULL,cmd);
}

static int touch_window(termole_session *s,termole_cview *v)
{
    HWND w=termole_cview_hwnd(v);
    termole_cview_set_selection_target(v,TERMOLE_SELECTION_NONE);
    int visible=1;
    uint16_t x,y;
    for (int i=0;i<150 && visible;i++) {
        Sleep(10);
        termole_session_get_cursor(s,&x,&y,&visible);
    }
    if (visible) return 2;
    RECT r;
    GetClientRect(w,&r);
    int px=MulDiv(7,GetDpiForWindow(w),96),py=MulDiv(5,GetDpiForWindow(w),96);
    int cw=(r.right-2*px)/80;
    for (UINT id=1;id<=2;id++) {
        POINTER_INFO p={0};
        p.pointerType=PT_TOUCH;
        p.pointerFlags=POINTER_FLAG_PRIMARY;
        p.pointerId=id;
        p.dwTime=10;
        p.ptPixelLocation=(POINT){px+1,py+1};
        ClientToScreen(w,&p.ptPixelLocation);
        cview_touch_contact(v,WM_POINTERDOWN,&p);
        if (id==2) {
            POINTER_INFO stale=p;
            stale.pointerId=1;
            cview_touch_contact(v,WM_POINTERUP,&stale);
            SendMessageW(w,WM_POINTERCAPTURECHANGED,1,0);
        }
        p.dwTime+=400;
        cview_touch_contact(v,WM_POINTERUPDATE,&p);
        if (GetCapture()==w) return 3;
        ++p.dwTime;
        p.ptPixelLocation.x+=4*cw;
        cview_touch_contact(v,WM_POINTERUPDATE,&p);
        if (GetCapture()!=w) return 4;
        if (id==1) {
            char *selected=NULL;
            size_t n=0;
            if (termole_cview_get_selection_text(v,&selected,&n)!=TERMOLE_STATUS_OK ||
                n!=5 || memcmp(selected,"touch",5)) return 5;
            termole_free(selected);
            ReleaseCapture();
        } else {
            SendMessageW(w,WM_POINTERCAPTURECHANGED,2,0);
            if (GetCapture()==w) return 6;
        }
    }
    return termole_session_write(s,".",1)!=TERMOLE_STATUS_OK;
}

static int regex_child(int touch)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    const char *text=touch ? "touch\033[?25l" : "id:AB-42 rev:dead\r\nid:XY-7 rev:cafe\r\n\033]8;;https://a.org\aalias\033]8;;\a\033[?25l";
    char stop;
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
        !WriteFile(out,text,(DWORD)strlen(text),&n,NULL)) return 1;
    return !ReadFile(in,&stop,1,&n,NULL) || n!=1 || stop!='.';
}

static int regex_key(termole_cview *v,unsigned key)
{
    MSG m={termole_cview_hwnd(v),WM_KEYDOWN,key,1};
    if (!termole_cview_filter_key(v,&m)) return 0;
    m.message=WM_KEYUP;
    return termole_cview_filter_key(v,&m);
}

static int hint_child(void)
{
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE),output=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    const wchar_t text[]=L"https://a.org\r\nhttps://b.org\r\nhttps://c.org\r\nprimary\r\n"
                         L"选区\r\n选区🦀clip board\r\none\r\ntwo\r\nend\r\nOne ab:mid:cd end\033[?25l\033[?2004h";
    if (!SetConsoleMode(input,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(output,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
        !WriteConsoleW(output,text,ARRAYSIZE(text)-1,&n,NULL) || n!=ARRAYSIZE(text)-1) return 90;
    const char *parts[]={"\033[200~https://a.org\033[201~!!!!!","\033[200~https://a.org\033[201~!!!!!",
                         "\033[200~a.org\033[201~\033[200~primary\033[201~","a.orgprimary"};
    for (int i=0;i<4;i++) {
        for (const char *p=parts[i];*p;p++) {
            char ch;
            if (!ReadFile(input,&ch,1,&n,NULL) || n!=1 || ch!=*p) return 95+i;
        }
        if (i==1) {
            const char *updates[]={"\033[12;1HFoo\033]2;live-1\a"," Foo!\033]2;live-2\a",
                                   "\rbar bar\033]2;live-3\a","\rBAR BAR\033]2;live-4\a"};
            for (unsigned j=0;j<ARRAYSIZE(updates);++j) {
                char ch;
                DWORD size=(DWORD)strlen(updates[j]);
                if (!ReadFile(input,&ch,1,&n,NULL) || n!=1 || ch!='1'+(int)j ||
                    !WriteFile(output,updates[j],size,&n,NULL) || n!=size) return 100+j;
            }
        }
        if (i==2 && !WriteFile(output,"\033[?2004l",8,&n,NULL)) return 99;
    }
    return 42;
}

static int hint_key(termole_cview *view,unsigned key,int shift,int ctrl)
{
    BYTE state[256]={0};
    if (shift) state[VK_SHIFT]=0x80;
    if (ctrl) state[VK_CONTROL]=0x80;
    return SetKeyboardState(state) && regex_key(view,key);
}

static int clip_equals(const wchar_t *expected)
{
    const wchar_t *value=block?GlobalLock(block):NULL;
    int equal=value && !wcscmp(value,expected);
    if (value) GlobalUnlock(block);
    return equal;
}

static int search_selection(termole_cview *view,const char *expected)
{
    char *text=NULL;
    size_t length=0;
    int ok=termole_cview_get_selection_text(view,&text,&length)==TERMOLE_STATUS_OK &&
           length==strlen(expected) && text && !memcmp(text,expected,length);
    if (!ok) fprintf(stderr,"search expected '%s', got '%.*s'\n",expected,(int)length,text ? text : "");
    termole_free(text);
    return ok;
}

static int live_update(termole_session *session,char step)
{
    char expected[]="live-0";
    expected[5]=step;
    if (termole_session_write(session,&step,1)!=TERMOLE_STATUS_OK) return 0;
    /* Acknowledge the output without pumping WM_PAINT before commit. */
    for (int i=0;i<200;++i) {
        char *title=NULL;
        int ready=termole_session_get_title(session,&title,NULL)==TERMOLE_STATUS_OK &&
                  title && !strcmp(title,expected);
        termole_free(title);
        if (ready) return 1;
        Sleep(10);
    }
    return 0;
}

static int hint_window(termole_session *session,termole_cview *view,termole_cview_options options)
{
    static startup_config cfg;
    if (!config_read_text("[key-bindings]\nregex-copy='[link] F6'\nshow-urls-copy='F8'\n"
                          "[search-bindings]\nunicode-input='F8'\nextend-backward-to-next-whitespace='F7'\n"
                          "['regex:link']\nregex='(https://[abc][.]org)'",&cfg)) return 1;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    cview_regex_rules(view,&cfg.rules,NULL);
    HWND hwnd=termole_cview_hwnd(view);
    SetFocus(hwnd);
    termole_modes modes={0};
    for (int i=0;i<150 && !modes.bracketed_paste;i++) {
        Sleep(10);
        termole_session_get_modes(session,&modes);
    }
    if (!modes.bracketed_paste) return 2;
    const struct { const char *letters; int shift,enabled; } cases[]={
        {"AB",1,1},{"AB",1,0},{"AB",0,1},{"09",0,1},{"A;",0,1}
    };
    for (int named=0;named<2;named++) for (unsigned i=0;i<ARRAYSIZE(cases);i++) {
        const char *letters=cases[i].letters;
        options.style.insert_uppercase=cases[i].enabled;
        options.style.url_letters=(termole_alphabet){{letters[0],letters[1]},2};
        if (!seed_clipboard(L"old") || termole_cview_restyle(view,&options)!=TERMOLE_STATUS_OK) return 3;
        if (!hint_key(view,named?VK_F6:VK_F8,0,0) ||
            !hint_key(view,letters[0],!cases[i].shift,0) ||
            !hint_key(view,letters[1]==';'?VK_OEM_1:letters[1],cases[i].shift,0) ||
            !clip_equals(L"https://a.org")) return 10+named*5+i;
        if (termole_session_write(session,"!",1)!=TERMOLE_STATUS_OK) return 4;
    }
    BYTE state[256]={0};
    SetKeyboardState(state);
    RECT area;
    GetClientRect(hwnd,&area);
    int px=MulDiv(7,GetDpiForWindow(hwnd),96),py=MulDiv(5,GetDpiForWindow(hwnd),96);
    int w=(area.right-2*px)/80,h=(area.bottom-2*py)/24;
    termole_cview_set_selection_target(view,TERMOLE_SELECTION_PRIMARY);
    drag_text(hwnd,px+1,py+4*h+1,w,0,3);
    SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(px+1+w*3,py+4*h+1));
    if (!search_selection(view,"选区")) return 40;
    termole_cview_clear_selection(view);
    if (!hint_key(view,'R',1,1) || !seed_clipboard(L"mid") || !hint_key(view,'V',0,1)) return 47;
    const struct { unsigned key; int shift,ctrl; const char *text; } extensions[]={
        {VK_LEFT,1,0,":mid"},{VK_RIGHT,1,0,":mid:"},
        {VK_LEFT,1,1,"ab:mid:"},{VK_RIGHT,1,1,"ab:mid:cd"}
    };
    for (unsigned i=0;i<ARRAYSIZE(extensions);++i)
        if (!hint_key(view,extensions[i].key,extensions[i].shift,extensions[i].ctrl) ||
            !search_selection(view,extensions[i].text)) return 48+i;
    if (!hint_key(view,'U',0,1) || !hint_key(view,'V',0,1) || !hint_key(view,VK_F7,0,0) ||
        !hint_key(view,'W',1,1) || !search_selection(view,"ab:mid:cd")) return 52;
    if (!hint_key(view,'U',0,1) || !seed_clipboard(L"two") || !hint_key(view,'V',0,1) ||
        !hint_key(view,VK_DOWN,1,0) || !hint_key(view,VK_UP,1,0) ||
        !search_selection(view,"one\ntwo\nend")) return 53;
    if (!hint_key(view,'U',0,1) || !seed_clipboard(L"clip\nboard") ||
        !hint_key(view,'V',0,1) || !search_selection(view,"clip board")) return 41;
    if (!hint_key(view,VK_HOME,0,0) || !hint_key(view,VK_INSERT,1,0) ||
        !hint_key(view,VK_F8,0,0)) return 42;
    for (const char *p="1F980";*p;++p)
        if (!hint_key(view,*p,0,0)) return 43;
    if (!hint_key(view,VK_RETURN,0,0) || !search_selection(view,"选区🦀clip board")) return 44;
    if (!hint_key(view,VK_ESCAPE,0,0) || !hint_key(view,'R',1,1) ||
        !hint_key(view,'R',0,1) || !search_selection(view,"选区🦀clip board")) return 45;
    if (!hint_key(view,'U',0,1) || !hint_key(view,VK_INSERT,1,0) ||
        !search_selection(view,"选区") || !hint_key(view,VK_ESCAPE,0,0) ||
        !clip_equals(L"clip\nboard")) return 46;
    if (!hint_key(view,'R',1,1) || !seed_clipboard(L"One") || !hint_key(view,'V',0,1) ||
        !hint_key(view,'R',0,1) || !search_selection(view,"One")) return 54;
    if (!hint_key(view,'U',0,1) || !seed_clipboard(L"one") || !hint_key(view,'V',0,1) ||
        !search_selection(view,"One")) return 55;
    for (const char *p="RS";*p;++p) {
        if (!hint_key(view,*p,0,1) || !search_selection(view,"one") ||
            !hint_key(view,*p,0,1) || !search_selection(view,"One")) return 56;
    }
    if (!hint_key(view,VK_RETURN,0,0) || !hint_key(view,'R',1,1) ||
        !hint_key(view,'R',0,1) || !hint_key(view,'R',0,1) || !search_selection(view,"one") ||
        !hint_key(view,'G',0,1)) return 57;
    if (!hint_key(view,'R',1,1) || !hint_key(view,VK_INSERT,1,0) ||
        !hint_key(view,'R',0,1) || !search_selection(view,"One") ||
        !hint_key(view,VK_ESCAPE,0,0) || !clip_equals(L"one")) return 58;
    if (!hint_key(view,'R',1,1) || !seed_clipboard(L"Foo") || !hint_key(view,'V',0,1) ||
        !live_update(session,'1') || !hint_key(view,VK_RIGHT,1,0) ||
        !search_selection(view,"Foo")) return 59;
    if (!live_update(session,'2') || !hint_key(view,'R',0,1) ||
        !search_selection(view,"Foo") || !live_update(session,'3') ||
        !hint_key(view,VK_RETURN,0,0)) return 60;
    if (!hint_key(view,'R',1,1) || !hint_key(view,VK_INSERT,1,0) ||
        !search_selection(view,"One")) return 61;
    if (!hint_key(view,'U',0,1) || !seed_clipboard(L"bar") || !hint_key(view,'V',0,1) ||
        !search_selection(view,"bar") || !live_update(session,'4') ||
        !hint_key(view,VK_RETURN,0,0) || !search_selection(view,"BAR")) return 62;
    if (!hint_key(view,'R',1,1) || !hint_key(view,VK_INSERT,1,0) ||
        !search_selection(view,"BAR") || !hint_key(view,VK_ESCAPE,0,0) ||
        !clip_equals(L"bar")) return 63;
    SetKeyboardState(state);
    drag_text(hwnd,px+1,py+3*h+1,w,0,6);
    SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(px+1+w*6,py+3*h+1));
    termole_cview_clear_selection(view);
    if (!seed_clipboard(L"original") || !hint_key(view,'C',1,1) || !clip_equals(L"original")) return 20;
    termole_cview_set_selection(view,0,8,0,12);
    if (!hint_key(view,'C',1,1) || !clip_equals(L"a.org") ||
        !hint_key(view,'V',1,1) || !hint_key(view,VK_INSERT,1,0)) return 21;
    for (int i=0;i<150 && modes.bracketed_paste;i++) {
        Sleep(10);
        termole_session_get_modes(session,&modes);
    }
    if (modes.bracketed_paste) return 22;
    if (!config_assign(&cfg,"key-bindings","primary-paste","F9") ||
        !config_assign(&cfg,"key-bindings","clipboard-paste","Shift+Insert") ||
        !config_valid_settings(&cfg)) return 23;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    if (!hint_key(view,VK_INSERT,1,0) || !hint_key(view,VK_F9,0,0)) return 24;
    int running=1;
    for (int i=0;i<150 && running;i++) {
        Sleep(10);
        termole_session_is_running(session,&running);
    }
    int32_t code=-1;
    termole_session_get_exit_code(session,&code);
    if (block) GlobalFree(block);
    return code==42 ? 0 : (int)code+100;
}

static int url_keys(termole_cview *view,termole_cview_options options)
{
    static startup_config cfg;
    options.style.url_letters=(termole_alphabet){{'T','1'},2};
    if (termole_cview_restyle(view,&options)!=TERMOLE_STATUS_OK ||
        !config_read_text("[key-bindings]\nshow-urls-copy='F8'",&cfg) ||
        !seed_clipboard(L"unchanged")) return 30;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    const unsigned cancel[]={VK_ESCAPE,'C','G','D'};
    for (unsigned i=0;i<ARRAYSIZE(cancel);i++) {
        if (!hint_key(view,VK_F8,0,0) || !hint_key(view,'T',0,0) || !hint_key(view,'T',0,0) ||
            !hint_key(view,cancel[i],0,cancel[i]!=VK_ESCAPE) || !clip_equals(L"unchanged")) return 31+i;
    }
    if (!config_assign(&cfg,"url-bindings","toggle-url-visible","F9") ||
        !config_assign(&cfg,"url-bindings","cancel","t") || !config_valid_settings(&cfg)) return 35;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    if (!hint_key(view,VK_F8,0,0) || !hint_key(view,VK_ESCAPE,0,0) || !hint_key(view,VK_F9,0,0) ||
        !hint_key(view,'T',0,0) || !clip_equals(L"unchanged")) return 36;
    if (!config_assign(&cfg,"url-bindings","cancel","Escape") || !config_valid_settings(&cfg)) return 37;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    if (!hint_key(view,VK_F8,0,0) || !hint_key(view,'T',0,0) || !clip_equals(L"https://a.org")) return 38;
    return 0;
}

static int regex_window(termole_session *session,termole_cview *view,const wchar_t *path,termole_cview_options options)
{
    static startup_config cfg;
    char toml[4096],exe[2048],name[96];
    if (!WideCharToMultiByte(CP_UTF8,0,path,-1,exe,sizeof exe,NULL,NULL)) return 1;
    snprintf(name,sizeof name,"Local\\Termole-Match-%lu",GetCurrentProcessId());
    HANDLE event=CreateEventA(NULL,TRUE,FALSE,name);
    if (!event) return 1;
    snprintf(toml,sizeof toml,"[key-bindings]\nregex-copy=['[issue] F6 F7','[hash] F8']\n"
        "regex-launch='[issue] F9'\n['regex:issue']\nregex='id:([A-Z]+-[0-9]+)'\n"
        "launch='\"%s\" --match-probe %s ${match}'\n['regex:hash']\nregex='rev:([0-9a-f]+)'",exe,name);
    if (!config_read_text(toml,&cfg)) return 2;
    termole_cview_set_shortcuts(view,&cfg.shortcuts);
    cview_regex_rules(view,&cfg.rules,L"regex-command.js");
    cview_url_handler(view,open_test_url,NULL,NULL);
    HWND hwnd=termole_cview_hwnd(view);
    SetFocus(hwnd);
    int visible=1;
    uint16_t x,y;
    for (int i=0;i<150 && visible;i++) {
        Sleep(10);
        termole_session_get_cursor(session,&x,&y,&visible);
    }
    if (visible) return 3;
    BYTE keys[256]={0};
    if (!SetKeyboardState(keys)) return 4;
    const struct { unsigned key,label; const wchar_t *expected; } cases[]={
        {VK_F6,'1',L"XY-7"},{VK_F8,'2',L"dead"},{VK_F7,'2',L"AB-42"},{VK_F8,'1',L"cafe"}
    };
    for (unsigned i=0;i<ARRAYSIZE(cases);i++) {
        if (!regex_key(view,cases[i].key) || !regex_key(view,cases[i].label)) return 5;
        const wchar_t *value=block?GlobalLock(block):NULL;
        if (!value || wcscmp(value,cases[i].expected)) return 6;
        GlobalUnlock(block);
    }
    for (int accept=0;accept<=1;accept++) {
        if (!regex_key(view,VK_F9)) return 7;
        if (accept && !config_assign(&cfg,"regex:issue","launch","unused.exe ${match}")) return 8;
        if (!regex_key(view,'1')) return 9;
        HWND popup=GetFocus();
        if (!popup || GetWindow(popup,GW_OWNER)!=GetAncestor(hwnd,GA_ROOT) ||
            WaitForSingleObject(event,0)!=WAIT_TIMEOUT) return 10;
        SendMessageW(popup,WM_KEYDOWN,accept?VK_RETURN:VK_ESCAPE,1);
        SendMessageW(hwnd,WM_TIMER,1,0);
        if (IsWindow(popup)) return 11;
    }
    int ok=WaitForSingleObject(event,3000)==WAIT_OBJECT_0 && writes==4 && !reads && !invalid;
    CloseHandle(event);
    int url_rc=url_keys(view,options);
    if (block) GlobalFree(block);
    if (url_rc) return url_rc;
    if (termole_session_write(session,".",1)!=TERMOLE_STATUS_OK) return 12;
    return ok?0:13;
}

static int wheel_child(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 1;
    for (int i=0;i<48;i++) if (!WriteFile(out,"row\r\n",5,&n,NULL)) return 2;
    if (!WriteFile(out,"\033[?2004h",8,&n,NULL)) return 3;
    char key;
    return ReadFile(in,&key,1,&n,NULL) && n==1 && key=='q' ? 0 : 4;
}

static int wheel_window(termole_session *s,termole_cview *view)
{
    static startup_config cfg;
    if (!config_read_text("[mouse-bindings]\nscrollback-up-mouse='BTN_WHEEL_BACK BTN_WHEEL_LEFT'\n"
                          "scrollback-down-mouse='BTN_WHEEL_FORWARD BTN_WHEEL_RIGHT'",&cfg)) return 1;
    cview_mouse_bindings(view,&cfg.mouse);
    termole_cview_set_scroll_multiplier(view,1);
    termole_modes modes={0};
    for (int i=0;i<200 && !modes.bracketed_paste;i++) {
        Sleep(10);
        termole_session_get_modes(s,&modes);
    }
    if (!modes.bracketed_paste) return 2;
    const struct {UINT message; int delta,offset;} steps[]={
        {WM_MOUSEHWHEEL,-60,0},{WM_MOUSEWHEEL,60,0},
        {WM_MOUSEHWHEEL,-60,1},{WM_MOUSEWHEEL,60,2},
        {WM_MOUSEHWHEEL,120,1},{WM_MOUSEWHEEL,-120,0}
    };
    HWND hwnd=termole_cview_hwnd(view);
    BYTE neutral[256]={0};
    if (!SetKeyboardState(neutral)) return 3;
    int result=0;
    for (unsigned i=0;i<ARRAYSIZE(steps);i++) {
        SendMessageW(hwnd,steps[i].message,MAKEWPARAM(0,steps[i].delta),0);
        int offset=termole_cview_scroll_offset(view);
        if (offset!=steps[i].offset) {
            fprintf(stderr,"wheel step %u offset=%d expected=%d\n",i,offset,steps[i].offset);
            result=4;
        }
    }
    if (termole_session_write(s,"q",1)!=TERMOLE_STATUS_OK) return 5;
    int32_t code=-1;
    for (int i=0;i<200;i++) {
        if (termole_session_get_exit_code(s,&code)==TERMOLE_STATUS_OK) break;
        Sleep(10);
    }
    return code ? 6 : result;
}

int main(int argc, char **argv)
{
    if (argc>1 && !strcmp(argv[1],"regex-child")) return regex_child(0);
    if (argc>1 && !strcmp(argv[1],"touch-child")) return regex_child(1);
    if (argc>1 && !strcmp(argv[1],"wheel-child")) return wheel_child();
    int test_wheel=argc>1 && !strcmp(argv[1],"--wheel");
    int test_touch=argc>1 && !strcmp(argv[1],"--touch");
    if (argc>1 && !strcmp(argv[1],"hint-child")) return hint_child();
    int test_hint=argc>1 && !strcmp(argv[1],"--hint");
    int test_regex=argc>1 && !strcmp(argv[1],"--regex");
    if ((test_wheel || test_touch || test_hint || test_regex) && !isolate_test_desktop()) return 1;
    if (argc>1 && (!strcmp(argv[1],"--match-probe") || !strcmp(argv[1],"--url-probe") || !strcmp(argv[1],"--literal-probe"))) {
        int count=0;
        wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
        int ok=args && count==4 && !wcscmp(args[3],!strcmp(argv[1],"--match-probe") ? L"XY-7" : !strcmp(argv[1],"--url-probe") ?
            L"https://termole.invalid" : L"中文 \" --extra \\");
        if (args) LocalFree(args);
        if (argc!=4 || !ok) return 1;
        HANDLE event=OpenEventA(EVENT_MODIFY_STATE,FALSE,argv[2]);
        if (!event) return 1;
        SetEvent(event);
        CloseHandle(event);
        return 0;
    }
    if (argc>1 && !strcmp(argv[1],"ime-child")) return ime_child();
    if (argc>1 && !strcmp(argv[1],"osc-child")) return osc_child();
    scripted_osc=argc>1 && !strcmp(argv[1],"--osc52-dialog");
    int test_osc=scripted_osc || (argc>1 && !strcmp(argv[1],"--osc52"));
    if (argc > 1 && !strcmp(argv[1], "layout-child")) return layout_child();
    int test_layout = argc > 1 && !strcmp(argv[1], "--layout");
    if (argc > 1 && !strcmp(argv[1], "system-child")) return system_child();
    int test_system = argc > 1 && !strcmp(argv[1], "--system-keys");
    if (argc > 1 && !strcmp(argv[1], "child")) return child();
    test_plugins=argc>1 && !strcmp(argv[1],"--plugins");
    int test_ime = argc > 1 && !strcmp(argv[1], "--ime");
    /* Physical modifiers must not alter the synthetic keyboard state. */
    if ((argc == 1 || test_system || test_layout || test_ime || test_osc) && !isolate_test_desktop()) return 1;
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) return 1;
    const wchar_t *args[] = {test_wheel ? L"wheel-child" : test_touch ? L"touch-child" : test_hint ? L"hint-child" : test_regex ? L"regex-child" : test_osc ? L"osc-child" : test_ime ? L"ime-child" : L"child"};
    termole_session_options o = TERMOLE_SESSION_OPTIONS_INIT;
    o.program = path;
    if (test_layout) args[0] = L"layout-child";
    if (test_system) args[0] = L"system-child";
    o.arguments = args;
    o.argument_count = 1;
    o.columns = 80;
    o.rows = 24;
    termole_session *s = NULL;
    if (termole_session_create(&o, &s) != TERMOLE_STATUS_OK) return 1;
    HWND parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 600, 400, NULL, NULL, NULL, NULL);
    termole_cview *view = NULL;
    termole_cview_options options = TERMOLE_CVIEW_OPTIONS_INIT;
    options.columns = 80;
    options.rows = 24;
    options.background = 0x282c34;
    options.style.has_search_colors[0]=options.style.has_search_colors[1]=1;
    if (test_osc) {
        options.style.has_indicator_colors=1;
        options.style.indicator_fg=0xffffff;
        options.style.indicator_bg=0x0a821e;
    }
    options.style.search_bg[0]=0x405060;
    options.style.search_bg[1]=0xab2345;
    options.style.url_letters=(termole_alphabet){{'S','A'},2};
    if (test_regex) options.style.url_letters=(termole_alphabet){{'1','2'},2};
    options.style.has_jump_colors=1;
    options.style.jump_bg=0xf6c982;
    options.style.pad_x = 7;
    options.style.pad_y = 5;
    if (termole_cview_create(parent, s, &options, &view) != TERMOLE_STATUS_OK) return 1;
    HWND hwnd = termole_cview_hwnd(view);
    if (test_ime && !ime_reset(s,view)) return 1;
    if (test_system || test_layout || test_wheel || test_touch || test_regex || test_hint) {
        int rc = test_system ? system_window(s, view) :
                 test_layout ? layout_window(s, view) :
                 test_wheel ? wheel_window(s, view) :
                 test_touch ? touch_window(s, view) :
                 test_hint ? hint_window(s, view, options) : regex_window(s, view, path, options);
        if (rc) fprintf(stderr,"Window step %d failed\n",rc);
        termole_cview_destroy(view);
        DestroyWindow(parent);
        termole_session_destroy(s);
        return rc;
    }
    if (test_osc) {
        if (scripted_osc) cview_osc52_programs(view,L"osc-decision.js",L"osc-decision.js");
        int rc=osc_window(s,view,hwnd);
        termole_cview_destroy(view);
        DestroyWindow(parent);
        termole_session_destroy(s);
        return rc;
    }
    uint16_t col = 0, row = 0;
    int visible = 1;
    for (int i = 0; i < 100 && (col != 4 || row != 2 || visible); ++i) {
        Sleep(20);
        termole_session_get_cursor(s, &col, &row, &visible);
    }
    HIMC owned = test_ime ? ImmCreateContext() : NULL;
    HIMC previous = owned ? ImmAssociateContext(hwnd, owned) : NULL;
    SendMessageW(hwnd, WM_IME_STARTCOMPOSITION, 0, 0);
    SendMessageW(hwnd, WM_KEYDOWN, VK_RETURN, 1);
    HIMC context = ImmGetContext(hwnd);
    COMPOSITIONFORM form = {0};
    CANDIDATEFORM candidate = {0};
    RECT area;
    GetClientRect(hwnd, &area);
    HDC screen = GetDC(hwnd);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    HGDIOBJ old = SelectObject(memory, bitmap);
    PatBlt(memory, 0, 0, area.right, area.bottom, WHITENESS);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)memory, PRF_CLIENT);
    COLORREF bg = RGB(40,44,52);
    int edges = GetPixel(memory, 0, 0) == bg &&
                GetPixel(memory, area.right - 1, 0) == bg &&
                GetPixel(memory, area.right - 1, area.bottom - 1) == bg &&
                GetPixel(memory, 0, area.bottom - 1) == bg;
    if (!edges) fprintf(stderr, "client edges do not match configured background\n");
    int x = MulDiv(7, GetDpiForWindow(hwnd), 96);
    int y = MulDiv(5, GetDpiForWindow(hwnd), 96);
    int w = (area.right - 2*x) / 80;
    int h = (area.bottom - 2*y) / 24;
    int red_pixels=0,outside=0;
    for (int py=y+4*h;py<y+5*h;py++) for (int px=0;px<9*w;px++) {
        COLORREF pixel=GetPixel(memory,x+px,py);
        if (GetRValue(pixel)>128 && GetGValue(pixel)<80 && GetBValue(pixel)<80) {
            if (px<8*7*w/9 || px>=7*w) ++outside;
            else ++red_pixels;
        }
    }
    if (!red_pixels || outside) {
        fprintf(stderr,"OSC 66 ink in last slot=%d outside=%d\n",red_pixels,outside);
        edges=0;
    }
    x += 4*w;
    y += 2*h;
    int valid = !test_ime || (owned && context==owned && ImmGetCompositionWindow(context, &form) &&
        ImmGetCandidateWindow(context, 0, &candidate) && !visible && col == 4 && row == 2 &&
        form.ptCurrentPos.x == x && form.ptCurrentPos.y == y &&
        candidate.ptCurrentPos.x == x && candidate.ptCurrentPos.y == y &&
        candidate.rcArea.right == x+w && candidate.rcArea.bottom == y+h);
    if (context) ImmReleaseContext(hwnd, context);
    SendMessageW(hwnd, WM_IME_ENDCOMPOSITION, 0, 0);
    if (!valid) fprintf(stderr, "IME context=%p cursor=%d,%d visible=%d expected=%d,%d got=%ld,%ld candidate=%ld,%ld\n",
        (void *)context, col, row, visible, x, y, form.ptCurrentPos.x, form.ptCurrentPos.y,
        candidate.ptCurrentPos.x, candidate.ptCurrentPos.y);
    BYTE original[256], keys[256] = {0};
    GetKeyboardState(original);
    const unsigned search_keys[]={'R','H','E','L','L','O','Z',VK_BACK,'R',VK_ESCAPE};
    for (unsigned i=0;i<ARRAYSIZE(search_keys);++i) {
        keys[VK_CONTROL]=!i || i==8 ? 0x80 : 0;
        keys[VK_SHIFT]=i ? 0 : 0x80;
        SetKeyboardState(keys);
        MSG key={hwnd,WM_KEYDOWN,search_keys[i],1};
        int handled=termole_cview_filter_key(view,&key);
        if (i>=1 && i<=6) {
            if (handled) valid=0;
            SendMessageW(hwnd,WM_CHAR,key.wParam+32,1);
        } else if (!handled) valid=0;
        key.message=WM_KEYUP;
        if (!termole_cview_filter_key(view,&key)) valid=0;
        SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)memory,PRF_CLIENT);
        COLORREF pixel=GetPixel(memory,area.right-1,area.bottom-1);
        if (owned && (i==5 || i==6 || i==9)) {
            SendMessageW(hwnd,WM_IME_STARTCOMPOSITION,0,0);
            POINT anchor={x,y};
            if (i!=9) {
                anchor.x=area.right-24*w+w/2+(4+(int)i)*w;
                anchor.y=area.bottom-h-w/2;
            }
            if (!ImmGetCompositionWindow(owned,&form) || !ImmGetCandidateWindow(owned,0,&candidate) ||
                form.ptCurrentPos.x!=anchor.x || form.ptCurrentPos.y!=anchor.y ||
                candidate.ptCurrentPos.x!=anchor.x || candidate.ptCurrentPos.y!=anchor.y ||
                (i!=9 && GetPixel(memory,anchor.x,anchor.y)!=RGB(0,0,0))) {
                fprintf(stderr,"search IME stage %u expected %ld,%ld got %ld,%ld\n",
                        i,anchor.x,anchor.y,form.ptCurrentPos.x,form.ptCurrentPos.y);
                valid=0;
            }
            SendMessageW(hwnd,WM_IME_ENDCOMPOSITION,0,0);
        }
        if (pixel!=(i==9 ? bg : i==6 ? RGB(171,35,69) : RGB(64,80,96))) {
            fprintf(stderr,"find stage %u pixel %lx\n",i,(unsigned long)pixel);
            valid=0;
        }
        if (i==5 || i==8) {
            char *selected=NULL;
            size_t length=0;
            if (termole_cview_get_selection_text(view,&selected,&length)!=TERMOLE_STATUS_OK ||
                length!=5 || memcmp(selected,"hello",5)) valid=0;
            termole_free(selected);
        }
    }
    if (owned) {
        ImmAssociateContext(hwnd,previous);
        ImmDestroyContext(owned);
    }
    const unsigned link_keys[]={'O','S',VK_ESCAPE};
    for (unsigned i=0;i<ARRAYSIZE(link_keys);++i) {
        keys[VK_CONTROL]=keys[VK_SHIFT]=i ? 0 : 0x80;
        SetKeyboardState(keys);
        MSG key={hwnd,WM_KEYDOWN,link_keys[i],1};
        if (!termole_cview_filter_key(view,&key)) valid=0;
        key.message=WM_KEYUP;
        if (!termole_cview_filter_key(view,&key)) valid=0;
        SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)memory,PRF_CLIENT);
        int px=i ? area.right-MulDiv(7,GetDpiForWindow(hwnd),96)-1 : x-4*w;
        int py=i ? area.bottom-MulDiv(5,GetDpiForWindow(hwnd),96)-1 : y-h;
        COLORREF actual=GetPixel(memory,px,py);
        if (actual!=(i==2 ? bg : RGB(246,201,130))) {
            fprintf(stderr,"link stage %u at %d,%d got %lx\n",i,px,py,(unsigned long)actual);
            valid=0;
        }
    }
    HWND before_link=GetFocus();
    LPARAM link_point=MAKELPARAM(x,y-h);
    SendMessageW(hwnd,WM_RBUTTONDOWN,MK_RBUTTON|MK_CONTROL|MK_SHIFT,link_point);
    SendMessageW(hwnd,WM_RBUTTONUP,MK_CONTROL|MK_SHIFT,link_point);
    const wchar_t *uri=block ? GlobalLock(block) : NULL;
    if (!uri || wcscmp(uri,L"https://termole.invalid") || writes!=1 || invalid || opened) {
        fprintf(stderr,"mouse link clipboard mismatch\n");
        valid=0;
    }
    if (uri) GlobalUnlock(block);
    if (block) GlobalFree(block);
    block=NULL;
    writes=0;
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL|MK_SHIFT,link_point);
    SendMessageW(hwnd,WM_LBUTTONUP,MK_CONTROL|MK_SHIFT,link_point);
    SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)memory,PRF_CLIENT);
    if (GetPixel(memory,area.right-MulDiv(7,GetDpiForWindow(hwnd),96)-1,
                 area.bottom-MulDiv(5,GetDpiForWindow(hwnd),96)-1)!=RGB(246,201,130)) valid=0;
    char pattern[4096],exe[3072],event_name[64];
    snprintf(event_name,sizeof event_name,"Local\\Termole-URL-%lu",(unsigned long)GetCurrentProcessId());
    HANDLE launched=CreateEventA(NULL,TRUE,FALSE,event_name);
    if (!launched || !WideCharToMultiByte(CP_UTF8,0,path,-1,exe,sizeof exe,NULL,NULL)) return 1;
    snprintf(pattern,sizeof pattern,"\"%s\" --url-probe %s ${url}",exe,event_name);
    cview_url_handler(view,open_test_url,NULL,pattern);
    MSG confirm_link={hwnd,WM_KEYDOWN,VK_ESCAPE,1};
    if (!termole_cview_filter_key(view,&confirm_link)) valid=0;
    confirm_link.message=WM_KEYUP;
    if (!termole_cview_filter_key(view,&confirm_link)) valid=0;
    if (WaitForSingleObject(launched,0)!=WAIT_TIMEOUT) return 1;
    cview_url_programs(view,NULL,L"osc-decision.js");
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL|MK_SHIFT,link_point);
    SendMessageW(hwnd,WM_LBUTTONUP,MK_CONTROL|MK_SHIFT,link_point);
    HWND popup=GetFocus();
    if (!popup || GetWindow(popup,GW_OWNER)!=parent || WaitForSingleObject(launched,0)!=WAIT_TIMEOUT) {
        fprintf(stderr,"Expected a launcher popup before starting the process\n");
        return 1;
    }
    pattern[0]=0;
    SendMessageW(popup,WM_KEYDOWN,VK_TAB,1);
    SendMessageW(popup,WM_KEYDOWN,VK_RETURN,1);
    SendMessageW(hwnd,WM_TIMER,1,0);
    if (WaitForSingleObject(launched,3000)!=WAIT_OBJECT_0) {
        fprintf(stderr,"URL handler did not receive the confirmed target\n");
        valid=0;
    }
    ResetEvent(launched);
    snprintf(pattern,sizeof pattern,"\"%s\" --literal-probe %s ${url}",exe,event_name);
    if (!launch_url(NULL,pattern,"中文 \" --extra \\") ||
        WaitForSingleObject(launched,3000)!=WAIT_OBJECT_0) valid=0;
    CloseHandle(launched);
    cview_url_handler(view,NULL,NULL,NULL);
    cview_url_programs(view,L"osc-decision.js",NULL);
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL|MK_SHIFT,link_point);
    SendMessageW(hwnd,WM_LBUTTONUP,MK_CONTROL|MK_SHIFT,link_point);
    popup=GetFocus();
    if (!popup || GetWindow(popup,GW_OWNER)!=parent) {
        fprintf(stderr,"Missing plain URL dialog\n");
        return 1;
    }
    SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,1);
    SendMessageW(hwnd,WM_TIMER,1,0);
    if (IsWindow(popup)) return 1;
    SetFocus(before_link);
    const char *entries[]={"01F60D0\r","4E0F\b8\r","D800\r","110000\r","12Q","0000\r","\x66" "1 "};
    for (unsigned i=0;i<ARRAYSIZE(entries);i++) {
        const char *p=entries[i];
        for (int first=1;first || *p;first=0) {
            keys[VK_CONTROL]=keys[VK_SHIFT]=first ? 0x80 : 0;
            SetKeyboardState(keys);
            MSG key={hwnd,WM_KEYDOWN,first ? 'U' : *p++,1};
            if (!termole_cview_filter_key(view,&key)) valid=0;
            if (i==2 && (first || *p=='\r' || !*p)) {
                SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)memory,PRF_CLIENT);
                int right=area.right-MulDiv(7,GetDpiForWindow(hwnd),96)-1;
                int bottom=area.bottom-MulDiv(5,GetDpiForWindow(hwnd),96)-1;
                COLORREF actual=GetPixel(memory,right,bottom);
                COLORREF expected=first ? RGB(64,80,96) : *p ? RGB(171,35,69) : bg;
                if (actual!=expected) {
                    fprintf(stderr,"Unicode input background %lx expected %lx\n",(unsigned long)actual,(unsigned long)expected);
                    valid=0;
                }
            }
            key.message=WM_KEYUP;
            key.lParam=1L<<30;
            if (!termole_cview_filter_key(view,&key)) valid=0;
        }
    }
    SelectObject(memory,old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(hwnd,screen);
    keys[VK_CONTROL] = 0x80;
    /* Ctrl+V is reserved for local paste. Never touch the desktop clipboard here. */
    const unsigned char *input = (const unsigned char *)"RAEHIMABCDEFGHIJKLMNOPQRSTUWXYZ \xdb\xdc\xdd\r";
    for (; *input; ++input) {
        /* Draining WM_CHAR can update this thread's keyboard state. Each
           synthetic keydown needs its own explicit modifier snapshot. */
        if (*input == '\r') keys[VK_CONTROL] = 0;
        if (!SetKeyboardState(keys)) valid = 0;
        MSG msg = {hwnd, WM_KEYDOWN, *input, 1 | (MapVirtualKeyW(*input, MAPVK_VK_TO_VSC) << 16)};
        if (termole_cview_filter_key(view, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        while (PeekMessageW(&msg, hwnd, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&msg);
    }
    SendMessageW(hwnd, WM_CHAR, 'x', 2);
    SendMessageW(hwnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(hwnd, WM_CHAR, 0xde00, 1);
    SendMessageW(hwnd, WM_CHAR, '!', 1);
    for (int vk = VK_F1; vk <= VK_F12; ++vk)
        SendMessageW(hwnd, vk == VK_F10 ? WM_SYSKEYDOWN : WM_KEYDOWN, vk, 1);
    SendMessageW(hwnd, WM_KEYUP, VK_F12, 0xc0580001u);
    for (int vk=VK_F13;vk<=VK_F24;++vk) {
        SendMessageW(hwnd,WM_KEYDOWN,vk,1);
        SendMessageW(hwnd,WM_KEYDOWN,vk,0x40000001);
        SendMessageW(hwnd,WM_KEYUP,vk,0xc0000001u);
    }
    SendMessageW(hwnd, WM_KEYDOWN, VK_HOME, 0x01470001);
    SendMessageW(hwnd, WM_KEYDOWN, VK_END, 0x014f0001);
    SendMessageW(hwnd, WM_KEYDOWN, VK_UP, 0x01480001);
    SendMessageW(hwnd, WM_KEYDOWN, VK_UP, 0x41480001);
    SendMessageW(hwnd, WM_KEYUP, VK_UP, 0xc1480001u);
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(hwnd, WM_KEYDOWN, VK_LEFT, 1);
    keys[VK_CONTROL] = 0;
    keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(hwnd, WM_KEYDOWN, VK_TAB, 1);
    keys[VK_SHIFT] = 0;
    keys[VK_MENU] = 0x80;
    SetKeyboardState(keys);
    MSG alt = {hwnd, WM_SYSKEYDOWN, 'X', (1L << 29) | (MapVirtualKeyW('X', MAPVK_VK_TO_VSC) << 16) | 1};
    TranslateMessage(&alt);
    DispatchMessageW(&alt);
    while (PeekMessageW(&alt, hwnd, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE)) DispatchMessageW(&alt);
    keys[VK_MENU] = 0;
    keys[VK_NUMLOCK] = 1;
    SetKeyboardState(keys);
    const int keypad[] = {VK_NUMPAD2, VK_ADD, VK_RETURN, VK_RETURN};
    for (int i = 0; i < 4; ++i) {
        MSG key = {hwnd, WM_KEYDOWN, keypad[i], (i == 0 ? 2 : 1) |
            (MapVirtualKeyW(keypad[i], MAPVK_VK_TO_VSC) << 16) | (i == 2 ? 1L << 24 : 0)};
        if (!termole_cview_filter_key(view, &key)) {
            TranslateMessage(&key);
            DispatchMessageW(&key);
            while (PeekMessageW(&key, hwnd, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&key);
        }
    }
    keys[VK_CONTROL] = keys[VK_MENU] = keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    MSG divide = {hwnd, WM_SYSKEYDOWN, VK_DIVIDE, 0x21350001};
    if (!termole_cview_filter_key(view, &divide)) valid = 0;
    divide.lParam |= 1L << 30;
    if (!termole_cview_filter_key(view, &divide)) valid = 0;
    keys[VK_CONTROL] = keys[VK_MENU] = keys[VK_SHIFT] = 0;
    SetKeyboardState(original);
    divide.message = WM_KEYUP;
    divide.lParam = (LPARAM)0xc1350001u;
    if (!termole_cview_filter_key(view, &divide)) DispatchMessageW(&divide);
    SendMessageW(hwnd, WM_CHAR, '.', 1);
    termole_modes modes = {0};
    for (int i = 0; i < 100 && modes.modify_other_keys != 2; ++i) {
        Sleep(10);
        termole_session_get_modes(s, &modes);
    }
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    MSG ctrl_a = {hwnd, WM_KEYDOWN, 'A', (MapVirtualKeyW('A', MAPVK_VK_TO_VSC) << 16) | 1};
    if (!termole_cview_filter_key(view, &ctrl_a)) {
        fprintf(stderr, "Ctrl+A not encoded at modifyOtherKeys level %d\n", modes.modify_other_keys);
        valid = 0;
    }
    SendMessageW(hwnd, WM_KEYDOWN, VK_TAB, 1);
    SetKeyboardState(original);
    SendMessageW(hwnd, WM_CHAR, '!', 1);
    for (int i = 0; i < 100 && modes.kitty_flags != 31; ++i) {
        Sleep(10);
        termole_session_get_modes(s, &modes);
    }
    keys[VK_NUMLOCK] = 0;
    SetKeyboardState(keys);
    MSG b = {hwnd, WM_KEYDOWN, 'B', (MapVirtualKeyW('B', MAPVK_VK_TO_VSC) << 16) | 2};
    if (!termole_cview_filter_key(view, &b)) valid = 0;
    b.message = WM_KEYUP;
    b.lParam -= 1;
    if (!termole_cview_filter_key(view, &b)) valid = 0;
    keys[VK_CONTROL] = 0;
    keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    b.message = WM_KEYDOWN;
    if (!termole_cview_filter_key(view, &b)) valid = 0;
    MSG special = {hwnd, WM_KEYDOWN, VK_SHIFT, (0x2a << 16) | 1};
    if (!termole_cview_filter_key(view, &special)) valid = 0;
    keys[VK_SHIFT] = 0;
    SetKeyboardState(keys);
    special.message = WM_KEYUP;
    if (!termole_cview_filter_key(view, &special)) valid = 0;
    for (int i = 0; i < 2; ++i) {
        special.wParam = i ? VK_NUMPAD3 : VK_F3;
        special.lParam = (MapVirtualKeyW((UINT)special.wParam, MAPVK_VK_TO_VSC) << 16) | 1;
        keys[VK_NUMLOCK] = (BYTE)i;
        SetKeyboardState(keys);
        special.message = WM_KEYDOWN;
        if (!termole_cview_filter_key(view, &special)) valid = 0;
        special.message = WM_KEYUP;
        if (!termole_cview_filter_key(view, &special)) valid = 0;
    }
    for (int i = 0; i < 100 && modes.kitty_flags; ++i) {
        Sleep(10);
        termole_session_get_modes(s, &modes);
    }
    special.message = WM_KEYDOWN;
    special.wParam = VK_UP;
    special.lParam = (1L << 24) | 1;
    if (modes.kitty_flags || termole_cview_filter_key(view, &special)) valid = 0;
    else SendMessageW(hwnd, special.message, special.wParam, special.lParam);
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    MSG protocol_v = {hwnd, WM_KEYDOWN, 'V', (MapVirtualKeyW('V', MAPVK_VK_TO_VSC) << 16) | 1};
    if (modes.modify_other_keys != 2 || !termole_cview_filter_key(view, &protocol_v) || reads) valid = 0;
    SetKeyboardState(original);
    const unsigned meta_order[] = {1, 2, 0};
    for (unsigned i = 0; i < ARRAYSIZE(meta_order); ++i) {
        for (int j = 0; j < 100 && modes.meta_mode != meta_order[i]; ++j) {
            Sleep(10);
            termole_session_get_modes(s, &modes);
        }
        if (modes.meta_mode != meta_order[i]) valid = 0;
        const wchar_t *text = i ? L"a\u4e2d\U0001f642" : L"a\u4e2d";
        for (; *text; ++text) SendMessageW(hwnd, WM_SYSCHAR, *text, (1L << 29) | 1);
        SendMessageW(hwnd, WM_CHAR, 'a', 1);
        SendMessageW(hwnd, WM_CHAR, '!', 1);
    }
    for (int i = 0; i < 100 && !modes.bracketed_paste; ++i) {
        Sleep(10);
        termole_session_get_modes(s, &modes);
    }
    if (!clipboard_probe(view,w)) valid = 0;
    /* ABI 3 hosts can dispatch posted keys through TranslateMessage without
       using the standalone filter. Cancelling must not send a command. */
    const UINT dismiss[] = {VK_RETURN, VK_ESCAPE};
    for (int i=0;i<2;++i) {
        termole_cview_paste_text(view,"discard\n",8);
        if (!termole_cview_paste_pending(view)) valid=0;
        if (!PostMessageW(hwnd,WM_KEYDOWN,dismiss[i],0) || !PostMessageW(hwnd,WM_KEYUP,dismiss[i],0)) valid=0;
        MSG posted;
        /* A keyboard-only pump can leave private queue markers pending. */
        while (PeekMessageW(&posted,hwnd,i ? WM_KEYFIRST : 0,i ? WM_KEYLAST : 0,PM_REMOVE)) {
            TranslateMessage(&posted);
            DispatchMessageW(&posted);
        }
        if (termole_cview_paste_pending(view)) valid=0;
        SendMessageW(hwnd,WM_CHAR,'q',1);
        SendMessageW(hwnd,WM_CHAR,dismiss[i],1);
    }
    termole_cview_paste_text(view, "cancel\n", 7);
    if (!termole_cview_paste_pending(view)) valid = 0;
    SendMessageW(hwnd, WM_KEYDOWN, VK_RETURN, 1);
    if (termole_cview_paste_pending(view)) valid = 0;
    termole_cview_paste_text(view,"cancel\n",7);
    SendMessageW(hwnd,WM_KEYDOWN,VK_RIGHT,1);
    SendMessageW(hwnd,WM_KEYDOWN,VK_ESCAPE,1);
    if (termole_cview_paste_pending(view)) valid=0;
    termole_cview_paste_text(view,"cancel\n",7);
    HDC prompt_dc=GetDC(hwnd);
    SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)prompt_dc,PRF_CLIENT);
    ReleaseDC(hwnd,prompt_dc);
    /* One line in the centered 80x24 grid. A drag across choices must do nothing. */
    int grid_x=x-4*w,grid_y=y-2*h;
    LPARAM cancel_at=MAKELPARAM(grid_x+34*w+1,grid_y+13*h+1);
    LPARAM paste_at=MAKELPARAM(grid_x+42*w+1,grid_y+13*h+1);
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,paste_at);
    if (!termole_cview_paste_pending(view)) valid=0;
    SendMessageW(hwnd,WM_LBUTTONUP,0,cancel_at);
    if (!termole_cview_paste_pending(view)) valid=0;
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,paste_at);
    SendMessageW(hwnd,WM_SIZE,SIZE_RESTORED,MAKELPARAM(area.right,area.bottom));
    SendMessageW(hwnd,WM_LBUTTONUP,0,paste_at);
    if (!termole_cview_paste_pending(view)) valid=0;
    prompt_dc=GetDC(hwnd);
    SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)prompt_dc,PRF_CLIENT);
    ReleaseDC(hwnd,prompt_dc);
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,cancel_at);
    if (!termole_cview_paste_pending(view)) valid=0;
    SendMessageW(hwnd,WM_LBUTTONUP,0,cancel_at);
    if (termole_cview_paste_pending(view)) { fprintf(stderr,"cancel did not dismiss prompt\n"); valid=0; }
    char paste[] = "x\r\ny\033[201~";
    termole_cview_paste_text(view, paste, sizeof paste - 1);
    paste[0] = 'z';
    HDC preview = GetDC(hwnd);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)preview, PRF_CLIENT);
    ReleaseDC(hwnd, preview);
    MSG choice = {hwnd, WM_KEYDOWN, VK_TAB, 1};
    if (!termole_cview_filter_key(view,&choice)) valid = 0;
    choice.wParam = VK_RETURN;
    if (!termole_cview_filter_key(view,&choice) || termole_cview_paste_pending(view)) valid = 0;
    choice.lParam |= 1L << 30;
    if (!termole_cview_filter_key(view,&choice)) valid = 0;
    choice.message = WM_KEYUP;
    if (!termole_cview_filter_key(view,&choice)) valid = 0;
    /* Extend without restoring focus. The child checks DEC 1004 reports separately. */
    termole_cview_set_selection(view,0,0,0,2);
    SendMessageW(hwnd,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(x+2*w+1,y+1));
    if (GetCapture()!=hwnd) valid=0;
    SendMessageW(hwnd, WM_CHAR, '!', 1);
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 100; ++j) {
            Sleep(10);
            termole_session_get_modes(s,&modes);
            if (modes.alternate_screen == !i) break;
        }
        char *selected = NULL;
        size_t length = 0;
        if (!i) {
            SendMessageW(hwnd,WM_MOUSEMOVE,MK_RBUTTON,MAKELPARAM(x+3*w+1,y+1));
            if (GetCapture()==hwnd) {
                fprintf(stderr,"screen switch retained mouse capture\n");
                valid=0;
            }
            SendMessageW(hwnd,WM_RBUTTONUP,0,MAKELPARAM(x+3*w+1,y+1));
        }
        if (modes.alternate_screen != !i ||
            termole_cview_get_selection_text(view,&selected,&length) != TERMOLE_STATUS_INVALID_STATE) {
            fprintf(stderr,"screen switch %d did not invalidate selection, alternate=%d\n",i,modes.alternate_screen);
            valid = 0;
        }
        termole_free(selected);
        if (!i) {
            termole_cview_set_selection(view,0,0,0,2);
            BYTE shift[256]={0};
            shift[VK_SHIFT]=0x80;
            SetKeyboardState(shift);
            MSG page={hwnd,WM_KEYDOWN,VK_PRIOR,(1L<<24)|1};
            if (termole_cview_filter_key(view,&page)) valid=0;
            else DispatchMessageW(&page);
            shift[VK_CONTROL]=0x80;
            SetKeyboardState(shift);
            page.wParam='Z';
            if (termole_cview_filter_key(view,&page)) valid=0;
            page.wParam='X';
            if (termole_cview_filter_key(view,&page)) valid=0;
            SetKeyboardState(original);
            for (int part = 0; part < 4; ++part)
                SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA/4),0);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
            termole_cview_set_scroll_multiplier(view,1.5f);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_SHIFT,-WHEEL_DELTA),0);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_SHIFT,-40),0);
            termole_session_set_alternate_scroll(s,0);
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
        }
        SendMessageW(hwnd, WM_CHAR, '#', 1);
    }
    for (int i = 0; i < 100; ++i) {
        Sleep(10);
        termole_session_get_modes(s,&modes);
        if (modes.mouse_tracking && modes.mouse_sgr) break;
    }
    if (!modes.mouse_tracking || !modes.mouse_sgr) {
        fprintf(stderr,"tracking unavailable %d/%d\n",modes.mouse_tracking,modes.mouse_sgr);
        valid = 0;
    }
    char *command_output=NULL;
    size_t command_size=0;
    if (termole_session_get_command_output(s,&command_output,&command_size)!=TERMOLE_STATUS_OK ||
        command_size!=11 || !command_output || strcmp(command_output,"SESSION-OUT")) {
        fprintf(stderr,"unexpected command output [%s]\n",command_output ? command_output : "null");
        valid=0;
    }
    termole_free(command_output);
    SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL,0);
    SendMessageW(hwnd,WM_MOUSEMOVE,MK_LBUTTON,0);
    SendMessageW(hwnd,WM_MOUSEMOVE,MK_LBUTTON,0);
    SendMessageW(hwnd,WM_LBUTTONUP,0,0);
    for (int i=0;i<2;++i) {
        SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,0);
        SendMessageW(hwnd,WM_RBUTTONDOWN,MK_LBUTTON|MK_RBUTTON,0);
        SendMessageW(hwnd,WM_MOUSEMOVE,MK_LBUTTON|MK_RBUTTON,0);
        if (GetCapture()!=hwnd) valid=0;
        SendMessageW(hwnd,i ? WM_RBUTTONUP : WM_LBUTTONUP,0,0);
        if (GetCapture()!=hwnd) valid=0;
        SendMessageW(hwnd,WM_MOUSEMOVE,i ? MK_LBUTTON : MK_RBUTTON,0);
        SendMessageW(hwnd,i ? WM_LBUTTONUP : WM_RBUTTONUP,0,0);
        if (GetCapture()==hwnd) valid=0;
    }
    SendMessageW(hwnd,WM_MBUTTONDOWN,0,0);
    SendMessageW(hwnd,WM_XBUTTONDOWN,MAKEWPARAM(0,XBUTTON1),0);
    if (GetCapture()!=hwnd || !ReleaseCapture()) valid=0;
    SendMessageW(hwnd,WM_MBUTTONUP,0,0);
    SendMessageW(hwnd,WM_XBUTTONUP,MAKEWPARAM(0,XBUTTON1),0);
    SendMessageW(hwnd,WM_MOUSEMOVE,0,0);
    POINT origin = {0};
    ClientToScreen(hwnd,&origin);
    for (int i=0;i<3;++i)
        SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,40),MAKELPARAM(origin.x,origin.y));
    SendMessageW(hwnd,WM_CHAR,'#',1);
    int running = 1;
    for (int i = 0; running && i < 100; ++i) {
        Sleep(20);
        termole_session_is_running(s, &running);
    }
    int32_t code = -1;
    termole_session_get_exit_code(s, &code);
    termole_cview_destroy(view);
    DestroyWindow(parent);
    termole_session_destroy(s);
    if (running || code) fprintf(stderr, "Control, repeat or Unicode input failed, running=%d code=%d\n", running, (int)code);
    return running || code || !valid || !edges;
}
