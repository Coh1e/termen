#include <termole/cview.h>
#include "session/tray_session.h"
#include "windows_input_desktop.h"
#include <string.h>
#include <stdlib.h>

static termole_session *session;
static termole_cview *view;
static HWND child;

static int screen_has(const char *needle)
{
    char *text=NULL;
    size_t size=0;
    if (termole_session_get_text_at(session,0,&text,&size)!=TERMOLE_STATUS_OK) return 0;
    int found=text && strstr(text,needle);
    termole_free(text);
    return found;
}

static int wait_screen(const char *needle,int present)
{
    for (int i=0;i<200;++i) {
        if (screen_has(needle)==present) return 1;
        Sleep(25);
    }
    fprintf(stderr,"Shell did not %s %s\n",present ? "show" : "clear",needle);
    return 0;
}

static void type_text(const char *s)
{
    for (;*s;++s) SendMessageW(child,WM_CHAR,(unsigned char)*s,1);
}

static int control(unsigned key)
{
    BYTE keys[256]={0};
    keys[VK_CONTROL]=keys[VK_LCONTROL]=0x80;
    if (!SetKeyboardState(keys)) return 0;
    MSG msg={child,WM_KEYDOWN,key,1|(MapVirtualKeyW(key,MAPVK_VK_TO_VSC)<<16)};
    int intercepted=termole_cview_filter_key(view,&msg);
    if (!intercepted) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        while (PeekMessageW(&msg,child,WM_CHAR,WM_CHAR,PM_REMOVE)) DispatchMessageW(&msg);
    }
    memset(keys,0,sizeof keys);
    return SetKeyboardState(keys) && !intercepted;
}

static int report(const char *want)
{
    for (int i=0;i<120;++i) {
        FILE *f=fopen("executed.txt","r");
        if (f) {
            char actual[256]={0};
            size_t n=fread(actual,1,sizeof actual-1,f);
            fclose(f);
            if (n==strlen(want) && !strcmp(actual,want)) return 1;
            if (n>strlen(want)) break;
        }
        Sleep(25);
    }
    fprintf(stderr,"Shell command execution count or order mismatch\n");
    return 0;
}

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); goto done; } } while (0)
int main(int argc,char **argv)
{
    int queued=argc>1 && !strcmp(argv[1],"--queued");
    if (queued) { --argc; ++argv; }
    int ps=argc>1;
    const char *search=ps ? "bck-i-search" : "reverse-i-search";
    const wchar_t *program=!ps ? L"cmd.exe" :
        !strcmp(argv[1],"pwsh.exe") ? L"pwsh.exe" : L"powershell.exe";
    if (!isolate_test_desktop()) return 1;
    wchar_t dir[96];
    swprintf(dir,96,L"clink-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    if (!CreateDirectoryW(dir,NULL) || !SetCurrentDirectoryW(dir)) return 1;
    FILE *file=fopen("probe.lua","wb");
    if (!file) return 1;
    fputs("local f=clink.promptfilter(1)\nfunction f:filter(p) return 'HistoryReady>',false end\n",file);
    if (fclose(file)) return 1;
    const wchar_t *args[]={L"/d",L"/q",L"/k",L"clink inject --quiet --profile . --scripts ."};
    const wchar_t *env[]={L"PROMPT=$G"};
    termole_session_options options=TERMOLE_SESSION_OPTIONS_INIT;
    wchar_t setup[640];
    swprintf(setup,ARRAYSIZE(setup),L"%ls%ls",
        L"Import-Module PSReadLine -ErrorAction Stop; "
        L"Set-PSReadLineOption -HistorySaveStyle SaveNothing -HistorySavePath (Join-Path $pwd history.txt); "
        L"function mark($s) { [IO.File]::AppendAllText((Join-Path $pwd executed.txt),$s+[char]10) }; "
        L"function prompt { 'HistoryReady>' }; ",
        argc>2 ? L"Set-PSReadLineKeyHandler -Chord Ctrl+r -Function ReverseSearchHistory" : L"");
    const wchar_t *ps_args[]={L"-NoLogo",L"-NoProfile",L"-NoExit",L"-Command",setup};
    options.program=program;
    options.arguments=ps ? ps_args : args;
    options.argument_count=ps ? ARRAYSIZE(ps_args) : ARRAYSIZE(args);
    options.environment=env;
    options.environment_count=1;
    options.columns=100;
    options.rows=24;
    int result=1;
    HWND parent=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,900,480,NULL,NULL,NULL,NULL);
    REQUIRE(parent);
    if (queued) {
        REQUIRE(termole_create_tray_session(&options,&session,0,(sixel_config){0},NULL)==TERMOLE_STATUS_OK);
    } else REQUIRE(termole_session_create(&options,&session)==TERMOLE_STATUS_OK);
    termole_cview_options window=TERMOLE_CVIEW_OPTIONS_INIT;
    window.columns=100;
    window.rows=24;
    REQUIRE(termole_cview_create(parent,session,&window,&view)==TERMOLE_STATUS_OK);
    child=termole_cview_hwnd(view);
    REQUIRE(wait_screen("HistoryReady>",1));
    char command[100],token[48];
    snprintf(token,sizeof token,"termole%lu",GetCurrentProcessId());
    snprintf(command,sizeof command,ps ? "mark hit # %s\r" : "echo hit>>executed.txt& rem %s\r",token);
    type_text(command);
    REQUIRE(report("hit\n"));
    type_text("cls\r");
    REQUIRE(wait_screen(token,0));
    REQUIRE(control('R'));
    REQUIRE(wait_screen(search,1));
    type_text(token);
    REQUIRE(wait_screen(token,1));
    REQUIRE(wait_screen(ps ? "mark hit" : "echo hit",1));
    REQUIRE(control(ps ? 'C' : 'G'));
    REQUIRE(wait_screen(search,0));
    type_text(ps ? "mark cancel\r" : "echo cancel>>executed.txt\r");
    REQUIRE(report("hit\ncancel\n"));
    type_text("cls\r");
    REQUIRE(wait_screen(ps ? "mark hit" : "echo hit",0));
    REQUIRE(control('R'));
    REQUIRE(wait_screen(search,1));
    type_text(token);
    REQUIRE(wait_screen(token,1));
    REQUIRE(wait_screen(ps ? "mark hit" : "echo hit",1));
    type_text("\r");
    REQUIRE(report("hit\ncancel\nhit\n"));
    type_text(ps ? "mark done\r" : "echo done>>executed.txt\r");
    REQUIRE(report("hit\ncancel\nhit\ndone\n"));
    printf("%s %s binding: history hit, cancel, normal input and one recalled execution passed\n",
           ps ? argv[1] : "Clink",argc>2 ? "explicit" : "default");
    result=0;
done:
    if (view) termole_cview_destroy(view);
    if (session) termole_session_destroy(session);
    if (parent) DestroyWindow(parent);
    return result;
}
