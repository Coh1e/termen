/* Real fzf under ConPTY, driven through both the public session and a C view. */
#include <termole/cview.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static void pump(void)
{
    MSG m;
    while (PeekMessageW(&m,NULL,0,0,PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    Sleep(10);
}

static int wait_text(termole_session *s,const char *wanted,const char *absent)
{
    ULONGLONG end=GetTickCount64()+8000;
    do {
        pump();
        char *text=NULL;
        size_t len=0;
        if (termole_session_get_screen_text(s,&text,&len)!=TERMOLE_STATUS_OK || !text) return 0;
        int ok=strstr(text,wanted) && (!absent || !strstr(text,absent));
        if (!ok && GetTickCount64()>=end) fprintf(stderr,"wanted %s, got:\n%s\n",wanted,text);
        termole_free(text);
        if (ok) return 1;
    } while (GetTickCount64()<end);
    return 0;
}

enum phase { MAIN, LIST, FILTERED, APP_FILTERED, CANCELLED, SELECTED, APP_SELECTED };

/* A single 'b' already leaves banana as the only match. Wait for all of
   "> ban" and the cursor in the standalone 81x25 grid before Enter. */
static int query_ready(const DWORD *pixels,int width,int rows,int height)
{
    int cell=width/81;
    if (!cell || height<1 || rows<25*height) return 0;
    DWORD bg=pixels[width/2];
    int ink[4]={0};
    for (int j=24*height;j<25*height;++j)
        for (int i=2*cell;i<6*cell;++i)
            ink[i/cell-2]+=pixels[j*width+i]!=bg;
    printf("query ink=%d,%d,%d cursor=%d\n",ink[0],ink[1],ink[2],ink[3]);
    return ink[0] && ink[1] && ink[2] && ink[3];
}
static int restored(const DWORD *pixels,int width,int height,int cell,int rows,enum phase phase)
{
    int last=phase==CANCELLED ? 3 : phase==APP_SELECTED ? 7 : 6;
    int column=phase==CANCELLED ? 6 : 5;
    if (cell<1 || height<1 || (last+1)*height>rows || (column+1)*cell>width) return 0;
    DWORD bg=pixels[width/2];
    for (int row=0;row<=last;++row) {
        int ink=0;
        for (int j=row*height;j<(row+1)*height;++j)
            for (int i=0;i<width/2;++i) ink+=pixels[j*width+i]!=bg;
        if (ink<20) return 0;
    }
    int cursor=0;
    for (int j=last*height;j<(last+1)*height;++j)
        for (int i=column*cell;i<(column+1)*cell;++i) cursor+=pixels[j*width+i]!=bg;
    printf("restored cursor pixels=%d\n",cursor);
    return cursor>50;
}
static int capture(HWND view,const char *file,enum phase phase,int y,int height)
{
    RECT r;
    if (!GetClientRect(view,&r) || r.right<=0 || r.bottom<=0) return 0;
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=r.right;
    info.bmiHeader.biHeight=-r.bottom;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    DWORD size=r.right*r.bottom*4;
    BITMAPFILEHEADER header={0};
    header.bfType=0x4d42;
    header.bfOffBits=sizeof header+sizeof info.bmiHeader;
    header.bfSize=header.bfOffBits+size;
    HDC dc=GetDC(view), copy=CreateCompatibleDC(dc);
    void *bits=NULL;
    HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);
    HGDIOBJ old=SelectObject(copy,image);
    int ok=image && PrintWindow(view,copy,PW_CLIENTONLY);
    GdiFlush();
    FILE *f=ok ? fopen(file,"wb") : NULL;
    ok=f && fwrite(&header,sizeof header,1,f)==1 && fwrite(&info.bmiHeader,sizeof info.bmiHeader,1,f)==1 &&
       fwrite(bits,size,1,f)==1;
    if (f && fclose(f)) ok=0;
    if (ok) {
        const DWORD *pixels=bits;
        DWORD bg=pixels[r.right/2];
        int top=0,bottom=0,pointer=0,above=0,footer=0;
        for (int row=0;row<r.bottom;++row) for (int x=0;x<r.right;++x) {
            DWORD rgb=pixels[row*r.right+x];
            if (rgb==bg) continue;
            if (row<r.bottom/2) ++top;
            else ++bottom;
            if (row>=y && row<y+height && x<10 && ((rgb>>16)&255)>(rgb&255)+40) ++pointer;
            if (row>=y-((phase==FILTERED || phase==APP_FILTERED) ? 2 : 1)*height && row<y && x>=20 && x<160) ++above;
            if (row>=y+height && row<y+2*height) ++footer;
        }
        printf("%s top=%d bottom=%d pointer=%d above=%d footer=%d\n",file,top,bottom,pointer,above,footer);
        if (phase>=CANCELLED)
            ok=bottom==0 && restored(pixels,r.right,height,y,r.bottom,phase);
        else if (phase==MAIN) ok=top>50 && bottom==0;
        else ok=pointer>20 && footer>100 && (phase==LIST ? above>40 : above==0);
        if (ok && phase==APP_FILTERED) ok=query_ready(pixels,r.right,r.bottom,height);
    }
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    return ok;
}


/* Measure the solid background between fzf's pointer and its label. */
static int highlight(HWND view)
{
    RECT r;
    if (!GetClientRect(view,&r)) return 0;
    HDC dc=GetDC(view),mem=CreateCompatibleDC(dc);
    HBITMAP image=CreateCompatibleBitmap(dc,r.right,r.bottom);
    if (!image || !mem) {
        if (image) DeleteObject(image);
        if (mem) DeleteDC(mem);
        ReleaseDC(view,dc);
        return 0;
    }
    HGDIOBJ old=SelectObject(mem,image);
    PrintWindow(view,mem,PW_CLIENTONLY);
    COLORREF bg=GetPixel(mem,r.right/2,10);
    int step=r.right/81;
    int y0=-1,run=0;
    COLORREF last=CLR_INVALID;
    for (int y=r.bottom/2;y<r.bottom;++y) {
        COLORREF a=GetPixel(mem,step+2,y);
        if (a!=CLR_INVALID && a!=bg && a==GetPixel(mem,step+5,y)) {
            run=a==last ? run+1 : 1;
            if (run>=8) { y0=y-run+1; break; }
        } else run=0;
        last=a;
    }
    SelectObject(mem,old);
    DeleteObject(image);
    DeleteDC(mem);
    ReleaseDC(view,dc);
    return y0;
}

static int wait_band(HWND view,int initial,int direction)
{
    ULONGLONG end=GetTickCount64()+3000;
    int y;
    do {
        pump();
        y=highlight(view);
        if (y>0 && (!initial || (direction<0 ? y<initial-5 : y==initial))) return y;
    } while (GetTickCount64()<end);
    fprintf(stderr,"selection y=%d initial=%d direction=%d\n",y,initial,direction);
    return 0;
}

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); goto done; } } while (0)
static int wait_capture(HWND view,const char *name,enum phase phase,int y,int height)
{
    ULONGLONG deadline=GetTickCount64()+4000;
    do {
        if (!IsWindow(view)) return 0;
        if (capture(view,name,phase,y,height)) return 1;
        Sleep(40);
    } while (GetTickCount64()<deadline);
    return 0;
}

/* Standalone has no Session handle. Check the actual window, and have cmd
   verify the exit codes, selected line and the next input independently. */
static int standalone(const wchar_t *app,const wchar_t *work,const wchar_t *script)
{
    wchar_t title[80],cmd[2048],config[MAX_PATH],result[MAX_PATH];
    PROCESS_INFORMATION pi={0};
    STARTUPINFOW si={0};
    si.cb=sizeof si;
    int ok=0;
    HWND view=NULL;
    HANDLE job=NULL;
    swprintf(title,80,L"Termole fzf %lu",GetCurrentProcessId());
    swprintf(config,MAX_PATH,L"%ls\\isolated.toml",work);
    swprintf(result,MAX_PATH,L"%ls\\choice.txt",work);
    FILE *file=_wfopen(config,L"wb");
    REQUIRE(file);
    fputs("[main]\npad='0x0'\ninitial-window-size-chars='81x25'\n",file);
    REQUIRE(!fclose(file));
    int n=swprintf(cmd,2048,L"\"%ls\" --config \"%ls\" --borderless --title \"%ls\" -e cmd.exe /D /Q /C \"%ls\"",
                   app,config,title,script);
    REQUIRE(n>0 && n<2048);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit={0};
    limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    job=CreateJobObjectW(NULL,NULL);
    REQUIRE(job && SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limit,sizeof limit));
    REQUIRE(CreateProcessW(app,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,NULL,work,&si,&pi));
    if (!AssignProcessToJobObject(job,pi.hProcess)) {
        TerminateProcess(pi.hProcess,1);
        goto done;
    }
    ResumeThread(pi.hThread);
    for (int i=0;i<800 && !view && WaitForSingleObject(pi.hProcess,10)==WAIT_TIMEOUT;++i) {
        HWND parent=FindWindowW(NULL,title);
        DWORD pid=0;
        if (parent && IsWindowVisible(parent)) GetWindowThreadProcessId(parent,&pid);
        if (pid==pi.dwProcessId) view=FindWindowExW(parent,NULL,L"TermoleViewWindow",NULL);
    }
    REQUIRE(view && wait_capture(view,"fz-app-main.bmp",MAIN,0,0));
    PostMessageW(view,WM_KEYDOWN,VK_RETURN,0x1c0001);
    int y=wait_band(view,0,0);
    /* The test config requests 25 rows. The default selection is three
       rows from the bottom, with the status line and prompt below it. */
    REQUIRE(y>22 && wait_capture(view,"fz-app-first.bmp",LIST,y,y/22));
    PostMessageW(view,WM_KEYDOWN,VK_UP,0x1480001);
    int up=wait_band(view,y,-1);
    REQUIRE(up && y-up>5);
    int height=y-up;
    REQUIRE(wait_capture(view,"fz-app-up.bmp",LIST,up,height));
    PostMessageW(view,WM_KEYDOWN,VK_DOWN,0x1500001);
    REQUIRE(wait_band(view,y,1) && wait_capture(view,"fz-app-down.bmp",LIST,y,height));
    PostMessageW(view,WM_KEYDOWN,VK_ESCAPE,0x10001);
    RECT rect;
    REQUIRE(GetClientRect(view,&rect));
    int cell=rect.right/81;
    REQUIRE(wait_capture(view,"fz-app-cancel.bmp",CANCELLED,cell,height));
    PostMessageW(view,WM_KEYDOWN,VK_RETURN,0x1c0001);
    REQUIRE(wait_capture(view,"fz-app-second.bmp",LIST,y,height));
    for (const char *p="ban";*p;++p) PostMessageW(view,WM_CHAR,*p,1);
    REQUIRE(wait_capture(view,"fz-app-filtered.bmp",APP_FILTERED,y,height));
    PostMessageW(view,WM_KEYDOWN,VK_RETURN,0x1c0001);
    REQUIRE(wait_capture(view,"fz-app-return.bmp",APP_SELECTED,cell,height));
    for (const char *p="hello";*p;++p) PostMessageW(view,WM_CHAR,*p,1);
    PostMessageW(view,WM_KEYDOWN,VK_RETURN,0x1c0001);
    DWORD code=1;
    REQUIRE(WaitForSingleObject(pi.hProcess,8000)==WAIT_OBJECT_0);
    REQUIRE(GetExitCodeProcess(pi.hProcess,&code));
    if (code) fprintf(stderr,"standalone exit=%lu (31 cancel, 32 select, 33 post-selection input)\n",code);
    REQUIRE(!code);
    file=_wfopen(result,L"rb");
    REQUIRE(file);
    char line[32]={0};
    size_t bytes=fread(line,1,sizeof line,file);
    fclose(file);
    REQUIRE((bytes==7 && !memcmp(line,"banana\n",7)) || (bytes==8 && !memcmp(line,"banana\r\n",8)));
    ok=1;
done:
    if (job) CloseHandle(job);
    if (pi.hThread) CloseHandle(pi.hThread);
    if (pi.hProcess) {
        WaitForSingleObject(pi.hProcess,2000);
        CloseHandle(pi.hProcess);
    }
    DeleteFileW(config);
    DeleteFileW(result);
    return ok;
}

int wmain(int argc,wchar_t **argv)
{
    int app=argc==4 && !wcscmp(argv[2],L"standalone");
    /* Match the standalone manifest so PrintWindow includes the last rows. */
    if (app) SetProcessDPIAware();
    if (argc!=3 && !app) return 2;
    int embedded=!wcscmp(argv[2],L"view"),ok=0;
    wchar_t dir[MAX_PATH],work[MAX_PATH],script[MAX_PATH]={0},items[MAX_PATH]={0};
    int created=0;
    termole_session *s=NULL;
    termole_cview *cv=NULL;
    HWND parent=NULL,view=NULL;
    REQUIRE(SetEnvironmentVariableW(L"TERMOLE_TEST_FZF",argv[1]));
    SetEnvironmentVariableW(L"NO_COLOR",NULL);
    SetEnvironmentVariableW(L"FZF_DEFAULT_OPTS",NULL);
    SetEnvironmentVariableW(L"FZF_DEFAULT_OPTS_FILE",NULL);
    DWORD n=GetTempPathW(MAX_PATH,dir);
    REQUIRE(n && n<MAX_PATH-48);
    REQUIRE(swprintf(work,MAX_PATH,L"%lstermole-fzf-%lu",dir,GetCurrentProcessId())>0);
    REQUIRE(CreateDirectoryW(work,NULL));
    created=1;
    REQUIRE(swprintf(script,MAX_PATH,L"%ls\\run.cmd",work)>0);
    REQUIRE(swprintf(items,MAX_PATH,L"%ls\\items.txt",work)>0);
    FILE *file=_wfopen(items,L"wb");
    REQUIRE(file);
    fputs("apple\r\nbanana\r\ncherry\r\n",file);
    REQUIRE(!fclose(file));
    file=_wfopen(script,L"wb");
    REQUIRE(file);
    fputs("@echo off\r\necho MAIN-READY\r\n",file);
    const char *run="type \"%~dp0items.txt\" | \"%TERMOLE_TEST_FZF%\"\r\n";
    if (embedded || app) {
        fputs("set /p start=START:\r\n",file);
        fputs(run,file);
        if (app) fputs("if not \"%errorlevel%\"==\"130\" exit /b 31\r\n",file);
        fputs("echo CANCEL=%errorlevel%\r\nset /p again=AGAIN:\r\n",file);
    }
    if (app) {
        fputs("type \"%~dp0items.txt\" | \"%TERMOLE_TEST_FZF%\" >\"%~dp0choice.txt\"\r\n"
              "if not \"%errorlevel%\"==\"0\" exit /b 32\r\n"
              "type \"%~dp0choice.txt\"\r\necho SELECT=0\r\necho MAIN-RESTORED\r\n"
              "set /p post=POST:\r\nif not \"%post%\"==\"hello\" exit /b 33\r\nexit /b 0\r\n",file);
        REQUIRE(!fclose(file));
        ok=standalone(argv[3],work,script);
        goto done;
    }
    fputs(run,file);
    fputs("echo SELECT=%errorlevel%\r\nset /p post=POST:\r\necho AFTER=%post%\r\n"
          "set /p end=END:\r\nexit /b 0\r\n",file);
    REQUIRE(!fclose(file));
    const wchar_t *args[]={L"/d",L"/q",L"/c",script};
    termole_session_options opts=TERMOLE_SESSION_OPTIONS_INIT;
    opts.program=L"cmd.exe";
    opts.arguments=args;
    opts.argument_count=4;
    opts.columns=80;
    opts.rows=20;
    REQUIRE(!termole_session_create(&opts,&s));
    if (embedded) {
        parent=CreateWindowExW(0,L"STATIC",L"Termole fzf",WS_POPUP,0,0,900,600,
                               NULL,NULL,GetModuleHandleW(NULL),NULL);
        termole_cview_options vo=TERMOLE_CVIEW_OPTIONS_INIT;
        vo.style.unfocused_cursor=1;
        REQUIRE(parent && !termole_cview_create(parent,s,&vo,&cv));
        view=termole_cview_hwnd(cv);
        MoveWindow(view,0,0,900,600,TRUE);
        ShowWindow(parent,SW_SHOWNOACTIVATE);
        REQUIRE(wait_text(s,"START:",NULL));
        REQUIRE(capture(view,"fz-main.bmp",MAIN,0,0));
        SendMessageW(view,WM_CHAR,'\r',1);
    }
    int y=0,height=0,cell=0;
    REQUIRE(wait_text(s,"banana","MAIN-READY"));
    if (embedded) {
        REQUIRE(wait_text(s,"cherry",NULL));
        y=wait_band(view,0,0);
        REQUIRE(y);
        REQUIRE(wait_text(s,"\xe2\x96\x8c",NULL));
        SendMessageW(view,WM_KEYDOWN,VK_UP,0x1480001);
        int up=wait_band(view,y,-1);
        REQUIRE(up);
        height=y-up;
        REQUIRE(height>5 && capture(view,"fz-up.bmp",LIST,up,height));
        SendMessageW(view,WM_KEYDOWN,VK_DOWN,0x1500001);
        REQUIRE(wait_band(view,y,1));
        REQUIRE(capture(view,"fz-down.bmp",LIST,y,height));
        SendMessageW(view,WM_CHAR,27,1);
        REQUIRE(wait_text(s,"AGAIN:","banana"));
        uint16_t cols,rows;
        REQUIRE(!termole_session_get_size(s,&cols,&rows) && cols);
        cell=900/cols;
        REQUIRE(wait_capture(view,"fz-cancel.bmp",CANCELLED,cell,height));
        REQUIRE(wait_text(s,"CANCEL=130",NULL) && wait_text(s,"MAIN-READY",NULL));
        SendMessageW(view,WM_CHAR,'\r',1);
        REQUIRE(wait_text(s,"banana","MAIN-READY"));
        for (const char *p="ban";*p;++p) SendMessageW(view,WM_CHAR,*p,1);
    } else REQUIRE(!termole_session_write(s,"ban",3));
    REQUIRE(wait_text(s,"1/3","apple") && wait_text(s,"banana","cherry"));
    if (embedded) {
        REQUIRE(capture(view,"fz-filtered.bmp",FILTERED,y,height));
        SendMessageW(view,WM_CHAR,'\r',1);
    }
    else REQUIRE(!termole_session_send_key(s,TERMOLE_KEY_ENTER));
    REQUIRE(wait_text(s,"POST:","1/3") && wait_text(s,"SELECT=0",NULL));
    REQUIRE(wait_text(s,"banana",NULL) && wait_text(s,"MAIN-READY",NULL));
    if (embedded) REQUIRE(wait_capture(view,"fz-return.bmp",SELECTED,cell,height));
    REQUIRE(!termole_session_write(s,"hello\r",6) && wait_text(s,"AFTER=hello",NULL));
    REQUIRE(!termole_session_send_key(s,TERMOLE_KEY_ENTER));
    int running=1;
    for (int i=0;i<500 && running;++i) {
        pump();
        REQUIRE(!termole_session_is_running(s,&running));
    }
    int32_t code=-1;
    REQUIRE(!running && !termole_session_get_exit_code(s,&code) && !code);
    ok=1;
done:
    if (cv) termole_cview_destroy(cv);
    if (s) termole_session_destroy(s);
    if (parent) DestroyWindow(parent);
    if (created) {
        if (*items) DeleteFileW(items);
        if (*script) DeleteFileW(script);
        RemoveDirectoryW(work);
    }
    return !ok;
}
