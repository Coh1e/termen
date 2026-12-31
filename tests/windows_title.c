#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "gui/gdi_render.h"
#include <termole/termole.h>
#include "windows_input_desktop.h"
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
    if (!GetClassNameW(hwnd, cls, 64) || wcscmp(cls, L"TermenCGui")) return TRUE;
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

static int check_edges(HWND window,int cols,int rows,int mode,int fullscreen,int border)
{
    HWND view = FindWindowExW(window,NULL,L"TermenViewWindow",NULL);
    RECT r;
    if (!view || !GetClientRect(view,&r)) return 0;
    int dpi=GetDpiForWindow(view), w=r.right, h=r.bottom;
    int left=MulDiv(mode ? 1 : 8,dpi,96), top=MulDiv(mode ? 3 : 8,dpi,96);
    int right=MulDiv(mode ? 6 : 8,dpi,96), bottom=MulDiv(8,dpi,96);
    int b=MulDiv(border,dpi,96);
    left+=b; top+=b; right+=b; bottom+=b;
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
            if (GetPixel(copy,x+i*step,py)!=(i<b ? RGB(17,34,51) : i>=dx && i<dx+cw ? RGB(1,221,33) : RGB(40,44,52))) ok=0;
        for (int i=0;i<=dy+ch;i++)
            if (GetPixel(copy,px,y+i*step)!=(i<b ? RGB(17,34,51) : i>=dy && i<dy+ch ? RGB(1,221,33) : RGB(40,44,52))) ok=0;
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

// T12 wire checks. Each title signals that the next input mode is active.
static const struct { const char *send,*expect; } phases[]={
    {"\033[?1002;1006;2004h\033]2;Mouse1\a",
     "\033[<0;4;3M\033[<32;7;3M\033[<0;7;3m\033[<64;4;3M\033[<65;4;3M"},
    {"\033[?1002l\033[?1000h\033]2;Mouse2\a",
     "\033[<0;4;3M\033[<0;7;3m\033[<0;4;3M\033[<2;7;3M\033[<0;7;3m\033[<2;7;3m!"},
    {"\033[?1000l\033[?1003h\033]2;Mouse3\a","\033[<35;4;3M"},
    {"\033[?1003;1006;2004l\033[?1h\033]2;Mouse4\a","\033OA"},
    {"\033[?1l\033]2;Mouse5\a","\033[B\t"},
    {"\033[?1000h\033]2;Mouse6\a","\033[M $#\033[M#$#"},
    {"\033[?1000l\033[?1002;1006h\033]2;Mouse7\a",""},
    {"\033[?25l\033[2;4H\033[48;2;1;221;33m \033[27;93H \033[0m\033]2;Mouse8\a",
     "\033[<0;4;2M\033[<0;4;2m\033[<0;93;27M\033[<0;93;27m"},
    {"\033[2;4H\033[48;2;221;33;1m \033[27;93H \033[0m\033]2;Mouse9\a","\033[B"}
};


static char visible_byte(char byte)
{
    return byte=='\033' ? '^' : byte=='\t' ? 'T' : byte;
}

static const char *expected_report(int phase)
{
    const char *report="";
    for (int i=0;i<phase-1;i++)
        if (*phases[i].expect) report=phases[i].expect;
    return report;
}

static int verify_mouse(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 50;
    char received[80]={0};
    for (unsigned i=0;i<ARRAYSIZE(phases);i++) {
        if (i<7) {
            // A different background for each phase detects stale captures.
            char marker[128];
            int length=snprintf(marker,sizeof marker,
                "\033[?25l\033[2;4H\033[48;2;%u;101;177m \033[24;80H \033[0m",31+i);
            DWORD written;
            if (length<=0 || length>=(int)sizeof marker ||
                !WriteFile(out,marker,(DWORD)length,&written,NULL) || written!=(DWORD)length) return 54;
        }
        if (i==7) {
            ULONGLONG deadline=GetTickCount64()+3000;
            for (;;) {
                CONSOLE_SCREEN_BUFFER_INFO info;
                if (!GetConsoleScreenBufferInfo(out,&info)) return 52;
                if (info.srWindow.Right-info.srWindow.Left+1==93 &&
                    info.srWindow.Bottom-info.srWindow.Top+1==27) break;
                if (GetTickCount64()>=deadline) return 53;
                Sleep(10);
            }
        }
        // Print the actual bytes received in the preceding phase. Keep the
        // last report through the resize handshake, which sends no input.
        // Match the preceding glyph as well. A right overhang can affect
        // the first pixels of the next cell even for ASCII text.
        const char *expected=expected_report(i+1);
        char reference[80]={0};
        if (strlen(expected)>=sizeof reference) return 57;
        for (unsigned j=0;expected[j];j++) reference[j]=visible_byte(expected[j]);
        char text[512];
        int size=snprintf(text,sizeof text,
            "%s\033[HInput probe %u\033[K\033[6;1H\033[2KREPORT: %s"
            "\033[10;1H\033[2KREPORT: %s\033[11;1HESC is shown as ^ and Tab as T",
            i==7 ? "\033[2J" : "",i+1,received,reference);
        DWORD n,len=(DWORD)strlen(phases[i].send);
        if (size<=0 || size>=(int)sizeof text ||
            !WriteFile(out,text,(DWORD)size,&n,NULL) || n!=(DWORD)size) return 56;
        if (!WriteFile(out,phases[i].send,len,&n,NULL) || n!=len) return 51;
        for (unsigned j=0;phases[i].expect[j];j++) {
            char byte;
            if (!ReadFile(in,&byte,1,&n,NULL) || n!=1) return 55;
            if (byte!=phases[i].expect[j])
                return (100*(i+1)+j)*256+(unsigned char)byte;
            if (j+1>=sizeof received) return 57;
            received[j]=visible_byte(byte);
            received[j+1]=0;
        }
    }
    return 0;
}

static int check_wire_image(const DWORD *pixels,int width,int cw,int ch,int phase)
{
    // Compare glyphs using the same face and DPI inside each frame. This also
    // detects swapped digits and stale text even when ink counts are equal.
    const char *report=expected_report(phase);
    if (width<(8+(int)strlen(report))*cw) return 0;
    for (int row=0;row<=5;row+=5) {
        int ink=0;
        for (int y=row*ch;y<(row+1)*ch;y++) {
            const DWORD *line=pixels+(size_t)y*width;
            for (int x=0;x<width;x++)
                if ((line[x]^line[width-1])&0xffffff) ++ink;
        }
        if (ink<40) return 0;
    }
    for (int j=0;report[j];j++) {
        int ink=0;
        for (int y=0;y<ch;y++) {
            const DWORD *actual=pixels+(size_t)(5*ch+y)*width+(8+j)*cw;
            const DWORD *sample=pixels+(size_t)(9*ch+y)*width+(8+j)*cw;
            for (int x=0;x<cw;x++) {
                if ((actual[x]^sample[x])&0xffffff) return 0;
                if ((actual[x]^pixels[width-1])&0xffffff) ++ink;
            }
        }
        if (!ink && report[j]!=' ') return 0;
    }
    int end=(8+(int)strlen(report))*cw;
    for (int y=5*ch;y<6*ch;y++)
        for (int x=end;x<width;x++)
            if ((pixels[(size_t)y*width+x]^pixels[(size_t)(y+4*ch)*width+x])&0xffffff) return 0;
    return 1;
}

static int mouse_pixels(HWND view,RECT r,int cw,int ch,COLORREF expected,int phase)
{
    HDC screen=GetDC(view);
    if (!screen) return 0;
    HDC copy=CreateCompatibleDC(screen);
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=r.right,
        .biHeight=-r.bottom,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    void *bits=NULL;
    HBITMAP image=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,NULL,0);
    HGDIOBJ old=copy && image ? SelectObject(copy,image) : NULL;
    int ok=old && old!=HGDI_ERROR && PatBlt(copy,0,0,r.right,r.bottom,BLACKNESS) &&
        PrintWindow(view,copy,PW_CLIENTONLY) &&
        GetPixel(copy,3*cw+cw/2,ch+ch/2)==expected &&
        GetPixel(copy,r.right-cw/2,r.bottom-ch/2)==expected &&
        GetPixel(copy,2*cw+cw/2,ch+ch/2)!=expected;
    if (ok && GdiFlush()) {
        char name[64];
        DWORD pid=0;
        GetWindowThreadProcessId(view,&pid);
        snprintf(name,sizeof name,"wire-%s-%02d.bmp",pid==GetCurrentProcessId() ? "host" : "app",phase);
        DWORD size=(DWORD)r.right*r.bottom*4;
        BITMAPFILEHEADER header={.bfType=0x4d42,.bfOffBits=sizeof header+sizeof info.bmiHeader};
        header.bfSize=header.bfOffBits+size;
        FILE *f=fopen(name,"wb");
        ok=f && fwrite(&header,sizeof header,1,f)==1 &&
            fwrite(&info.bmiHeader,sizeof info.bmiHeader,1,f)==1 && fwrite(bits,size,1,f)==1;
        if (f && fclose(f)) ok=0;
        if (ok) ok=check_wire_image(bits,r.right,cw,ch,phase);
    } else ok=0;
    static int logged;
    if (!ok && !logged++) fprintf(stderr,"mouse pixels %ldx%ld cell %dx%d got %06lx %06lx expected %06lx\n",
        r.right,r.bottom,cw,ch,(long)GetPixel(copy,3*cw+cw/2,ch+ch/2),
        (long)GetPixel(copy,r.right-cw/2,r.bottom-ch/2),(long)expected);
    if (old && old!=HGDI_ERROR) SelectObject(copy,old);
    if (image) DeleteObject(image);
    if (copy) DeleteDC(copy);
    ReleaseDC(view,screen);
    return ok;
}

static int send_mouse_phase(HWND window,int phase)
{
    HWND view=FindWindowExW(window,NULL,L"TermenViewWindow",NULL);
    RECT r;
    if (!view || !GetClientRect(view,&r) || r.right<80 || r.bottom<24) return 0;
    int cw=r.right/80,ch=r.bottom/24;
    if (phase<=7 && !mouse_pixels(view,r,cw,ch,RGB(30+phase,101,177),phase)) return 0;
    if (phase==7) {
        RECT bounds;
        if (!GetWindowRect(window,&bounds)) return 0;
        return SetWindowPos(window,NULL,0,0,bounds.right-bounds.left+13*cw,
                            bounds.bottom-bounds.top+3*ch,
                            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    if (phase>=8) {
        cw=r.right/93;
        ch=r.bottom/27;
        if (!cw || !ch || r.right%93 || r.bottom%27 ||
            !mouse_pixels(view,r,cw,ch,phase==8 ? RGB(1,221,33) : RGB(221,33,1),phase)) return 0;
        if (phase==8) {
            LPARAM points[]={MAKELPARAM(3*cw+cw/2,ch+ch/2),
                             MAKELPARAM(r.right-1,r.bottom-1)};
            for (unsigned i=0;i<ARRAYSIZE(points);i++) {
                // Queue each pair together so capture-generated mouse motion
                // cannot be dispatched between two cross-thread SendMessage calls.
                if (!PostMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,points[i]) ||
                    !PostMessageW(view,WM_LBUTTONUP,0,points[i])) return 0;
            }
            return 1;
        }
    }
    POINT pt={3*cw+cw/2,2*ch+ch/2};
    LPARAM from=MAKELPARAM(pt.x,pt.y),to=MAKELPARAM(pt.x+3*cw,pt.y);
    if (phase==6) {
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,from);
        SendMessageW(view,WM_LBUTTONUP,0,from);
    } else if (phase<=2) {
        SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,from);
        SendMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,to);
        SendMessageW(view,WM_LBUTTONUP,0,to);
        if (phase==2) {
            // Losing capture releases both buttons at the last client point.
            // The physical ups must not report them a second time.
            SendMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,from);
            SendMessageW(view,WM_RBUTTONDOWN,MK_LBUTTON|MK_RBUTTON,to);
            SendMessageW(view,WM_CANCELMODE,0,0);
            SendMessageW(view,WM_LBUTTONUP,0,from);
            SendMessageW(view,WM_RBUTTONUP,0,from);
            SendMessageW(view,WM_CHAR,'!',1);
        }
        if (phase==1) {
            if (!ClientToScreen(view,&pt)) return 0;
            LPARAM screen=MAKELPARAM(pt.x,pt.y);
            SendMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),screen);
            SendMessageW(view,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),screen);
        }
    } else if (phase==3) SendMessageW(view,WM_MOUSEMOVE,0,from);
    else {
        WPARAM key=phase==4 ? VK_UP : VK_DOWN;
        SendMessageW(view,WM_KEYDOWN,key,1);
        SendMessageW(view,WM_KEYUP,key,1);
        // Drive the message loop, including TranslateMessage. A duplicate
        // Tab would precede the X10 press in the next phase.
        if (phase==5 && (!PostMessageW(view,WM_KEYDOWN,VK_TAB,1) ||
                         !PostMessageW(view,WM_KEYUP,VK_TAB,(LPARAM)0xc0000001u))) return 0;
    }
    return 1;
}

static int host_mouse(void)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t path[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,path,MAX_PATH);
    if (!n || n>=MAX_PATH) return 1;
    HWND parent=CreateWindowExW(0,L"STATIC",L"Mouse host",WS_POPUP,0,0,640,400,
                                NULL,NULL,GetModuleHandleW(NULL),NULL);
    if (!parent) return 2;
    termole_session_options options=TERMOLE_SESSION_OPTIONS_INIT;
    const wchar_t *args[]={L"verify-mouse"};
    options.program=path;
    options.arguments=args;
    options.argument_count=1;
    options.columns=80;
    options.rows=24;
    termole_session *session=NULL;
    termole_view_options style=TERMOLE_VIEW_OPTIONS_INIT;
    termole_view *host=NULL;
    float cw,ch;
    int phase=0,sent=0;
    int32_t code=-1;
    if (termole_session_create(&options,&session) ||
        termole_view_create(session,parent,&style,&host) ||
        termole_view_get_cell_metrics(host,&cw,&ch)) goto done;
    HWND view=termole_view_hwnd(host);
    MoveWindow(parent,0,0,(int)cw*80,(int)ch*24,FALSE);
    MoveWindow(view,0,0,(int)cw*80,(int)ch*24,TRUE);
    ShowWindow(parent,SW_SHOWNOACTIVATE);
    ShowWindow(view,SW_SHOWNA);
    ULONGLONG deadline=GetTickCount64()+7000;
    while (GetTickCount64()<deadline) {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        termole_event event=TERMOLE_EVENT_INIT;
        while (termole_session_poll_event(session,&event)==TERMOLE_STATUS_OK) {
            if (event.type==TERMOLE_EVENT_TITLE_CHANGED && event.text)
                sscanf(event.text,"Mouse%d",&phase);
            termole_free(event.text);
            event.text=NULL;
        }
        /* The isolated host thread may still inherit Alt from its creator.
           The wire fixture sends unmodified input in every phase. */
        BYTE neutral[256]={0};
        if (phase==sent+1 && !SetKeyboardState(neutral)) goto done;
        if (phase==sent+1 && send_mouse_phase(parent,phase)) {
            if (phase==7) MoveWindow(view,0,0,(int)cw*93,(int)ch*27,TRUE);
            ++sent;
        }
        if (termole_session_get_exit_code(session,&code)==TERMOLE_STATUS_OK) break;
        Sleep(5);
    }
done:
    fprintf(stderr,"host mouse phase=%d sent=%d exit=%ld\n",phase,sent,(long)code);
    termole_view_destroy(host);
    termole_session_destroy(session);
    DestroyWindow(parent);
    return sent!=9 || code!=0;
}

// The child keeps the PTY open until the parent has verified the rendered
// pixels. Process exit alone does not guarantee that ConPTY has painted.
static HANDLE probe_event(DWORD pid,const wchar_t *phase,int create)
{
    wchar_t name[80];
    swprintf(name,ARRAYSIZE(name),L"Local\\Termen.Probe.%lu.%ls",pid,phase);
    if (!create) return OpenEventW(SYNCHRONIZE|EVENT_MODIFY_STATE,FALSE,name);
    HANDLE event=CreateEventW(NULL,TRUE,FALSE,name);
    if (event && GetLastError()==ERROR_ALREADY_EXISTS) {
        CloseHandle(event);
        return NULL;
    }
    return event;
}

static int run_fastfetch(DWORD parent)
{
    wchar_t exe[MAX_PATH], config[MAX_PATH], command[MAX_PATH*2+32];
    DWORD a=GetEnvironmentVariableW(L"FETCH_EXE",exe,MAX_PATH);
    DWORD b=GetEnvironmentVariableW(L"FETCH_CONFIG",config,MAX_PATH);
    if (!a || !b || a>=MAX_PATH || b>=MAX_PATH) return 31;
    swprintf(command,ARRAYSIZE(command),L"\"%ls\" --config \"%ls\"",exe,config);
    STARTUPINFOW si={0};
    si.cb=sizeof si;
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(exe,command,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)) return 32;
    DWORD code=1;
    if (WaitForSingleObject(pi.hProcess,5000)==WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess,&code);
    else TerminateProcess(pi.hProcess,33);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code) return (int)code;
    HANDLE ready=probe_event(parent,L"ready",0);
    HANDLE captured=probe_event(parent,L"captured",0);
    int verified=ready && captured && SetEvent(ready) &&
        WaitForSingleObject(captured,4000)==WAIT_OBJECT_0;
    if (ready) CloseHandle(ready);
    if (captured) CloseHandle(captured);
    return verified ? 0 : 34;
}

static int check_fastfetch(HWND window,int mono)
{
    HWND view=FindWindowExW(window,NULL,L"TermenViewWindow",NULL);
    RECT r;
    if (!view || !GetClientRect(view,&r)) return 0;
    int pad=MulDiv(8,GetDpiForWindow(view),96);
    int cw=(r.right-2*pad)/40, ch=(r.bottom-2*pad)/8;
    if (cw<1 || ch<1) return 0;
    int w=pad+23*cw, h=pad+2*ch;
    HDC dc=GetDC(view), copy=CreateCompatibleDC(dc);
    HBITMAP image=CreateCompatibleBitmap(dc,w,h);
    HGDIOBJ old=SelectObject(copy,image);
    int ok=PrintWindow(view,copy,PW_CLIENTONLY);
    int ink[2]={0}, chinese[3]={0}, marker=0;
    unsigned shapes[3]={0};
    for (int y=0; ok && y<h; ++y) for (int x=0; x<w; ++x) {
        COLORREF c=GetPixel(copy,x,y);
        if (y>=pad && y<pad+ch && x>=pad+15*cw && x<pad+21*cw) {
            unsigned *hash=&shapes[((x-pad)/cw-15)/2];
            *hash=(*hash ^ (unsigned)c)*16777619u;
        }
        if (c==RGB(40,44,52)) continue;
        if (x<pad || y<pad || c==CLR_INVALID) { ok=0; break; }
        int col=(x-pad)/cw, row=(y-pad)/ch;
        int red=GetRValue(c), green=GetGValue(c), blue=GetBValue(c);
        int white=red>160 && green>160 && blue>160;
        if (col<2+row) {
            int match=c==(row ? RGB(18,240,132) : RGB(240,187,18));
            if (mono ? white : match) ++ink[row];
            if (mono && match) ok=0;
        }
        // Four prefix cells, eleven ASCII cells, three double-width glyphs.
        if (!row && col>=15 && col<21 && white) ++chinese[(col-15)/2];
        if (!row && col==21 && white) ++marker;
    }
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    if (marker) fprintf(stderr,"fetch mono=%d padding=%d labels=%d,%d CJK=%d,%d,%d marker=%d\n",
        mono,ok,ink[0],ink[1],chinese[0],chinese[1],chinese[2],marker);
    if (marker) fprintf(stderr,"CJK shapes: %08x %08x %08x\n",shapes[0],shapes[1],shapes[2]);
    return ok && ink[0]>=4 && ink[1]>=4 && chinese[0] && chinese[1] && chinese[2] && marker &&
        shapes[0]!=shapes[1] && shapes[1]!=shapes[2] && shapes[0]!=shapes[2];
}

static int custom_bar(HWND window,int phase)
{
    RECT area,child;
    HWND view=FindWindowExW(window,NULL,L"TermenViewWindow",NULL);
    if (!view || !GetClientRect(window,&area) || !GetWindowRect(view,&child)) return 0;
    POINT origin={0};
    ClientToScreen(window,&origin);
    int dpi=GetDpiForWindow(window),b=MulDiv(2,dpi,96),h=MulDiv(20,dpi,96),bw=MulDiv(16,dpi,96);
    int end=area.right-b-3*bw;
    if (child.top-origin.y!=b+h || (GetWindowLongPtrW(window,GWL_STYLE)&WS_CAPTION)) return 0;
    HDC dc=GetDC(window),copy=CreateCompatibleDC(dc);
    HBITMAP image=CreateCompatibleBitmap(dc,area.right,h+b);
    HGDIOBJ old=SelectObject(copy,image);
    int ok=PrintWindow(window,copy,PW_CLIENTONLY) && GetPixel(copy,0,0)==RGB(17,34,51) &&
           GetPixel(copy,end-2,b+2)==RGB(42,0,0);
    int ink=0;
    for (int y=b;y<b+h;y++) for (int x=b+5;x<end && x<160;x++)
        if (GetGValue(GetPixel(copy,x,y))>100) ++ink;
    const COLORREF colors[]={RGB(0,0,255),RGB(0,255,0),RGB(255,0,0)};
    const int hits[]={HTMINBUTTON,HTMAXBUTTON,HTCLOSE};
    for (int i=0;i<3;i++) {
        int x=end+i*bw+2;
        if (GetPixel(copy,x,b+2)!=colors[i] ||
            SendMessageW(window,WM_NCHITTEST,0,MAKELPARAM(origin.x+x,origin.y+b+2))!=hits[i]) ok=0;
    }
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(window,dc);
    if (!ok || ink<15 || SendMessageW(window,WM_NCHITTEST,0,
        MAKELPARAM(origin.x+b+6,origin.y+b+2))!=HTCAPTION ||
        SendMessageW(window,WM_NCHITTEST,0,MAKELPARAM(origin.x+b+6,origin.y+b+h))==HTCAPTION) return 0;
    GUITHREADINFO info={.cbSize=sizeof info};
    DWORD thread=GetWindowThreadProcessId(window,NULL);
    if (!phase) {
        for (int i=0;i<3;i++) {
            SendMessageW(window,WM_NCLBUTTONDOWN,hits[i],MAKELPARAM(origin.x+end+i*bw+2,origin.y+b+2));
            if (!GetGUIThreadInfo(thread,&info) || info.hwndCapture!=window) return 0;
            SendMessageW(window,WM_LBUTTONUP,0,0);
            if (!GetGUIThreadInfo(thread,&info) || info.hwndCapture==window) return 0;
        }
    }
    int target=phase<2 ? 1 : phase==2 ? 0 : 2;
    int x=end+target*bw+2;
    SendMessageW(window,WM_NCLBUTTONDOWN,hits[target],MAKELPARAM(origin.x+x,origin.y+b+2));
    if (!GetGUIThreadInfo(thread,&info) || info.hwndCapture!=window) return 0;
    SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(x,b+2));
    return 1;
}

static int toggle_probe(HWND view)
{
    if (!PostMessageW(view,WM_KEYDOWN,VK_F9,1)) {
        fprintf(stderr,"fullscreen key down failed %lu\n",GetLastError());
        return 0;
    }
    if (!PostMessageW(view,WM_KEYUP,VK_F9,1L<<30)) {
        fprintf(stderr,"fullscreen key up failed %lu\n",GetLastError());
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc==2 && !strcmp(argv[1],"host-mouse")) return isolate_test_desktop() ? host_mouse() : 5;
    if (argc==2 && !strcmp(argv[1],"verify-mouse")) return verify_mouse();
    if ((argc==2 || argc==3) && !strcmp(argv[1],"verify-mode")) {
        HANDLE restored=argc==3 ? probe_event(strtoul(argv[2],NULL,10),L"restored",0) : NULL;
        if (argc==3 && !restored) return 35;
        HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD flags;
        if (!GetConsoleMode(out,&flags) || !SetConsoleMode(out,flags|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 26;
        int old_cols=0, old_rows=0;
        for (int i=0;restored || i<120;i++) {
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
            if (restored) {
                DWORD state=WaitForSingleObject(restored,20);
                if (state==WAIT_OBJECT_0) { CloseHandle(restored); return 0; }
                if (state!=WAIT_TIMEOUT) return 35;
            } else Sleep(20);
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
    if (argc==3 && !strcmp(argv[1],"verify-fetch")) return run_fastfetch(strtoul(argv[2],NULL,10));
    if (argc==2 && !strcmp(argv[1],"verify-sixel")) {
        HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode;
        if (!GetConsoleMode(out,&mode) || !SetConsoleMode(out,mode|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 21;
        printf("\033[?25l\033[2J\033[H\033P7;1q#15!4~$#3@\033\\");
        fflush(stdout);
        Sleep(1200);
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
    int console_sixel=argc==4 && !strcmp(argv[3],"console-sixel");
    int sixel=console_sixel || (argc==5 && !strcmp(argv[3],"sixel"));
    if (!timer && !sixel && argc!=4) return 2;
    wchar_t child[MAX_PATH], exe[MAX_PATH], config[MAX_PATH], command[MAX_PATH*4+64];
    if (!GetModuleFileNameW(NULL, child, MAX_PATH) ||
        !MultiByteToWideChar(CP_ACP, 0, argv[1], -1, exe, MAX_PATH) ||
        !MultiByteToWideChar(CP_ACP, 0, argv[2], -1, config, MAX_PATH)) return 3;
    int directory=!strcmp(argv[3],"directory");
    int quoted = !strcmp(argv[3],"quotes");
    int locked = !strcmp(argv[3], "locked");
    swprintf(command, ARRAYSIZE(command), L"\"%ls\" -c \"%ls\" -e \"%ls\"", exe, config, child);
    int mono=!strcmp(argv[3],"fetch-mono");
    int fetch=mono || !strcmp(argv[3],"fetch");
    HANDLE ready=NULL,captured=NULL;
    if (fetch) {
        DWORD parent=GetCurrentProcessId();
        ready=probe_event(parent,L"ready",1);
        captured=probe_event(parent,L"captured",1);
        if (!ready || !captured) return 35;
        SetEnvironmentVariableW(L"NO_COLOR",mono ? L"1" : NULL);
        size_t used=wcslen(command);
        swprintf(command+used,ARRAYSIZE(command)-used,L" verify-fetch %lu",parent);
    }
    if (console_sixel) wcscat(command,L" verify-sixel");
    else if (timer || sixel) {
        wchar_t script[MAX_PATH];
        if (!MultiByteToWideChar(CP_ACP,0,argv[4],-1,script,MAX_PATH)) return 3;
        if (sixel) swprintf(command,ARRAYSIZE(command),L"\"%ls\" -c \"%ls\" --js \"%ls\"",exe,config,script);
        else swprintf(command,ARRAYSIZE(command),L"\"%ls\" -c \"%ls\" --script \"%ls\" -e \"%ls\"",exe,config,script,child);
    }
    int mouse=!strcmp(argv[3],"mouse");
    if (mouse) {
        if (!isolate_test_desktop()) return 5;
        wcscat(command,L" verify-mouse");
    }
    int large = !strcmp(argv[3], "large");
    int edges = !strcmp(argv[3],"edges");
    int pixels=!strcmp(argv[3],"client");
    int custom=!strcmp(argv[3],"custom");
    int hidden=!strcmp(argv[3],"hidden"), undecorated=!strcmp(argv[3],"undecorated");
    int caption=!strcmp(argv[3],"caption");
    int keyboard_mode=!strcmp(argv[3],"keyboard_mode");
    int full=!strcmp(argv[3],"fullscreen"), maximized=keyboard_mode || hidden || undecorated || caption || !strcmp(argv[3],"maximized");
    if (custom || fetch || sixel || mouse || pixels || edges || full || maximized) SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int grid = pixels || edges || large || !strcmp(argv[3], "grid");
    if (grid) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -e \"%ls\" verify-grid",exe,config,child);
    if (large) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -W 120x30 -e \"%ls\" verify-large",exe,config,child);
    if (pixels) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -w 720x400 -e \"%ls\" verify-client",exe,config,child);
    if (edges) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" -e \"%ls\" verify-edges",exe,config,child);
    if (custom || full || maximized) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c \"%ls\" %ls -e \"%ls\" verify-mode",exe,config,hidden ? L"-m -o csd.hide-when-maximized=true -o csd.border-width=3" :
        undecorated ? L"-m -o csd.preferred=none" : caption ? L"-m -o csd.double-click-to-maximize=true" : maximized ? L"-m" : L"",child);
    if (full) {
        DWORD parent=GetCurrentProcessId();
        captured=probe_event(parent,L"restored",1);
        if (!captured) return 35;
        size_t used=wcslen(command);
        swprintf(command+used,ARRAYSIZE(command)-used,L" %lu",parent);
    }
    if (directory) swprintf(command,ARRAYSIZE(command),
        L"\"%ls\" -c directory.toml --script directory.js -D \"工作 目录\" --env TERMOLE_ENV_TEST=old --env \"TERMOLE_ENV_TEST=中文 a=b\" -e \"%ls\" verify-cwd",exe,child);
    if (quoted) swprintf(command, ARRAYSIZE(command), L"\"%ls\" -c \"%ls\"", exe, config);
    STARTUPINFOW si = {0};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    /* Hidden windows never paint and would retain the initial PTY size. */
    if (mouse) si.lpDesktop=desktop_name;
    si.wShowWindow = (custom || fetch || sixel || mouse || grid || full || maximized) ? SW_SHOWNOACTIVATE : SW_HIDE;
    PROCESS_INFORMATION pi = {0};
    if (!CreateProcessW(exe, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 4;
    probe p = {.pid=pi.dwProcessId};
    int samples = 0, changed = 0, minimized = 0, attempts = 0;
    while (WaitForSingleObject(pi.hProcess, 20) == WAIT_TIMEOUT) {
        p.title[0] = 0;
        EnumWindows(locate, (LPARAM)&p);
        if (custom) {
            if (p.window && samples==3 && IsIconic(p.window)) {
                PostMessageW(p.window,WM_SYSCOMMAND,SC_RESTORE,0);
                ++samples;
            }
            if (p.window && samples<5 && samples!=3 && !wcsncmp(p.title,L"Mode ",5) &&
                !!IsZoomed(p.window)==(samples==1) && !IsIconic(p.window) &&
                (!wcscmp(p.title,L"Mode 93x27"))==(samples!=1) && custom_bar(p.window,samples)) ++samples;
            continue;
        }
        if (fetch) {
            if (p.window && !samples && WaitForSingleObject(ready,0)==WAIT_OBJECT_0) {
                ++attempts;
                samples=check_fastfetch(p.window,mono);
                if (samples && !SetEvent(captured)) samples=-1;
            }
            continue;
        }
        if (sixel) {
            if (!p.window || samples) continue;
            HWND view=FindWindowExW(p.window,NULL,L"TermenViewWindow",NULL);
            if (!view) continue;
            int pad=MulDiv(8,GetDpiForWindow(view),96);
            HDC dc=GetDC(view),copy=CreateCompatibleDC(dc);
            HBITMAP image=CreateCompatibleBitmap(dc,pad+6,pad+8);
            HGDIOBJ old=SelectObject(copy,image);
            samples=PrintWindow(view,copy,PW_CLIENTONLY) &&
                GetPixel(copy,pad,pad)==RGB(51,204,51) &&
                GetPixel(copy,pad+3,pad+5)==RGB(171,18,86) &&
                GetPixel(copy,pad+4,pad+5)==RGB(40,44,52) &&
                GetPixel(copy,pad,pad+6)==RGB(40,44,52);
            SelectObject(copy,old);
            DeleteObject(image);
            DeleteDC(copy);
            ReleaseDC(view,dc);
            continue;
        }
        if (mouse) {
            int phase;
            if (swscanf(p.title,L"Mouse%d",&phase)==1 && phase==samples+1 &&
                send_mouse_phase(p.window,phase)) ++samples;
            continue;
        }
        if (full || maximized) {
            RECT bounds;
            MONITORINFO mi={.cbSize=sizeof mi};
            if (!p.window || !IsWindowVisible(p.window) || !GetWindowRect(p.window,&bounds) ||
                !GetMonitorInfoW(MonitorFromWindow(p.window,MONITOR_DEFAULTTONEAREST),&mi) ||
                wcsncmp(p.title,L"Mode ",5)) continue;
            int is_full=!IsZoomed(p.window) && EqualRect(&bounds,&mi.rcMonitor) && !(GetWindowLongPtrW(p.window,GWL_STYLE)&WS_CAPTION);
            static DWORD last_style;
            static RECT last_bounds;
            static wchar_t last_title[64];
            DWORD actual_style=(DWORD)GetWindowLongPtrW(p.window,GWL_STYLE);
            if (actual_style!=last_style || !EqualRect(&last_bounds,&bounds) || wcscmp(last_title,p.title)) {
                fprintf(stderr,"style=%lx bounds=%ldx%ld title=%ls\n",actual_style,
                    bounds.right-bounds.left,bounds.bottom-bounds.top,p.title);
                last_style=actual_style;
                last_bounds=bounds;
                wcsncpy(last_title,p.title,ARRAYSIZE(last_title)-1);
            }
            if (samples==changed && samples<2 && (full ? is_full : IsZoomed(p.window)) && wcscmp(p.title,L"Mode 93x27")) {
                HWND view=FindWindowExW(p.window,NULL,L"TermenViewWindow",NULL);
                int cols,rows;
                if (!view || swscanf(p.title,L"Mode %dx%d",&cols,&rows)!=2 ||
                    !check_edges(p.window,cols,rows,1,full,0)) continue;
                ++samples;
                if (full) {
                    if (!toggle_probe(view)) { samples=-1; break; }
                } else {
                    DWORD style=(DWORD)GetWindowLongPtrW(p.window,GWL_STYLE);
                    if (!!(style&WS_CAPTION)==(hidden || undecorated) || !!(style&WS_POPUP)!=undecorated) {
                        fprintf(stderr,"unexpected maximized frame %lx\n",style);
                        samples=-1;
                        break;
                    }
                    DWORD_PTR result;
                    if (!SendMessageTimeoutW(p.window,WM_NCLBUTTONDBLCLK,HTCAPTION,0,
                                             SMTO_ABORTIFHUNG,1000,&result) || !!IsZoomed(p.window)==caption) {
                        samples=-1;
                        break;
                    }
                    if (keyboard_mode) {
                        PostMessageW(view,WM_KEYDOWN,VK_F7,1);
                        PostMessageW(view,WM_KEYUP,VK_F7,1L<<30);
                    } else if (!caption) PostMessageW(p.window,WM_SYSCOMMAND,SC_RESTORE,0);
                }
            } else if (samples>changed && !is_full && !IsZoomed(p.window) &&
                       !wcscmp(p.title,L"Mode 93x27") && check_edges(p.window,93,27,1,0,hidden ? 3 : 0)) {
                if (!!(GetWindowLongPtrW(p.window,GWL_STYLE)&WS_CAPTION)==undecorated) break;
                if (++changed==1) {
                    if (full) {
                        HWND view=FindWindowExW(p.window,NULL,L"TermenViewWindow",NULL);
                        if (!toggle_probe(view)) { samples=-1; break; }
                    } else if (keyboard_mode) {
                        HWND view=FindWindowExW(p.window,NULL,L"TermenViewWindow",NULL);
                        PostMessageW(view,WM_KEYDOWN,VK_F8,1);
                        PostMessageW(view,WM_KEYUP,VK_F8,1L<<30);
                        for (int i=0;i<100 && !IsIconic(p.window);i++) Sleep(10);
                        if (!IsIconic(p.window)) { samples=-1;break; }
                        PostMessageW(p.window,WM_SYSCOMMAND,SC_RESTORE,0);
                        for (int i=0;i<100 && IsIconic(p.window);i++) Sleep(10);
                        if (IsIconic(p.window)) { samples=-1;break; }
                        PostMessageW(view,WM_KEYDOWN,VK_F7,1);
                        PostMessageW(view,WM_KEYUP,VK_F7,1L<<30);
                    } else PostMessageW(p.window,WM_SYSCOMMAND,SC_MAXIMIZE,0);
                } else if (full && !SetEvent(captured)) { samples=-1; break; }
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
            if ((!samples || (samples==1 && minimized)) && check_edges(p.window,120,30,0,0,0)) {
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
        if (!wcscmp(p.title, L"Termen configuration test")) ++samples;
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    fprintf(stderr, "exit=%lu initial=%d changed=%d placed=%d\n", code, samples, changed, p.placed);
    if (custom) return code!=130 || samples!=5;
    if (full) CloseHandle(captured);
    if (full || maximized) return code || samples!=2 || changed!=2;
    if (fetch) {
        fprintf(stderr,"fastfetch ready=%d captures=%d verified=%d\n",
                WaitForSingleObject(ready,0)==WAIT_OBJECT_0,attempts,samples);
        CloseHandle(ready);
        CloseHandle(captured);
        return code || samples!=1;
    }
    if (sixel) return code || !samples;
    if (mouse) return code || samples!=9;
    if (timer) return code || !samples || !changed;
    if (grid) return code!=0 || !p.placed || (edges && samples!=2) || (pixels && !samples);
    if (directory) return code!=0;
    if (quoted) return code != 37;
    return code || (locked ? samples < 5 || changed != 0 : changed < 5);
}
