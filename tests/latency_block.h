#pragma once
#include <string.h>

/* These probes and the internal span recorder use the same monotonic clock.
   A readback is an upper bound on visibility, not a GPU completion timestamp. */
#ifdef TERMOLE_RENDER_TRACE
#define RECORD_OBSERVATION(index, start, end, success) \
    printf("observation=%d start_100ns=%.0f end_100ns=%.0f ok=%d\n", \
           (index),(start)*10000.,(end)*10000.,(success))
#else
#define RECORD_OBSERVATION(index, start, end, success) ((void)0)
#endif

/* 100 writes of this block produce 10,000 rows. Keep the prior color
   until the child sends the final marker so partial output cannot match. */
typedef char latency_block[100][78];

static void fill_latency_block(latency_block block)
{
    for (int row=0;row<100;++row) {
        memset(block[row],'T',76);
        block[row][76]='\r';
        block[row][77]='\n';
    }
}
