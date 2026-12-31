#define _POSIX_C_SOURCE 200809L
#include "host.h"
#include "pipe_job.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#define pause_ms(n) Sleep(n)
#define PATH(s) L##s
#else
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
static void pause_ms(long ms)
{
    struct timespec ts={ms/1000,(ms%1000)*1000000};
    nanosleep(&ts,NULL);
}
#define PATH(s) s
#endif

static int child(const char *mode)
{
#ifdef _WIN32
    _setmode(0,_O_BINARY);
    _setmode(1,_O_BINARY);
    _setmode(2,_O_BINARY);
#endif
    if (!strcmp(mode,"retry")) {
        char input[5];
        return fread(input,1,sizeof input,stdin)==4 && feof(stdin) &&
            !memcmp(input,"42\r\n",4) ? 42 : 43;
    }
    if (!strcmp(mode,"tree")) {
        FILE *out=fopen(getenv("TERMOLE_TREE_TEST"),"wx");
        if (!out) return 2;
#ifdef _WIN32
        STARTUPINFOW si={0};
        si.cb=sizeof si;
        PROCESS_INFORMATION pi={0};
        wchar_t command[]=L"process_script_test.exe wait";
        if (!CreateProcessW(NULL,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) return 3;
        fprintf(out,"%lu %lu\n",GetCurrentProcessId(),pi.dwProcessId);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
#else
        pid_t pid=fork();
        if (pid<0) return 3;
        if (!pid) { pause_ms(60000); _exit(99); }
        fprintf(out,"%lu %lu\n",(unsigned long)getpid(),(unsigned long)pid);
#endif
        fclose(out);
        pause_ms(60000);
        return 99;
    }
    static unsigned char bytes[196608];
    if (!strcmp(mode,"exit")) return 27;
    if (!strcmp(mode,"early")) {
        fwrite("done\r\n",1,6,stdout);
        return 41;
    }
    if (!strcmp(mode,"overflow")) {
        for (int i=0;i<22;i++) fwrite(bytes,1,sizeof bytes,stdout);
        fflush(stdout);
        pause_ms(60000);
        return 99;
    }
    if (!strcmp(mode,"wait")) { pause_ms(60000); return 99; }
    if (!strcmp(mode,"both")) {
        const char *env=getenv("TERMOLE_RUN_TEST");
        if (!env || strcmp(env,"81")) return 88;
        bytes[0]=255;
        fwrite(bytes,1,sizeof bytes,stderr);
        bytes[0]=128;
        fwrite(bytes,1,sizeof bytes,stdout);
        return 37;
    }
    fwrite(bytes,1,131072,stderr);
    size_t n;
    while ((n=fread(bytes,1,sizeof bytes,stdin))) fwrite(bytes,1,n,stdout);
    return 23;
}

static int dispose_tree(script_host *host,const script_io *io)
{
    char name[100];
#ifdef _WIN32
    snprintf(name,sizeof name,"process-tree-%lu.pid",GetCurrentProcessId());
    if (_putenv_s("TERMOLE_TREE_TEST",name)) return 1;
#else
    snprintf(name,sizeof name,"process-tree-%lu.pid",(unsigned long)getpid());
    if (setenv("TERMOLE_TREE_TEST",name,1)) return 1;
#ifdef __linux__
    if (prctl(PR_SET_CHILD_SUBREAPER,1)) return 1;
#endif
#endif
    if (!script_queue(host,"focus",80,24)) return 1;
    script_tick(host,io);
    unsigned long parent=0,child_pid=0;
    for (int i=0;i<500;i++) {
        FILE *in=fopen(name,"r");
        if (in) {
            int n=fscanf(in,"%lu %lu",&parent,&child_pid);
            fclose(in);
            if (n==2) break;
        }
        pause_ms(5);
    }
    if (!parent || !child_pid) { script_close(host); return 1; }
    remove(name);
#ifdef _WIN32
    HANDLE handles[]={OpenProcess(SYNCHRONIZE,FALSE,parent),OpenProcess(SYNCHRONIZE,FALSE,child_pid)};
    if (!handles[0] || !handles[1] || WaitForMultipleObjects(2,handles,FALSE,0)!=WAIT_TIMEOUT) return 1;
    script_close(host);
    DWORD result=WaitForMultipleObjects(2,handles,TRUE,5000);
    CloseHandle(handles[0]);
    CloseHandle(handles[1]);
    return result!=WAIT_OBJECT_0;
#else
    if (kill(parent,0) || kill(child_pid,0)) return 1;
    script_close(host);
    if (kill(parent,0)!=-1 || errno!=ESRCH) return 1;
#ifdef __linux__
    int status;
    return waitpid(child_pid,&status,0)!=(pid_t)child_pid || !WIFSIGNALED(status) || WTERMSIG(status)!=SIGKILL;
#else
    return 0;
#endif
#endif
}

int main(int argc,char **argv)
{
    if (argc>1) return child(argv[1]);
    static startup_config cfg,next;
    script_host *host=NULL;
    script_io io={0};
    if (!config_read_text("",&cfg) || !script_load_peer(NULL,PATH("process-script.js"),&cfg,&host)) return 1;
    script_bind(host,&cfg);
    if (!script_queue(host,"ready",80,24)) return 2;
    for (int i=0;i<3000;i++) {
        int delay=script_wait(host,5000);
        if (delay==5000) break;
        if (delay) pause_ms(delay);
        script_tick(host,&io);
        if (script_take(host,&next)==SCRIPT_SETTINGS) cfg=next;
    }
    int ok=cfg.scroll_multiplier==9 && script_wait(host,5000)==5000;
    if (!ok) { script_close(host); return 4; }
    return dispose_tree(host,&io);
}
