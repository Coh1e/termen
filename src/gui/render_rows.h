#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The caller participates. Zero and one run inline, UINT32_MAX is automatic.
   All callbacks finish before this function returns. */
typedef void (*render_row_fn)(void *data,size_t first,size_t end);
unsigned render_cpus(void);
void render_rows(render_row_fn fn,void *data,size_t height,size_t chunks,uint32_t workers);

#ifdef __cplusplus
}
#endif
