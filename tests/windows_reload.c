#include "main.h"
#include "host.h"
#include "cli.h"
#include "windows_input_desktop.h"
#include "gui/gdi_render.h"
#include <shellscalingapi.h>
#include "tray.h"
#include "notice_png.h"
#include "window_app_id.h"
#include <termole/cview.h>
#include "selection_gestures.h"
#include "standalone_palette.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>

/* Drive the real GUI loop on this thread only. Do not send system input. */
static wchar_t path[MAX_PATH];
static char bell_exe[4*MAX_PATH],bell_name[96];
#include <io.h>
#include <fcntl.h>
#include "pipe_probe.h"
static BYTE saved[256];
static int stage, failed, ticks;
static HWND window;

/* The test window is hidden. Simulate only the desktop pointer APIs. */
static int pointer_x=5,pointer_visible=1;
static HCURSOR last_cursor;
bool probe_pointer_position(HWND view,POINT *screen)
{
    *screen=(POINT){pointer_x,5};
    return ClientToScreen(view,screen)!=0;
}
void probe_set_pointer(HCURSOR cursor)
{
    last_cursor=cursor;
    pointer_visible=cursor!=NULL;
}
static const struct {
    const char *settings;
    const wchar_t *title;
    COLORREF background;
} steps[] = {
    {"local c={ cursor = { style = 'beam', blink = true, blink_rate = 300, unfocused_style = 'unchanged', beam_thickness = '1px' }, main = { pad = '0x0', app_id = 'Termen.Start', title = 'Start', font_size_adjustment = '6px', word_delimiters = '/\\'', initial_window_size_chars = '80x24' }, scrollback = { lines = 2, indicator_format = 'percentage' }, mouse = { hide_when_typing = true, alternate_scroll_mode = false }, colors = { flash = 'ff8800', flash_alpha = 1, background = '282c34', cursor = '282c34 ffffff', regular1 = 'e06c75' }, colors_light = { background = 'f7f4ed', regular1 = '286845' }, environment = { TERMOLE_PIPE_CHECK = '中文=ok' }, key_bindings = { pipe_visible = '[windows_reload.exe pipe-sink 0] F1', pipe_scrollback = { '[windows_reload.exe pipe-sink 0] F12', '[windows_reload.exe pipe-sink 1] F2' }, pipe_selected = '[windows_reload.exe pipe-sink 2] F3', pipe_command_output = '[windows_reload.exe pipe-sink 3] F4', color_theme_toggle = 'F8 Control+Shift+t', reload_config = 'Control+Shift+F6', noop = 'Control+Shift+F5' }, mouse_bindings = { pipe_scrollback = '[windows_reload.exe pipe-sink 4] Control+BTN_EXTRA', pipe_selected = { '[windows_reload.exe pipe-sink 0] BTN_EXTRA', '[windows_reload.exe pipe-sink 2] Control+BTN_SIDE-2' } }, text_bindings = { ['中文\\\\x00\\\\x1b[A'] = 'Control+Shift+F7 Alt+K' } }",
     L"WheelReady", RGB(40,44,52)},
    {"local c={ cursor = { style = 'beam', beam_thickness = '1px' }, main = { pad = '0x0', app_id = 'Termen.After', title = 'After', word_delimiters = '', locked_title = true, font = 'Consolas:pixelsize=32' }, mouse = { alternate_scroll_mode = true }, scrollback = { multiplier = 1.5 }, colors_light = { background = '123456', cursor = '000000 ffffff', regular1 = 'b02c49', selection_background = '5a6374' } }",
     L"After", RGB(18,52,86)},
    {"local c={ main = { pad = '0x0', title = 'Broken', locked_title = true }, mouse = { alternate_scroll_mode = false }, colors = { background = 'ff0000' }, scrollback = { multiplier = 0/0 } }", L"After", RGB(18,52,86)},
    {"local c={ cursor = { style = 'beam', beam_thickness = '1px', unfocused_style = 'hollow' }, main = { pad = '0x0', title = 'Zero', resize_keep_grid = false, locked_title = true }, scrollback = { multiplier = 0 }, colors_light = { background = '345678', cursor = '000000 ffffff' } }",
     L"Zero", RGB(52,86,120)},
    {"local c={ cursor = { style = 'beam', beam_thickness = '1px', unfocused_style = 'none' }, main = { pad = '0x0', title = 'Final', locked_title = true, resize_keep_grid = false, font_size_adjustment = '8px' }, scrollback = { multiplier = 2 }, colors_light = { background = '654321', cursor = '000000 ffffff' } }",
     L"Final", RGB(101,67,33)}
};

static BOOL WINAPI probe_icon(DWORD action,PNOTIFYICONDATAW icon)
{
    return action==NIM_DELETE || (action==NIM_ADD && icon->hIcon && icon->dwInfoFlags==(NIIF_ERROR|NIIF_NOSOUND|NIIF_RESPECT_QUIET_TIME) &&
        !wcscmp(icon->szInfoTitle,L"Termen") && !wcscmp(icon->szInfo,L"long title 标题"));
}

static int red_center(HICON red)
{
    HDC dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=32,.biHeight=32,
                                 .biPlanes=1,.biBitCount=32}};
    void *bits=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);
    HGDIOBJ old=SelectObject(dc,bitmap);
    int ok=red && old && PatBlt(dc,0,0,32,32,BLACKNESS) && DrawIconEx(dc,0,0,red,32,32,0,NULL,DI_NORMAL);
    COLORREF center=GetPixel(dc,16,16);
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return ok && center>=0xfd && center<=0xff;
}

static int tray_pixels(void)
{
    termole_vt *vt=NULL;
    if (termole_vt_create(40,4,&vt)!=TERMOLE_CORE_OK) return 0;
    const char data[]=RED_UPLOAD "\033]99;g=red;title\a\033]99;n=d2FybmluZw==;warning\a";
    termole_vt_feed(vt,data,sizeof data-1);
    termole_shell_batch batch;
    termole_vt_take_shell_events(vt,&batch);
    notice_icon *image=vt_notice_icon(vt,0),*symbol=vt_notice_icon(vt,1);
    termole_vt_free(vt);
    HICON red=tray_icon(image),warning=tray_icon(symbol);
    notice_file file={0};
    notice_file_set(&file,symbol);
    free(image);
    free(symbol);
    int ok=warning && !file.temporary && !strcmp(file.name,"warning") && red_center(red);
    if (red) DestroyIcon(red);
    if (warning) DestroyIcon(warning);
    return ok;
}

static int tray_sounds(void)
{
    static const struct { const char *encoded,*name,*helper; UINT cue; } cases[]={
        {"ZXJyb3I","error","dialog-error",MB_ICONERROR},
        {"d2Fybg","warn","dialog-warning",MB_ICONWARNING},
        {"d2FybmluZw","warning","dialog-warning",MB_ICONWARNING},
        {"aW5mbw","info","dialog-information",MB_ICONINFORMATION},
        {"cXVlc3Rpb24","question","dialog-question",MB_ICONQUESTION},
        {"c3lzdGVt","system","",0},{"c2lsZW50","silent","",0},
        {"Y3VzdG9tLWNoaW1l","custom-chime","custom-chime",0}
    };
    termole_vt *vt=NULL;
    if (termole_vt_create(40,4,&vt)!=TERMOLE_CORE_OK) return 0;
    int ok=1;
    for (size_t i=0;i<ARRAYSIZE(cases);++i) {
        char packet[256];
        int n=snprintf(packet,sizeof packet,"\033]99;s=c2lsZW50:s=%s:d=0;title\a"
                       "\033]99;s=AA==:s=!!!:s=Cg==:p=body;text\a",cases[i].encoded);
        termole_shell_batch batch;
        ok=ok && termole_vt_feed(vt,packet,n)==TERMOLE_CORE_OK;
        termole_vt_take_shell_events(vt,&batch);
        const char *name=batch.notifications[0].sound_name;
        ok=ok && batch.notification_count==1 && !strcmp(name,cases[i].name) &&
            !strcmp(notice_sound(name),cases[i].helper) && tray_cue(name)==cases[i].cue;
    }
    termole_vt_free(vt);
    return ok;
}

static int wait_foreground(HWND window)
{
    ULONGLONG end=GetTickCount64()+3000;
    while (GetForegroundWindow()!=window && GetTickCount64()<end) {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(10);
    }
    return GetForegroundWindow()==window;
}

/* Opt-in desktop test. Wait for Explorer's own notification callback. */
static LRESULT CALLBACK shell_probe_proc(HWND window,UINT message,WPARAM id,LPARAM event)
{
    if (message==TERMOLE_TRAY_EVENT) {
        PostMessageW(window,TERMOLE_TRAY_DISPATCH,id,event);
        return 0;
    }
    return DefWindowProcW(window,message,id,event);
}

static int tray_shell(int click)
{
    WNDCLASSW wc={.lpfnWndProc=shell_probe_proc,.hInstance=GetModuleHandleW(NULL),
                  .lpszClassName=L"TermenShellProbe"};
    if (!RegisterClassW(&wc)) return 0;
    HWND target=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"Termen notification probe",
        WS_POPUP,30,30,180,90,NULL,NULL,wc.hInstance,NULL);
    if (!target) return 0;
    if (click) ShowWindow(target,SW_SHOWMINNOACTIVE);
    tray_state tray={.window=target,.notify=Shell_NotifyIconW};
    termole_shell_batch batch={.notification_count=1,
        .notifications={{.title="Termen notification test",.body="Desktop delivery check",
                          .sound_name="silent",.timeout_ms=10000,.focus=true}}};
    tray_update(&tray,&batch,0);
    QUERY_USER_NOTIFICATION_STATE state;
    HRESULT hr=SHQueryUserNotificationState(&state);
    fprintf(stderr,"shell registered=%d state=%d\n",tray.shown,SUCCEEDED(hr) ? (int)state : -1);
    int seen=0,clicked=0;
    ULONGLONG end=GetTickCount64()+10000;
    while ((!seen || click) && tray.shown && GetTickCount64()<end) {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            if (msg.hwnd==target && msg.message==TERMOLE_TRAY_DISPATCH && msg.wParam==tray.id) {
                fprintf(stderr,"shell callback=%u\n",(UINT)msg.lParam);
                if (msg.lParam==NIN_BALLOONSHOW) seen=1;
                if (msg.lParam==NIN_BALLOONUSERCLICK) clicked=1;
                tray_event(&tray,NULL,msg.wParam,msg.lParam);
            } else DispatchMessageW(&msg);
        }
        Sleep(10);
    }
    if (click) {
        int active=clicked && !IsIconic(target) && wait_foreground(target);
        fprintf(stderr,"shell clicked=%d active=%d\n",clicked,active);
        seen=seen && active;
    }
    tray_clear(&tray,false);
    DestroyWindow(target);
    return seen;
}

static int tray_activation(int desktop)
{
    HWND target=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"Notification target",
        WS_POPUP,30,30,180,90,NULL,NULL,NULL,NULL);
    HWND other=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"Notification observer",
        WS_POPUP|SS_NOTIFY,240,30,180,90,NULL,NULL,NULL,NULL);
    if (!target || !other) return 0;
    tray_state tray={.window=target,.notify=probe_icon};
    termole_shell_batch batch={.notification_count=1,
        .notifications={{.title="long title 标题",.urgency=2,.sound_name="info",.focus=true}}};
    const UINT clicks[]={NIN_BALLOONUSERCLICK,WM_LBUTTONUP,NIN_SELECT,NIN_KEYSELECT};
    int ok=1;
    for (unsigned i=0;i<ARRAYSIZE(clicks);i++) {
        ShowWindow(target,SW_SHOWMINNOACTIVE);
        ShowWindow(other,SW_SHOW);
        SetActiveWindow(other);
        if (desktop) {
            SetForegroundWindow(other);
            if (!wait_foreground(other)) {
                fprintf(stderr,"observer did not gain foreground\n");
                ok=0;
                break;
            }
        }
        tray_update(&tray,&batch,0);
        tray_event(&tray,NULL,tray.id-1,clicks[i]);
        tray_event(&tray,NULL,tray.id,NIN_BALLOONSHOW);
        tray_event(&tray,NULL,tray.id,WM_RBUTTONUP);
        if (!tray.shown || !IsIconic(target) || GetActiveWindow()!=other) ok=0;
        tray_event(&tray,NULL,tray.id,clicks[i]);
        if (tray.shown || IsIconic(target) || GetActiveWindow()!=target ||
            (desktop && !wait_foreground(target))) ok=0;
        fprintf(stderr,"tray click=%u restored=%d active=%d foreground=%d ok=%d\n",clicks[i],
                !IsIconic(target),GetActiveWindow()==target,GetForegroundWindow()==target,ok);
        ShowWindow(target,SW_SHOWMINNOACTIVE);
        SetActiveWindow(other);
        tray_event(&tray,NULL,tray.id,clicks[i]);
        if (!IsIconic(target)) ok=0;
    }
    batch.notifications[0].focus=false;
    tray_update(&tray,&batch,0);
    tray_event(&tray,NULL,tray.id,NIN_BALLOONUSERCLICK);
    if (tray.shown || !IsIconic(target) || GetActiveWindow()!=other) ok=0;
    batch.notifications[0].focus=true;
    tray_update(&tray,&batch,0);
    tray_event(&tray,NULL,tray.id,NIN_BALLOONTIMEOUT);
    if (tray.shown || !IsIconic(target) || GetActiveWindow()!=other) ok=0;
    tray_update(&tray,&batch,0);
    tray.deadline=1;
    tray_event(&tray,NULL,tray.id,NIN_BALLOONUSERCLICK);
    fprintf(stderr,"expired notification dismissed=%d stayed minimized=%d\n",!tray.shown,IsIconic(target));
    if (tray.shown || !IsIconic(target) || GetActiveWindow()!=other) ok=0;
    tray_clear(&tray,false);
    DestroyWindow(target);
    DestroyWindow(other);
    return ok;
}

static int tray_lifetime(void)
{
    HWND target=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    if (!target) return 0;
    tray_state tray={.window=target,.notify=probe_icon};
    termole_shell_batch batch={.notification_count=1,
        .notifications={{.title="long title 标题",.urgency=2,.sound_name="info",.timeout_ms=125}}};
    tray_update(&tray,&batch,0);
    tray_event(&tray,NULL,tray.id-1,NIN_BALLOONTIMEOUT);
    tray_event(&tray,NULL,tray.id-1,NIN_BALLOONUSERCLICK);
    tray_event(&tray,NULL,tray.id,WM_RBUTTONUP);
    tray_event(&tray,NULL,tray.id,NIN_BALLOONSHOW);
    int ok=tray.shown && tray.deadline;
    tray.deadline=1;
    tray_update(&tray,&batch,-1);
    ok=ok && !tray.shown && !tray.deadline;
    batch.notifications[0].timeout_ms=0;
    tray_update(&tray,&batch,0);
    ok=ok && tray.shown && !tray.deadline;
    tray_event(&tray,NULL,tray.id,NIN_BALLOONHIDE);
    ok=ok && !tray.shown;
    static startup_config cfg,next;
    const char *same="return {desktop_notifications={command='helper show'}, environment={CHANNEL='first'}}";
    if (!config_lua_text(same,&cfg) || !config_lua_text(same,&next)) return 0;
    tray.config=&cfg;
    tray.shown=tray.helper.active=true;
    tray.helper.reply=(notice_reply){.id=42,.has_id=true};
    tray_reconfigure(&tray,&next);
    ok=ok && tray.shown && tray.helper.reply.has_id && tray.helper.reply.id==42;
    if (!config_assign(&next,"desktop-notifications","close","new-helper close")) return 0;
    tray_reconfigure(&tray,&next);
    ok=ok && !tray.shown && !tray.helper.reply.has_id;
    tray.shown=tray.helper.active=true;
    tray.helper.reply=(notice_reply){.id=43,.has_id=true};
    if (!config_lua_text("return {desktop_notifications={command='helper show'}, environment={CHANNEL='second'}}",&next)) return 0;
    tray_reconfigure(&tray,&next);
    ok=ok && !tray.shown && !tray.helper.reply.has_id;
    tray.shown=tray.helper.active=true;
    tray.helper.reply=(notice_reply){.id=44,.has_id=true};
    tray_clear(&tray,false);
    ok=ok && !tray.shown && !tray.helper.reply.has_id;
    DestroyWindow(target);
    return ok;
}

static unsigned adds,deletes;
static BOOL WINAPI tray_probe(DWORD action,PNOTIFYICONDATAW icon)
{
    if (action==NIM_DELETE) { ++deletes; return TRUE; }
    if (action!=NIM_ADD || !icon->hIcon || !(icon->dwInfoFlags&NIIF_NOSOUND)) return FALSE;
    ++adds;
    if (adds==1) return !wcscmp(icon->szInfoTitle,L"job") && !wcscmp(icon->szInfo,L"done");
    if (icon->hIcon!=icon->hBalloonIcon || (icon->dwInfoFlags&NIIF_ICON_MASK)!=NIIF_USER ||
        !red_center(icon->hIcon)) return FALSE;
    if (adds!=2 || wcscmp(icon->szInfoTitle,L"build") || wcscmp(icon->szInfo,L"中文")) return FALSE;
    PostMessageW(icon->hWnd,icon->uCallbackMessage,icon->uID-1,NIN_BALLOONUSERCLICK);
    PostMessageW(icon->hWnd,icon->uCallbackMessage,icon->uID,NIN_BALLOONSHOW);
    PostMessageW(icon->hWnd,icon->uCallbackMessage,icon->uID,NIN_BALLOONUSERCLICK);
    PostMessageW(icon->hWnd,icon->uCallbackMessage,icon->uID,NIN_BALLOONUSERCLICK);
    return TRUE;
}

static int save(void)
{
    FILE *f = _wfopen(path,L"wb");
    if (!f) return 0;
    int ok=fputs(steps[stage].settings,f)>=0;
    if (!stage) ok=ok && fprintf(f," c.bell={system=false,visual=true,command_focused=true,"
        "command=[=[\"%s\" bell-probe %s \"two words\"]=]} c.desktop_notifications={inhibit_when_focused=false} ",bell_exe,bell_name)>0;
    if (!stage && !getenv("TERMOLE_TEST_OSC_OVERLAYS"))
        ok=ok && fputs(" c.colors_dark={scrollback_indicator='ffffff ff00ff',"
                     "search_box_match='102030 405060',jump_labels='282c34 f6c982'} ",f)>=0;
    ok=ok && fputs(" local t=require('termen') local started,ended,bell,notice,joined,clicks=false,false,false,false,false,0 "
        "t.on('notificationClick',function(s,e) if e.title=='build' and e.body=='中文' and e.cols>0 and e.rows>0 then clicks=clicks+1 end end) "
        "t.on('commandStart',function(s,e) started=e.command=='echo ok' end) "
        "t.on('commandEnd',function(s,e) ended=started and e.exit_code==-9 and e.error==nil end) "
        "t.on('bell',function() bell=true end) "
        "t.on('notification',function(s,e) if e.title=='job' then notice=e.body=='done' s:send('Y') "
        "elseif e.title=='suppressed' then s:send('X') "
        "else joined=notice and e.title=='build' and e.app_name=='工具' and e.body=='中文' end end) "
        "t.command.create('test.input',function() t.session.current():send(not ended and '!' or not bell and 'B' "
        "or not notice and 'N' or not joined and 'K' or clicks~=1 and 'C' or 'J') end) "
        "t.keymap.set('Shift+Control+j','test.input') "
        "t.on('reload',function(s,e) s:select_block(10,0,8,0) local selected=s:selection() s:select() "
        "if e.type=='reload' and e.cols>0 and e.rows>0 and selected=='dir' and s:text():find('dir/file:abc',1,true) "
        "and s:selection()==nil then s:send(s:text('output')) else s:send('!') end end) return c",f)>=0;
    return !fclose(f) && ok;
}

static bool has_app_id(HWND target,const wchar_t *want)
{
    IPropertyStore *store=NULL;
    PROPVARIANT id={0};
    if (FAILED(SHGetPropertyStoreForWindow(target,&IID_IPropertyStore,(void **)&store))) return false;
    bool ok=SUCCEEDED(store->lpVtbl->GetValue(store,&window_app_id_key,&id)) &&
            (want ? id.vt==VT_LPWSTR && !wcscmp(id.pwszVal,want) : id.vt==VT_EMPTY);
    PropVariantClear(&id);
    store->lpVtbl->Release(store);
    return ok;
}

static bool independent_app_ids(void)
{
    HWND first=CreateWindowExW(0,L"STATIC",L"first",WS_OVERLAPPEDWINDOW,0,0,240,126,NULL,NULL,NULL,NULL);
    HWND second=CreateWindowExW(0,L"STATIC",L"second",WS_OVERLAPPEDWINDOW,0,0,240,126,NULL,NULL,NULL,NULL);
    bool ok=first && second && set_window_app_id(first,"Termen.First") &&
        set_window_app_id(second,"Termen.Second") && has_app_id(first,L"Termen.First") &&
        set_window_app_id(first,"Termen.Updated") && has_app_id(first,L"Termen.Updated") &&
        set_window_app_id(first,"") && has_app_id(first,NULL) && has_app_id(second,L"Termen.Second");
    if (first) { set_window_app_id(first,""); DestroyWindow(first); }
    if (second) { set_window_app_id(second,""); DestroyWindow(second); }
    return ok;
}

static int child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD n;
    const char start[] = "\033]176;\a\033]7;file:///C:/\a\033]22;pointer\a\033[?1049h\033]11;?\a\033[?996n\033[?2031h\033[H\033[41m    \033[0m\033[1;9Hdir/file:abc\033[1;5H\033[?25h\033[0 q\033]2;WheelReady\a";
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 10;
    char queries[16384], expected[16384], actual[16384];
    int q=0, length=0;
    for (unsigned i=0;i<256;++i) {
        unsigned rgb=i==1 ? 0xe06c75 : standalone_color(i);
        q+=snprintf(queries+q,sizeof queries-q,"\033]4;%u;?\033\\",i);
        length+=snprintf(expected+length,sizeof expected-length,"\033]4;%u;rgb:%04x/%04x/%04x\033\\",i,
                         (rgb>>16)*257,((rgb>>8)&255)*257,(rgb&255)*257);
    }
    if (!WriteFile(out,queries,q,&n,NULL) || n!=(DWORD)q) return 33;
    for (int used=0;used<length;used+=(int)n) {
        if (!ReadFile(in,actual+used,length-used,&n,NULL) || !n) return 34;
        if (memcmp(actual+used,expected+used,n)) return 35;
    }
    const char caps[]="\033]99;p=?;\a";
    const char prefix[]="\033]99;i=0:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible";
    const char suffix[]=":u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\a";
    length=snprintf(expected,sizeof expected,"%s,always%s",prefix,suffix);
    if (!WriteFile(out,caps,sizeof caps-1,&n,NULL)) return 84;
    for (int used=0;used<length;used+=(int)n) {
        if (!ReadFile(in,actual+used,length-used,&n,NULL) || !n) return 85;
        if (memcmp(actual+used,expected+used,n)) return 86;
    }
    const char visibility[]="\033[?998n\033[?2033h\033[?2033l";
    if (!WriteFile(out,visibility,sizeof visibility-1,&n,NULL)) return 41;
    for (const wchar_t *p=L"\033[?999;2n\033[?999;2n";*p;++p) {
        wchar_t byte;
        if (!ReadConsoleW(in,&byte,1,&n,NULL) || n!=1 || byte!=*p) return 42;
    }
    const char notices[]="\033]777;notify;job;done\a\033]9;suppressed\a"
                         "\033]99;i=other:p=close;\a\033]99;i=before:p=alive;\a";
    wchar_t received;
    if (!WriteFile(out,notices,sizeof notices-1,&n,NULL)) return 36;
    for (const wchar_t *p=L"\033]99;i=before:p=alive;0\033\\Y";*p;++p)
        if (!ReadConsoleW(in,&received,1,&n,NULL) || n!=1 || received!=*p) return 36;
    const char probe[]="\033]99;i=probe:p=alive;\a";
    if (!WriteFile(out,probe,sizeof probe-1,&n,NULL)) return 37;
    for (const wchar_t *p=L"\033]99;i=probe:p=alive;0\033\\";*p;++p)
        if (!ReadConsoleW(in,&received,1,&n,NULL) || n!=1 || received!=*p) return 38;
    // Exceed both 128 controls and 8192 total identifier bytes in one write.
    q=length=0;
    for (unsigned i=0;i<150;++i) {
        q+=snprintf(queries+q,sizeof queries-q,"\033]99;i=%064u:p=alive;\a",i);
        length+=snprintf(expected+length,sizeof expected-length,"\033]99;i=%064u:p=alive;0\033\\",i);
        if (i%30==0) {
            q+=snprintf(queries+q,sizeof queries-q,"\033[?996n");
            length+=snprintf(expected+length,sizeof expected-length,"\033[?997;1n");
        }
    }
    if (!WriteFile(out,queries,q,&n,NULL) || n!=(DWORD)q) return 81;
    for (int used=0;used<length;used+=(int)n) {
        if (!ReadFile(in,actual+used,length-used,&n,NULL) || !n) return 82;
        if (memcmp(actual+used,expected+used,n)) return 83;
    }
    const char missing[]="\033]2;PipeMissing\a";
    if (!WriteFile(out,missing,sizeof missing-1,&n,NULL) ||
        !ReadConsoleW(in,&received,1,&n,NULL) || n!=1 || received!='k') return 46;
    const char unavailable[]="\033[?1049hprivate\033]2;PipeUnavailable\a";
    if (!WriteFile(out,unavailable,sizeof unavailable-1,&n,NULL)) return 43;
    for (const wchar_t *p=L"\033OQ";*p;++p)
        if (!ReadConsoleW(in,&received,1,&n,NULL) || n!=1 || received!=*p) return 44;
    const char restore[]="\033[?1049l";
    if (!WriteFile(out,restore,sizeof restore-1,&n,NULL)) return 45;
    Sleep(1050);
    char history[2048];
    int len=snprintf(history,sizeof history,"\033]4;3;#17ac59;12;#1683ac\a");
    for (int i=1;i<=28;++i)
        len+=snprintf(history+len,sizeof history-len,"%s%s\033[48;2;%d;80;90m    \033[0m%d",
                      i==1 ? "\033[H" : "\r\n",i==3 ? "\033[5;4;38;2;120;160;201m" : i==4 ? "\033]133;A\a" : "",i+20,i);
    len+=snprintf(history+len,sizeof history-len,PIPE_MARK "\033]7;file:///C:/\a\033]2;PipeReady\a");
    if (!WriteFile(out,history,len,&n,NULL) || !ReadConsoleW(in,&received,1,&n,NULL) ||
        n!=1 || received!='~') return 39;
    len=snprintf(history,sizeof history,"\033[12;1Hhttps://termen.invalid\033[6;1H\033[2K" GESTURE_FIRST
                  "\033[7;1H\033[2K" GESTURE_SECOND
                  "\033[8;1H\033[2K" GESTURE_SIZED
                  "\033[9;1H\033[2K" GESTURE_EMBEDDED "\033]176;Termen.Override\a\033]2;HistoryReady\a");
    wchar_t ack;
    if (!WriteFile(out,history,len,&n,NULL) || !ReadConsoleW(in,&ack,1,&n,NULL) ||
        n!=1 || ack!='!' || !WriteFile(out,start,sizeof start-1,&n,NULL)) return 11;
    const wchar_t *expect[] = {L"\033]11;rgb:2828/2c2c/3434\a\033[?997;1n?\033[?997;2n.",L"X\033[A.",L"\033[A\033[A.",L"X.",L"X\033[A\033[A."};
    const char blink[]="\033[1;7H\033[5;38;2;0;255;0mX\033[0m\033[1;6H";
    SHORT width[5]={0};
    for (int i=0;i<5;++i) {
        for (const wchar_t *p=expect[i];*p;++p) {
            wchar_t ch;
            if (!ReadConsoleW(in,&ch,1,&n,NULL) || n != 1 || ch != *p) return 20+i;
            if (ch=='?' && p[1]=='\033') {
                if (!WriteFile(out,"\033[1;5H",6,&n,NULL) ||
                    !ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!='+' ||
                    !WriteFile(out,blink,sizeof blink-1,&n,NULL) ||
                    !ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!='>' ||
                    !WriteFile(out,"\033[D",3,&n,NULL) ||
                    !ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=':') return 32;
                const char update[]="\033[2;1H\033]133;C;cmdline_url=echo%20ok\aX\033]133;D;-9\a\a" RED_UPLOAD "\033]99;i=n:g=red:a=-focus,report:c=1:d=0:f=5bel5YW3;build\a\033]99;i=n:p=body:e=1;5Lit5paH\a\033[1;5H";
                if (!WriteFile(out,update,sizeof update-1,&n,NULL)) return 32;
                const wchar_t clicked[]=L"\033]99;i=n;\033\\\033]99;i=n:p=close;\033\\";
                for (size_t j=0;j<ARRAYSIZE(clicked)-1;++j)
                    if (!ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=clicked[j]) return 39;
                const char after[]="\033]99;p=alive;\033\\";
                if (!WriteFile(out,after,sizeof after-1,&n,NULL)) return 40;
                const wchar_t bound[]=L"\033]99;i=0:p=alive;\033\\中文\0\033[AJ";
                for (size_t j=0;j<ARRAYSIZE(bound)-1;++j) {
                    if (!ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=bound[j]) return (int)((j+1)*65536+ch);
                }
            }
        }
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (!GetConsoleScreenBufferInfo(out,&info)) return 30;
        width[i]=info.dwSize.X;
    }
    length=snprintf(expected,sizeof expected,"%s%s",prefix,suffix);
    if (!WriteFile(out,caps,sizeof caps-1,&n,NULL)) return 87;
    for (int used=0;used<length;used+=(int)n) {
        if (!ReadFile(in,actual+used,length-used,&n,NULL) || !n) return 88;
        if (memcmp(actual+used,expected+used,n)) return 89;
    }
    return width[0] == width[1] && width[1] == width[2] && width[3] > width[0] && width[4] < width[3] ? 0 : 31;
}

static BOOL CALLBACK locate(HWND h, LPARAM unused)
{
    (void)unused;
    wchar_t name[64];
    if (GetClassNameW(h,name,64) && !wcscmp(name,L"TermenCGui")) {
        window=h;
        return FALSE;
    }
    return TRUE;
}

static int text_phase(HWND view,HDC copy,int height,COLORREF expected,int timeout)
{
    ULONGLONG start=GetTickCount64();
    do {
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        for (int y=0;y<height;++y)
            if (GetPixel(copy,1,y)==expected) return 1;
        Sleep(15);
    } while (GetTickCount64()-start<(ULONGLONG)timeout);
    fprintf(stderr,"missing text phase %lx\n",(unsigned long)expected);
    return 0;
}

static int wait_edge(HWND view,HDC copy,COLORREF expected)
{
    ULONGLONG start=GetTickCount64();
    do {
        MSG msg;
        if (GetCapture()!=view) {
            fprintf(stderr,"edge scroll lost capture after %llu ms\n",GetTickCount64()-start);
            return 0;
        }
        while (PeekMessageW(&msg,view,WM_TIMER,WM_TIMER,PM_REMOVE)) DispatchMessageW(&msg);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        if (GetPixel(copy,1,1)==expected) return 1;
        Sleep(5);
    } while (GetTickCount64()-start<800);
    fprintf(stderr,"edge expected=%lx actual=%lx\n",expected,GetPixel(copy,1,1));
    return 0;
}

bool probe_selection_dragging(const termole_cview *view);
bool probe_primary_matches(const termole_cview *view,const char *expected);

static int gesture_probe(HWND hwnd,int cw,int ch)
{
    termole_cview *view=(termole_cview*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    for (size_t i=0;i<ARRAYSIZE(gestures);++i) {
        const struct selection_gesture *g=&gestures[i];
        LPARAM at=MAKELPARAM(g->x*cw+1,(5+g->y)*ch+1);
        WPARAM mods=g->ctrl ? MK_CONTROL : 0;
        WPARAM held=mods|(g->right ? MK_RBUTTON : MK_LBUTTON);
        if (!g->right) {
            SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(25*cw,1));
            SendMessageW(hwnd,WM_LBUTTONUP,0,MAKELPARAM(25*cw,1));
        }
        for (int j=0;j<g->count;++j) {
            SendMessageW(hwnd,g->right ? WM_RBUTTONDOWN : j%2 ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN,held,at);
            if (j==g->count-1 && (g->end_x!=g->x || g->end_y!=g->y)) {
                at=MAKELPARAM(g->end_x*cw+1,(5+g->end_y)*ch+1);
                SendMessageW(hwnd,WM_MOUSEMOVE,held,at);
            }
            SendMessageW(hwnd,g->right ? WM_RBUTTONUP : WM_LBUTTONUP,mods,at);
            if (GetCapture()==hwnd || probe_selection_dragging(view)) return 0;
        }
        char *text=NULL;
        size_t len=0;
        int ok=termole_cview_get_selection_text(view,&text,&len)==TERMOLE_STATUS_OK &&
            len==strlen(g->expected) && !memcmp(text,g->expected,len);
        if (ok && !probe_primary_matches(view,g->expected)) {
            fprintf(stderr,"gesture %zu primary selection mismatch\n",i);
            termole_free(text);
            return 0;
        }
        if (!ok) fprintf(stderr,"gesture %zu got [%.*s] expected [%s]\n",i,(int)len,text ? text : "",g->expected);
        termole_free(text);
        if (!ok) return 0;
    }
    return 1;
}

static int overlay_key(termole_cview *cv, HWND view, WPARAM key, int modified)
{
    BYTE keys[256]={0};
    if (modified) keys[VK_CONTROL]=keys[VK_SHIFT]=0x80;
    SetKeyboardState(keys);
    MSG msg={view,WM_KEYDOWN,key,1};
    int handled=termole_cview_filter_key(cv,&msg);
    msg.message=WM_KEYUP;
    termole_cview_filter_key(cv,&msg);
    return handled;
}

static int history_probe(HWND view)
{
    RECT r;
    GetClientRect(view,&r);
    HDC dc=GetDC(view), copy=CreateCompatibleDC(dc);
    HBITMAP image=CreateCompatibleBitmap(dc,r.right,r.bottom);
    HGDIOBJ old=SelectObject(copy,image);
    int ok=1;
    int dynamic=getenv("TERMOLE_TEST_OSC_OVERLAYS")!=NULL;
    COLORREF indicator=dynamic ? RGB(22,131,172) : RGB(255,0,255);
    const int delta[]={0,39,1,120,-120,120,-120};
    const int row[]={5,5,4,3,5,3,5};
    for (int i=0;i<7;++i) {
        if (delta[i]) SendMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(0,delta[i]),0);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        int indicator_y=-1;
        for (int y=0;y<r.bottom;++y) {
            if (GetPixel(copy,r.right-4,y)==indicator) {indicator_y=y;break;}
        }
        if ((row[i]==5 && indicator_y!=-1) || (row[i]==3 && (indicator_y<0 || indicator_y>r.bottom/4)) ||
            (row[i]==4 && indicator_y<r.bottom/3)) {
            fprintf(stderr,"indicator step %d y=%d\n",i,indicator_y);
            ok=0;
        }
        if (row[i]==3) {
            if (!text_phase(view,copy,r.bottom/24,RGB(120,160,201),100) ||
                !text_phase(view,copy,r.bottom/24,RGB(80,106,134),850)) ok=0;
        }
        COLORREF pixel=GetPixel(copy,1,1);
        if (pixel!=RGB(row[i]+20,80,90)) {
            fprintf(stderr,"history step %d top=%lu expected=%d\n",i,(unsigned long)GetRValue(pixel),row[i]+20);
            ok=0;
        }
    }
    const int cw=r.right/80,ch=r.bottom/24;
    BYTE saved[256],shift[256]={0};
    GetKeyboardState(saved);
    shift[VK_SHIFT]=0x80;
    SetKeyboardState(shift);
    termole_cview *cv=(termole_cview*)GetWindowLongPtrW(view,GWLP_USERDATA);
    for (int i=0;i<2;++i) {
        MSG msg={0};
        msg.hwnd=view;
        msg.message=WM_KEYDOWN;
        msg.wParam=i ? VK_NEXT : VK_PRIOR;
        msg.lParam=(1L<<24)|1;
        if (!termole_cview_filter_key(cv,&msg)) ok=0;
        msg.message=WM_KEYUP;
        if (!termole_cview_filter_key(cv,&msg)) ok=0;
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        if (GetPixel(copy,1,1)!=RGB((i ? 25 : 23),80,90)) ok=0;
    }
    shift[VK_CONTROL]=0x80;
    SetKeyboardState(shift);
    for (int i=0;i<2;++i) {
        MSG msg={view,WM_KEYDOWN,i ? 'X' : 'Z',1};
        if (!termole_cview_filter_key(cv,&msg)) ok=0;
        msg.message=WM_KEYUP;
        if (!termole_cview_filter_key(cv,&msg)) ok=0;
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        if (GetPixel(copy,1,1)!=RGB((i ? 25 : 24),80,90)) {
            fprintf(stderr,"prompt step %d top=%lu\n",i,(unsigned long)GetRValue(GetPixel(copy,1,1)));
            ok=0;
        }
    }
    for (int link=0;link<2;++link) {
        COLORREF expected=dynamic ? RGB(23,172,89) : link ? RGB(246,201,130) : RGB(64,80,96);
        if (!overlay_key(cv,view,link ? 'O' : 'R',1)) ok=0;
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF actual=link ? GetPixel(copy,0,11*ch) : GetPixel(copy,r.right-1,r.bottom-1);
        if (actual!=expected) {
            fprintf(stderr,"overlay %d pixel %lx expected %lx\n",link,(long)actual,(long)expected);
            ok=0;
        }
        if (!overlay_key(cv,view,VK_ESCAPE,0)) ok=0;
    }
    SetKeyboardState(saved);
    if (!gesture_probe(view,cw,ch)) ok=0;
    SendMessageW(view,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(cw+1,1));
    SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(cw+1,1));
    SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    for (int x=0;x<5;++x) {
        if ((GetPixel(copy,x*cw+1,1)==RGB(38,91,152))!=(x<4)) {
            fprintf(stderr,"double click mismatch at %d\n",x);
            ok=0;
        }
    }
    for (int count=3;count<=4;++count) {
        SendMessageW(view,count==3 ? WM_LBUTTONDOWN : WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(cw+1,1));
        SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(cw+1,1));
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        if (GetPixel(copy,12*cw,1)!=RGB(38,91,152)) ok=0;
    }
    SendMessageW(view,WM_LBUTTONDOWN,MK_CONTROL|MK_LBUTTON,MAKELPARAM(2*cw+1,ch+1));
    SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(cw+1,1));
    SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    for (int y=0;y<2;++y) for (int x=0;x<4;++x) {
        COLORREF expected=(x==1 || x==2) ? RGB(38,91,152) : RGB(25+y,80,90);
        if (GetPixel(copy,x*cw+1,y*ch+1)!=expected) {
            fprintf(stderr,"block mismatch at %d,%d\n",x,y);
            ok=0;
        }
    }
    SendMessageW(view,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(1,2*ch+1));
    SendMessageW(view,WM_RBUTTONUP,0,MAKELPARAM(1,2*ch+1));
    SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    for (int y=0;y<3;++y) for (int x=0;x<4;++x) {
        COLORREF expected=x<3 ? RGB(38,91,152) : RGB(25+y,80,90);
        if (GetPixel(copy,x*cw+1,y*ch+1)!=expected) {
            fprintf(stderr,"extension mismatch at %d,%d\n",x,y);
            ok=0;
        }
    }
    SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(1,1));
    SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(1,1));
    SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(2*cw+1,1));
    SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(2*cw+1,-1));
    if (!wait_edge(view,copy,RGB(23,80,90))) ok=0;
    SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(2*cw+1,r.bottom));
    if (!wait_edge(view,copy,RGB(25,80,90))) ok=0;
    SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(2*cw+1,r.bottom));
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    return ok;
}

static int beam_visible(HWND view, HDC copy, int x)
{
    SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    COLORREF left = GetPixel(copy,x,2);
    if (GetPixel(copy,x+1,2) != steps[0].background) return -1;
    return left == RGB(255,255,255) ? 1 : left == steps[0].background ? 0 : -1;
}

static int green_ink(HDC copy,int cw)
{
    int peak=0;
    for (int y=0;y<2*cw;y++) for (int x=6*cw;x<7*cw;x++) {
        COLORREF pixel=GetPixel(copy,x,y);
        int green=GetGValue(pixel);
        if (green>peak && GetRValue(pixel)<40) peak=green;
    }
    return peak;
}

static int focus_probe(HWND view, HDC copy, int x)
{
    SetFocus(NULL);
    if (GetFocus() || beam_visible(view,copy,x)!=1) return 0;
    SetFocus(view);
    if (GetFocus()!=view || beam_visible(view,copy,x)!=1) return 0;
    ULONGLONG start=GetTickCount64();
    int visible;
    do {
        Sleep(15);
        visible=beam_visible(view,copy,x);
    } while (visible==1 && GetTickCount64()-start<900);
    ULONGLONG elapsed=GetTickCount64()-start;
    fprintf(stderr,"blink hidden=%d after %llu ms\n",visible==0,(unsigned long long)elapsed);
    if (visible!=0 || elapsed<250) return 0;
    if (!pointer_visible || last_cursor!=LoadCursorW(NULL,IDC_HAND)) return 0;
    termole_cview *cv=(termole_cview*)GetWindowLongPtrW(view,GWLP_USERDATA);
    for (unsigned shape=0;shape<TERMOLE_POINTER_COUNT;shape++) {
        termole_cview_set_pointer(cv,shape);
        if (!last_cursor) return 0;
    }
    termole_cview_set_pointer(cv,TERMOLE_POINTER_HAND);
    SendMessageW(view,WM_CHAR,'?',1);
    if (pointer_visible) return 0;
    SendMessageW(view,WM_SETCURSOR,(WPARAM)view,MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
    SendMessageW(view,WM_MOUSEMOVE,0,MAKELPARAM(pointer_x,5));
    if (pointer_visible) return 0;
    ++pointer_x;
    SendMessageW(view,WM_MOUSEMOVE,0,MAKELPARAM(pointer_x,5));
    if (!pointer_visible || last_cursor!=LoadCursorW(NULL,IDC_HAND)) return 0;
    start=GetTickCount64();
    do {
        Sleep(10);
        visible=beam_visible(view,copy,x);
    } while (!visible && GetTickCount64()-start<180);
    fprintf(stderr,"after output visible=%d after %llu ms\n",visible,
            (unsigned long long)(GetTickCount64()-start));
    if (visible!=1 || GetTickCount64()-start>=220) return 0;
    /* Start the two clocks together. The beam hides at 300 ms, ink dims
       at 500 ms, and cursor-only output must not brighten the ink. */
    SendMessageW(view,WM_CHAR,'+',1);
    start=GetTickCount64();
    do {
        Sleep(5);
        visible=beam_visible(view,copy,x+x/4);
    } while (!visible && GetTickCount64()-start<180);
    if (visible!=1) return 0;
    int bright=green_ink(copy,x/4),dim;
    if (bright<180) return 0;
    do {
        Sleep(10);
        visible=beam_visible(view,copy,x+x/4);
        dim=green_ink(copy,x/4);
    } while (dim==bright && GetTickCount64()-start<800);
    fprintf(stderr,"joint blink bright=%d dim=%d beam=%d\n",bright,dim,visible);
    if (visible!=0 || dim<=0 || dim>=bright) return 0;
    SendMessageW(view,WM_CHAR,'>',1);
    start=GetTickCount64();
    do {
        Sleep(5);
        visible=beam_visible(view,copy,x);
    } while (!visible && GetTickCount64()-start<180);
    fprintf(stderr,"cursor move green=%d beam=%d\n",green_ink(copy,x/4),visible);
    if (visible!=1 || green_ink(copy,x/4)!=dim) return 0;
    SendMessageW(view,WM_CHAR,':',1);
    SetFocus(NULL);
    if (GetFocus() || beam_visible(view,copy,x)!=1) return 0;
    Sleep(350);
    if (beam_visible(view,copy,x)!=1) return 0;
    SetFocus(view);
    return GetFocus()==view && beam_visible(view,copy,x)==1;
}

static COLORREF corner(HWND view, int toggled)
{
    RECT r;
    GetClientRect(view,&r);
    HDC dc = GetDC(view), copy = CreateCompatibleDC(dc);
    HBITMAP image = CreateCompatibleBitmap(dc,r.right,r.bottom);
    HGDIOBJ old = SelectObject(copy,image);
    SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    COLORREF result = GetPixel(copy,r.right-1,r.bottom-1);
    if (toggled) {
        if (GetPixel(copy,1,1) != RGB(40,104,69)) failed = 1;
    } else if (stage <= 2) {
        static int original_width;
        COLORREF expected = stage ? RGB(176,44,73) : RGB(224,108,117);
        int width = 0;
        while (width < r.right && GetPixel(copy,width,1) == expected) ++width;
        if (!stage) {
            original_width = width;
            if (!focus_probe(view,copy,width)) failed=1;
            COLORREF beam = GetPixel(copy,width,2), next = GetPixel(copy,width+1,2);
            fprintf(stderr,"beam=%lx next=%lx\n",(unsigned long)beam,(unsigned long)next);
            if (beam != RGB(255,255,255) || next != steps[0].background) failed = 1;
        }
        fprintf(stderr,"stage %d indexed color=%lx run=%d\n",stage,(unsigned long)GetPixel(copy,0,1),width);
        if (width < 4 || (stage && width <= original_width)) failed = 1;
        const int cw=width/4;
        LPARAM word=MAKELPARAM(9*cw+1,1);
        SendMessageW(view,WM_LBUTTONDBLCLK,MK_LBUTTON,word);
        SendMessageW(view,WM_LBUTTONUP,0,word);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF highlight=stage ? RGB(90,99,116) : RGB(38,91,152);
        if (GetPixel(copy,8*cw+1,1)!=highlight ||
            (GetPixel(copy,18*cw+1,1)==highlight)!=(stage!=0)) {
            fprintf(stderr,"word delimiter mismatch stage=%d width=%d\n",stage,cw);
            failed=1;
        }
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(1,1));
        SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(1,1));
    }
    if (stage) {
        SetFocus(view);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        int x=0;
        while (x<r.right && GetPixel(copy,x,2)!=RGB(255,255,255)) ++x;
        for (int pass=0;pass<3;++pass) {
            SetFocus(pass==1 ? NULL : view);
            SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
            COLORREF bg=steps[stage].background, fg=RGB(255,255,255);
            COLORREF left=GetPixel(copy,x,2), top=GetPixel(copy,x+2,0), center=GetPixel(copy,x+2,2);
            if ((GetFocus()==view)!=(pass!=1) || center!=bg ||
                left!=(pass==1 && stage==4 ? bg : fg) || top!=(pass==1 && stage!=4 ? fg : bg)) {
                fprintf(stderr,"cursor stage=%d pass=%d x=%d left=%lx top=%lx center=%lx\n",
                        stage,pass,x,(unsigned long)left,(unsigned long)top,(unsigned long)center);
                failed=1;
            }
        }
    }
    if (!toggled && stage <= 2) {
        int x = r.right / 2, y = r.bottom / 2;
        LPARAM point = MAKELPARAM(x,y);
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,point);
        SendMessageW(view,WM_LBUTTONUP,0,point);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF click = GetPixel(copy,x,y);
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+80,y));
        SendMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(x+80,y));
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF drag = GetPixel(copy,x,y);
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageW(view,WM_LBUTTONUP,0,point);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF cleared = GetPixel(copy,x,y);
        fprintf(stderr,"click=%06lx drag=%06lx cleared=%06lx (COLORREF)\n",
                (unsigned long)click,(unsigned long)drag,(unsigned long)cleared);
        if (click != result || drag != (stage ? RGB(90,99,116) : RGB(38,91,152)) || cleared != result) failed=1;
    }
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    return result;
}

static void CALLBACK tick(HWND h, UINT msg, UINT_PTR id, DWORD now)
{
    (void)h; (void)msg; (void)now;
    if (!window) EnumThreadWindows(GetCurrentThreadId(),locate,0);
    if (!window || !IsWindow(window)) return;
    if (++ticks > 80) goto fail;
    HWND view = GetWindow(window,GW_CHILD);
    wchar_t title[256];
    GetWindowTextW(window,title,256);
    static int missing_sent;
    if (view && !wcscmp(title,L"PipeMissing")) {
        if (!missing_sent) {
            missing_sent=1;
            termole_cview *cv=(termole_cview*)GetWindowLongPtrW(view,GWLP_USERDATA);
            if (!overlay_key(cv,view,VK_F3,0) || !overlay_key(cv,view,VK_F4,0)) goto fail;
            PostMessageW(view,WM_CHAR,'k',1);
        }
        return;
    }
    static int unavailable_sent;
    if (view && !wcscmp(title,L"PipeUnavailable")) {
        if (!unavailable_sent) {
            unavailable_sent=1;
            BYTE keys[256]={0};
            SetKeyboardState(keys);
            SendMessageW(view,WM_XBUTTONDOWN,MAKEWPARAM(MK_CONTROL|MK_XBUTTON2,XBUTTON2),MAKELPARAM(2,2));
            SendMessageW(view,WM_XBUTTONUP,MAKEWPARAM(MK_CONTROL,XBUTTON2),MAKELPARAM(2,2));
            const int sequence[]={VK_F3,VK_F4,VK_F2};
            for (unsigned i=0;i<ARRAYSIZE(sequence);++i) {
                PostMessageW(view,WM_KEYDOWN,sequence[i],1);
                PostMessageW(view,WM_KEYUP,sequence[i],1);
            }
        }
        return;
    }
    static int next_pipe=-1;
    if (view && !wcscmp(title,L"PipeReady")) {
        termole_cview *cv=(termole_cview*)GetWindowLongPtrW(view,GWLP_USERDATA);
        if (next_pipe<0) {
            if (!termole_cview_select_visible(cv,(int[]){4,22,5,22},0)) goto fail;
            for (int i=0;i<5;i++) {
                if (i==4) {
                    SendMessageW(view,WM_XBUTTONDOWN,MAKEWPARAM(MK_CONTROL|MK_XBUTTON2,XBUTTON2),MAKELPARAM(2,2));
                    SendMessageW(view,WM_XBUTTONUP,MAKEWPARAM(MK_CONTROL,XBUTTON2),MAKELPARAM(2,2));
                } else if (i==2) {
                    WPARAM flags=MAKEWPARAM(MK_CONTROL|MK_XBUTTON1,XBUTTON1);
                    SendMessageW(view,WM_XBUTTONDOWN,flags,MAKELPARAM(2,2));
                    SendMessageW(view,WM_XBUTTONUP,MAKEWPARAM(MK_CONTROL,XBUTTON1),MAKELPARAM(2,2));
                    SendMessageW(view,WM_XBUTTONDBLCLK,flags,MAKELPARAM(2,2));
                    SendMessageW(view,WM_XBUTTONUP,MAKEWPARAM(MK_CONTROL,XBUTTON1),MAKELPARAM(2,2));
                } else if (!overlay_key(cv,view,VK_F1+i,0)) goto fail;
            }
            next_pipe=0;
        }
        while (next_pipe<5 && pipe_received(next_pipe)) next_pipe++;
        if (next_pipe==5) {
            wchar_t original[32];
            if (!GetEnvironmentVariableW(L"TERMOLE_PIPE_CHECK",original,32) || wcscmp(original,L"parent")) goto fail;
            next_pipe++;
            termole_cview_clear_selection(cv);
            SendMessageW(view,WM_CHAR,'~',1);
        }
        return;
    }
    static int history_checked;
    if (view && !history_checked && !wcscmp(title,L"HistoryReady")) {
        if (!has_app_id(window,L"Termen.Override")) return;
        history_checked=1;
        RECT before;
        if (!GetWindowRect(window, &before)) goto fail;
        RECT drag = before;
        drag.left -= 1;
        drag.top += 1;
        if (!SendMessageW(window, WM_SIZING, WMSZ_TOPLEFT, (LPARAM)&drag) ||
            !EqualRect(&drag, &before)) goto fail;
        drag.right += 1;
        drag.bottom += 1;
        if (!SendMessageW(window, WM_SIZING, WMSZ_RIGHT, (LPARAM)&drag) ||
            drag.right != before.right || drag.bottom != before.bottom+1) goto fail;
        if (!SendMessageW(window, WM_SIZING, WMSZ_BOTTOMRIGHT, (LPARAM)&drag) ||
            !EqualRect(&drag, &before)) goto fail;
        if (!history_probe(view)) failed=1;
        SetFocus(view);
        SendMessageW(view,WM_CHAR,'!',1);
        if (pointer_visible) failed=1;
        SetFocus(NULL);
        if (!pointer_visible) failed=1;
        SetFocus(view);
        return;
    }
    if (!view || (!stage && wcscmp(title,steps[0].title))) return;
    static int switched;
    SetKeyboardState(saved);
    int toggled = switched && !stage;
    static int zoom_step;
    static RECT original;
    if (zoom_step && zoom_step<=6) {
        RECT current;
        GetClientRect(view,&current);
        if (zoom_step%2 ? current.bottom<=original.bottom :
            current.bottom!=original.bottom || current.right!=original.right) goto fail;
        zoom_step++;
        if (zoom_step==5 || zoom_step==6) {
            int delta=zoom_step==5 ? WHEEL_DELTA : -WHEEL_DELTA;
            PostMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,delta),0);
            return;
        }
        if (zoom_step<=4) {
            BYTE ctrl[256]={0};
            ctrl[VK_CONTROL]=0x80;
            SetKeyboardState(ctrl);
            int key=zoom_step==2 ? VK_SUBTRACT : zoom_step==3 ? VK_ADD : VK_NUMPAD0;
            PostMessageW(view,WM_KEYDOWN,key,1);
            PostMessageW(view,WM_KEYUP,key,1L<<30);
            return;
        }
    }
    static int waiting_flash,fixed_zoom;
    if (fixed_zoom) {
        RECT current;
        GetClientRect(view,&current);
        if (!EqualRect(&current,&original)) goto fail;
        if (++fixed_zoom<3) return;
    } else if (waiting_flash) {
        RECT bounds;
        GetClientRect(view,&bounds);
        HDC dc=GetDC(view),copy=CreateCompatibleDC(dc);
        HBITMAP image=CreateCompatibleBitmap(dc,bounds.right,bounds.bottom);
        HGDIOBJ old=SelectObject(copy,image);
        SendMessageW(view,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
        COLORREF sample=GetPixel(copy,bounds.right-1,bounds.bottom-1);
        SelectObject(copy,old);
        DeleteObject(image);
        DeleteDC(copy);
        ReleaseDC(view,dc);
        if (sample==RGB(255,136,0)) { waiting_flash=2; return; }
        if (waiting_flash==1 || sample!=steps[0].background) return;
        waiting_flash=0;
        GetClientRect(view,&original);
        BYTE ctrl[256]={0};
        ctrl[VK_CONTROL]=0x80;
        SetKeyboardState(ctrl);
        zoom_step=1;
        PostMessageW(view,WM_KEYDOWN,VK_OEM_PLUS,1);
        PostMessageW(view,WM_KEYUP,VK_OEM_PLUS,1L<<30);
        return;
    } else if (stage || switched || !zoom_step) {
        COLORREF pixel=corner(view,toggled);
        COLORREF expected=toggled ? RGB(247,244,237) : steps[stage].background;
        const wchar_t *want=stage==0 ? L"Termen.Start" : stage<3 ? L"Termen.After" : NULL;
        if (!has_app_id(window,want)) {
            fprintf(stderr,"stage %d wrong window app-id\n",stage);
            failed=1;
        }
        if (wcscmp(title,steps[stage].title) || pixel != expected) {
            fprintf(stderr,"stage %d title=%ls pixel=%lx\n",stage,title,(unsigned long)pixel);
            goto fail;
        }
        if (!stage && !switched) { waiting_flash=1; return; }
    }
    if (!stage && !switched) {
        BYTE chord[256]={0};
        chord[VK_CONTROL]=chord[VK_SHIFT]=0x80;
        SetKeyboardState(chord);
        switched=1;
        PostMessageW(view,WM_KEYDOWN,'N',1);
        PostMessageW(view,WM_KEYUP,'N',1L<<30);
        PostMessageW(view,WM_KEYDOWN,VK_F7,1);
        PostMessageW(view,WM_KEYUP,VK_F7,1L<<30);
        PostMessageW(view,WM_KEYDOWN,'J',1);
        PostMessageW(view,WM_KEYUP,'J',1L<<30);
        PostMessageW(view,WM_KEYDOWN,'T',1);
        PostMessageW(view,WM_KEYDOWN,'T',(1L << 30)|1);
        PostMessageW(view,WM_KEYUP,'T',1L << 30);
        return;
    }
    if (stage>=1 && stage<=3) {
        static RECT enlarged;
        RECT current;
        GetClientRect(view,&current);
        if (stage==1) {
            if (current.right<=original.right || current.bottom<=original.bottom) goto fail;
            enlarged=current;
        } else if (!EqualRect(&current,&enlarged)) goto fail;
    }
    if (stage==4 && !fixed_zoom) {
        GetClientRect(view,&original);
        BYTE ctrl[256]={0};
        ctrl[VK_CONTROL]=ctrl[VK_SHIFT]=0x80;
        SetKeyboardState(ctrl);
        fixed_zoom=1;
        PostMessageW(view,WM_KEYDOWN,VK_OEM_PLUS,1);
        PostMessageW(view,WM_KEYUP,VK_OEM_PLUS,1L<<30);
        return;
    }
    SendMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
    SendMessageW(view,WM_CHAR,'.',1);
    if (++stage == ARRAYSIZE(steps)) {
        KillTimer(NULL,id);
        return;
    }
    BYTE keys[256]={0};
    keys[VK_CONTROL]=keys[VK_SHIFT]=0x80;
    if (!save() || !SetKeyboardState(keys)) goto fail;
    if (stage==1) {
        PostMessageW(view,WM_KEYDOWN,VK_F5,1);
        PostMessageW(view,WM_KEYUP,VK_F5,1L<<30);
    }
    WPARAM reload=stage==1 ? VK_F6 : VK_F5;
    if (!PostMessageW(view,WM_KEYDOWN,reload,1) || !PostMessageW(view,WM_KEYUP,reload,1L<<30)) goto fail;
    return;
fail:
    failed=1;
    KillTimer(NULL,id);
    PostMessageW(window,WM_CLOSE,0,0);
}

static int font_child(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 11;
    DWORD n;
    for (int i=0;i<4;++i) {
        wchar_t ack;
        if (i && (!ReadConsoleW(in,&ack,1,&n,NULL) || n!=1 || ack!='.')) return 12;
        const char *osc=i==0 ? "\033]176;Termen.BeforeReload\a" : i==3 ? "\033]176;\a" : "";
        if (*osc && !WriteFile(out,osc,(DWORD)strlen(osc),&n,NULL)) return 13;
        for (;;) {
            CONSOLE_SCREEN_BUFFER_INFO info;
            if (!GetConsoleScreenBufferInfo(out,&info)) return 14;
            char text[96];
            int len=snprintf(text,sizeof text,"\033]2;Grid%d-%dx%d\a",i,info.dwSize.X,info.dwSize.Y);
            if (!WriteFile(out,text,len,&n,NULL)) return 15;
            if (WaitForSingleObject(in,40)==WAIT_OBJECT_0) {
                INPUT_RECORD record;
                if (!PeekConsoleInputW(in,&record,1,&n) || !n) continue;
                if (record.EventType==KEY_EVENT && record.Event.KeyEvent.bKeyDown) break;
                if (!ReadConsoleInputW(in,&record,1,&n)) return 16;
            }
        }
    }
    return 0;
}

static bool physical_test;
static bool font_file(int size)
{
    FILE *file=_wfopen(path,L"wb");
    if (!file) return false;
    bool points=physical_test && size==18;
    int n=fprintf(file,"return {pad='0x0',dpi_aware=%s,font='TermenMissingFont:pixelsize=16, Consolas:%s=%d',"
        "app_id='Termen.AfterReload',resize_keep_grid=false,resize_delay_ms=0,"
        "font_size_adjustment='2px',initial_window_size_pixels='480x720'}",
        physical_test && !points ? "false" : "true",points ? "size" : "pixelsize",points ? 12 : size);
    return !fclose(file) && n>0;
}

static void CALLBACK font_tick(HWND unused,UINT msg,UINT_PTR timer,DWORD now)
{
    (void)unused; (void)msg; (void)now;
    if (!window) EnumThreadWindows(GetCurrentThreadId(),locate,0);
    if (!window) return;
    HWND view=GetWindow(window,GW_CHILD);
    if (!view) return;
    static RECT original;
    static const int em[]={18,20,16,14};
    RECT client;
    GetClientRect(view,&client);
    if (!stage) original=client;
    if (!EqualRect(&client,&original)) goto fail;
    double expected_em=em[stage];
    if (physical_test) {
        UINT x=0,y=0,system=GetDpiForWindow(window);
        if (FAILED(GetDpiForMonitor(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),MDT_RAW_DPI,&x,&y)) ||
            y<48 || y>960) y=system;
        expected_em=(stage<2 ? 12.0*y/72 : 14.0*system/96)+(stage==1 || stage==2 ? 2 : 0);
    }
    termole_gdi_renderer *font=termole_gdi_create(L"Consolas",expected_em,0);
    if (!font) goto fail;
    int cols=client.right/(int)termole_gdi_cell_width(font);
    int rows=client.bottom/(int)termole_gdi_cell_height(font);
    termole_gdi_destroy(font);
    wchar_t title[128],expected[128];
    GetWindowTextW(window,title,128);
    swprintf(expected,128,L"Grid%d-%dx%d",stage,cols,rows);
    if (wcscmp(title,expected) || !has_app_id(window,stage==3 ? L"Termen.AfterReload" : L"Termen.BeforeReload")) {
        if (++ticks<80) return;
        fprintf(stderr,"expected %ls got %ls or wrong app-id\n",expected,title);
        goto fail;
    }
    fprintf(stderr,"window dpi=%u %gpx %ls\n",GetDpiForWindow(window),expected_em,title);
    if (stage==1 && !font_file(14)) goto fail;
    if (stage<3) {
        BYTE keys[256]={0};
        keys[VK_CONTROL]=0x80;
        if (stage==1) keys[VK_SHIFT]=0x80;
        if (!SetKeyboardState(keys)) goto fail;
        WPARAM key=stage==0 ? VK_OEM_PLUS : stage==1 ? VK_F5 : VK_NUMPAD0;
        PostMessageW(view,WM_KEYDOWN,key,1);
        PostMessageW(view,WM_KEYUP,key,1L<<30);
    }
    if (++stage==4) KillTimer(NULL,timer);
    PostMessageW(view,WM_CHAR,'.',1);
    return;
fail:
    failed=1;
    KillTimer(NULL,timer);
    PostMessageW(window,WM_CLOSE,0,0);
}

int main(int argc, char **argv)
{
    if (argc==2 && !strcmp(argv[1],"tray-focus")) return tray_activation(1) ? 0 : 93;
    if (argc==2 && !strcmp(argv[1],"tray-shell")) return tray_shell(0) ? 0 : 93;
    if (argc==2 && !strcmp(argv[1],"tray-click")) return tray_shell(1) ? 0 : 93;
    if (argc==3 && !strcmp(argv[1],"pipe-sink")) {
        wchar_t name[MAX_PATH+8];
        if (!GetEnvironmentVariableW(L"TERMOLE_TEST_CONFIG",path,MAX_PATH)) return 8;
        char counter[96];
        if (!GetEnvironmentVariableA("TERMOLE_PIPE_COUNTER",counter,sizeof counter)) return 11;
        HANDLE runs=OpenSemaphoreA(SEMAPHORE_MODIFY_STATE,FALSE,counter);
        if (!runs || !ReleaseSemaphore(runs,1,NULL)) return 12;
        CloseHandle(runs);
        wchar_t cwd[MAX_PATH],value[64];
        if (!GetCurrentDirectoryW(MAX_PATH,cwd) || wcscmp(cwd,L"C:\\") ||
            !GetEnvironmentVariableW(L"TERMOLE_PIPE_CHECK",value,64) || wcscmp(value,L"中文=ok")) return 10;
        swprintf(name,MAX_PATH+8,L"%ls.%d",path,atoi(argv[2]));
        _setmode(_fileno(stdin),_O_BINARY);
        char data[512];
        size_t count=fread(data,1,sizeof data,stdin);
        FILE *file=_wfopen(name,L"wb");
        if (!file || fwrite(data,1,count,file)!=count || fclose(file)) return 9;
        return 7;
    }
    if (argc>1 && !strcmp(argv[1],"--config")) {
        int count=0;
        wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
        char name[96];
        wchar_t expected[MAX_PATH];
        if (!GetEnvironmentVariableW(L"TERMOLE_TEST_CONFIG",expected,MAX_PATH) ||
            !args || count!=5 || wcscmp(args[2],expected) || !wcschr(args[2],L' ') ||
            wcscmp(args[3],L"-D") ||
            wcscmp(args[4],L"C:\\") || !GetEnvironmentVariableA("TERMOLE_TEST_NEW",name,sizeof name)) return 95;
        LocalFree(args);
        HANDLE ready=OpenSemaphoreA(SEMAPHORE_MODIFY_STATE,FALSE,name);
        if (!ready) return 96;
        BOOL sent=ReleaseSemaphore(ready,1,NULL);
        CloseHandle(ready);
        return sent ? 0 : 97;
    }
    if (argc==4 && !strcmp(argv[1],"bell-probe") && !strcmp(argv[3],"two words")) {
        HANDLE signal=OpenSemaphoreA(SEMAPHORE_MODIFY_STATE,FALSE,argv[2]);
        if (!signal) return 90;
        BOOL sent=ReleaseSemaphore(signal,1,NULL);
        CloseHandle(signal);
        return sent ? 0 : 91;
    }
    if (argc==2 && !strcmp(argv[1],"font-child")) return font_child();
    if (argc == 2 && !strcmp(argv[1],"child")) return child();
    if (!isolate_test_desktop()) return 99;
    wchar_t dir[MAX_PATH], exe[MAX_PATH];
    if (!GetModuleFileNameW(NULL,exe,MAX_PATH) || !GetTempPathW(MAX_PATH,dir) ||
        !GetTempFileNameW(dir,L"t l",0,path) || !SetEnvironmentVariableW(L"TERMOLE_TEST_CONFIG",path) ||
        !SetEnvironmentVariableW(L"TERMOLE_PIPE_CHECK",L"parent")) return 2;
    window_settings settings={0};
    termole_cgui_options options = {.session=TERMOLE_SESSION_OPTIONS_INIT};
    physical_test=argc==2 && !strcmp(argv[1],"physical-reload");
    if (physical_test || (argc==2 && !strcmp(argv[1],"font-reload"))) {
        if (!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return 98;
        const wchar_t *child_args[]={L"font-child"};
        settings.path=path;
        options.session.program=exe;
        options.session.arguments=child_args;
        options.session.argument_count=1;
        int result=1;
        if (font_file(18) && config_prepare_live(path,NULL,NULL,&settings.config,NULL,&settings.host) &&
            GetKeyboardState(saved)) {
            options.font=L"TermenMissingFont,Consolas";
            options.font_size=settings.config.pixels;
            UINT_PTR timer=SetTimer(NULL,0,80,font_tick);
            if (timer) {
                result=termole_cgui_run(GetModuleHandleW(NULL),&settings,&options,SW_HIDE);
                KillTimer(NULL,timer);
                SetKeyboardState(saved);
            }
        }
        script_close(settings.host);
        DeleteFileW(path);
        return result || failed || stage!=4;
    }
    const wchar_t *args[]={L"child"};
    termole_notification labels={.button_count=2,.labels="A&B\0打开",.label_offsets={0,4}};
    HMENU menu=tray_menu(&labels);
    wchar_t text[32];
    if (!menu || GetMenuItemCount(menu)!=2 || GetMenuItemID(menu,1)!=2 ||
        GetMenuStringW(menu,1,text,ARRAYSIZE(text),MF_BYCOMMAND)!=4 || wcscmp(text,L"A&&B")) return 92;
    DestroyMenu(menu);
    if (!independent_app_ids()) return 94;
    if (!tray_pixels() || !tray_sounds() || !tray_lifetime() || !tray_activation(0)) return 93;
    options.notify_icon=tray_probe;
    settings.path=path;
    options.session.program=exe;
    options.session.arguments=args;
    options.session.argument_count=1;
    int result=3;
    if (!WideCharToMultiByte(CP_UTF8,0,exe,-1,bell_exe,sizeof bell_exe,NULL,NULL)) return 6;
    snprintf(bell_name,sizeof bell_name,"TermenBellProbe-%lu",(unsigned long)GetCurrentProcessId());
    HANDLE signal=CreateSemaphoreA(NULL,0,8,bell_name);
    if (!signal || GetLastError()==ERROR_ALREADY_EXISTS) return 7;
    char counter[96];
    snprintf(counter,sizeof counter,"TermenPipeCount-%lu",(unsigned long)GetCurrentProcessId());
    HANDLE runs=CreateSemaphoreA(NULL,0,32,counter);
    if (!runs || GetLastError()==ERROR_ALREADY_EXISTS || !SetEnvironmentVariableA("TERMOLE_PIPE_COUNTER",counter)) return 98;
    char spawn_name[96];
    snprintf(spawn_name,sizeof spawn_name,"TermenSpawn-%lu",(unsigned long)GetCurrentProcessId());
    HANDLE spawned=CreateSemaphoreA(NULL,0,8,spawn_name);
    if (!spawned || GetLastError()==ERROR_ALREADY_EXISTS || !SetEnvironmentVariableA("TERMOLE_TEST_NEW",spawn_name)) return 94;
    if (save() && config_prepare_live(path,NULL,NULL,&settings.config,NULL,&settings.host) && GetKeyboardState(saved)) {
        UINT_PTR timer=SetTimer(NULL,0,80,tick);
        if (timer) {
            result=termole_cgui_run(GetModuleHandleW(NULL),&settings,&options,SW_HIDE);
            KillTimer(NULL,timer);
            SetKeyboardState(saved);
        }
    }
    if (WaitForSingleObject(signal,1000)!=WAIT_OBJECT_0 || WaitForSingleObject(signal,0)!=WAIT_TIMEOUT) {
        fputs("bell probe did not run exactly once\n",stderr);
        failed=1;
    }
    CloseHandle(signal);
    if (WaitForSingleObject(spawned,1000)!=WAIT_OBJECT_0 || WaitForSingleObject(spawned,0)!=WAIT_TIMEOUT) {
        fputs("new terminal argument probe failed\n",stderr);
        failed=1;
    }
    CloseHandle(spawned);
    int run_count=0;
    while (WaitForSingleObject(runs,0)==WAIT_OBJECT_0) ++run_count;
    CloseHandle(runs);
    if (run_count!=5) { fprintf(stderr,"expected five pipe receivers, got %d\n",run_count); failed=1; }
    if (adds!=2 || deletes!=2) {
        fprintf(stderr,"tray add=%u delete=%u\n",adds,deletes);
        failed=1;
    }
    script_close(settings.host);
    DeleteFileW(path);
    fprintf(stderr,"Windows reload stage=%d exit=%d failed=%d\n",stage,result,failed);
    return result || failed || stage != ARRAYSIZE(steps);
}
