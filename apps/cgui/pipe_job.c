#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "common/diagnostic.h"
#include "pipe_job.h"
#include "terminal_spawn.h"
#include "gui/launch_command.h"
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

struct pipe_job {
    pipe_job *next,*input;
    bool stream,ended,notify,finished;
    atomic_bool delivered;
#ifdef _WIN32
    HANDLE process,thread,writer,group,readers[2];
    volatile LONG stop;
    HANDLE wake,ack,monitor,changed,shutdown;
#else
    pid_t process;
    pthread_t thread;
    int writer,readers[2];
    atomic_bool stop;
#endif
    size_t size;
    bool joined,written,exited;
    process_result result;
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
    if (pthread_sigmask(SIG_BLOCK,&blocked,NULL)) {
        close(job->writer);
        atomic_store(&job->delivered,true);
        return NULL;
    }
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
    atomic_store(&job->delivered,true);
#ifdef _WIN32
    CloseHandle(job->writer);
    if (job->changed) SetEvent(job->changed);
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

static bool capture_start(pipe_job *,const char *,const startup_config *,
#ifdef _WIN32
                          HANDLE
#else
                          int
#endif
                          );
static pipe_job *start_in(const char *command,const void *data,size_t size,const char **error,
                          const startup_config *cfg,const config_char *cwd,bool capture,bool stream)
{
    *error="invalid pipe command or snapshot";
    if (!command || !*command || (!data && size) || size>SIZE_MAX-sizeof(pipe_job)) return NULL;
    *error="could not allocate pipe snapshot";
    pipe_job *job=calloc(1,sizeof *job+size);
    if (!job) return NULL;
    job->stream=job->joined=stream;
    atomic_init(&job->delivered,false);
    job->size=size;
    if (size) memcpy(job->bytes,data,size);
    *error="could not create pipe writer";
#ifdef _WIN32
    HANDLE reader;
    if (!CreatePipe(&reader,&job->writer,NULL,0)) goto fail;
    if (!SetHandleInformation(reader,HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT) ||
        (!stream && !(job->thread=CreateThread(NULL,0,deliver,job,0,NULL)))) { CloseHandle(reader); CloseHandle(job->writer); goto fail; }
    bool ok=capture ? capture_start(job,command,cfg,reader) : gui_spawn_hidden(command,reader,&job->process,cfg,cwd);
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
    if (fcntl(fd[1],F_SETFL,O_NONBLOCK)<0 || (!stream && pthread_create(&job->thread,NULL,deliver,job))) {
        close(fd[0]); close(fd[1]); goto fail;
    }
    char *args[]={"sh","-c",(char *)command,NULL};
    bool ok=capture ? capture_start(job,command,cfg,fd[0]) : gui_spawn_redirected(&job->process,"/bin/sh",args,fd[0],cfg,cwd);
    close(fd[0]);
#endif
    if (!ok) {
        if (stream) stream_end(job);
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

static const config_char *process_directory(const startup_config *cfg)
{
    return cfg && cfg->has_directory && !cfg->directory_pending ? cfg->directory : NULL;
}

#ifdef _WIN32
static bool capture_start(pipe_job *job,const char *command,const startup_config *cfg,HANDLE input)
{
    job->group=CreateJobObjectW(NULL,NULL);
    if (!job->group) return false;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info={0};
    info.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    HANDLE writers[2]={0};
    bool ok=SetInformationJobObject(job->group,JobObjectExtendedLimitInformation,&info,sizeof info);
    for (int i=0;i<2 && ok;i++)
        ok=CreatePipe(&job->readers[i],&writers[i],NULL,65536) &&
           SetHandleInformation(writers[i],HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT);
    if (ok) ok=gui_spawn_streams(command,input,writers[0],writers[1],job->group,&job->process,cfg,process_directory(cfg));
    for (int i=0;i<2;i++) {
        if (writers[i]) CloseHandle(writers[i]);
        if (!ok && job->readers[i]) CloseHandle(job->readers[i]);
    }
    if (!ok) CloseHandle(job->group);
    return ok;
}
#else
static bool capture_start(pipe_job *job,const char *command,const startup_config *cfg,int input)
{
    launch_command cmd;
    if (!launch_split(&cmd,command)) return false;
    int writers[2]={-1,-1};
    job->readers[0]=job->readers[1]=-1;
    bool ok=true;
    for (int i=0;i<2 && ok;i++) {
        int fd[2];
#ifdef __linux__
        if (pipe2(fd,O_CLOEXEC)) { ok=false; break; }
#else
        if (pipe(fd)) { ok=false; break; }
        ok=fcntl(fd[0],F_SETFD,FD_CLOEXEC)>=0 && fcntl(fd[1],F_SETFD,FD_CLOEXEC)>=0;
#endif
        job->readers[i]=fd[0];
        writers[i]=fd[1];
        ok=ok && fcntl(fd[0],F_SETFL,O_NONBLOCK)>=0;
    }
    if (ok) ok=gui_spawn_streams(&job->process,cmd.argv[0],cmd.argv,input,writers[0],writers[1],cfg,process_directory(cfg));
    launch_free(&cmd);
    for (int i=0;i<2;i++) {
        if (writers[i]>=0) close(writers[i]);
        if (!ok && job->readers[i]>=0) close(job->readers[i]);
    }
    return ok;
}
#endif

enum { PROCESS_LIMIT=4*1024*1024 };

pipe_job *process_start(const char *command,const void *input,size_t size,const startup_config *cfg)
{
    const char *error;
    return size>PROCESS_LIMIT ? NULL : start_in(command,input,size,&error,cfg,NULL,true,false);
}

#ifdef _WIN32
void *stream_event(pipe_job *job) { return job->wake; }

// Anonymous pipe handles cannot be waited on for readability. Coalesce data,
// process exit and input completion into one event for the window loop.
static DWORD WINAPI watch_stream(void *opaque)
{
    pipe_job *job=opaque;
    HANDLE changes[]={job->shutdown,job->process,job->changed};
    HANDLE consumed[]={job->shutdown,job->ack};
    for (;;) {
        DWORD rc=WaitForMultipleObjects(3,changes,FALSE,8);
        if (rc==WAIT_OBJECT_0 || rc==WAIT_FAILED) break;
        if (rc==WAIT_TIMEOUT) {
            DWORD n=0;
            for (int i=0;i<2;i++) {
                if (PeekNamedPipe(job->readers[i],NULL,0,NULL,&n,NULL) && n) break;
                n=0;
            }
            if (!n) continue;
        }
        SetEvent(job->wake);
        if (WaitForMultipleObjects(2,consumed,FALSE,INFINITE)!=WAIT_OBJECT_0+1) break;
    }
    return 0;
}
#endif

pipe_job *stream_start(const char *command,const startup_config *cfg)
{
    const char *error;
    pipe_job *job=start_in(command,NULL,0,&error,cfg,NULL,true,true);
#ifdef _WIN32
    if (job) {
        job->wake=CreateEventW(NULL,TRUE,FALSE,NULL);
        job->shutdown=CreateEventW(NULL,TRUE,FALSE,NULL);
        job->ack=CreateEventW(NULL,FALSE,FALSE,NULL);
        job->changed=CreateEventW(NULL,FALSE,FALSE,NULL);
        if (job->wake && job->shutdown && job->ack && job->changed)
            job->monitor=CreateThread(NULL,0,watch_stream,job,0,NULL);
        if (!job->monitor) { process_close(job); return NULL; }
    }
#endif
    return job;
}

void stream_end(pipe_job *job)
{
    if (job->ended) return;
    job->ended=true;
#ifdef _WIN32
    CloseHandle(job->writer);
#else
    close(job->writer);
#endif
}

bool process_exited(pipe_job *job)
{
    if (job->exited) return true;
#ifdef _WIN32
    return WaitForSingleObject(job->process,0)!=WAIT_TIMEOUT;
#else
    siginfo_t info={0};
    int rc;
    do rc=waitid(P_PID,job->process,&info,WEXITED|WNOHANG|WNOWAIT);
    while (rc && errno==EINTR);
    return rc || info.si_pid;
#endif
}

int stream_write(pipe_job *job,const void *data,size_t size,bool notify)
{
    if (!job->stream || job->ended || process_exited(job)) return -1;
    if (size>PROCESS_LIMIT) return -2;
    if (job->input) return 0;
    // A duplicate lets endTask close the original immediately while an
    // accepted snapshot finishes independently of the caller's buffer.
    pipe_job *input=calloc(1,sizeof *input+size);
    if (!input) return -3;
    input->size=size;
    atomic_init(&input->delivered,false);
    if (size) memcpy(input->bytes,data,size);
#ifdef _WIN32
    input->changed=job->changed;
    HANDLE here=GetCurrentProcess();
    if (!DuplicateHandle(here,job->writer,here,&input->writer,0,FALSE,DUPLICATE_SAME_ACCESS)) goto fail;
    input->thread=CreateThread(NULL,0,deliver,input,0,NULL);
    if (!input->thread) { CloseHandle(input->writer); goto fail; }
#else
    atomic_init(&input->stop,false);
    input->writer=fcntl(job->writer,F_DUPFD_CLOEXEC,3);
    if (input->writer<0) goto fail;
    if (pthread_create(&input->thread,NULL,deliver,input)) { close(input->writer); goto fail; }
#endif
    job->input=input;
    job->notify=notify;
    return 1;
fail:
    free(input);
    return -3;
}

static void finish_input(pipe_job *job)
{
    pipe_job *input=job->input;
    if (!input) return;
    pipe_job_cancel(input);
    if (!input->written) {
        if (!job->result.error) job->result.error="WriteFailed";
        stream_end(job);
    }
    free(input);
    job->input=NULL;
    job->result.write_complete=job->notify;
    job->notify=false;
}

static void stop_process(pipe_job *job)
{
#ifdef _WIN32
    TerminateJobObject(job->group,1);
#else
    kill(-job->process,SIGKILL);
#endif
}

void process_close(pipe_job *job)
{
    if (!job) return;
    if (job->stream) {
#ifdef _WIN32
        if (job->monitor) {
            SetEvent(job->shutdown);
            WaitForSingleObject(job->monitor,INFINITE);
            CloseHandle(job->monitor);
        }
#endif
        stream_end(job);
        finish_input(job);
#ifdef _WIN32
        if (job->shutdown) CloseHandle(job->shutdown);
        if (job->wake) CloseHandle(job->wake);
        if (job->ack) CloseHandle(job->ack);
        if (job->changed) CloseHandle(job->changed);
#endif
    }
    if (!job->exited) stop_process(job);
    pipe_job_cancel(job);
#ifdef _WIN32
    CloseHandle(job->group);
    CloseHandle(job->process);
    for (int i=0;i<2;i++) CloseHandle(job->readers[i]);
#else
    if (!job->exited) while (waitpid(job->process,NULL,0)<0 && errno==EINTR) {}
    for (int i=0;i<2;i++) close(job->readers[i]);
#endif
    free(job->result.out.bytes);
    free(job->result.err.bytes);
    free(job);
}

// Limit work per GUI iteration. After exit, drain only immediately available data.
static bool drain(pipe_job *job,int index,process_buffer *buf)
{
    unsigned char data[16384];
    for (int i=0;i<(job->stream ? 1 : 32);i++) {
#ifdef _WIN32
        DWORD available,n;
        if (!PeekNamedPipe(job->readers[index],NULL,0,NULL,&available,NULL)) {
            if (GetLastError()!=ERROR_BROKEN_PIPE) job->result.error="ReadFailed";
            return true;
        }
        if (!available) return true;
        if (!ReadFile(job->readers[index],data,available<sizeof data ? available : sizeof data,&n,NULL)) {
            job->result.error="ReadFailed";
            return true;
        }
#else
        ssize_t n=read(job->readers[index],data,sizeof data);
        if (n<0 && errno==EINTR) continue;
        if (n<0) {
            if (errno!=EAGAIN && errno!=EWOULDBLOCK) job->result.error="ReadFailed";
            return true;
        }
#endif
        if (!n) return true;
        if ((size_t)n>PROCESS_LIMIT-buf->size) { job->result.error="OutputTooLarge"; return true; }
        if (buf->size+n>buf->capacity) {
            size_t cap=buf->capacity ? buf->capacity*2 : sizeof data;
            void *p=realloc(buf->bytes,cap);
            if (!p) { job->result.error="OutOfMemory"; return true; }
            buf->bytes=p;
            buf->capacity=cap;
        }
        memcpy(buf->bytes+buf->size,data,n);
        buf->size+=n;
    }
    return false;
}

bool process_poll(pipe_job *job,process_result *result)
{
    if (job->finished) return false;
    if (job->stream) {
#ifdef _WIN32
        if (WaitForSingleObject(job->wake,0)==WAIT_OBJECT_0) {
            ResetEvent(job->wake);
            SetEvent(job->ack);
        }
#endif
        job->result.out.size=job->result.err.size=0;
        job->result.write_complete=false;
    }
    if (!job->exited) {
#ifdef _WIN32
        if (WaitForSingleObject(job->process,0)==WAIT_OBJECT_0) {
            DWORD code;
            job->result.code=GetExitCodeProcess(job->process,&code) ? code : UINT32_MAX;
#else
        // Keep the leader unreaped until group cancellation, preventing PID reuse.
        siginfo_t info={0};
        if (!waitid(P_PID,job->process,&info,WEXITED|WNOHANG|WNOWAIT) && info.si_pid) {
            job->result.code=info.si_code==CLD_EXITED ? info.si_status : 128+info.si_status;
#endif
            job->exited=true;
            stop_process(job);
#ifndef _WIN32
            while (waitpid(job->process,NULL,0)<0 && errno==EINTR) {}
#endif
        }
    }
    if (job->stream) {
        drain(job,0,&job->result.out);
        drain(job,1,&job->result.err);
        if (!job->exited && job->result.error && strcmp(job->result.error,"WriteFailed"))
            stop_process(job);
        bool data=job->result.out.size || job->result.err.size;
        if (job->exited && data) {
            // Publish buffered output first. Completion belongs to the final status.
            *result=job->result;
            return true;
        }
        if (job->input && (job->exited || atomic_load(&job->input->delivered))) finish_input(job);
        if (!job->exited && !data && !job->result.write_complete) return false;
        job->finished=job->result.done=job->exited;
        *result=job->result;
        return true;
    }
    if (!job->result.error) {
        bool out=drain(job,0,&job->result.out);
        bool err=drain(job,1,&job->result.err);
        if (job->result.error && !job->exited) stop_process(job);
        if (!out || !err) return false;
    }
    if (!job->exited) return false;
    pipe_job_cancel(job);
    if (!job->written && !job->result.error) job->result.error="WriteFailed";
    job->finished=job->result.done=true;
    *result=job->result;
    return true;
}

pipe_job *pipe_job_start(const char *command,const void *data,size_t size,const char **error)
{
    return start_in(command,data,size,error,NULL,NULL,false,false);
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
    pipe_job *job=start_in(command,data,size,&error,cfg,receiver_directory(cfg,uri,path),false,false);
    if (!job) { app_log(APP_ERROR,"termole: %s\n",error); return; }
    job->next=*jobs;
    *jobs=job;
}
