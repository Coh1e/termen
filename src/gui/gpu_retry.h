#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Retry only on a requested frame. A flapping device cannot regain its
   retry budget with one lucky swap. A newly opened window starts fresh. */
typedef struct {
    uint64_t due;
    unsigned failures,stable;
} gpu_retry;

static inline bool gpu_ready(const gpu_retry *r,uint64_t now)
{
    return r->failures<=3 && now>=r->due;
}

static inline void gpu_lost(gpu_retry *r,uint64_t now)
{
    r->stable=0;
    if (r->failures<4) r->failures++;
    r->due=now+(100u<<(2*(r->failures-1)));
}

static inline void gpu_presented(gpu_retry *r)
{
    if (r->failures && ++r->stable>=60) *r=(gpu_retry){0};
}

#ifdef TERMOLE_RENDER_TRACE
#include <stdlib.h>
#include <string.h>
#include "common/render_trace.h"
// Diagnostic builds only. Inject once per render thread, including across recreation.
static inline bool gpu_fault(const char *stage)
{
    static _Thread_local bool fired;
    if (fired) return false;
    const char *requested=getenv("TERMOLE_TEST_GPU_FAULT");
    if (!requested || strcmp(requested,stage)) return false;
    fired=true;
    TRACE_TIME(now);
    TRACE_SPAN("gpu_fault",now,now,1);
    return true;
}
#else
#define gpu_fault(stage) false
#endif
