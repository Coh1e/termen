/* Run under termen_check. The orchestrator must verify its lease with
   termen_check --verify before launching the isolated terminal and redirect
   stderr to a separate CSV. Pass CHECK_ROOT as for termen_check to check
   the checkout's owner file here too. Never start a terminal from this tool.

   escape_writer [--pty] MODE [RECORD_BYTES [RECORDS [CHUNK_BYTES]]]
   Zero selects the default. Match chunk and record sizes for one request per
   record, or use a continuous stream (default 16384 bytes per request).
   stdout contains only workload bytes. stderr has one CSV row:
   mode,record_bytes,records,chunk_bytes,bytes,requests,calls,fnv1a64,write_ms
   Timing ends on the last successful write, before any drain or mode reset.
   It makes no claim about parsing, display completion or PTY read boundaries. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "escape_workload.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif

enum { max_bytes=64*1024*1024 };

static int admitted(void)
{
    const char *token=getenv("TERMOLE_CHECK_LEASE");
    if (!token || !*token) return 0;
#ifdef CHECK_ROOT
    FILE *owner=fopen(CHECK_ROOT "/build/.termen-test-lock/owner","r");
    if (!owner) return 0;
    char value[128];
    int ok=fscanf(owner,"%127s",value)==1 && !strcmp(value,token);
    fclose(owner);
    if (!ok) return 0;
#endif
    return 1;
}

static int number(const char *arg,size_t *out)
{
    if (!*arg) return 0;
    size_t n=0;
    for (;*arg;++arg) {
        if (*arg<'0' || *arg>'9') return 0;
        unsigned digit=(unsigned)(*arg-'0');
        if (n>(max_bytes-digit)/10) return 0;
        n=n*10+digit;
    }
    if (n) *out=n;
    return 1;
}

#ifdef _WIN32
static HANDLE output;
static DWORD old_mode;
static UINT old_cp;
static LARGE_INTEGER frequency;

static int redirected(HANDLE handle)
{
    DWORD type=GetFileType(handle);
    return type==FILE_TYPE_PIPE || type==FILE_TYPE_DISK;
}

static int prepare(int pty)
{
    output=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!QueryPerformanceFrequency(&frequency) ||
        !redirected(GetStdHandle(STD_ERROR_HANDLE))) return 0;
    if (!pty) return redirected(output);
    wchar_t desktop[256];
    DWORD used;
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,
                                   desktop,sizeof desktop,&used) ||
        (wcsncmp(desktop,L"TermenCheck-",sizeof(L"TermenCheck-")/sizeof(wchar_t)-1) && wcsncmp(desktop,L"TermenInput-",sizeof(L"TermenInput-")/sizeof(wchar_t)-1)) ||
        !GetConsoleMode(output,&old_mode) || !GetConsoleScreenBufferInfo(output,&info) ||
        info.dwSize.X!=80 || info.srWindow.Right-info.srWindow.Left+1!=80 ||
        info.srWindow.Bottom-info.srWindow.Top+1!=24) return 0;
    old_cp=GetConsoleOutputCP();
    if (!old_cp || !SetConsoleOutputCP(CP_UTF8)) return 0;
    if (SetConsoleMode(output,ENABLE_PROCESSED_OUTPUT|ENABLE_WRAP_AT_EOL_OUTPUT|
                              ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 1;
    SetConsoleOutputCP(old_cp);
    return 0;
}

static int restore(void)
{
    int ok=SetConsoleMode(output,old_mode);
    return SetConsoleOutputCP(old_cp) && ok;
}

static double now_ms(void)
{
    LARGE_INTEGER t;
    return QueryPerformanceCounter(&t) ? 1000.0*t.QuadPart/frequency.QuadPart : -1;
}

static size_t send_bytes(const char *p,size_t n,size_t *calls)
{
    DWORD done=0;
    ++*calls;
    return WriteFile(output,p,(DWORD)n,&done,NULL) ? done : 0;
}
#else
static struct termios old_mode;

static int prepare(int pty)
{
    if (isatty(STDERR_FILENO) || signal(SIGPIPE,SIG_IGN)==SIG_ERR) return 0;
    if (!pty) return !isatty(STDOUT_FILENO);
    const char *display=getenv("DISPLAY"), *auth=getenv("XAUTHORITY");
    struct winsize grid={0};
    /* foot can inherit the scheduler's Xvfb credentials through a nested
       compositor. Verify the outer runner before starting that compositor. */
    if (!display || display[0]!=':' || !auth || !*auth || getenv("WSL2_GUI_APPS_ENABLED") ||
        tcgetpgrp(STDOUT_FILENO)!=getpgrp() ||
        ioctl(STDOUT_FILENO,TIOCGWINSZ,&grid) || grid.ws_col!=80 || grid.ws_row!=24 ||
        tcgetattr(STDOUT_FILENO,&old_mode)) return 0;
    struct termios raw=old_mode;
    raw.c_oflag&=~OPOST;
    return tcsetattr(STDOUT_FILENO,TCSANOW,&raw)==0;
}

static int restore(void)
{
    return tcsetattr(STDOUT_FILENO,TCSANOW,&old_mode)==0;
}

static double now_ms(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    return t.tv_sec*1000.0+t.tv_nsec/1e6;
}

static size_t send_bytes(const char *p,size_t n,size_t *calls)
{
    ssize_t done;
    do {
        ++*calls;
        done=write(STDOUT_FILENO,p,n);
    } while (done<0 && errno==EINTR);
    return done>0 ? (size_t)done : 0;
}
#endif

int main(int argc,char **argv)
{
    int pty=argc>1 && !strcmp(argv[1],"--pty");
    int arg=1+pty;
    if (argc<=arg || argc>arg+4) return 2;
    const escape_workload *mode=escape_lookup(argv[arg++]);
    if (!mode) return 2;
    size_t bytes=mode->bytes,records=mode->records,chunk=16384;
    if ((arg<argc && !number(argv[arg++],&bytes)) ||
        (arg<argc && !number(argv[arg++],&records)) ||
        (arg<argc && !number(argv[arg],&chunk)) || records>max_bytes/bytes) return 2;
    if (!admitted()) return 125;
    size_t size=bytes*records;
    char *data=malloc(size);
    if (!data) return 3;
    if (!escape_record(mode,data,bytes)) {
        free(data);
        return 2;
    }
    for (size_t offset=bytes;offset<size;offset+=bytes) memcpy(data+offset,data,bytes);
    uint64_t hash=UINT64_C(14695981039346656037);
    for (size_t i=0;i<size;++i)
        hash=(hash^(unsigned char)data[i])*UINT64_C(1099511628211);
    if (!prepare(pty)) {
        free(data);
        return 125;
    }
    size_t calls=0,requests=0,offset=0;
    double start=now_ms();
    int ok=start>=0;
    while (ok && offset<size) {
        size_t end=offset+(size-offset<chunk ? size-offset : chunk);
        ++requests;
        /* A short write does not change subsequent request boundaries. */
        while (offset<end) {
            size_t n=send_bytes(data+offset,end-offset,&calls);
            if (!n) { ok=0; break; }
            offset+=n;
        }
    }
    double end=now_ms();
    if (pty && !restore()) ok=0;
    free(data);
    if (!ok || end<=start) return 4;
    if (fprintf(stderr,"%s,%zu,%zu,%zu,%zu,%zu,%zu,%016" PRIx64 ",%.6f\n",
                mode->name,bytes,records,chunk,size,requests,calls,hash,end-start)<0 ||
        fflush(stderr)) return 5;
    return 0;
}
