#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include "windows_input_desktop.h"
#include <io.h>
#include <fcntl.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

static int drive(char *exe,int shell)
{
#ifdef _WIN32
    if (!isolate_test_desktop()) return 2;
    wchar_t path[4096],cmd[4608];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,exe,-1,path,4096)) return 3;
    swprintf(cmd,4608,L"\"%ls\" --close-on-exit -c stream.toml --script stream.js -e %ls",path,
             shell ? L"cmd.exe /d /q" : L"process_reload_test.exe session");
    STARTUPINFOW si={0};
    si.cb=sizeof si;
    si.lpDesktop=desktop_name;
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(path,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) return 4;
    CloseHandle(pi.hThread);
    DWORD code=0;
    if (WaitForSingleObject(pi.hProcess,20000)!=WAIT_OBJECT_0) TerminateProcess(pi.hProcess,99);
    else GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
#else
    pid_t pid=fork();
    if (pid<0) return 2;
    if (!pid) {
        if (shell) execl(exe,exe,"--close-on-exit","-c","stream.toml","--script","stream.js",
                         "-e","/bin/sh",(char *)NULL);
        else execl(exe,exe,"--close-on-exit","-c","stream.toml","--script","stream.js",
              "-e","./process_reload_test","session",(char *)NULL);
        _exit(3);
    }
    int status;
    if (waitpid(pid,&status,0)<0 || !WIFEXITED(status)) return 4;
    int code=WEXITSTATUS(status);
#endif
    if (code!=43) fprintf(stderr,"unexpected stream session status %u\n",(unsigned)code);
    return code!=43;
}

int main(int argc,char **argv)
{
    if (argc==3 && !strcmp(argv[1],"driver")) return drive(argv[2],0);
    if (argc==3 && !strcmp(argv[1],"shell")) return drive(argv[2],1);
    if (argc!=2) return 2;
    if (!strcmp(argv[1],"session")) {
        char line[32];
#ifdef _WIN32
        /* Let the hosted test observe the real child independently of IPC. */
        const wchar_t *report=_wgetenv(L"TERMOLE_TEST_RELOAD_PID");
        if (report && *report) {
            FILE *file=_wfopen(report,L"wb");
            if (!file) return 9;
            fprintf(file,"%lu\n",(unsigned long)GetCurrentProcessId());
            if (fclose(file)) return 9;
        }
        HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
        if (!SetConsoleMode(input,ENABLE_VIRTUAL_TERMINAL_INPUT)) return 7;
        DWORD used=0,n;
        while (used<8) {
            if (!ReadFile(input,line+used,sizeof line-used,&n,NULL) || !n) return 8;
            used+=n;
        }
        return used==8 && !memcmp(line,"exit 43\r",8) ? 43 : 5;
#else
        return fgets(line,sizeof line,stdin) && !strcmp(line,"exit 43\n") ? 43 : 5;
#endif
    }
#ifdef _WIN32
    _setmode(0,_O_BINARY);
    _setmode(1,_O_BINARY);
    _setmode(2,_O_BINARY);
#endif
    int identity=!strcmp(argv[1],"identity");
    if (!identity) { putchar(255); fflush(stdout); }
    char buf[8192];
    for (;;) {
#ifdef _WIN32
        int n=_read(0,buf,sizeof buf);
#else
        int n=read(0,buf,sizeof buf);
#endif
        if (n<=0) break;
        if (fwrite(buf,1,n,stdout)!=(size_t)n || fflush(stdout)) return 6;
    }
    if (identity) return 41;
    fputs("diag",stderr);
    return 37;
}
