#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
typedef wchar_t arg_char;
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
typedef char arg_char;
#include <sys/wait.h>
#include <time.h>
#include <X11/Xlib.h>
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)

static int echo_bytes(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    fputs("diagnostic",stderr);
    fflush(stderr);
    int c;
    while ((c=getchar())!=EOF) {
        putchar(c);
        fflush(stdout);
    }
    putchar('*');
    return ferror(stdin) ? 24 : 23;
}

#ifdef _WIN32
typedef HANDLE channel;
static int snapshot(DWORD pid,const char *expected)
{
    HWND win=NULL;
    while ((win=FindWindowExW(NULL,win,L"TermoleCGui",NULL))) {
        DWORD owner;
        GetWindowThreadProcessId(win,&owner);
        if (owner!=pid) continue;
        char title[64];
        return GetWindowTextA(win,title,64) && !strcmp(title,expected);
    }
    return 0;
}
#else
typedef int channel;
static int snapshot(Display *d,const char *expected)
{
    Window root=DefaultRootWindow(d),parent,*children=NULL;
    unsigned count;
    if (!XQueryTree(d,root,&root,&parent,&children,&count)) return 0;
    int found=0;
    for (unsigned i=0;i<count;i++) {
        char *title=NULL;
        if (XFetchName(d,children[i],&title)) {
            found|=!strcmp(title,expected);
            XFree(title);
        }
    }
    XFree(children);
    return found;
}
#endif

static int expect(channel stream,const char *bytes,size_t n)
{
    for (size_t i=0;i<n;i++) {
        char c;
#ifdef _WIN32
        DWORD got;
        if (!ReadFile(stream,&c,1,&got,NULL) || got!=1) return 0;
#else
        if (read(stream,&c,1)!=1) return 0;
#endif
        if (c!=bytes[i]) return 0;
    }
    return 1;
}

static int run(arg_char **argv,int redirect)
{
    channel input,output,errors;
    const char payload[]="\0\xff\x80\r\n\033";
    const char *title=redirect ? "Pipe clean" : "Pipe diagnostic";
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
    STARTUPINFOW si={.cb=sizeof si,.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW,.wShowWindow=SW_HIDE};
    PROCESS_INFORMATION pi={0};
    CHECK(CreatePipe(&si.hStdInput,&input,&sa,0) && CreatePipe(&output,&si.hStdOutput,&sa,0) &&
          CreatePipe(&errors,&si.hStdError,&sa,0));
    CHECK(SetHandleInformation(input,HANDLE_FLAG_INHERIT,0) && SetHandleInformation(output,HANDLE_FLAG_INHERIT,0) &&
          SetHandleInformation(errors,HANDLE_FLAG_INHERIT,0));
    wchar_t command[8192];
    int len=swprintf(command,ARRAYSIZE(command),L"\"%ls\" -c \"%ls\" --script \"%ls\" --pipe %ls -e \"%ls\" echo %ls",
                     argv[1],argv[2],argv[3],redirect ? L"--stderr" : L"",argv[0],redirect ? L"pipe" : L"console");
    CHECK(len>0 && len<(int)ARRAYSIZE(command));
    CHECK(CreateProcessW(argv[1],command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi));
    CloseHandle(pi.hThread);
    CloseHandle(si.hStdInput); CloseHandle(si.hStdOutput); CloseHandle(si.hStdError);
    DWORD sent;
    CHECK(WriteFile(input,payload,sizeof payload-1,&sent,NULL) && sent==sizeof payload-1);
#else
    int in[2],out[2],err[2];
    CHECK(!pipe(in) && !pipe(out) && !pipe(err));
    pid_t pid=fork();
    CHECK(pid>=0);
    if (!pid) {
        if (dup2(in[0],0)<0 || dup2(out[1],1)<0 || dup2(err[1],2)<0) _exit(126);
        for (int j=0;j<2;j++) { close(in[j]); close(out[j]); close(err[j]); }
        char *args[]={argv[1],"-c",argv[2],"--script",argv[3],"--pipe",NULL,NULL,NULL,NULL,NULL};
        int i=6;
        if (redirect) args[i++]="--stderr";
        args[i++]="-e"; args[i++]=argv[0]; args[i]="echo";
        execv(argv[1],args);
        _exit(127);
    }
    close(in[0]); close(out[1]); close(err[1]);
    input=in[1]; output=out[0]; errors=err[0];
    CHECK(write(input,payload,sizeof payload-1)==sizeof payload-1);
    Display *display=XOpenDisplay(NULL);
    CHECK(display);
#endif
    CHECK(expect(output,payload,sizeof payload-1));
    if (redirect) CHECK(expect(errors,"diagnostic",10));
    int stable=0;
    for (int i=0;i<150 && stable<5;i++) {
#ifdef _WIN32
        Sleep(20);
        CHECK(WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT);
        stable=snapshot(pi.dwProcessId,title) ? stable+1 : 0;
#else
        nanosleep(&(struct timespec){0,20000000},NULL);
        CHECK(waitpid(pid,NULL,WNOHANG)==0);
        stable=snapshot(display,title) ? stable+1 : 0;
#endif
    }
    CHECK(stable==5);
#ifdef _WIN32
    CloseHandle(input);
    CHECK(expect(output,"*",1));
    DWORD status,got;
    CHECK(WaitForSingleObject(pi.hProcess,5000)==WAIT_OBJECT_0 &&
          GetExitCodeProcess(pi.hProcess,&status) && status==23);
    CloseHandle(pi.hProcess);
    char c;
    CHECK(!ReadFile(output,&c,1,&got,NULL) && GetLastError()==ERROR_BROKEN_PIPE);
    CHECK(!ReadFile(errors,&c,1,&got,NULL) && GetLastError()==ERROR_BROKEN_PIPE);
    CloseHandle(output); CloseHandle(errors);
#else
    XCloseDisplay(display);
    close(input);
    CHECK(expect(output,"*",1));
    int status;
    CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==23);
    char c;
    CHECK(!read(output,&c,1) && !read(errors,&c,1));
    close(output); close(errors);
#endif
    return 0;
}

#ifdef _WIN32
int wmain(int argc,wchar_t **argv)
{
    if (argc==3 && !wcscmp(argv[1],L"echo")) {
        HANDLE error=GetStdHandle(STD_ERROR_HANDLE);
        DWORD mode;
        if (!wcscmp(argv[2],L"console")) {
            CONSOLE_SCREEN_BUFFER_INFO info;
            CHECK(GetConsoleMode(error,&mode) && GetConsoleScreenBufferInfo(error,&info));
            CHECK(SetConsoleMode(error,mode|ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING));
        } else {
            CHECK(GetFileType(error)==FILE_TYPE_PIPE && !GetConsoleMode(error,&mode));
        }
        return echo_bytes();
    }
#else
int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"echo")) return echo_bytes();
#endif
    CHECK(argc==4);
    return run(argv,0) || run(argv,1);
}
