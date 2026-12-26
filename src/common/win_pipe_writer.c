#define _WIN32_WINNT 0x0A00
#include "win_pipe_writer.h"
#include <stdlib.h>
#include <string.h>

struct pipe_writer {
    SRWLOCK lock;
    CONDITION_VARIABLE ready;
    HANDLE handle,thread;
    size_t head,used;
    unsigned long long sent;
    bool closing,stopped;
    bool diagnostics;
    size_t capacity,committed;
    unsigned char *bytes;
};

static DWORD WINAPI pump(void *arg)
{
    pipe_writer *p=arg;
    AcquireSRWLockExclusive(&p->lock);
    for (;;) {
        while (!p->used && !p->closing && !p->stopped)
            SleepConditionVariableSRW(&p->ready,&p->lock,INFINITE,0);
        if (!p->used || p->stopped) break;
        // Keep the entire batch charged until its last byte has been written.
        // Producers may append only in the remaining portion of the ring.
        size_t batch=p->used,offset=0;
        while (offset<batch && !p->stopped) {
            size_t pos=(p->head+offset)%p->capacity;
            size_t n=batch-offset;
            if (n>p->capacity-pos) n=p->capacity-pos;
            if (p->diagnostics && n>4096) n=4096;
            ReleaseSRWLockExclusive(&p->lock);
            DWORD written=0;
            BOOL ok=WriteFile(p->handle,p->bytes+pos,(DWORD)n,&written,NULL);
            AcquireSRWLockExclusive(&p->lock);
            if (!ok || !written) { p->stopped=true; break; }
            offset+=written;
            p->sent+=written;
        }
        if (p->stopped) break;
        p->head=(p->head+batch)%p->capacity;
        p->used-=batch;
        if (!p->used && !p->diagnostics && p->committed>65536 &&
            VirtualFree(p->bytes+65536,p->committed-65536,MEM_DECOMMIT))
            p->committed=65536;
    }
    p->stopped=true;
    ReleaseSRWLockExclusive(&p->lock);
    return 0;
}

pipe_writer *pipe_writer_start(HANDLE handle,bool diagnostics)
{
    pipe_writer *p=calloc(1,sizeof *p);
    if (!p) return NULL;
    InitializeSRWLock(&p->lock);
    InitializeConditionVariable(&p->ready);
    p->handle=handle;
    p->diagnostics=diagnostics;
    p->capacity=diagnostics ? LOG_PIPE_CAPACITY : INPUT_PIPE_CAPACITY;
    // Reserve a stable ring so a producer cannot relocate a pending WriteFile.
    // Commit pages only when a batch first needs them.
    p->bytes=VirtualAlloc(NULL,p->capacity,MEM_RESERVE,PAGE_READWRITE);
    if (!p->bytes) { free(p); return NULL; }
    p->thread=CreateThread(NULL,0,pump,p,0,NULL);
    if (!p->thread) { VirtualFree(p->bytes,0,MEM_RELEASE); free(p); return NULL; }
    return p;
}

bool pipe_writer_enqueue(pipe_writer *p,const void *bytes,size_t size)
{
    if (!p || (!bytes && size)) return false;
    AcquireSRWLockExclusive(&p->lock);
    bool accepted=!p->closing && !p->stopped && size<=p->capacity-p->used;
    if (accepted && size) {
        if (!p->used && !p->diagnostics) p->head=0;
        size_t tail=(p->head+p->used)%p->capacity;
        size_t first=p->capacity-tail;
        if (first>size) first=size;
        if (tail+first>p->committed) {
            size_t end=(tail+first+65535)&~(size_t)65535;
            if (!VirtualAlloc(p->bytes+p->committed,end-p->committed,MEM_COMMIT,PAGE_READWRITE)) {
                ReleaseSRWLockExclusive(&p->lock);
                return false;
            }
            p->committed=end;
        }
        memcpy(p->bytes+tail,bytes,first);
        if (first<size) memcpy(p->bytes,(const unsigned char *)bytes+first,size-first);
        p->used+=size;
        WakeConditionVariable(&p->ready);
    }
    ReleaseSRWLockExclusive(&p->lock);
    return accepted;
}

static void drain(pipe_writer *p)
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
}

void pipe_writer_stop(pipe_writer *p)
{
    if (!p) return;
    AcquireSRWLockExclusive(&p->lock);
    p->stopped=true;
    WakeConditionVariable(&p->ready);
    ReleaseSRWLockExclusive(&p->lock);
    // Cancellation can race the interval between unlocking and WriteFile.
    while (WaitForSingleObject(p->thread,0)==WAIT_TIMEOUT) {
        CancelSynchronousIo(p->thread);
        if (WaitForSingleObject(p->thread,10)==WAIT_OBJECT_0) break;
    }
}

void pipe_writer_finish(pipe_writer *p)
{
    if (!p) return;
    if (p->diagnostics) drain(p);
    pipe_writer_stop(p);
    CloseHandle(p->thread);
    VirtualFree(p->bytes,0,MEM_RELEASE);
    free(p);
}
