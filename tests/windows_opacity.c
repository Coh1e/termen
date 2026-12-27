#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <dwmapi.h>
#include <stdio.h>
#include <wchar.h>

static DWORD pid;
static HWND root;

static BOOL CALLBACK locate(HWND w,LPARAM unused)
{
    DWORD id;
    wchar_t cls[64];
    (void)unused;
    GetWindowThreadProcessId(w,&id);
    if (id!=pid || !IsWindowVisible(w) || !GetClassNameW(w,cls,64) || wcscmp(cls,L"TermoleCGui")) return TRUE;
    root=w;
    return FALSE;
}

static int surface(int mode)
{
    HWND view=FindWindowExW(root,NULL,L"TermoleViewWindow",NULL);
    RECT area;
    if (!view || !GetClientRect(view,&area) || area.right<100 || area.bottom<100) return 0;
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=area.right;
    info.bmiHeader.biHeight=-area.bottom;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    void *bits=NULL;
    HDC dc=CreateCompatibleDC(NULL);
    HBITMAP dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);
    HGDIOBJ old=SelectObject(dc,dib);
    int ok=bits && PrintWindow(view,dc,PW_CLIENTONLY);
    GdiFlush();
    if (ok) {
        DWORD pixel=((DWORD *)bits)[80*area.right+80];
        DWORD backdrop=0;
        HRESULT hr=DwmGetWindowAttribute(root,38,&backdrop,sizeof backdrop);
        fprintf(stderr,"surface mode=%d pixel=%08lx backdrop=%lu\n",mode,pixel,backdrop);
        ok=mode==2 ? (pixel&0xffffff)==0x123456 : pixel==0x80091a2b;
        if (SUCCEEDED(hr)) {
            DWORD effects=1,size=sizeof effects;
            if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"EnableTransparency",RRF_RT_REG_DWORD,NULL,&effects,&size)!=ERROR_SUCCESS) effects=1;
            DWORD expected=mode==1 && effects && !GetSystemMetrics(SM_REMOTESESSION) ? 3u : 1u;
            ok=ok && backdrop==expected;
            const UINT changes[]={WM_SETTINGCHANGE,WM_THEMECHANGED,WM_DWMCOMPOSITIONCHANGED,WM_DISPLAYCHANGE};
            for (unsigned i=0;ok && mode==1 && i<ARRAYSIZE(changes);i++) {
                /* Simulate a compositor reset on the test window only. */
                DWORD other=expected==3 ? 1 : 3;
                hr=DwmSetWindowAttribute(root,38,&other,sizeof other);
                if (SUCCEEDED(hr)) {
                    ok=SUCCEEDED(DwmGetWindowAttribute(root,38,&backdrop,sizeof backdrop)) && backdrop==other;
                    SendMessageW(root,changes[i],0,0);
                    ok=ok && PrintWindow(view,dc,PW_CLIENTONLY) &&
                       SUCCEEDED(DwmGetWindowAttribute(root,38,&backdrop,sizeof backdrop)) &&
                       backdrop==expected;
                    GdiFlush();
                    ok=ok && ((DWORD *)bits)[80*area.right+80]==pixel;
                } else ok=0;
                fprintf(stderr,"message=%u reset hr=%08lx backdrop=%lu expected=%lu\n",changes[i],(DWORD)hr,backdrop,expected);
            }
        }
    }
    SelectObject(dc,old);
    DeleteObject(dib);
    DeleteDC(dc);
    return ok;
}

/* DWM can request a repaint while the foreground window is activating. */
static POINT pattern_origin;
static LRESULT CALLBACK pattern(HWND bg,UINT message,WPARAM w,LPARAM l)
{
    if (message!=WM_PAINT) return DefWindowProcW(bg,message,w,l);
    PAINTSTRUCT ps;
    HDC paper=BeginPaint(bg,&ps);
    POINT local=pattern_origin;
    FillRect(paper,&ps.rcPaint,(HBRUSH)GetStockObject(BLACK_BRUSH));
    for (int x=0;x<256;x+=8) {
        RECT line={local.x+x,local.y+20,local.x+x+4,local.y+90};
        FillRect(paper,&line,(HBRUSH)GetStockObject(WHITE_BRUSH));
    }
    RECT white={local.x,local.y+90,local.x+128,local.y+210};
    FillRect(paper,&white,(HBRUSH)GetStockObject(WHITE_BRUSH));
    EndPaint(bg,&ps);
    return 0;
}

static int contrast(HWND bg,int mode,int expected)
{
    int x0=(GetSystemMetrics(SM_CXSCREEN)-800)/2,y0=(GetSystemMetrics(SM_CYSCREEN)-600)/2;
    /* An owned popup stays above its owner even when focus moves away. */
    SetLastError(0);
    if (!SetWindowLongPtrW(root,GWLP_HWNDPARENT,(LONG_PTR)bg) && GetLastError()) return 0;
    if (!SetWindowPos(bg,HWND_TOPMOST,x0,y0,0,0,SWP_NOSIZE|SWP_NOACTIVATE) ||
        !SetWindowPos(root,HWND_TOPMOST,x0+40,y0+40,0,0,SWP_NOSIZE|SWP_NOACTIVATE)) return 0;
    SetForegroundWindow(root);
    Sleep(400);
    DwmFlush();
    POINT origin={0};
    HWND view=FindWindowExW(root,NULL,L"TermoleViewWindow",NULL);
    RECT rect;
    if (!view || !ClientToScreen(view,&origin) || !GetClientRect(view,&rect) ||
        rect.right<255 || rect.bottom<130) return 0;
    POINT pts[]={{80,60},{84,60},{60,126},{208,126}};
    /* The window manager may still be applying activation changes.
       Wait for unobstructed points before drawing the measurement pattern. */
    for (int attempt=0;attempt<30;attempt++) {
        int ready=1;
        for (int i=0;i<4;i++) {
            POINT p={origin.x+pts[i].x+1,origin.y+pts[i].y};
            if (GetAncestor(WindowFromPoint(p),GA_ROOT)!=root) ready=0;
        }
        if (ready) break;
        /* A shell overlay may cover the centre of a virtual desktop. Move
           both test windows together, then verify the original sample points. */
        if (attempt==14) {
            if (!SetWindowPos(bg,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOACTIVATE) ||
                !SetWindowPos(root,HWND_TOPMOST,40,40,0,0,SWP_NOSIZE|SWP_NOACTIVATE)) return 0;
            origin=(POINT){0};
            if (!ClientToScreen(view,&origin)) return 0;
            DwmFlush();
            continue;
        }
        UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE;
        if (!SetWindowPos(bg,HWND_TOPMOST,0,0,0,0,flags) ||
            !SetWindowPos(root,HWND_TOPMOST,0,0,0,0,flags)) return 0;
        Sleep(30);
    }
    pattern_origin=origin;
    if (!ScreenToClient(bg,&pattern_origin)) return 0;
    if (!RedrawWindow(bg,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW)) return 0;
    GdiFlush();
    DwmFlush();
    DwmFlush();
    int values[4];
    for (int i=0;i<4;i++) {
        POINT p={origin.x+pts[i].x+1,origin.y+pts[i].y};
        if (GetAncestor(WindowFromPoint(p),GA_ROOT)!=root) {
            wchar_t cls[80]={0};
            GetClassNameW(WindowFromPoint(p),cls,80);
            if (!wcscmp(cls,L"LockScreenBackstopFrame")) {
                fprintf(stderr,"lock screen covers test window, DWM output unavailable\n");
                return -1;
            }
            fwprintf(stdout,L"cover class=%ls foreground=%d minimized=%d\n",cls,GetForegroundWindow()==root,IsIconic(root));
            RECT bounds;
            GetWindowRect(view,&bounds);
            HDESK current=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
            fprintf(stderr,"input desktop=%d window found=%d topmost=%d bounds %ld,%ld,%ld,%ld\n",
                current!=NULL,WindowFromPoint(p)!=NULL,!!(GetWindowLongW(root,GWL_EXSTYLE)&WS_EX_TOPMOST),
                bounds.left,bounds.top,bounds.right,bounds.bottom);
            if (current) CloseDesktop(current);
            fprintf(stderr,"point %ld,%ld outside test window, backdrop=%d visible=%d\n",
                p.x,p.y,GetAncestor(WindowFromPoint(p),GA_ROOT)==bg,IsWindowVisible(root));
            return 0;
        }
        HDC screen=GetDC(NULL);
        COLORREF pixel=GetPixel(screen,p.x,p.y);
        ReleaseDC(NULL,screen);
        if (pixel==CLR_INVALID) { fprintf(stderr,"screen DC not available\n"); return 0; }
        values[i]=GetRValue(pixel);
    }
    int fine=values[0]-values[1],broad=values[2]-values[3];
    DWORD backdrop=0;
    HRESULT hr=DwmGetWindowAttribute(root,38,&backdrop,sizeof backdrop);
    fprintf(stderr,"mode=%d backdrop=%lu fine=%d broad=%d\n",mode,backdrop,fine,broad);
    if (mode==2) return !fine && !broad && backdrop!=3;
    if (mode==1 && SUCCEEDED(hr) && backdrop==3)
        return abs(fine)<=15 && broad>=3 && broad>2*abs(fine);
    if (expected) return abs(fine-expected)<=5 && abs(broad-expected)<=5;
    return fine>=90 && fine<=200 && abs(fine-broad)<=10;
}

int wmain(int argc,wchar_t **argv)
{
    if (argc==1) {
        SetConsoleTitleW(L"Opacity ready");
        Sleep(8000);
        return 0;
    }
    int desktop=argc==4 && !wcscmp(argv[3],L"desktop");
    if (!desktop && argc!=3) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW cls={.lpfnWndProc=pattern,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"ContrastPattern"};
    if (!RegisterClassW(&cls)) return 3;
    const wchar_t *depths[]={L"",L"",L"",L" -o tweak.surface-bit-depth=8-bit",
        L" -o tweak.surface-bit-depth=10-bit",L" -o tweak.surface-bit-depth=16-bit",
        L" -o main.gamma-correct-blending=true",L" -o tweak.surface-bit-depth=10-bit"};
    const int expected[]={0,0,0,127,170,127,127,85};
    for (unsigned test=0;test<ARRAYSIZE(depths);test++) {
        int mode=test<3 ? (int)test : 0;
        fprintf(stderr,"composition case %u\n",test);
        /* Each terminal gets a fresh owner with no inherited topmost state. */
        pattern_origin=(POINT){0};
        HWND bg=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Termole contrast",WS_POPUP,
            40,40,800,600,NULL,NULL,GetModuleHandleW(NULL),NULL);
        if (!bg) return 3;
        if (desktop) ShowWindow(bg,SW_SHOW);
        UpdateWindow(bg);
        wchar_t line[4096],self[1024];
        if (!GetModuleFileNameW(NULL,self,1024)) return 4;
        swprintf(line,4096,L"\"%ls\" -c \"%ls\" -W 48x14 -o colors.background=%ls "
            L"-o colors.alpha=%ls -o colors.blur=%ls%ls -- \"%ls\"",argv[1],argv[2],
            desktop ? L"000000" : L"123456",mode==2 ? L"1" : desktop && test==4 ? L"0.333333" : L"0.5",
            mode ? L"true" : L"false",depths[test],self);
        STARTUPINFOW si={.cb=sizeof si};
        PROCESS_INFORMATION child={0};
        if (!CreateProcessW(argv[1],line,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&child)) return 5;
        pid=child.dwProcessId;
        root=NULL;
        for (int i=0;i<100 && !root;i++) {
            Sleep(20);
            EnumWindows(locate,0);
        }
        Sleep(250);
        int ok=!root ? 0 : desktop ? contrast(bg,mode,expected[test]) : surface(mode);
        if (root) PostMessageW(root,WM_CLOSE,0,0);
        if (WaitForSingleObject(child.hProcess,2500)!=WAIT_OBJECT_0) {
            TerminateProcess(child.hProcess,1);
            ok=0;
        }
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        DestroyWindow(bg);
        if (ok<0) return 77;
        if (!ok) return 6+mode;
    }
    return 0;
}
