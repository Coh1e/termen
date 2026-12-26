#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdio.h>
#include "gui/gdi_render.h"
#include <wchar.h>
#include <string.h>

typedef struct {
    DWORD pid;
    wchar_t title[256];
    int placed;
    HWND window;
} probe;

static BOOL CALLBACK locate(HWND hwnd, LPARAM data)
{
    probe *p = (probe *)data;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != p->pid) return TRUE;
    wchar_t cls[64];
    if (!GetClassNameW(hwnd, cls, 64) || wcscmp(cls, L"TermoleCGui")) return TRUE;
    p->window = hwnd;
    GetWindowTextW(hwnd, p->title, 256);
    RECT r;
    MONITORINFO m = {0};
    m.cbSize = sizeof m;
    if (IsWindowVisible(hwnd) && !IsIconic(hwnd) && GetWindowRect(hwnd, &r) &&
        GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &m)) {
        RECT w = m.rcWork;
        p->placed = r.left >= w.left && r.top >= w.top &&
            (r.right <= w.right || r.left == w.left) &&
            (r.bottom <= w.bottom || r.top == w.top);
        if (!p->placed)
            fprintf(stderr,"outside window=%ld,%ld,%ld,%ld work=%ld,%ld,%ld,%ld visible=%d valid=%d tick=%llu\n",
                r.left,r.top,r.right,r.bottom,w.left,w.top,w.right,w.bottom,
                IsWindowVisible(hwnd),IsWindow(hwnd),(unsigned long long)GetTickCount64());
    }
    return FALSE;
}

static int check_edges(HWND window,int cols,int rows,int mode,int fullscreen)
{
    HWND view = FindWindowExW(window,NULL,L"TermoleViewWindow",NULL);
    RECT r;
    if (!view || !GetClientRect(view,&r)) return 0;
    int dpi=GetDpiForWindow(view), w=r.right, h=r.bottom;
    int left=MulDiv(mode ? 1 : 8,dpi,96), top=MulDiv(mode ? 3 : 8,dpi,96);
    int right=MulDiv(mode ? 6 : 8,dpi,96), bottom=MulDiv(8,dpi,96);
    int available_w=w-left-right, available_h=h-top-bottom;
    if (cols<2 || rows<2 || available_w<cols || available_h<rows) return 0;
    int cw=available_w/cols, ch=available_h/rows;
    if (mode) {
        termole_gdi_renderer *font=termole_gdi_create(L"Consolas",16.0*dpi/96,0);
        if (!font) return 0;
        cw=(int)termole_gdi_cell_width(font);
        ch=(int)termole_gdi_cell_height(font);
        termole_gdi_destroy(font);
        if (available_w/cw!=cols || available_h/ch!=rows) return 0;
    } else if (available_w%cols || available_h%rows) return 0;
    if (fullscreen) {
        left+=(available_w-cols*cw)/2;
        top+=(available_h-rows*ch)/2;
    }
    right=w-left-cols*cw;
    bottom=h-top-rows*ch;
    HDC dc=GetDC(view), copy=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,w,h);
    HGDIOBJ old=SelectObject(copy,bitmap);
    PatBlt(copy,0,0,w,h,WHITENESS);
    int captured=PrintWindow(view,copy,PW_CLIENTONLY);
    int ok=captured;
    for (int side=0;ok && side<2;side++) {
        int x=side ? w-1 : 0, y=side ? h-1 : 0, step=side ? -1 : 1;
        int dx=side ? right : left, dy=side ? bottom : top;
        int px=x+step*dx, py=y+step*dy;
        for (int i=0;i<=dx+cw;i++)
            if (GetPixel(copy,x+i*step,py)!=(i>=dx && i<dx+cw ? RGB(1,221,33) : RGB(40,44,52))) ok=0;
        for (int i=0;i<=dy+ch;i++)
            if (GetPixel(copy,px,y+i*step)!=(i>=dy && i<dy+ch ? RGB(1,221,33) : RGB(40,44,52))) ok=0;
    }
    if (!ok && !mode) {
        RECT bounds={0};
        GetWindowRect(view,&bounds);
        fprintf(stderr,"capture=%d pos=%ld,%ld iconic=%d valid=%d mid=%06lx ",captured,
                bounds.left,bounds.top,IsIconic(window),IsWindow(view),GetPixel(copy,w/2,h/2));
        fprintf(stderr,"grid %dx%d client %dx%d corners %06lx %06lx margins %06lx %06lx\n",
            cols,rows,w,h,GetPixel(copy,left,top),GetPixel(copy,w-right-1,h-bottom-1),
            GetPixel(copy,0,top),GetPixel(copy,w-1,h-bottom-1));
    }
    SelectObject(copy,old);
    DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc==2 && !strcmp(argv[1],"verify-mode")) {
        HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD flags;
        if (!GetConsoleMode(out,&flags) || !SetConsoleMode(out,flags|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 26;
        int old_cols=0, old_rows=0;
        for (int i=0;i<120;i++) {
            CONSOLE_SCREEN_BUFFER_INFO info;
            if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&info)) return 24;
            wchar_t title[64];
            swprintf(title,64,L"Mode %dx%d",info.srWindow.Right-info.srWindow.Left+1,
                     info.srWindow.Bottom-info.srWindow.Top+1);
            int cols=info.srWindow.Right-info.srWindow.Left+1, rows=info.srWindow.Bottom-info.srWindow.Top+1;
            if (cols!=old_cols || rows!=old_rows) {
                printf("\033[2J\033[?25l\033[H\033[48;2;1;221;33m \033[%d;%dH \033[0m",rows,cols);
                fflush(stdout);
                old_cols=cols;
                old_rows=rows;
            }
            if (!SetConsoleTitleW(title)) return 25;
            Sleep(20);
        }
        return 0;
    }
    if (argc==2 && !strcmp(argv[1],"verify-client")) {
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&info)) return 22;
        wchar_t title[64];
        swprintf(title,64,L"Client %dx%d",info.srWindow.Right-info.srWindow.Left+1,
                 info.srWindow.Bottom-info.srWindow.Top+1);
        if (!SetConsoleTitleW(title)) return 23;
        Sleep(1000);
        return 0;
    }
    if (argc==2 && !strcmp(argv[1],"verify-edges")) {
        HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode;
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (!GetConsoleMode(out,&mode) || !SetConsoleMode(out,mode|ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
            !GetConsoleScreenBufferInfo(out,&info) || info.srWindow.Right-info.srWindow.Left!=119 ||
            info.srWindow.Bottom-info.srWindow.Top!=29) return 21;
        printf("\033[2J\033[?25l\033[1;1H\033[48;2;1;221;33m \033[30;120H \033[0m");
        fflush(stdout);
        if (!SetConsoleTitleW(L"Grid ready")) return 27;
        for (int i=0;i<100;i++) {
            Sleep(20);
            if (!GetConsoleScreenBufferInfo(out,&info) || info.srWindow.Right-info.srWindow.Left!=119 ||
                info.srWindow.Bottom-info.srWindow.Top!=29) return 28;
        }
        return 0;
    }
    if (argc==2 && (!strcmp(argv[1],"verify-grid") || !strcmp(argv[1],"verify-large"))) {
        int large = !strcmp(argv[1],"verify-large");
        /* Let the host finish fitting the real client area after PTY creation. */
        Sleep(500);
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) return 14;
        return info.srWindow.Right - info.srWindow.Left == (large ? 119 : 79) &&
               info.srWindow.Bottom - info.srWindow.Top == (large ? 29 : 23) ? 0 : 15;
    }
    if (argc==2 && !strcmp(argv[1],"verify-cwd")) {
        wchar_t value[64];
        if (!GetEnvironmentVariableW(L"TERMOLE_ENV_TEST", value, ARRAYSIZE(value)) ||
            wcscmp(value, L"中文 a=b")) return 13;
        if (!GetEnvironmentVariableW(L"config_var", value, ARRAYSIZE(value)) ||
            wcscmp(value, L"中文=1")) return 16;
        if (!GetEnvironmentVariableW(L"TERM", value, ARRAYSIZE(value)) ||
            wcscmp(value, L"xterm-256color")) return 17;
        if (!GetEnvironmentVariableW(L"SCRIPT_VAR", value, ARRAYSIZE(value)) ||
            wcscmp(value, L"after")) return 18;
        SetLastError(ERROR_SUCCESS);
        if (GetEnvironmentVariableW(L"CONFIG_EMPTY", value, ARRAYSIZE(value)) ||
            GetLastError() == ERROR_ENVVAR_NOT_FOUND) return 19;
        return GetFileAttributesW(L"cwd.marker")==INVALID_FILE_ATTRIBUTES ? 12 : 0;
    }
    if (argc == 1) {
        if (!SetConsoleTitleW(L"NestedProgram")) return 8;
        Sleep(1000);
        return 0;
    }
    int timer = argc==5 && !strcmp(argv[3],"timer");
    if (!timer && argc!=4) return 2;
    wchar_t child[MAX_PATH], exe[MAX_PATH], config[MAX_PATH], command[MAX_PATH*4+64];
    if (!GetModuleFileNameW(NULL, child, MAX_PATH) ||
        !MultiByteToWideChar(CP_ACP, 0, argv[1], -1, exe, MAX_PATH) ||
        !MultiByteToWideChar(CP_ACP, 0, argv[2], -1, config, MAX_PATH)) return 3;
    int directory=!strcmp(argv[3],"directory");
    int quoted = !strcmp(argv[3],"quotes");
    int locked = !strcmp(argv[3], "locked");
    swprintf(command, ARRAYSIZE(command), L"\"%ls\" -c \"%ls\" -e \"%ls\"", exe, config, child);
    if (timer) {
        wchar_t script[MAX_PATH];
        if (!MultiByteToWideChar(CP_ACP,0,argv[4],-1,script,MAX_PATH)) return 3;
        swprintf(command,ARRAYSIZE(command),L"\"%ls\" -c \"%ls\" --script \"%ls\" -e \"%ls\"",exe,config,script,child);
    }
    int large = !strcmp(argv[3], "large");
    int edges = !strcmp(argv[3],"edges");
    int pixels=!strcmp(argv[3],"client");
    int full=!strcmp(argv[3],"fullscreen"), maximized=!strcmp(argv[3],"maximized");
    if (pixels || edges || full || maximized) SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int grid = pixels || edges || large || !strcmp(argv[3], "grid");
    if (grid) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -e \"%ls\" verify-grid",exe,config,child);
    if (large) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -W 120x30 -e \"%ls\" verify-large",exe,config,child);
    if (pixels) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -w 720x400 -e \"%ls\" verify-client",exe,config,child);
    if (edges) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -e \"%ls\" verify-edges",exe,config,child);
    if (full || maximized) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" %ls -e \"%ls\" verify-mode",exe,config,maximized ? L"-m" : L"",child);
    if (directory) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c directory.toml --script directory.js -D \"工作 目录\" --env TERMOLE_ENV_TEST=old --env \"TERMOLE_ENV_TEST=中文 a=b\" -e \"%ls\" verify-cwd",exe,child);
    if (quoted) swprintf(command, ARRAYSIZE(command), L"\"%ls\" -c \"%ls\"", exe, config);
    STARTUPINFOW si = {0};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    /* Hidden windows never paint and would retain the initial PTY size. */
    si.wShowWindow = (grid || full || maximized) ? SW_SHOWNOACTIVATE : SW_HIDE;
    PROCESS_INFORMATION pi = {0};
    if (!CreateProcessW(exe, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 4;
    probe p = {.pid=pi.dwProcessId};
    int samples = 0, changed = 0, minimized = 0;
    while (WaitForSingleObject(pi.hProcess, 20) == WAIT_TIMEOUT) {
        p.title[0] = 0;
        EnumWindows(locate, (LPARAM)&p);
        if (full || maximized) {
            RECT bounds;
            MONITORINFO mi={.cbSize=sizeof mi};
            if (!p.window || !IsWindowVisible(p.window) || !GetWindowRect(p.window,&bounds) ||
                !GetMonitorInfoW(MonitorFromWindow(p.window,MONITOR_DEFAULTTONEAREST),&mi) ||
                wcsncmp(p.title,L"Mode ",5)) continue;
            int is_full=EqualRect(&bounds,&mi.rcMonitor) && !(GetWindowLongPtrW(p.window,GWL_STYLE)&WS_CAPTION);
            if (samples==changed && samples<2 && (full ? is_full : IsZoomed(p.window)) && wcscmp(p.title,L"Mode 93x27")) {
                HWND view=FindWindowExW(p.window,NULL,L"TermoleViewWindow",NULL);
                int cols,rows;
                if (!view || swscanf(p.title,L"Mode %dx%d",&cols,&rows)!=2 ||
                    !check_edges(p.window,cols,rows,1,full)) continue;
                ++samples;
                if (full) {
                    PostMessageW(view,WM_KEYDOWN,VK_F9,1);
                    PostMessageW(view,WM_KEYUP,VK_F9,1L<<30);
                } else PostMessageW(p.window,WM_SYSCOMMAND,SC_RESTORE,0);
            } else if (samples>changed && !is_full && !IsZoomed(p.window) &&
                       !wcscmp(p.title,L"Mode 93x27") && check_edges(p.window,93,27,1,0)) {
                if (++changed==1) {
                    if (full) {
                        HWND view=FindWindowExW(p.window,NULL,L"TermoleViewWindow",NULL);
                        PostMessageW(view,WM_KEYDOWN,VK_F9,1);
                        PostMessageW(view,WM_KEYUP,VK_F9,1L<<30);
                    } else PostMessageW(p.window,WM_SYSCOMMAND,SC_MAXIMIZE,0);
                }
            }
            continue;
        }
        if (pixels && !samples && p.placed && !wcsncmp(p.title,L"Client ",7)) {
            RECT r;
            int dpi=GetDpiForWindow(p.window), pad=MulDiv(8,dpi,96);
            termole_gdi_renderer *font=termole_gdi_create(L"Cascadia Mono, Microsoft YaHei, Segoe UI Emoji",16.0*dpi/72,0);
            if (font && GetClientRect(p.window,&r) && r.right==MulDiv(720,dpi,96) && r.bottom==MulDiv(400,dpi,96)) {
                wchar_t expected[64];
                swprintf(expected,64,L"Client %dx%d",(r.right-2*pad)/(int)termole_gdi_cell_width(font),
                         (r.bottom-2*pad)/(int)termole_gdi_cell_height(font));
                if (!wcscmp(expected,p.title)) ++samples;
            }
            termole_gdi_destroy(font);
            continue;
        }
        if (edges) {
            if (!p.window || !IsWindowVisible(p.window)) continue;
            if (IsIconic(p.window)) {
                if (samples==1) minimized=1;
                ShowWindowAsync(p.window,SW_SHOWNOACTIVATE);
                continue;
            }
            if (wcscmp(p.title,L"Grid ready") || !p.placed) continue;
            if ((!samples || (samples==1 && minimized)) && check_edges(p.window,120,30,0,0)) {
                if (++samples==1) ShowWindowAsync(p.window,SW_SHOWMINNOACTIVE);
            }
            continue;
        }
        if (!p.title[0]) continue;
        if (timer) {
            if (!wcscmp(p.title,L"Timer active")) ++samples;
            if (samples && !wcscmp(p.title,L"Timer reloaded")) ++changed;
            continue;
        }
        if (!wcscmp(p.title, L"NestedProgram")) ++changed;
        if (!wcscmp(p.title, L"Termole configuration test")) ++samples;
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    fprintf(stderr, "exit=%lu initial=%d changed=%d placed=%d\n", code, samples, changed, p.placed);
    if (full || maximized) return code || samples!=2 || changed!=2;
    if (timer) return code || !samples || !changed;
    if (grid) return code!=0 || !p.placed || (edges && samples!=2) || (pixels && !samples);
    if (directory) return code!=0;
    if (quoted) return code != 37;
    return code || (locked ? samples < 5 || changed != 0 : changed < 5);
}
