#pragma once

/* Internal diagnostic builds only. All timestamps share the render batch
   monotonic clock. No data, key strokes or window contents are recorded. */
#ifdef TERMOLE_RENDER_TRACE
#include "common/render_batch.h"
#ifdef __cplusplus
extern "C" {
#endif
void render_trace_bind(const void *session, uint64_t revision);
void render_trace_span(const char *stage, uint64_t start, uint64_t end, uint64_t amount);
#ifdef __cplusplus
}
#endif
#define TRACE_TIME(name) const uint64_t name = render_ticks()
#define TRACE_BIND(session, revision) render_trace_bind(session, revision)
#define TRACE_SPAN(stage, start, end, amount) render_trace_span(stage, start, end, amount)
#else
#define TRACE_TIME(name) ((void)0)
#define TRACE_BIND(session, revision) ((void)0)
#define TRACE_SPAN(stage, start, end, amount) ((void)0)
#endif
