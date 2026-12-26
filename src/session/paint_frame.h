#pragma once
#include <termole/termole.h>
#include "gui/find.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct termole_paint_cache termole_paint_cache;
/* The returned frame borrows its cells and extra text until the next paint. */
int termole_session_paint(termole_session *session,int offset,termole_paint_cache **cache,termole_frame *frame);
int termole_session_find(termole_session*,termole_find*,int,const char*,size_t,int);
void termole_paint_free(termole_paint_cache *cache);
#ifdef __cplusplus
}
#endif
