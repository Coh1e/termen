#define _POSIX_C_SOURCE 200809L
#include "pipe_job.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#define PROGRAM "process_stream_test.exe "
#define sleep_ms(n) Sleep(n)
#else
#include <time.h>
#define PROGRAM "./process_stream_test "
static void sleep_ms(long n)
{
    struct timespec ts={n/1000,n%1000*1000000};
    nanosleep(&ts,NULL);
}
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static int child(const char *mode)
{
#ifdef _WIN32
    _setmode(0,_O_BINARY);
    _setmode(1,_O_BINARY);
#endif
    if (!strcmp(mode,"exit")) return 23;
    if (!strcmp(mode,"stall")) { sleep_ms(30000); return 99; }
    if (!strcmp(mode,"count")) {
        char buf[4096];
        size_t n,total=0;
        while ((n=fread(buf,1,sizeof buf,stdin))) total+=n;
        printf("%zu",total);
        return 31;
    }
    char line[16];
    if (!fgets(line,sizeof line,stdin) || strcmp(line,"go\r\n")) return 3;
    if (!strcmp(mode,"both")) {
        fputs("out",stdout);
        fputs("err",stderr);
        return 29;
    }
    fputs("done\r\n",stdout);
    return 39;
}

static bool poll_result(pipe_job *job,process_result *r)
{
    for (int i=0;i<1000;i++) {
#ifdef _WIN32
        if (WaitForSingleObject(stream_event(job),3000)!=WAIT_OBJECT_0) return false;
#else
        sleep_ms(3);
#endif
        if (process_poll(job,r)) return true;
    }
    return false;
}

static int finish(pipe_job *job,unsigned code,const char *out,const char *err,bool notify)
{
    char a[64]={0},b[64]={0};
    process_result r;
    do {
        CHECK(poll_result(job,&r) && !r.error);
        CHECK(r.write_complete==(notify && r.done));
        CHECK(strlen(a)+r.out.size<sizeof a && strlen(b)+r.err.size<sizeof b);
        if (r.out.size) memcpy(a+strlen(a),r.out.bytes,r.out.size);
        if (r.err.size) memcpy(b+strlen(b),r.err.bytes,r.err.size);
    } while (!r.done);
    CHECK(r.code==code && !strcmp(a,out) && !strcmp(b,err));
    CHECK(!process_poll(job,&r));
    process_close(job);
    return 0;
}

int main(int argc,char **argv)
{
    if (argc>1) return child(argv[1]);
    static unsigned char bytes[4194305];
    process_result result;
    pipe_job *job=stream_start(PROGRAM "both",NULL);
    CHECK(job);
#ifdef _WIN32
    CHECK(WaitForSingleObject(stream_event(job),50)==WAIT_TIMEOUT);
#endif
    CHECK(!process_poll(job,&result));
    CHECK(stream_write(job,"go\r\n",4,false)==1);
    stream_end(job);
    CHECK(!finish(job,29,"out","err",false));

    job=stream_start(PROGRAM "count",NULL);
    CHECK(job);
    for (int i=0;i<3;i++) {
        CHECK(stream_write(job,bytes,i==1 ? 0 : 262144,true)==1);
        CHECK(stream_write(job,"busy",4,false)==0);
        CHECK(poll_result(job,&result) && result.write_complete && !result.done && !result.error);
        CHECK(!process_poll(job,&result));
    }
    stream_end(job);
    CHECK(!finish(job,31,"524288","",false));

    job=stream_start(PROGRAM "final",NULL);
    CHECK(job && stream_write(job,"go\r\n",4,true)==1);
    for (int i=0;i<1000 && !process_exited(job);i++) sleep_ms(3);
    CHECK(process_exited(job));
    CHECK(stream_write(job,NULL,0,true)==-1 && stream_write(job,"late",4,false)==-1);
    CHECK(!finish(job,39,"done\r\n","",true));

    job=stream_start(PROGRAM "exit",NULL);
    CHECK(job);
    for (int i=0;i<1000 && !process_exited(job);i++) sleep_ms(3);
    CHECK(process_exited(job));
    CHECK(stream_write(job,NULL,0,true)==-1 && stream_write(job,"late",4,false)==-1);
    CHECK(!finish(job,23,"","",false));

    job=stream_start(PROGRAM "stall",NULL);
    CHECK(job && stream_write(job,bytes,sizeof bytes,true)==-2);
    CHECK(stream_write(job,bytes,sizeof bytes-1,true)==1 && stream_write(job,"busy",4,true)==0);
    stream_end(job);
    stream_end(job);
    CHECK(stream_write(job,NULL,0,true)==-1);
    process_close(job);
    return 0;
}
