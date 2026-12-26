#define _WIN32_WINNT 0x0A00
#include "win_log_pipe.h"
#include <stdlib.h>
#include <string.h>

struct log_pipe {
    SRWLOCK lock;
    CONDITION_VARIABLE ready;
    HANDLE handle,thread;
    size_t head,used;
    unsigned long long sent;
    bool closing,stopped;
    unsigned char bytes[LOG_PIPE_CAPACITY];
};

static DWORD WINAPI pump(void *arg)
{
    log_pipe *p=arg;
    AcquireSRWLockExclusive(&p->lock);
    for (;;) {
        while (!p->used && !p->closing && !p->stopped)
            SleepConditionVariableSRW(&p->ready,&p->lock,INFINITE,0);
        if (!p->used || p->stopped) break;
        // Keep the entire batch charged until its last byte has been written.
        // Producers may append only in the remaining portion of the ring.
        size_t batch=p->used,offset=0;
        while (offset<batch && !p->stopped) {
            size_t pos=(p->head+offset)%LOG_PIPE_CAPACITY;
            size_t n=batch-offset;
            if (n>LOG_PIPE_CAPACITY-pos) n=LOG_PIPE_CAPACITY-pos;
            if (n>4096) n=4096;
            ReleaseSRWLockExclusive(&p->lock);
            DWORD written=0;
            BOOL ok=WriteFile(p->handle,p->bytes+pos,(DWORD)n,&written,NULL);
            AcquireSRWLockExclusive(&p->lock);
            if (!ok || !written) { p->stopped=true; break; }
            offset+=written;
            p->sent+=written;
        }
        if (p->stopped) break;
        p->head=(p->head+batch)%LOG_PIPE_CAPACITY;
        p->used-=batch;
    }
    p->stopped=true;
    ReleaseSRWLockExclusive(&p->lock);
    return 0;
}

log_pipe *log_pipe_start(HANDLE handle)
{
    log_pipe *p=calloc(1,sizeof *p);
    if (!p) return NULL;
    InitializeSRWLock(&p->lock);
    InitializeConditionVariable(&p->ready);
    p->handle=handle;
    p->thread=CreateThread(NULL,0,pump,p,0,NULL);
    if (!p->thread) { free(p); return NULL; }
    return p;
}

bool log_pipe_enqueue(log_pipe *p,const void *bytes,size_t size)
{
    if (!p || !bytes) return false;
    AcquireSRWLockExclusive(&p->lock);
    bool accepted=!p->closing && !p->stopped && size<=LOG_PIPE_CAPACITY-p->used;
    if (accepted && size) {
        size_t tail=(p->head+p->used)%LOG_PIPE_CAPACITY;
        size_t first=LOG_PIPE_CAPACITY-tail;
        if (first>size) first=size;
        memcpy(p->bytes+tail,bytes,first);
        if (first<size) memcpy(p->bytes,(const unsigned char *)bytes+first,size-first);
        p->used+=size;
        WakeConditionVariable(&p->ready);
    }
    ReleaseSRWLockExclusive(&p->lock);
    return accepted;
}

void log_pipe_finish(log_pipe *p)
{
    if (!p) return;
    AcquireSRWLockExclusive(&p->lock);
    p->closing=true;
    unsigned long long sent=p->sent;
    WakeConditionVariable(&p->ready);
    ReleaseSRWLockExclusive(&p->lock);
    // A slow reader gets another interval only while writes make progress.
    for (int i=0;i<8 && WaitForSingleObject(p->thread,250)==WAIT_TIMEOUT;i++) {
        AcquireSRWLockExclusive(&p->lock);
        bool stalled=sent==p->sent;
        sent=p->sent;
        ReleaseSRWLockExclusive(&p->lock);
        if (stalled) break;
    }
    AcquireSRWLockExclusive(&p->lock);
    p->stopped=true;
    ReleaseSRWLockExclusive(&p->lock);
    // Cancellation can race the interval between unlocking and WriteFile.
    while (WaitForSingleObject(p->thread,0)==WAIT_TIMEOUT) {
        CancelSynchronousIo(p->thread);
        if (WaitForSingleObject(p->thread,10)==WAIT_OBJECT_0) break;
    }
    CloseHandle(p->thread);
    free(p);
}
