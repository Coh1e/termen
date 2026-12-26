#pragma once
#include <stdint.h>
#include <stdbool.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

/* One tick is 100 ns, the unit of a relative Windows waitable timer.
   The owning session holds its lock while changing or inspecting a batch. */
typedef struct {
    uint64_t lower,upper,due,limit;
} render_batch;

static inline uint64_t render_ticks(void)
{
#ifdef _WIN32
    LARGE_INTEGER t,f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    uint64_t ticks=(uint64_t)t.QuadPart,hz=(uint64_t)f.QuadPart;
    if (hz==10000000) return ticks;
    return ticks/hz*10000000 + ticks%hz*10000000/hz;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*10000000 + (uint64_t)t.tv_nsec/100;
#endif
}

static inline void render_configure(render_batch *b,uint32_t lower_ns,uint32_t upper_ns)
{
    b->lower=(lower_ns+99u)/100;
    b->upper=(upper_ns+99u)/100;
    b->due=b->limit=0;
}

static inline void render_extend(render_batch *b,uint64_t now)
{
    if (!b->lower || !b->upper) return;
    if (!b->due) b->limit=now+b->upper;
    else if (now>=b->due) return;
    b->due=now+b->lower;
    if (b->due>b->limit) b->due=b->limit;
}

static inline uint64_t render_remaining(render_batch *b,uint64_t now)
{
    if (b->due>now) return b->due-now;
    b->due=0;
    return 0;
}

#ifdef _WIN32
static inline bool render_arm(HANDLE timer,uint64_t remaining)
{
    if (!timer || !remaining) return false;
    LARGE_INTEGER delta;
    delta.QuadPart=-(LONGLONG)remaining;
    return SetWaitableTimer(timer,&delta,0,NULL,NULL,FALSE)!=0;
}
#endif
