#pragma once
#include <termole/termole.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct termole_paint_cache termole_paint_cache;
/* The returned frame borrows its cells and extra text until the next paint. */
int termole_session_paint(termole_session *session,int offset,termole_paint_cache **cache,termole_frame *frame);
void termole_paint_free(termole_paint_cache *cache);
#ifdef __cplusplus
}
#endif
