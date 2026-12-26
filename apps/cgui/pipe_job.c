#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "common/diagnostic.h"
#include "pipe_job.h"
#include "terminal_spawn.h"
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

struct pipe_job {
    pipe_job *next;
#ifdef _WIN32
    HANDLE process,thread,writer;
    volatile LONG stop;
#else
    pid_t process;
    pthread_t thread;
    int writer;
    atomic_bool stop;
#endif
    size_t size;
    bool joined,written;
    unsigned char bytes[];
};

#ifdef _WIN32
static DWORD WINAPI deliver(void *opaque)
#else
static void *deliver(void *opaque)
#endif
{
    pipe_job *job=opaque;
    size_t offset=0;
#ifndef _WIN32
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked,SIGPIPE);
    if (pthread_sigmask(SIG_BLOCK,&blocked,NULL)) { close(job->writer); return NULL; }
#endif
    while (offset<job->size) {
        size_t chunk=job->size-offset;
        if (chunk>65536) chunk=65536;
#ifdef _WIN32
        DWORD n;
        if (InterlockedCompareExchange(&job->stop,0,0) ||
            !WriteFile(job->writer,job->bytes+offset,(DWORD)chunk,&n,NULL) || !n) break;
#else
        if (atomic_load(&job->stop)) break;
        ssize_t n=write(job->writer,job->bytes+offset,chunk);
        if (n<0 && errno==EINTR) continue;
        if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK)) {
            struct pollfd fd={job->writer,POLLOUT,0};
            if (poll(&fd,1,25)<0 && errno!=EINTR) break;
            continue;
        }
        if (n<=0) break;
#endif
        offset+=(size_t)n;
    }
    job->written=offset==job->size;
#ifdef _WIN32
    CloseHandle(job->writer);
    return 0;
#else
    close(job->writer);
    return NULL;
#endif
}

void pipe_job_cancel(pipe_job *job)
{
    if (!job || job->joined) return;
#ifdef _WIN32
    InterlockedExchange(&job->stop,1);
    /* Cancellation can race the interval between checking stop and WriteFile. */
    while (WaitForSingleObject(job->thread,0)==WAIT_TIMEOUT) {
        CancelSynchronousIo(job->thread);
        WaitForSingleObject(job->thread,10);
    }
    CloseHandle(job->thread);
#else
    atomic_store(&job->stop,true);
    pthread_join(job->thread,NULL);
#endif
    job->joined=true;
}

static pipe_job *start_in(const char *command,const void *data,size_t size,const char **error,
                          const startup_config *cfg,const config_char *cwd)
{
    *error="invalid pipe command or snapshot";
    if (!command || !*command || (!data && size) || size>SIZE_MAX-sizeof(pipe_job)) return NULL;
    *error="could not allocate pipe snapshot";
    pipe_job *job=calloc(1,sizeof *job+size);
    if (!job) return NULL;
    job->size=size;
    if (size) memcpy(job->bytes,data,size);
    *error="could not create pipe writer";
#ifdef _WIN32
    HANDLE reader;
    if (!CreatePipe(&reader,&job->writer,NULL,0)) goto fail;
    if (SetHandleInformation(reader,HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT))
        job->thread=CreateThread(NULL,0,deliver,job,0,NULL);
    if (!job->thread) { CloseHandle(reader); CloseHandle(job->writer); goto fail; }
    bool ok=gui_spawn_hidden(command,reader,&job->process,cfg,cwd);
    CloseHandle(reader);
#else
    atomic_init(&job->stop,false);
    int fd[2];
#ifdef __linux__
    if (pipe2(fd,O_CLOEXEC)) goto fail;
#else
    if (pipe(fd)) goto fail;
    if (fcntl(fd[0],F_SETFD,FD_CLOEXEC)<0 || fcntl(fd[1],F_SETFD,FD_CLOEXEC)<0) {
        close(fd[0]); close(fd[1]); goto fail;
    }
#endif
    job->writer=fd[1];
    if (fcntl(fd[1],F_SETFL,O_NONBLOCK)<0 || pthread_create(&job->thread,NULL,deliver,job)) {
        close(fd[0]); close(fd[1]); goto fail;
    }
    char *args[]={"sh","-c",(char *)command,NULL};
    bool ok=gui_spawn_redirected(&job->process,"/bin/sh",args,fd[0],cfg,cwd);
    close(fd[0]);
#endif
    if (!ok) {
        pipe_job_cancel(job);
        *error="could not start pipe receiver";
        goto fail;
    }
    *error=NULL;
    return job;
fail:
    free(job);
    return NULL;
}

pipe_job *pipe_job_start(const char *command,const void *data,size_t size,const char **error)
{
    return start_in(command,data,size,error,NULL,NULL);
}

bool pipe_job_poll(pipe_job *job,uint32_t *status,bool *written)
{
#ifdef _WIN32
    if (WaitForSingleObject(job->process,0)==WAIT_TIMEOUT) return false;
    DWORD code;
    *status=GetExitCodeProcess(job->process,&code) ? code : UINT32_MAX;
    CloseHandle(job->process);
#else
    int code;
    pid_t result=waitpid(job->process,&code,WNOHANG);
    if (!result || (result<0 && errno==EINTR)) return false;
    *status=result<0 ? UINT32_MAX : WIFEXITED(code) ? WEXITSTATUS(code) : 128+WTERMSIG(code);
#endif
    pipe_job_cancel(job);
    *written=job->written;
    free(job);
    return true;
}

void pipe_jobs_reap(pipe_job **jobs,bool closing)
{
    while (*jobs) {
        pipe_job *job=*jobs,*next=job->next;
        bool written;
        uint32_t status;
        if (pipe_job_poll(job,&status,&written)) {
            if (!written) app_log(APP_WARNING,"termole: incomplete pipe write\n");
            if (status) app_log(APP_WARNING,"termole: pipe receiver exited with status %u\n",status);
        } else if (closing) {
            // The application is exiting. Close stdin but leave the tool independent.
            pipe_job_cancel(job);
#ifdef _WIN32
            CloseHandle(job->process);
#endif
            free(job);
        } else {
            jobs=&job->next;
            continue;
        }
        *jobs=next;
    }
}

void pipe_jobs_send(pipe_job **jobs,const char *command,const char *data,size_t size,
                    const startup_config *cfg,const char *uri)
{
    if (!data || !*command) return;
    pipe_jobs_reap(jobs,false);
    const char *error=NULL;
    config_char path[4096];
    pipe_job *job=start_in(command,data,size,&error,cfg,receiver_directory(cfg,uri,path));
    if (!job) { app_log(APP_ERROR,"termole: %s\n",error); return; }
    job->next=*jobs;
    *jobs=job;
}
