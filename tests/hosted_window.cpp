// Run only against a private test server. Its GUI, not the client, owns the PTY.
#include "ipc/hosted.h"
#include "ipc/session_protocol.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <propsys.h>
#include <propkey.h>
#else
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

static bool grid(int cols,int rows)
{
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    return GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE),&info) &&
        info.srWindow.Right-info.srWindow.Left+1==cols && info.srWindow.Bottom-info.srWindow.Top+1==rows;
#else
    winsize size{};
    return !ioctl(0,TIOCGWINSZ,&size) && size.ws_col==cols && size.ws_row==rows;
#endif
}

static int child()
{
#ifdef _WIN32
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE),out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(in,ENABLE_PROCESSED_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
#else
    termios mode{};
    if (tcgetattr(0,&mode)) return 2;
    cfmakeraw(&mode);
    if (tcsetattr(0,TCSANOW,&mode)) return 2;
#endif
    if (!grid(80,24)) return 4;
    for (char key : {'a','q'}) {
        if (key=='q') {
            for (int i=0;i<100 && !grid(100,30);i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (!grid(100,30)) return 5;
        }
        std::printf("\033[?25l\033[48;2;%sm\033[2J\033[HIPC-KEPT",key=='a' ? "30;55;220" : "220;30;55");
        std::fflush(stdout);
        if (std::getchar()!=key) return 3;
    }
    return 7;
}

static bool protocol(uint32_t pid)
{
    using namespace termole::ipc;
    std::array<uint8_t,TERMOLE_IPC_HEADER_SIZE> bytes{};
    termole_ipc_header header{};
    termole_ipc_write_header(bytes.data(),{17,TERMOLE_IPC_FRAME,TERMOLE_IPC_VERSION});
    if (!termole_ipc_read_header(bytes.data(),&header) || header.size!=17 ||
        header.type!=TERMOLE_IPC_FRAME || header.version!=TERMOLE_IPC_VERSION) return false;
    termole_ipc_store_u32(bytes.data(),TERMOLE_IPC_MAX_PAYLOAD+1);
    if (termole_ipc_read_header(bytes.data(),&header)) return false;

    // Send a valid list request with only the version changed. The server
    // must close that connection and still accept the next valid client.
    if (!server_list(pid)) return false;
    std::string error;
    auto peer=connect_local(host_endpoint(pid),error);
    if (peer==invalid_handle) return false;
    termole_ipc_write_header(bytes.data(),{0,0x32,TERMOLE_IPC_VERSION+1});
    uint8_t first;
    bool rejected=expected_peer(peer,pid) && send_bytes(peer,bytes) && !read_bytes(peer,{&first,1});
    close_local(peer);
    return rejected && server_list(pid);
}

#ifdef _WIN32
// A managed redirect can put a pipe between the child and the output file.
// Pass the file handle directly and require exclusive access while still live.
static int redirected_pid(const wchar_t *exe,const wchar_t *path)
{
    SECURITY_ATTRIBUTES attr{sizeof attr,nullptr,TRUE};
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,&attr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return 20;
    HANDLE sink=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            &attr,OPEN_EXISTING,0,nullptr);
    if (sink==INVALID_HANDLE_VALUE) { CloseHandle(file); return 21; }
    STARTUPINFOW startup{sizeof startup};
    startup.dwFlags=STARTF_USESTDHANDLES;
    startup.hStdInput=startup.hStdError=sink;
    startup.hStdOutput=file;
    PROCESS_INFORMATION process{};
    std::wstring args=L"\""+std::wstring(exe)+L"\" -s -p 1";
    BOOL started=CreateProcessW(exe,args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,
                                nullptr,nullptr,&startup,&process);
    CloseHandle(file);
    CloseHandle(sink);
    if (!started) return 22;
    CloseHandle(process.hThread);
    const auto expected=std::to_string(process.dwProcessId)+"\n";
    int result=23;
    for (int i=0;i<200;i++) {
        if (WaitForSingleObject(process.hProcess,10)!=WAIT_TIMEOUT) { result=24; break; }
        file=CreateFileW(path,GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
        if (file==INVALID_HANDLE_VALUE) continue;
        char bytes[32];
        DWORD n=0;
        result=ReadFile(file,bytes,sizeof bytes,&n,nullptr) && std::string_view(bytes,n)==expected &&
               WaitForSingleObject(process.hProcess,0)==WAIT_TIMEOUT ? 0 : 25;
        CloseHandle(file);
        break;
    }
    TerminateProcess(process.hProcess,0);
    if (WaitForSingleObject(process.hProcess,5000)!=WAIT_OBJECT_0) result=26;
    CloseHandle(process.hProcess);
    return result;
}

static bool sample(uint32_t pid,const char *title,bool red,char key)
{
    HWND parent=FindWindowA("TermoleCGui",title);
    DWORD owner=0;
    if (!parent || !GetWindowThreadProcessId(parent,&owner) || owner!=pid || !IsWindowVisible(parent)) return false;
    HWND view=FindWindowExW(parent,nullptr,L"TermoleViewWindow",nullptr);
    if (!view) return false;
    HDC dc=GetDC(view),copy=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,241,81);
    HGDIOBJ old=SelectObject(copy,bitmap);
    bool ok=old && PrintWindow(view,copy,PW_CLIENTONLY);
    for (int x : {80,160,240})
        ok=ok && GetPixel(copy,x,80)==(red ? RGB(220,30,55) : RGB(30,55,220));
    SelectObject(copy,old);
    DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    if (ok && !red) {
        RECT outer{},client{};
        if (!GetWindowRect(parent,&outer) || !GetClientRect(view,&client)) return false;
        static bool reported;
        if (!reported) {
            std::fprintf(stderr,"client %ldx%ld at %u DPI\n",client.right,client.bottom,GetDpiForWindow(view));
            reported=true;
        }
        // Only the grid grows from 80x24 to 100x30. Padding stays fixed.
        const auto dpi=GetDpiForWindow(view);
        client.right-=2*MulDiv(8,dpi,96);
        client.bottom-=2*MulDiv(6,dpi,96);
        if (client.right<=0 || client.bottom<=0 || client.right%80 || client.bottom%24) return false;
        if (!SetWindowPos(parent,nullptr,0,0,outer.right-outer.left+client.right/4,
                          outer.bottom-outer.top+client.bottom/4,
                          SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) return false;
    }
    return ok && PostMessageW(view,WM_CHAR,key,1);
}
#else
static Display *display;
static Window named_window(const char *title)
{
    Window root=DefaultRootWindow(display),parent,*children=nullptr,view=None;
    unsigned count=0;
    if (!XQueryTree(display,root,&root,&parent,&children,&count)) return None;
    for (unsigned i=0;i<count;i++) {
        char *name=nullptr;
        if (XFetchName(display,children[i],&name)) {
            if (std::string_view(title)==name) view=children[i];
            XFree(name);
        }
    }
    XFree(children);
    return view;
}

// Xvfb has no window manager. Inspect the mapped window's initial EWMH request.
static int geometry(const char *title,std::string_view mode)
{
    Atom state=XInternAtom(display,"_NET_WM_STATE",False);
    Atom full=XInternAtom(display,"_NET_WM_STATE_FULLSCREEN",False);
    Atom horiz=XInternAtom(display,"_NET_WM_STATE_MAXIMIZED_HORZ",False);
    Atom vert=XInternAtom(display,"_NET_WM_STATE_MAXIMIZED_VERT",False);
    for (int i=0;i<150;i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        Window view=named_window(title);
        XWindowAttributes attr{};
        if (!view || !XGetWindowAttributes(display,view,&attr) || attr.map_state!=IsViewable) continue;
        Atom type=None;
        int format=0;
        unsigned long count=0,left=0;
        unsigned char *data=nullptr;
        if (XGetWindowProperty(display,view,state,0,8,False,XA_ATOM,&type,&format,&count,&left,&data)!=Success)
            return 6;
        auto values=reinterpret_cast<Atom *>(data);
        bool ok=mode=="normal" ? type==None && attr.width==643 && attr.height==359 :
            type==XA_ATOM && format==32 && !left && attr.width==671 && attr.height==373 &&
            (mode=="fullscreen" ? count==1 && values[0]==full :
             count==2 && ((values[0]==horiz && values[1]==vert) || (values[1]==horiz && values[0]==vert)));
        if (data) XFree(data);
        XClassHint hint{};
        if (!XGetClassHint(display,view,&hint)) return 9;
        ok=ok && hint.res_name && hint.res_class && std::string_view(hint.res_name)=="termole" &&
            std::string_view(hint.res_class)=="Termole.Geometry";
        XFree(hint.res_name);
        XFree(hint.res_class);
        std::fprintf(stderr,"%s %dx%d state count=%lu\n",title,attr.width,attr.height,count);
        return ok ? 0 : 7;
    }
    return 8;
}

static bool send_key(Window view,KeySym key)
{
    XEvent e{};
    e.xkey.window=view;
    e.xkey.root=DefaultRootWindow(display);
    e.xkey.same_screen=True;
    e.xkey.keycode=XKeysymToKeycode(display,key);
    e.xkey.type=KeyPress;
    if (!e.xkey.keycode || !XSendEvent(display,view,False,KeyPressMask,&e)) return false;
    e.xkey.type=KeyRelease;
    if (!XSendEvent(display,view,False,KeyReleaseMask,&e)) return false;
    XFlush(display);
    return true;
}

static bool sample(uint32_t,const char *title,bool red,char key)
{
    Window view=named_window(title);
    XWindowAttributes attr{};
    if (!view || !XGetWindowAttributes(display,view,&attr) || attr.map_state!=IsViewable) return false;
    XImage *image=XGetImage(display,view,80,80,161,1,AllPlanes,ZPixmap);
    if (!image) return false;
    bool ok=true;
    for (int x : {0,80,160}) ok=ok && XGetPixel(image,x,0)==(red ? 0xdc1e37 : 0x1e37dc);
    XDestroyImage(image);
    if (!ok) return false;
    if (!red) {
        XSizeHints hints{};
        long supplied=0;
        if (!XGetWMNormalHints(display,view,&hints,&supplied) || !(hints.flags&PResizeInc)) return false;
        XResizeWindow(display,view,attr.width+20*hints.width_inc,attr.height+6*hints.height_inc);
    }
    return send_key(view,key);
}
#endif

#ifdef _WIN32
static bool geometry_app_id(HWND window)
{
    IPropertyStore *store=nullptr;
    if (FAILED(SHGetPropertyStoreForWindow(window,IID_PPV_ARGS(&store)))) return false;
    PROPVARIANT id{};
    bool ok=SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID,&id)) && id.vt==VT_LPWSTR &&
        id.pwszVal && std::wstring_view(id.pwszVal)==L"Termole.Geometry";
    PropVariantClear(&id);
    store->Release();
    return ok;
}

// Round-trip through the real search overlay on the same owner and GUI thread.
static bool search_roundtrip(HWND window,HWND view,const char *title)
{
    DWORD owner=0;
    DWORD thread=GetWindowThreadProcessId(window,&owner);
    RECT client{};
    if (!thread || !GetClientRect(view,&client)) return false;
    HDC dc=GetDC(view),copy=CreateCompatibleDC(dc);
    HBITMAP bitmap=CreateCompatibleBitmap(dc,client.right,client.bottom);
    HGDIOBJ old=SelectObject(copy,bitmap);
    bool ok=old!=nullptr;
    for (int key : {VK_F5,0x9f98,VK_ESCAPE}) {
        bool posted=ok && (key==0x9f98 ? PostMessageW(view,WM_CHAR,key,1) :
            PostMessageW(view,WM_KEYDOWN,key,1) && PostMessageW(view,WM_KEYUP,key,0xc0000001));
        if (!posted) { ok=false; break; }
        ok=false;
        for (int i=0;i<100;++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            DWORD pid=0;
            char visible_title[256]={};
            if (!GetWindowTextA(window,visible_title,sizeof visible_title) ||
                std::string_view(visible_title)!=title ||
                GetWindowThreadProcessId(window,&pid)!=thread || pid!=owner ||
                !PrintWindow(view,copy,PW_CLIENTONLY)) break;
            int match=0,miss=0;
            for (int y=client.bottom-2;y>=client.bottom-64;y-=4)
                for (int x=client.right-2;x>=client.right-144;x-=12) {
                    COLORREF c=GetPixel(copy,x,y);
                    match+=c==RGB(0x12,0x74,0x56);
                    miss+=c==RGB(0xab,0x23,0x45);
                }
            if (key==VK_F5 ? match>=10 : key==0x9f98 ? miss>=10 : !match && !miss) {
                ok=true;
                break;
            }
        }
        if (!ok) std::fprintf(stderr,"%s search transition failed at %d\n",title,key);
    }
    if (old) SelectObject(copy,old);
    DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    if (ok) std::printf("%s search entered, edited and cancelled without title changes\n",title);
    return ok;
}

// v0.2.9 hosted.zig checkWindowKeys. Check the frame as well as the
// bounds: a maximized borderless popup is still in fullscreen mode.
static bool window_keys(HWND window,HWND view,const char *title)
{
    enum Mode { normal, maximized, fullscreen, minimized };
    struct Step { UINT key; Mode expected; bool direct=false; };
    constexpr Step steps[]={
        {VK_F6,maximized},{VK_F7,fullscreen},{VK_F7,maximized},{VK_F6,normal},
        {VK_F7,fullscreen},{VK_F6,maximized},{VK_F6,normal},{VK_F9,minimized},{0,normal},
        {VK_F6,maximized,true},{VK_F6,normal,true},{VK_F7,fullscreen,true},{VK_F7,normal,true}
    };
    RECT original{};
    MONITORINFO monitor{};
    monitor.cbSize=sizeof monitor;
    if (!GetWindowRect(window,&original) ||
        !GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)) return false;
    int index=0;
    for (auto step:steps) {
        ++index;
        if (!step.key) SendMessageW(window,WM_SYSCOMMAND,SC_RESTORE,0);
        else if (step.direct) {
            // Bypass the outer message filter as a nested ShowWindow pump would.
            SendMessageW(view,WM_KEYDOWN,step.key,1);
            SendMessageW(view,WM_KEYUP,step.key,0xc0000001);
        } else if (!PostMessageW(view,WM_KEYDOWN,step.key,1) ||
                 !PostMessageW(view,WM_KEYUP,step.key,0xc0000001)) return false;
        bool ok=false;
        for (int i=0;i<250 && !ok;++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            RECT bounds{};
            if (!GetWindowRect(window,&bounds)) return false;
            bool framed=(GetWindowLongW(window,GWL_STYLE)&WS_SYSMENU)!=0;
            switch (step.expected) {
            case normal: ok=framed && !IsZoomed(window) && !IsIconic(window) && EqualRect(&bounds,&original); break;
            case maximized: ok=framed && IsZoomed(window); break;
            case fullscreen: ok=!framed && EqualRect(&bounds,&monitor.rcMonitor); break;
            case minimized: ok=IsIconic(window); break;
            }
        }
        if (!ok) {
            std::fprintf(stderr,"%s step %d key %u style=%lx zoomed=%d iconic=%d\n",title,index,
                         step.key,(unsigned long)GetWindowLongW(window,GWL_STYLE),IsZoomed(window),IsIconic(window));
            return false;
        }
    }
    std::printf("%s nine window transitions and four direct transitions passed\n",title);
    return true;
}

static int geometry(DWORD pid,const char *title,std::string_view mode)
{
    bool restored=false;
    RECT client{},bounds{};
    int width=0,height=0;
    for (int i=0;i<200;i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        HWND window=FindWindowA("TermoleCGui",title);
        DWORD owner=0;
        if (!window || !IsWindowVisible(window) || !GetWindowThreadProcessId(window,&owner) || owner!=pid)
            continue;
        HWND view=FindWindowExW(window,nullptr,L"TermoleViewWindow",nullptr);
        UINT dpi=GetDpiForWindow(window);
        if (!view || !dpi || !GetWindowRect(window,&bounds) || !GetClientRect(window,&client)) continue;
        bool full=!(GetWindowLongW(window,GWL_STYLE)&WS_SYSMENU);
        if (!restored) {
            width=MulDiv(mode=="normal" ? 643 : 671,dpi,96);
            height=MulDiv(mode=="normal" ? 359 : 373,dpi,96);
            if (mode=="maximized") {
                if (!IsZoomed(window) || full) continue;
                if (!PostMessageW(window,WM_SYSCOMMAND,SC_RESTORE,0)) return 6;
            } else if (mode=="fullscreen") {
                MONITORINFO monitor{};
                monitor.cbSize=sizeof monitor;
                if (!full || IsZoomed(window) ||
                    !GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor) ||
                    !EqualRect(&bounds,&monitor.rcMonitor)) continue;
                if (!PostMessageW(view,WM_KEYDOWN,VK_F7,1) ||
                    !PostMessageW(view,WM_KEYUP,VK_F7,0xc0000001)) return 7;
            }
            restored=true;
            continue;
        }
        if (!full && !IsZoomed(window) && !IsIconic(window) && client.right==width && client.bottom==height) {
            if (!geometry_app_id(window)) return 10;
            if (mode=="normal" && !window_keys(window,view,title)) return 11;
            if (mode=="normal" && !search_roundtrip(window,view,title)) return 12;
            std::printf("%s %ldx%ld at %u DPI\n",title,client.right,client.bottom,dpi);
            return PostMessageW(window,WM_CLOSE,0,0) ? 0 : 8;
        }
    }
    std::fprintf(stderr,"%s restore requested=%d expected %dx%d got %ldx%ld\n",
        title,restored,width,height,client.right,client.bottom);
    return 9;
}
#endif

// Return the original top-level handle so the caller can verify that a
// failed reload and a timed-out shortcut never replaced the window.
static int shortcut(uint32_t pid,const char *title,std::string_view key)
{
    if (key!="F6" && key!="F7" && key!="F8" && key!="F9" && key!="id" && key!="identity"
#ifndef _WIN32
        && key!="close"
#endif
    ) return 4;
#ifdef _WIN32
    HWND window=FindWindowA("TermoleCGui",title);
    DWORD owner=0;
    DWORD thread=window ? GetWindowThreadProcessId(window,&owner) : 0;
    if (!thread || owner!=pid) return 5;
    HWND view=FindWindowExW(window,nullptr,L"TermoleViewWindow",nullptr);
    if (!view) return 6;
    if (key=="identity") {
        if (!geometry_app_id(window)) return 9;
    } else if (key!="id") {
        UINT vk=VK_F6+(key[1]-'6');
        UINT scan=MapVirtualKeyExW(vk,MAPVK_VK_TO_VSC,GetKeyboardLayout(thread));
        LPARAM bits=1|((scan&255)<<16);
        if (!scan || !PostMessageW(view,WM_KEYDOWN,vk,bits) ||
            !PostMessageW(view,WM_KEYUP,vk,bits|0xc0000000)) return 7;
    }
    std::printf("%p\n",static_cast<void *>(window));
#else
    (void)pid;
    if (!std::getenv("TERMOLE_TEST_PRIVATE_XVFB") || !(display=XOpenDisplay(nullptr))) return 5;
    Window window=named_window(title);
    bool ok=false;
    if (window && key=="identity") {
        XClassHint hint{};
        if (XGetClassHint(display,window,&hint)) {
            ok=hint.res_class && std::string_view(hint.res_class)=="Termole.Geometry";
            XFree(hint.res_name);
            XFree(hint.res_class);
        }
    } else if (window && key=="close") {
        XEvent event{};
        event.xclient.type=ClientMessage;
        event.xclient.window=window;
        event.xclient.message_type=XInternAtom(display,"WM_PROTOCOLS",False);
        event.xclient.format=32;
        event.xclient.data.l[0]=XInternAtom(display,"WM_DELETE_WINDOW",False);
        event.xclient.data.l[1]=CurrentTime;
        ok=XSendEvent(display,window,False,NoEventMask,&event);
    } else ok=window && (key=="id" || send_key(window,XK_F6+(key[1]-'6')));
    XCloseDisplay(display);
    if (!ok) return 7;
    std::printf("%lu\n",window);
#endif
    return 0;
}

int main(int argc,char **argv)
{
    if (argc==5 && std::string_view(argv[1])=="--shortcut")
        return shortcut(std::strtoul(argv[2],nullptr,10),argv[3],argv[4]);
    if (argc==2 && std::string_view(argv[1])=="--child") return child();
#ifdef _WIN32
    if (argc==4 && std::string_view(argv[1])=="--pid-file") {
        int count=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&count);
        int result=args && count==4 ? redirected_pid(args[2],args[3]) : 27;
        if (args) LocalFree(args);
        return result;
    }
    if (argc==5 && std::string_view(argv[1])=="--geometry") {
        if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return 5;
        return geometry(std::strtoul(argv[2],nullptr,10),argv[3],argv[4]);
    }
#else
    if (argc==4 && std::string_view(argv[1])=="--geometry") {
        if (!std::getenv("TERMOLE_TEST_PRIVATE_XVFB") || !(display=XOpenDisplay(nullptr))) return 5;
        int result=geometry(argv[2],argv[3]);
        XCloseDisplay(display);
        return result;
    }
#endif
    if (argc!=3) return 4;
    auto pid=static_cast<uint32_t>(std::strtoul(argv[1],nullptr,10));
#ifdef _WIN32
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
#else
    if (!std::getenv("TERMOLE_TEST_PRIVATE_XVFB") || !(display=XOpenDisplay(nullptr))) return 5;
#endif
    for (bool red : {false,true}) {
        bool ok=false;
        for (int i=0;i<150 && !ok;i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            ok=sample(pid,argv[2],red,red ? 'q' : 'a');
        }
        if (!ok) return red ? 11 : 10;
        if (!red && !protocol(pid)) return 12;
    }
#ifndef _WIN32
    XCloseDisplay(display);
#endif
    std::puts("80x24 blue -> resize + a -> 100x30 red -> q, incompatible peer rejected");
    return 0;
}
