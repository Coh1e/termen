/* v0.1.1 t02_host_args, using the C ABI and a self-checking console child. */
#include <termole/termole.h>
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>

static const wchar_t *first[]={L"alpha",L"a b",L"\"quoted\"",L"",L"中文-\U0001F42D",
                               L"back\\slash\"quote",L"-dash"};
static const wchar_t *second[]={L"second",L"two words"};

static int env_is(const wchar_t *key,const wchar_t *expected)
{
    wchar_t buf[512];
    DWORD n=GetEnvironmentVariableW(key,buf,512);
    if (!expected) return !n && GetLastError()==ERROR_ENVVAR_NOT_FOUND;
    return n && n<512 && !wcscmp(buf,expected);
}

static int child(int argc,wchar_t **argv)
{
    int other=!wcscmp(argv[1],L"second");
    if (argc!=(other ? 3 : 8)) return 11;
    for (int i=1;i<argc;++i) if (wcscmp(argv[i],(other ? second : first)[i-1])) return 12;
    wchar_t cwd[MAX_PATH],expected[MAX_PATH];
    if (!GetCurrentDirectoryW(MAX_PATH,cwd) || !env_is(L"TERMOLE_TEST_CWD",cwd)) return 13;
    if (swprintf(expected,MAX_PATH,L"%ls\\report helper.exe",cwd)<0 ||
        _wcsicmp(argv[0],expected)) return 14;
    if (!env_is(L"TERMOLE_PROBE_VALUE",other ? L"second value" : L"hello world") ||
        !env_is(L"TERMOLE_PROBE_EXTRA",other ? NULL : L"中文 value") ||
        !env_is(L"TERMOLE_CALLER_SENTINEL",L"caller-sentinel") ||
        !GetEnvironmentVariableW(L"SystemRoot",NULL,0)) return 15;
    DWORD mode;
    if (!GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),&mode) ||
        !GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE),&mode) ||
        !GetConsoleMode(GetStdHandle(STD_ERROR_HANDLE),&mode)) return 16;
    puts("T02-final-marker");
    return 0;
}

#define CHECK(test) do { if (!(test)) { fprintf(stderr,"line %d: %s: %s\n",__LINE__,#test,termole_last_error()); goto done; } } while (0)

int wmain(int argc,wchar_t **argv)
{
    if (argc>1) return child(argc,argv);
    wchar_t temp[MAX_PATH],self[MAX_PATH],dir[2][MAX_PATH],path[2][MAX_PATH],missing[MAX_PATH];
    termole_session *s[2]={NULL,NULL},*bad=NULL;
    int created=0,copied=0,ok=0;
    DWORD n=GetTempPathW(MAX_PATH,temp);
    CHECK(n && n<MAX_PATH-64);
    n=GetModuleFileNameW(NULL,self,MAX_PATH);
    CHECK(n && n<MAX_PATH);
    CHECK(SetEnvironmentVariableW(L"TERMOLE_CALLER_SENTINEL",L"caller-sentinel"));
    CHECK(SetEnvironmentVariableW(L"TERMOLE_PROBE_VALUE",L"caller-value"));
    SetEnvironmentVariableW(L"TERMOLE_PROBE_EXTRA",NULL);
    for (int i=0;i<2;++i) {
        CHECK(swprintf(dir[i],MAX_PATH,L"%lstermole args %lu %d",temp,GetCurrentProcessId(),i)>0);
        CHECK(CreateDirectoryW(dir[i],NULL));
        ++created;
        CHECK(swprintf(path[i],MAX_PATH,L"%ls\\report helper.exe",dir[i])>0);
        CHECK(CopyFileW(self,path[i],TRUE));
        ++copied;
        wchar_t cwd[MAX_PATH+32];
        CHECK(swprintf(cwd,MAX_PATH+32,L"TERMOLE_TEST_CWD=%ls",dir[i])>0);
        const wchar_t *env[]={cwd,i ? L"TERMOLE_PROBE_VALUE=second value" : L"TERMOLE_PROBE_VALUE=hello world",
                              L"TERMOLE_PROBE_EXTRA=中文 value"};
        termole_session_options o=TERMOLE_SESSION_OPTIONS_INIT;
        o.program=path[i];
        o.working_directory=dir[i];
        o.arguments=i ? second : first;
        o.argument_count=i ? 2 : 7;
        o.environment=env;
        o.environment_count=i ? 2 : 3;
        CHECK(!termole_session_create(&o,&s[i]));
    }
    for (int i=0;i<2;++i) {
        int running=1;
        for (int t=0;t<500 && running;++t) {
            CHECK(!termole_session_is_running(s[i],&running));
            if (running) Sleep(10);
        }
        int32_t code;
        CHECK(!running && !termole_session_get_exit_code(s[i],&code));
        if (code) fprintf(stderr,"child %d exit %d\n",i,(int)code);
        CHECK(!code);
        char *text=NULL;
        CHECK(!termole_session_get_screen_text(s[i],&text,NULL));
        int found=text && strstr(text,"T02-final-marker");
        termole_free(text);
        CHECK(found);
    }
    CHECK(env_is(L"TERMOLE_PROBE_VALUE",L"caller-value") && env_is(L"TERMOLE_PROBE_EXTRA",NULL));
    termole_session_options o=TERMOLE_SESSION_OPTIONS_INIT;
    CHECK(swprintf(missing,MAX_PATH,L"%ls\\missing.exe",dir[0])>0);
    o.program=missing;
    CHECK(termole_session_create(&o,&bad)==TERMOLE_STATUS_NOT_FOUND && !bad);
    o.program=path[0];
    o.working_directory=missing;
    CHECK(termole_session_create(&o,&bad)==TERMOLE_STATUS_INVALID_ARGUMENT && !bad);
    o.working_directory=dir[0];
    const wchar_t *invalid[]={L"NO_EQUALS"};
    o.environment=invalid;
    o.environment_count=1;
    CHECK(termole_session_create(&o,&bad)==TERMOLE_STATUS_INVALID_ARGUMENT && !bad);
    o=(termole_session_options)TERMOLE_SESSION_OPTIONS_INIT;
    o.argument_count=1;
    CHECK(termole_session_create(&o,&bad)==TERMOLE_STATUS_INVALID_ARGUMENT && !bad);
    ok=1;
done:
    if (bad) termole_session_destroy(bad);
    for (int i=0;i<created;++i) {
        if (s[i]) termole_session_destroy(s[i]);
        if (i<copied) DeleteFileW(path[i]);
        RemoveDirectoryW(dir[i]);
    }
    return !ok;
}
