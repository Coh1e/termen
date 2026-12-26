/* Exercise shell I/O through the public C Session ABI. */
#include <termole/termole.h>
#include <windows.h>
#include <stdio.h>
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
    if (!wcscmp(argv[1],L"retry")) {
        options.program=L"termole-missing-session-23934.exe";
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
    } else if (!wcscmp(argv[1],L"interactive")) {
        const wchar_t *args[]={L"/d",L"/q",L"/v:on",L"/c",
            L"set /p n=number: & set /a result=n*456 >nul & echo !result! & echo diagnostic 1>&2 & exit 37"};
        options.program=L"cmd.exe";
        options.arguments=args;
        options.argument_count=ARRAYSIZE(args);
        REQUIRE(!termole_session_create(&options,&s));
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
        REQUIRE(!termole_session_write(s,"123\r",4));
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
