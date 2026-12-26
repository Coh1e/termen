#include "gui/render_rows.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#include <stdlib.h>
#endif

unsigned render_cpus(void)
{
#ifdef _WIN32
    DWORD n=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    long n=sysconf(_SC_NPROCESSORS_ONLN);
#endif
    return n>0 ? (unsigned)n : 1;
}

typedef struct {
    render_row_fn fn;
    void *data;
    size_t height,count;
#ifdef _WIN32
    volatile LONG next;
#else
    pthread_t thread;
    size_t index;
#endif
} row_job;

static void run_slice(row_job *job,size_t index)
{
    size_t length=job->height/job->count,extra=job->height%job->count;
    size_t first=index*length+(index<extra ? index : extra);
    job->fn(job->data,first,first+length+(index<extra));
}

#ifdef _WIN32
static void CALLBACK dispatch(PTP_CALLBACK_INSTANCE instance,void *context,PTP_WORK work)
{
    (void)instance;
    (void)work;
    row_job *job=context;
    run_slice(job,(size_t)InterlockedIncrement(&job->next)-1);
}
#else
static void *dispatch(void *context)
{
    row_job *job=context;
    run_slice(job,job->index);
    return NULL;
}
#endif

void render_rows(render_row_fn fn,void *data,size_t height,size_t chunks,uint32_t workers)
{
    size_t count=height<chunks ? height : chunks;
    if (count>workers) count=workers;
    if (count>1) {
        unsigned cpus=render_cpus();
        if (count>cpus) count=cpus;
    }
    if (count<2) {
        fn(data,0,height);
        return;
    }
    row_job job={.fn=fn,.data=data,.height=height,.count=count};
#ifdef _WIN32
    PTP_WORK work=CreateThreadpoolWork(dispatch,&job,NULL);
    if (!work) {
        fn(data,0,height);
        return;
    }
    for (size_t i=1;i<count;++i) SubmitThreadpoolWork(work);
    dispatch(NULL,&job,work);
    WaitForThreadpoolWorkCallbacks(work,FALSE);
    CloseThreadpoolWork(work);
#else
    row_job *jobs=calloc(count-1,sizeof *jobs);
    if (!jobs) {
        fn(data,0,height);
        return;
    }
    size_t started=0;
    for (;started<count-1;++started) {
        jobs[started]=job;
        jobs[started].index=started;
        if (pthread_create(&jobs[started].thread,NULL,dispatch,&jobs[started])) break;
    }
    /* A failed spawn leaves this and all remaining slices to the caller. */
    for (size_t i=started;i<count;++i) run_slice(&job,i);
    for (size_t i=0;i<started;++i) pthread_join(jobs[i].thread,NULL);
    free(jobs);
#endif
}
