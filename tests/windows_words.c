#include <termole/cview.h>
#include "windows_input_desktop.h"
#include "word_boundaries.h"
#include "config.h"
#include <string.h>

static int selected(termole_cview *view,const char *want)
{
    char *text=NULL;
    size_t n=0;
    termole_status status=termole_cview_get_selection_text(view,&text,&n);
    int ok=!status && n==strlen(want) && !memcmp(text,want,n);
    if (status) fprintf(stderr,"selection status %d\n",status);
    if (!ok) fprintf(stderr,"expected [%s], got [%.*s]\n",want,(int)n,text ? text : "");
    termole_free(text);
    return ok;
}

static int key(termole_cview *view,int vk,int ctrl_shift)
{
    BYTE state[256]={0};
    if (ctrl_shift) state[VK_CONTROL]=state[VK_SHIFT]=0x80;
    if (!SetKeyboardState(state)) return 0;
    MSG msg={termole_cview_hwnd(view),WM_KEYDOWN,vk,1};
    int handled=termole_cview_filter_key(view,&msg);
    msg.message=WM_KEYUP;
    return termole_cview_filter_key(view,&msg) && handled;
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); goto done; } } while (0)
int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"child")) {
        DWORD n;
        const WCHAR sample[]=L"x\u2003[dir/name.txt]\u2003y";
        if (!WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE),sample,ARRAYSIZE(sample)-1,&n,NULL)) return 2;
        Sleep(12000);
        return 0;
    }
    BYTE saved[256];
    if (!isolate_test_desktop() || !GetKeyboardState(saved)) return 1;
    int result=1;
    termole_session *session=NULL;
    termole_cview *view=NULL;
    HWND parent=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,800,400,NULL,NULL,NULL,NULL);
    wchar_t path[MAX_PATH];
    CHECK(parent && GetModuleFileNameW(NULL,path,MAX_PATH));
    const wchar_t *args[]={L"child"};
    termole_session_options o=TERMOLE_SESSION_OPTIONS_INIT;
    o.program=path; o.arguments=args; o.argument_count=1; o.columns=40; o.rows=6;
    CHECK(!termole_session_create(&o,&session));
    termole_cview_options v=TERMOLE_CVIEW_OPTIONS_INIT;
    v.columns=o.columns; v.rows=o.rows;
    CHECK(!termole_cview_create(parent,session,&v,&view));
    termole_cview_set_selection_target(view,TERMOLE_SELECTION_NONE);
    termole_shortcuts bindings={0};
    bindings.modes.count=4;
    bindings.modes.bindings[0]=(termole_mode_binding){VK_F5,0,MODE_EXTEND_BACKWARD_TO_WORD_BOUNDARY};
    bindings.modes.bindings[1]=(termole_mode_binding){VK_F6,0,MODE_EXTEND_TO_WORD_BOUNDARY};
    bindings.modes.bindings[2]=(termole_mode_binding){VK_F7,0,MODE_EXTEND_BACKWARD_TO_NEXT_WHITESPACE};
    bindings.modes.bindings[3]=(termole_mode_binding){VK_F8,0,MODE_EXTEND_TO_NEXT_WHITESPACE};
    termole_cview_set_shortcuts(view,&bindings);
    HWND hwnd=termole_cview_hwnd(view);
    RECT r;
    CHECK(GetClientRect(hwnd,&r));
    int cw=r.right/o.columns;
    int ready=0;
    for (int i=0;i<100 && !ready;i++) {
        char *text=NULL;
        CHECK(!termole_session_get_screen_text(session,&text,NULL));
        ready=text && strstr(text,WORD_TOKEN);
        termole_free(text);
        if (!ready) Sleep(20);
    }
    CHECK(ready && cw>0);
    for (size_t i=0;i<ARRAYSIZE(word_cases);i++) {
        /* Exercise the first pair before the host ever paints the view. */
        if (i==1) {
            HDC dc=GetDC(hwnd);
            CHECK(dc);
            SendMessageW(hwnd,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
            ReleaseDC(hwnd,dc);
        }
        CHECK(!termole_session_set_word_delimiters(session,word_cases[i].delimiters));
        for (int token=0;token<2;token++) {
            const char *want=token ? WORD_TOKEN : word_cases[i].word;
            WPARAM mods=token ? MK_CONTROL : 0;
            LPARAM at=MAKELPARAM(8*cw+1,1);
            SendMessageW(hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON|mods,at);
            CHECK(GetCapture()==hwnd);
            SendMessageW(hwnd,WM_LBUTTONUP,mods,at);
            CHECK(GetCapture()!=hwnd && selected(view,want));
            CHECK(key(view,'R',1));
            SendMessageW(hwnd,WM_CHAR,'a',1);
            SendMessageW(hwnd,WM_CHAR,'m',1);
            CHECK(key(view,token ? VK_F7 : VK_F5,0));
            CHECK(key(view,token ? VK_F8 : VK_F6,0));
            CHECK(selected(view,want));
            CHECK(key(view,VK_ESCAPE,0));
        }
    }
    termole_cview_set_selection_target(view,TERMOLE_SELECTION_PRIMARY);
    LPARAM at=MAKELPARAM(8*cw+1,1);
    SendMessageW(hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,at);
    SendMessageW(hwnd,WM_LBUTTONUP,0,at);
    CHECK(selected(view,WORD_TOKEN));
    static startup_config cfg;
    CHECK(config_read_text("",&cfg));
    CHECK(config_assign(&cfg,"mouse-bindings","font-increase","BTN_MIDDLE"));
    CHECK(!config_valid_shortcuts(&cfg));
    CHECK(config_assign(&cfg,"mouse-bindings","primary-paste","Control+BTN_MIDDLE"));
    CHECK(config_valid_shortcuts(&cfg));
    MSG action;
    for (int remap=0;remap<=1;remap++) {
        if (remap) cview_mouse_bindings(view,&cfg.mouse);
        WPARAM mods=remap ? MK_CONTROL : 0;
        CHECK(key(view,'R',1));
        SendMessageW(hwnd,WM_MBUTTONDOWN,MK_MBUTTON|mods,at);
        SendMessageW(hwnd,WM_MBUTTONUP,mods,at);
        CHECK(selected(view,WORD_TOKEN));
        CHECK(key(view,VK_ESCAPE,0));
        if (remap) {
            SendMessageW(hwnd,WM_MBUTTONDOWN,MK_MBUTTON,at);
            SendMessageW(hwnd,WM_MBUTTONUP,0,at);
        } else SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WHEEL_DELTA),0);
        CHECK(PeekMessageW(&action,hwnd,TERMOLE_CVIEW_ACTION,TERMOLE_CVIEW_ACTION,PM_REMOVE));
        CHECK(action.wParam==ACTION_FONT_INCREASE);
        if (!remap) {
            SendMessageW(hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,-WHEEL_DELTA),0);
            CHECK(PeekMessageW(&action,hwnd,TERMOLE_CVIEW_ACTION,TERMOLE_CVIEW_ACTION,PM_REMOVE));
            CHECK(action.wParam==ACTION_FONT_DECREASE);
        }
    }
    result=0;
done:
    SetKeyboardState(saved);
    if (view) termole_cview_destroy(view);
    if (parent) DestroyWindow(parent);
    if (session) termole_session_destroy(session);
    return result;
}
