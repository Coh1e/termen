/* Exercise shell I/O through the public C Session ABI. */
#include <termole/termole.h>
#include "session/tray_session.h"
#include "common/win_pipe_writer.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int wait_screen(termole_session *s,const char *needle)
{
    ULONGLONG end=GetTickCount64()+25000;
    for (;;) {
        char *screen=NULL;
        if (termole_session_get_screen_text(s,&screen,NULL)!=TERMOLE_STATUS_OK) return 0;
        int found=screen && strstr(screen,needle);
        int running=0;
        termole_session_is_running(s,&running);
        if (!found && (!running || GetTickCount64()>=end)) {
            fprintf(stderr,"Expected %s, screen: %s\n",needle,screen ? screen : "");
            termole_free(screen);
            return 0;
        }
        termole_free(screen);
        if (found) return 1;
        Sleep(20);
    }
}

static int exited(termole_session *s,int expected)
{
    for (int i=0;i<500;++i) {
        int running=0;
        int32_t code=-1;
        if (termole_session_is_running(s,&running)) return 0;
        if (!running) return !termole_session_get_exit_code(s,&code) && code==expected;
        Sleep(20);
    }
    return 0;
}

static int enter(termole_session *s,const char *line)
{
    return !termole_session_write(s,line,strlen(line)) && !termole_session_send_key(s,TERMOLE_KEY_ENTER);
}

static int wrapped(termole_session *s)
{
    char command[206]="echo ";
    memset(command+5,'X',200);
    if (!enter(s,command)) return 0;
    /* Screen text joins soft wraps. Inspect physical rows for the original
       80-column assertion and require the complete 200-byte result line. */
    for (int i=0;i<250;++i) {
        termole_document_state doc;
        char *grid=NULL;
        size_t size=0;
        if (termole_session_document_state(s,&doc) || doc.columns!=80 || doc.rows!=10 ||
            termole_session_get_block_text(s,doc.history,0,doc.history+9,79,&grid,&size)) return 0;
        char expected[204];
        memset(expected,'X',sizeof expected);
        expected[80]=expected[161]=expected[202]='\n';
        expected[203]=0;
        int found=grid && size>=203 && strstr(grid,expected)!=NULL;
        if (!found && i==249) fprintf(stderr,"grid:\n%s\n",grid);
        termole_free(grid);
        if (found) return 1;
        Sleep(20);
    }
    return 0;
}

static int log_probe(const wchar_t *exe,const wchar_t *config)
{
    HANDLE err=GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode;
    if (!GetConsoleMode(err,&mode)) return 51;
    const wchar_t *flags[]={L"--log-colorize=auto",L"--log-colorize=auto",L"-l",
                           L"-lalways",L"--log-colorize",L"-lnever"};
    const wchar_t *values[]={NULL,NULL,L"1",L"1",L"",L""};
    for (unsigned i=0;i<=ARRAYSIZE(flags);i++) {
        wchar_t line[4096];
        int fail=i==ARRAYSIZE(flags);
        if (fail) {
            fputs("PS> ",stderr);
            fflush(stderr);
            swprintf(line,ARRAYSIZE(line),L"\"%ls\" -c \"%ls\" -lnever -- termen-missing-log-probe.exe",exe,config);
        } else {
            if (!SetEnvironmentVariableW(L"NO_COLOR",values[i]) && GetLastError()!=ERROR_ENVVAR_NOT_FOUND) return 52;
            if (!SetConsoleMode(err,i==1 ? mode & ~ENABLE_VIRTUAL_TERMINAL_PROCESSING :
                                          mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 53;
            swprintf(line,ARRAYSIZE(line),L"\"%ls\" -C -c \"%ls\" -dinfo %ls",exe,config,flags[i]);
        }
        STARTUPINFOW startup={.cb=sizeof startup};
        PROCESS_INFORMATION child={0};
        if (!CreateProcessW(exe,line,NULL,NULL,FALSE,0,NULL,NULL,&startup,&child)) return 54;
        DWORD code;
        int ok=WaitForSingleObject(child.hProcess,5000)==WAIT_OBJECT_0 &&
               GetExitCodeProcess(child.hProcess,&code) && (code!=0)==fail;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        if (!ok) return 55;
    }
    SetConsoleMode(err,mode);
    fputs("next",stderr);
    return 0;
}

static int log_cells(termole_session *s)
{
    termole_cell cells[10*64];
    size_t count;
    if (termole_session_snapshot(s,0,cells,ARRAYSIZE(cells),&count) || count!=ARRAYSIZE(cells)) return 0;
    for (int row=0;row<10;row++) {
        const char *text=row<6 ? "termen: configuration valid" :
                         row==6 ? "PS>" : row==7 ? "termen: program not found:" : row==8 ? "next" : "";
        for (int x=0;x<64;x++) {
            const termole_cell *c=cells+64*row+x;
            int colored=(row==0 || row==3 || row==4) && (size_t)x<sizeof("termen:")-1;
            unsigned cp=c->codepoint_count ? c->codepoints[0] : ' ';
            if (((size_t)x<strlen(text) ? cp!=(unsigned char)text[x] : row!=7 && cp!=' ') ||
                (cp!=' ' && colored==!!c->foreground_is_default)) {
                fprintf(stderr,"log row=%d col=%d cp=%u default=%u\n",row,x,cp,c->foreground_is_default);
                return 0;
            }
        }
    }
    return 1;
}

#define REQUIRE(test) do { if (!(test)) { fprintf(stderr,"line %d: %s: %s\n",__LINE__,#test,termole_last_error()); goto done; } } while (0)
int wmain(int argc,wchar_t **argv)
{
    if (argc<2) return 2;
    termole_session *s=NULL;
    int result=1;
    termole_session_options options=TERMOLE_SESSION_OPTIONS_INIT;
    options.columns=80;
    options.rows=24;
    HANDLE reader=NULL,writer=NULL,input=NULL,sender=NULL;
    if (argc==4 && !wcscmp(argv[1],L"log-probe")) return log_probe(argv[2],argv[3]);
    if (argc==3 && !wcscmp(argv[1],L"diagnostic")) {
        // ConPTY exercises AttachConsole and WriteConsoleW without changing
        // the code page or borrowing the interactive user's console.
        const wchar_t *args[]={L"--A\u672a\u77e5Z"};
        options.program=argv[2];
        options.arguments=args;
        options.argument_count=ARRAYSIZE(args);
        REQUIRE(!termole_session_create(&options,&s));
        REQUIRE(exited(s,2));
        // cli_contract checks the exact wording on redirected streams.
        REQUIRE(wait_screen(s,u8"'--A\u672a\u77e5Z'"));
        REQUIRE(wait_screen(s,"'termen --help'"));
    } else if (argc==4 && !wcscmp(argv[1],L"log")) {
        const wchar_t *args[]={L"log-probe",argv[2],argv[3]};
        options.program=argv[0];
        options.arguments=args;
        options.argument_count=ARRAYSIZE(args);
        options.columns=64;
        options.rows=10;
        REQUIRE(!termole_session_create(&options,&s));
        REQUIRE(exited(s,0));
        REQUIRE(wait_screen(s,"next"));
        REQUIRE(log_cells(s));
    } else if (!wcscmp(argv[1],L"retry")) {
        options.program=L"termen-missing-session-23934.exe";
        REQUIRE(termole_session_create(&options,&s)==TERMOLE_STATUS_NOT_FOUND && !s);
        REQUIRE(CreatePipe(&reader,&writer,NULL,0));
        REQUIRE(CreatePipe(&input,&sender,NULL,0));
        options.stdin_handle=input;
        options.stdout_handle=options.stderr_handle=writer;
        REQUIRE(termole_session_create(&options,&s)==TERMOLE_STATUS_NOT_FOUND && !s);
        DWORD count=0;
        REQUIRE(WriteFile(sender,"42\r\n",4,&count,NULL) && count==4);
        const wchar_t *args[]={L"/d",L"/q",L"/v:on",L"/c",
                              L"set /p n= & echo !n!& exit !n!"};
        options.program=L"cmd.exe";
        options.arguments=args;
        options.argument_count=ARRAYSIZE(args);
        REQUIRE(!termole_session_create(&options,&s));
        REQUIRE(exited(s,42));
        char reply[8];
        REQUIRE(PeekNamedPipe(reader,NULL,0,NULL,&count,NULL) && count==4);
        REQUIRE(ReadFile(reader,reply,sizeof reply,&count,NULL) && count==4 &&
                !memcmp(reply,"42\r\n",4));
        termole_session_destroy(s);
        s=NULL;
        REQUIRE(CloseHandle(writer));
        writer=NULL;
        REQUIRE(!PeekNamedPipe(reader,NULL,0,NULL,&count,NULL) &&
                GetLastError()==ERROR_BROKEN_PIPE);
    } else if (!wcscmp(argv[1],L"interactive") || !wcscmp(argv[1],L"window-input")) {
        const wchar_t *args[]={L"/d",L"/q",L"/v:on",L"/c",
            L"set /p n=number: & set /a result=n*456 >nul & echo !result! & echo diagnostic 1>&2 & exit 37"};
        options.program=L"cmd.exe";
        options.arguments=args;
        options.argument_count=ARRAYSIZE(args);
        bool window=!wcscmp(argv[1],L"window-input");
        if (window) {
            REQUIRE(!termole_create_tray_session(&options,&s,0,(vt_graphics_config){0},NULL,false));
            void *large=calloc(INPUT_PIPE_CAPACITY+1,1);
            REQUIRE(large);
            termole_status status=termole_session_write(s,large,INPUT_PIPE_CAPACITY+1);
            free(large);
            REQUIRE(status==TERMOLE_STATUS_INVALID_STATE);
        } else REQUIRE(!termole_session_create(&options,&s));
        int running=0;
        int32_t code=0;
        REQUIRE(!termole_session_is_running(s,&running) && running);
        REQUIRE(termole_session_get_exit_code(s,&code)==TERMOLE_STATUS_INVALID_STATE);
        REQUIRE(termole_session_resize(s,0,10)==TERMOLE_STATUS_INVALID_ARGUMENT);
        REQUIRE(wait_screen(s,"number:"));
        REQUIRE(!termole_session_resize(s,81,24));
        termole_document_state doc;
        REQUIRE(!termole_session_document_state(s,&doc) && doc.columns==81 && doc.rows==24);
        ULONGLONG start=GetTickCount64();
        if (window) {
            char digits[]="12";
            REQUIRE(!termole_session_write(s,digits,2));
            memset(digits,'9',2);
            REQUIRE(!termole_session_write(s,NULL,0));
            REQUIRE(!termole_session_write(s,"3",1));
            REQUIRE(!termole_session_send_key(s,TERMOLE_KEY_ENTER));
        } else REQUIRE(!termole_session_write(s,"123\r",4));
        REQUIRE(exited(s,37) && GetTickCount64()-start<=5000);
        REQUIRE(wait_screen(s,"56088") && wait_screen(s,"diagnostic"));
        REQUIRE(termole_session_write(s,"late",4)==TERMOLE_STATUS_INVALID_STATE);
        REQUIRE(termole_session_send_key(s,TERMOLE_KEY_ENTER)==TERMOLE_STATUS_INVALID_STATE);
        REQUIRE(exited(s,37));
    } else if (!wcscmp(argv[1],L"wsl")) {
        if (argc!=3) return 2;
        const wchar_t *args[]={L"sh",L"-c",L"printf 'WSL-OK\\n'"};
        options.program=argv[2];
        options.arguments=args;
        options.argument_count=3;
        REQUIRE(!termole_session_create(&options,&s));
        if (!wait_screen(s,"WSL-OK")) {
            char *screen=NULL;
            if (!termole_session_get_screen_text(s,&screen,NULL) && screen &&
                (strstr(screen,"Wsl/E_ACCESSDENIED") || strstr(screen,"WSL_E_DISTRO_NOT_FOUND") ||
                 strstr(screen,"no installed distributions") ||
                 (strstr(screen,"wsl.exe --list --online") && strstr(screen,"wsl.exe --install")))) {
                fprintf(stderr,"SKIP: WSL denied access or has no distribution\n");
                result=77;
            }
            termole_free(screen);
            goto done;
        }
        REQUIRE(exited(s,0));
        termole_session_destroy(s);
        s=NULL;
        const wchar_t *interactive[]={L"--exec",L"sh",L"-c",
            L"stty size; echo READY; read -r line; echo FROM-WSL=$line; stty size; exit 7"};
        options.arguments=interactive;
        options.argument_count=4;
        REQUIRE(!termole_session_create(&options,&s));
        REQUIRE(wait_screen(s,"24 80") && wait_screen(s,"READY"));
        REQUIRE(!termole_session_resize(s,100,30));
        REQUIRE(enter(s,"中文-123") && wait_screen(s,"FROM-WSL=中文-123"));
        REQUIRE(wait_screen(s,"30 100") && exited(s,7));
    } else {
        const wchar_t *args[]={L"/d",L"/q"};
        const wchar_t *env[]={L"PROMPT=TEST$G"};
        options.program=L"cmd.exe";
        options.arguments=args;
        options.argument_count=2;
        options.environment=env;
        options.environment_count=1;
        int wrap=!wcscmp(argv[1],L"wrap");
        if (!wrap && wcscmp(argv[1],L"cmd")) return 2;
        if (wrap) options.rows=10;
        REQUIRE(!termole_session_create(&options,&s));
        REQUIRE(wait_screen(s,"TEST>"));
        if (wrap) REQUIRE(wrapped(s));
        REQUIRE(enter(s,"echo CMD-OK") && wait_screen(s,"\nCMD-OK\n"));
        REQUIRE(enter(s,"exit") && exited(s,0));
    }
    result=0;
done:
    if (s) termole_session_destroy(s);
    if (sender) CloseHandle(sender);
    if (input) CloseHandle(input);
    if (writer) CloseHandle(writer);
    if (reader) CloseHandle(reader);
    return result;
}
