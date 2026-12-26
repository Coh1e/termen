#pragma once
#include <termole/core.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OSC52_DISABLED, OSC52_COPY, OSC52_PASTE, OSC52_ENABLED
} osc52_policy;

typedef struct {
    char target, alternate;
    int bell, query;
    const char *text;
    size_t size;
} osc52_request;

typedef struct {
    osc52_request items[16];
    size_t count;
    void *storage;
} osc52_batch;

/* Drain under the session lock, then process outside it. Release before reuse. */
void vt_osc52_policy(termole_vt *vt, osc52_policy policy);
void vt_osc52_take(termole_vt *vt, osc52_batch *batch);
void osc52_release(osc52_batch *batch);

#ifdef __cplusplus
}
#endif
