#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "pipe_job.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
static void pause_ms(unsigned ms) { Sleep(ms); }
static uint64_t now(void) { return GetTickCount64(); }
#else
#include <time.h>
static void pause_ms(unsigned ms) {
    struct timespec t={ms/1000,ms%1000*1000000L};
    nanosleep(&t,NULL);
}
static uint64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static const char payload[]="alpha\r\n中文\nno-final-newline\0after-nul";
enum { LARGE=1024*1024 };

static int receive(const char *mode)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    /* Redirected receivers are not PTY children. Keep the caller's identity. */
    const char *outer=getenv("TERM_PROGRAM");
    if (!outer || strcmp(outer,"pipe-parent")) return 34;
    fputs("RECEIVER-NOISE\n",stdout);
    fputs("RECEIVER-NOISE\n",stderr);
    if (!strcmp(mode,"stall")) {
        for (int i=0;i<4;++i) if (getchar()!=i) return 33;
        pause_ms(1800);
        return 9;
    }
    if (!strcmp(mode,"early")) return 42;
    size_t length=!strcmp(mode,"empty") ? 0 : !strcmp(mode,"large") ? LARGE : sizeof payload-1;
    for (size_t i=0;i<length;++i) {
        int expected=length==LARGE ? (unsigned char)i : (unsigned char)payload[i];
        if (getchar()!=expected) return 31;
    }
    return getchar()==EOF && feof(stdin) ? 7 : 32;
}

static int retry_snapshot(void)
{
    char snapshot[]="42\r\n";
    const char *error=NULL;
    const char *missing="termole-missing-pipe-recipient.exe";
    CHECK(!pipe_job_start("",snapshot,4,&error) && error);
    CHECK(!memcmp(snapshot,"42\r\n",5));
    pipe_job *job=pipe_job_start(missing,snapshot,4,&error);
    uint32_t status;
    bool written;
    uint64_t start=now();
#ifdef _WIN32
    CHECK(!job && error && strstr(error,"could not start"));
    const char *retry="cmd.exe /d /q /v:on /c \"set /p n= & exit !n!\"";
#else
    /* The shell itself starts successfully and reports command not found. */
    CHECK(job && !error);
    while (!pipe_job_poll(job,&status,&written)) {
        CHECK(now()-start<5000);
        pause_ms(5);
    }
    CHECK(status==127);
    const char *retry="IFS= read -r n && [ \"$n\" = \"42$(printf '\\r')\" ] && exit 42";
#endif
    CHECK(!memcmp(snapshot,"42\r\n",5));
    job=pipe_job_start(retry,snapshot,4,&error);
    CHECK(job && !error);
    memset(snapshot,0,sizeof snapshot);
    start=now();
    while (!pipe_job_poll(job,&status,&written)) {
        CHECK(now()-start<5000);
        pause_ms(5);
    }
    CHECK(status==42 && written);
    return 0;
}

int main(int argc,char **argv)
{
    if (argc==2) return receive(argv[1]);
    CHECK(!retry_snapshot());
    const char *error;
    CHECK(!pipe_job_start("",payload,sizeof payload-1,&error) && error);
#ifdef _WIN32
    CHECK(!pipe_job_start("termole-missing-pipe-recipient.exe",payload,sizeof payload-1,&error));
    CHECK(error && strstr(error,"could not start"));
#endif
    const char *modes[]={"normal","empty","large","early","stall"};
    pipe_job *jobs[5];
    unsigned char *data=malloc(LARGE);
    CHECK(data);
    for (size_t i=0;i<LARGE;++i) data[i]=(unsigned char)i;
#ifdef _WIN32
    CHECK(!pipe_job_start("termole-missing-pipe-recipient.exe",data,LARGE,&error) &&
          error && strstr(error,"could not start"));
    CHECK(!pipe_job_start("",data,LARGE,&error) && error && strstr(error,"invalid pipe command"));
#endif
    for (int i=0;i<5;++i) {
        char cmd[4096];
#ifdef _WIN32
        int n=snprintf(cmd,sizeof cmd,"cmd.exe /d /q /c call \"%s\" %s",argv[0],modes[i]);
#else
        int n=snprintf(cmd,sizeof cmd,"exec '%s' %s",argv[0],modes[i]);
#endif
        CHECK(n>0 && (size_t)n<sizeof cmd);
        jobs[i]=pipe_job_start(cmd,i<2 ? (const void *)payload : data,
                               i==0 ? sizeof payload-1 : i==1 ? 0 : LARGE,&error);
        if (!jobs[i]) fprintf(stderr,"%s\n",error);
        CHECK(jobs[i] && !error);
    }
    memset(data,0,LARGE);
    free(data);
    pause_ms(350);
    uint64_t start=now();
    pipe_job_cancel(jobs[4]);
    CHECK(now()-start<500);
    for (int i=0;i<5;++i) {
        bool written;
        uint32_t status;
        while (!pipe_job_poll(jobs[i],&status,&written)) {
            CHECK(now()-start<10000);
            pause_ms(5);
        }
        fprintf(stderr,"%s exit=%u written=%d\n",modes[i],status,written);
        CHECK(status==(i<3 ? 7u : i==3 ? 42u : 9u));
        CHECK(written==(i<3));
    }
    return 0;
}
