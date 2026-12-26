#include "config.h"
#include "gui/cview_layout.h"
#include "windows_input_desktop.h"
#include <string.h>

static int child(int standalone)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE);
    DWORD n;
    if (!SetConsoleMode(in,ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE),L"ready",5,&n,NULL)) return 2;
    if (standalone) {
        const char output[]="\033[2J\033[Ha\r\nb\033]2;DialogReady\a";
        HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
        if (!SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING) ||
            !WriteFile(out,output,sizeof output-1,&n,NULL)) return 4;
    }
    for (const wchar_t *p=standalone ? L"a\rb" : L"a\rb!";*p;p++) {
        wchar_t ch;
        if (!ReadConsoleW(in,&ch,1,&n,NULL) || n!=1 || ch!=*p) return 3;
    }
    return 0;
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Sleep(5);
}

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"line %d: %s\n",__LINE__,#e); goto done; } } while (0)

static int standalone(const wchar_t *exe,int close_parent)
{
    int result=1,phase=0;
    wchar_t self[MAX_PATH],config[MAX_PATH],cmd[2048];
    STARTUPINFOW si={.cb=sizeof si,.lpDesktop=desktop_name};
    PROCESS_INFORMATION pi={0};
    CHECK(GetModuleFileNameW(NULL,self,MAX_PATH));
    DWORD length=GetFullPathNameW(L"dialog-test.toml",ARRAYSIZE(config),config,NULL);
    CHECK(length && length<ARRAYSIZE(config) && GetFileAttributesW(config)!=INVALID_FILE_ATTRIBUTES);
    CHECK(swprintf(cmd,ARRAYSIZE(cmd),L"\"%ls\" -c \"%ls\" -e \"%ls\" child app",exe,config,self)>0);
    CHECK(CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi));
    HWND owner=NULL;
    for (int i=0;i<250 && WaitForSingleObject(pi.hProcess,20)==WAIT_TIMEOUT;i++) {
        if (!phase) {
            owner=FindWindowW(L"TermoleCGui",L"DialogReady");
            DWORD pid=0;
            if (!owner || !GetWindowThreadProcessId(owner,&pid) || pid!=pi.dwProcessId) continue;
            HWND view=FindWindowExW(owner,NULL,L"TermoleViewWindow",NULL);
            RECT r;
            CHECK(view && GetClientRect(view,&r));
            LPARAM start=MAKELPARAM(1,1),end=MAKELPARAM(1,r.bottom/10+1);
            PostMessageW(view,WM_LBUTTONDOWN,MK_LBUTTON,start);
            PostMessageW(view,WM_MOUSEMOVE,MK_LBUTTON,end);
            PostMessageW(view,WM_LBUTTONUP,0,end);
            PostMessageW(view,WM_MBUTTONDOWN,MK_MBUTTON,end);
            PostMessageW(view,WM_MBUTTONUP,0,end);
            phase=1;
        } else if (phase==1) {
            HWND popup=GetWindow(owner,GW_ENABLEDPOPUP);
            if (!popup || popup==owner || !IsWindowVisible(popup)) continue;
            CHECK(GetWindow(popup,GW_OWNER)==owner && !IsWindowEnabled(owner));
            if (close_parent) PostMessageW(owner,WM_CLOSE,0,0);
            else {
                PostMessageW(popup,WM_KEYDOWN,VK_TAB,1);
                PostMessageW(popup,WM_KEYDOWN,VK_RETURN,1);
            }
            phase=2;
        }
    }
    DWORD code;
    CHECK(phase==2 && GetExitCodeProcess(pi.hProcess,&code) && code!=STILL_ACTIVE && (close_parent || !code));
    result=0;
done:
    if (result) {
        DWORD status=0;
        if (pi.hProcess) GetExitCodeProcess(pi.hProcess,&status);
        fprintf(stderr,"standalone close=%d phase=%d status=%lu\n",close_parent,phase,status);
    }
    if (pi.hProcess && WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT) TerminateProcess(pi.hProcess,1);
    if (pi.hProcess) CloseHandle(pi.hProcess);
    if (pi.hThread) CloseHandle(pi.hThread);
    return result;
}

int main(int argc,char **argv)
{
    if (argc>1 && !strcmp(argv[1],"child")) return child(argc==3);
    if (!isolate_test_desktop()) return 1;
    if (argc==3 && !strcmp(argv[1],"standalone")) {
        wchar_t exe[MAX_PATH];
        if (!MultiByteToWideChar(CP_ACP,0,argv[2],-1,exe,MAX_PATH)) return 1;
        return standalone(exe,1) || standalone(exe,0);
    }
    int result=1;
    termole_session *session=NULL;
    termole_cview *view=NULL;
    HWND parent=CreateWindowW(L"STATIC",L"test",WS_POPUP,0,0,800,500,NULL,NULL,NULL,NULL);
    wchar_t path[MAX_PATH];
    static startup_config cfg;
    CHECK(parent && GetModuleFileNameW(NULL,path,MAX_PATH));
    CHECK(config_load(L"dialog-test.toml",&cfg));
    const wchar_t *args[]={L"child"};
    termole_session_options o=TERMOLE_SESSION_OPTIONS_INIT;
    o.program=path; o.arguments=args; o.argument_count=1; o.columns=40; o.rows=10;
    CHECK(!termole_session_create(&o,&session));
    termole_cview_options v=TERMOLE_CVIEW_OPTIONS_INIT;
    v.columns=o.columns; v.rows=o.rows;
    CHECK(!termole_cview_create(parent,session,&v,&view));
    HWND canvas=termole_cview_hwnd(view);
    ShowWindow(parent,SW_SHOW);
    SetFocus(canvas);
    int ready=0;
    for (int i=0;i<200 && !ready;i++) {
        pump();
        char *text=NULL;
        CHECK(!termole_session_get_screen_text(session,&text,NULL));
        ready=text && strstr(text,"ready");
        termole_free(text);
    }
    CHECK(ready);
    cview_paste_program(view,L"missing-dialog-script.js");
    termole_cview_paste_text(view,"deny\n",5);
    CHECK(termole_cview_paste_pending(view) && IsWindowEnabled(parent));
    SendMessageW(canvas,WM_KEYDOWN,VK_ESCAPE,1);
    CHECK(!termole_cview_paste_pending(view));
    for (int i=0;i<5;i++) {
        cview_paste_program(view,i==3 ? L"dialog-error.js" : cfg.confirmations[CONFIRM_PASTE]);
        char content[]="a\nb";
        termole_cview_paste_text(view,i==4 ? content : "deny\n",i==4 ? 3 : 5);
        content[0]='z';
        HWND popup=GetWindow(parent,GW_ENABLEDPOPUP);
        CHECK(popup && GetWindow(popup,GW_OWNER)==parent && !IsWindowEnabled(parent));
        CHECK((GetWindowLongW(popup,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_TOPMOST))==WS_EX_TOOLWINDOW);
        CHECK(!(GetWindowLongW(popup,GWL_STYLE)&(WS_CAPTION|WS_THICKFRAME)));
        UpdateWindow(popup);
        CHECK(termole_cview_paste_pending(view));
        SendMessageW(canvas,WM_KEYDOWN,VK_TAB,1);
        SendMessageW(canvas,WM_KEYDOWN,VK_RETURN,1);
        CHECK(termole_cview_paste_pending(view));
        if (i==2) PostMessageW(popup,WM_CLOSE,0,0);
        else {
            if (i==4) PostMessageW(popup,WM_KEYDOWN,VK_TAB,1);
            PostMessageW(popup,WM_KEYDOWN,i==1 ? VK_ESCAPE : VK_RETURN,1);
        }
        for (int tick=0;tick<200 && termole_cview_paste_pending(view);tick++) pump();
        CHECK(!termole_cview_paste_pending(view) && !IsWindow(popup) && IsWindowEnabled(parent));
        CHECK(GetFocus()==canvas);
    }
    CHECK(!termole_session_write(session,"!",1));
    int running=1;
    for (int i=0;i<200 && running;i++) {
        pump();
        CHECK(!termole_session_is_running(session,&running));
    }
    int32_t code=-1;
    CHECK(!running && !termole_session_get_exit_code(session,&code) && !code);
    result=0;
done:
    if (view) termole_cview_destroy(view);
    if (parent) DestroyWindow(parent);
    if (session) termole_session_destroy(session);
    return result;
}
