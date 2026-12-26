#define _POSIX_C_SOURCE 200809L
#include "pipe_job.h"
#include "terminal_spawn.h"
#include <string.h>
#ifdef _WIN32
typedef HANDLE endpoint;
#define INVALID NULL
static void sleep_ms(int n) { Sleep(n); }
static void drop(endpoint h) { CloseHandle(h); }
static endpoint copy_end(endpoint h)
{
    HANDLE copy=NULL,here=GetCurrentProcess();
    if (!DuplicateHandle(here,h,here,&copy,0,FALSE,DUPLICATE_SAME_ACCESS)) return NULL;
    return copy;
}
static bool put(endpoint h,const char *bytes,int size)
{
    DWORD n;
    return WriteFile(h,bytes,size,&n,NULL) && n==(DWORD)size;
}
#else
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
typedef int endpoint;
#define INVALID -1
static void sleep_ms(int n)
{
    struct timespec t={0,n*1000000};
    nanosleep(&t,NULL);
}
static void drop(endpoint fd) { close(fd); }
static endpoint copy_end(endpoint fd) { return fcntl(fd,F_DUPFD_CLOEXEC,3); }
static bool put(endpoint fd,const char *bytes,int size) { return write(fd,bytes,size)==size; }
#endif

// The test host retains all three ends independently of the child's lifetime.
static endpoint retained[3];
#ifdef _WIN32
bool observe_streams(const char *cmd,HANDLE in,HANDLE out,HANDLE err,HANDLE group,
                     HANDLE *child,const startup_config *cfg,const wchar_t *cwd)
#else
bool observe_streams(pid_t *pid,const char *program,char *const *args,int in,int out,int err,
                     const startup_config *cfg,const char *cwd)
#endif
{
    retained[0]=copy_end(in);
    retained[1]=copy_end(out);
    retained[2]=copy_end(err);
    for (int i=0;i<3;i++) if (retained[i]==INVALID) return false;
#ifdef _WIN32
    return gui_spawn_streams(cmd,in,out,err,group,child,cfg,cwd);
#else
    return gui_spawn_streams(pid,program,args,in,out,err,cfg,cwd);
#endif
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(int argc,char **argv)
{
    if (argc>1) {
        if (!strcmp(argv[1],"blocked")) { sleep_ms(150); return 41; }
        if (!strcmp(argv[1],"delayed")) return 17;
        return 43;
    }
    // The final poll must not block on a reader or EOF. Hold both write
    // ends open outside the process group until after the final status.
#ifdef _WIN32
    pipe_job *silent=stream_start("process_drain_test.exe delayed",NULL);
#else
    pipe_job *silent=stream_start("./process_drain_test delayed",NULL);
#endif
    CHECK(silent);
    for (int i=0;i<1000 && !process_exited(silent);i++) sleep_ms(2);
    CHECK(process_exited(silent));
    process_result final={0};
    CHECK(process_poll(silent,&final) && final.done && final.code==17);
    CHECK(!final.error && !final.out.size && !final.err.size);
    for (int k=0;k<3;k++) drop(retained[k]);
    process_close(silent);
    static unsigned char data[262144];
    memset(data,'*',sizeof data);
    for (int blocked=0;blocked<=2;blocked++) {
#ifdef _WIN32
        const char *cmd=blocked ? "process_drain_test.exe blocked" : "process_drain_test.exe silent";
#else
        const char *cmd=blocked ? "./process_drain_test blocked" : "./process_drain_test silent";
#endif
        pipe_job *job=blocked==2 ? stream_start(cmd,NULL) : process_start(cmd,data,blocked ? sizeof data : 0,NULL);
        CHECK(job);
        if (blocked==2) CHECK(stream_write(job,data,sizeof data,true)==1);
        if (blocked) {
            char first[4];
#ifdef _WIN32
            DWORD n;
            CHECK(ReadFile(retained[0],first,sizeof first,&n,NULL) && n==4);
#else
            CHECK(read(retained[0],first,4)==4);
#endif
            CHECK(!memcmp(first,"****",4));
            CHECK(put(retained[1],"done\r\n",6));
        } else {
            CHECK(put(retained[1],"head",4));
            CHECK(put(retained[1],"\0\xfftail",6));
        }
        process_result result={0};
        int i=0;
        if (blocked==2) {
            CHECK(process_poll(job,&result) && !result.done && !result.write_complete);
            CHECK(result.out.size==6 && !memcmp(result.out.bytes,"done\r\n",6));
        }
        while (!process_poll(job,&result) && ++i<500) sleep_ms(2);
        CHECK(result.done && result.write_complete==(blocked==2));
        CHECK(i<500 && result.code==(blocked ? 41u : 43u) && !result.err.size);
        if (blocked) {
            CHECK(result.error && !strcmp(result.error,"WriteFailed"));
            if (blocked==2) CHECK(!result.out.size && !process_poll(job,&result));
            else CHECK(result.out.size==6 && !memcmp(result.out.bytes,"done\r\n",6));
        } else {
            CHECK(!result.error && result.out.size==10 && !memcmp(result.out.bytes,"head\0\xfftail",10));
        }
        process_close(job);
        for (int k=0;k<3;k++) drop(retained[k]);
    }
    return 0;
}
