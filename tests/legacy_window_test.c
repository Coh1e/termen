#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include "legacy_window.h"
#include "windows_input_desktop.h"
#include <string.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while(0)

typedef struct { DWORD pid; HWND window; } probe;
static BOOL CALLBACK locate(HWND hwnd,LPARAM data)
{
    probe *p=(probe *)data;
    DWORD pid;
    GetWindowThreadProcessId(hwnd,&pid);
    wchar_t cls[64];
    if (pid!=p->pid || !IsWindowVisible(hwnd) ||
        !GetClassNameW(hwnd,cls,64) || wcscmp(cls,L"TermoleCGui")) return TRUE;
    p->window=hwnd;
    return FALSE;
}

static bool rendered(HWND window)
{
    RECT r;
    if (!GetClientRect(window,&r) || r.right<200 || r.bottom<100) return false;
    HDC screen=GetDC(window),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);
    HGDIOBJ saved=SelectObject(dc,bitmap);
    int ink=0;
    if (PrintWindow(window,dc,PW_CLIENTONLY|PW_RENDERFULLCONTENT)) {
        // Sample only the client. A title bar or a white background alone must not pass.
        COLORREF bg=GetPixel(dc,r.right/2,r.bottom/2);
        if (bg==RGB(255,255,255))
            for (int y=0;y<80;++y) for (int x=0;x<r.right/2;++x)
                if (GetRValue(GetPixel(dc,x,y))<128) ++ink;
    }
    SelectObject(dc,saved);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(window,screen);
    return ink>100;
}

// Exercise the installed GUI route without choosing an item on the shared clipboard.
static int popup_probe(const wchar_t *exe)
{
    CHECK(isolate_test_desktop());
    wchar_t line[]=L"termole --gui --config=plugins.toml -- cmd.exe /d /q /c \"echo PLUGIN-MENU-SELECTION-PROBE & ping -n 10 127.0.0.1 >nul\"";
    STARTUPINFOW startup={.cb=sizeof startup,.lpDesktop=desktop_name};
    PROCESS_INFORMATION process;
    CHECK(CreateProcessW(exe,line,NULL,NULL,FALSE,0,NULL,NULL,&startup,&process));
    CloseHandle(process.hThread);
    probe p={process.dwProcessId,NULL};
    bool opened=false;
    HWND view=NULL;
    for (int i=0;i<80 && WaitForSingleObject(process.hProcess,50)==WAIT_TIMEOUT;++i) {
        if (!p.window) EnumWindows(locate,(LPARAM)&p);
        if (!p.window) continue;
        view=FindWindowExW(p.window,NULL,L"TermoleViewWindow",NULL);
        if (!view) continue;
        GUITHREADINFO info={.cbSize=sizeof info};
        if (GetGUIThreadInfo(GetWindowThreadProcessId(view,NULL),&info) &&
            (info.flags&GUI_INMENUMODE) && info.hwndMenuOwner==view) {
            opened=true;
            PostMessageW(view,WM_CANCELMODE,0,0);
            break;
        }
        if (i%6) continue;
        PostMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,8));
        PostMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(160,8));
        PostMessageW(view,WM_LBUTTONUP,0,MAKELPARAM(160,8));
        PostMessageW(view,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(40,8));
        PostMessageW(view,WM_RBUTTONUP,0,MAKELPARAM(40,8));
    }
    if (view) PostMessageW(view,WM_CANCELMODE,0,0);
    if (p.window) PostMessageW(p.window,WM_CLOSE,0,0);
    bool closed=WaitForSingleObject(process.hProcess,3000)==WAIT_OBJECT_0;
    if (!closed) TerminateProcess(process.hProcess,1);
    CloseHandle(process.hProcess);
    CHECK(p.window && view && opened && closed);
    return 0;
}

int wmain(int argc,wchar_t **argv)
{
    if (argc==3 && !wcscmp(argv[2],L"--popup")) return popup_probe(argv[1]);
    CHECK(argc==2);
    CHECK(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2));
    static startup_config cfg;
    static legacy_profile profile;
    CHECK(load_legacy_profile(L"profiles.toml",L"work",&profile,&cfg));
    CHECK(profile.active && !wcscmp(profile.program,L"a b.exe") && profile.count==3);
    CHECK(!*profile.args[0] && !wcscmp(profile.args[1],L"two words") && !wcscmp(profile.args[2],L"\u4e2d\u6587"));
    CHECK(cfg.columns==90 && cfg.child_env_count==1 && !strcmp(cfg.child_env,"TEST=1"));
    unsigned action=termole_shortcut(&cfg.shortcuts,'J',5);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&cfg,action),"echo probe"));
    CHECK(load_legacy_profile(L"profiles.toml",L"bad",&profile,&cfg));
    CHECK(profile.active && !profile.program[0] && !profile.count && !cfg.child_env_count && cfg.columns==80);
    CHECK(!termole_shortcut(&cfg.shortcuts,'J',5));
    CHECK(!profile.plugins.count);
    CHECK(load_legacy_profile(L"window.toml",NULL,&profile,&cfg));
    CHECK(profile.active && profile.window.enabled && profile.window.width==1200 &&
          profile.window.height==800 && profile.window.borderless && profile.window.center &&
          profile.window.opacity==70 && cfg.rows==30 && cfg.columns==100 && !profile.plugins.count);
    const wchar_t *invalid_plugins[]={L"plugin-profile.toml",L"plugin-exe.toml",L"plugin-network.toml"};
    for (unsigned i=0;i<3;++i) {
        CHECK(load_legacy_profile(invalid_plugins[i],NULL,&profile,&cfg));
        CHECK(profile.active && cfg.columns==80 && !profile.plugins.count);
    }
    legacy_window w;
    int first=0;
    wchar_t *args[]={argv[1],L"--c-gui",L"--config=window.toml"};
    CHECK(parse_legacy_window(3,args,&w,&cfg,&first));
    CHECK(w.width==1200 && w.height==800 && w.center && w.borderless && w.opacity==70);
    CHECK(cfg.columns==100 && cfg.rows==30 && !strcmp(cfg.title,"Window Probe"));
    wchar_t *overrides[]={argv[1],L"--c-gui",L"--columns=50",L"--config=window.toml",L"--width",L"900"};
    CHECK(parse_legacy_window(6,overrides,&w,&cfg,&first) && cfg.columns==50 && w.width==900);
    args[2]=L"--config=invalid.toml";
    CHECK(!parse_legacy_window(3,args,&w,&cfg,&first));

    wchar_t line[]=L"termole --c-gui --config=visual.toml --program=cmd.exe -- /d /q /c \"echo C-GUI-VISIBLE & ping -n 8 127.0.0.1 >nul\"";
    STARTUPINFOW startup={.cb=sizeof startup};
    PROCESS_INFORMATION process;
    CHECK(CreateProcessW(argv[1],line,NULL,NULL,FALSE,0,NULL,NULL,&startup,&process));
    CloseHandle(process.hThread);
    probe p={process.dwProcessId,NULL};
    bool ok=false;
    for (int i=0;i<60 && WaitForSingleObject(process.hProcess,50)==WAIT_TIMEOUT;++i) {
        if (!p.window) EnumWindows(locate,(LPARAM)&p);
        wchar_t title[128];
        RECT r;
        if (!p.window || !GetWindowTextW(p.window,title,128) || wcscmp(title,L"C-GUI-Visual") ||
            !GetWindowRect(p.window,&r)) continue;
        UINT dpi=GetDpiForWindow(p.window);
        if (abs((int)(r.right-r.left)-MulDiv(700,dpi,96))<=1 &&
            abs((int)(r.bottom-r.top)-MulDiv(420,dpi,96))<=1 && rendered(p.window)) {
            ok=true;
            break;
        }
    }
    if (p.window) PostMessageW(p.window,WM_CLOSE,0,0);
    DWORD code=1;
    if (WaitForSingleObject(process.hProcess,5000)==WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess,&code);
    else TerminateProcess(process.hProcess,1);
    CloseHandle(process.hProcess);
    CHECK(ok && code==0);
    return 0;
}
