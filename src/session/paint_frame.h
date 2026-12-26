#pragma once
#include <termole/termole.h>
#include "gui/find.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct termole_paint_cache termole_paint_cache;
/* A delayed redraw reuses the last complete alternate screen. */
enum { PAINT_UNAVAILABLE, PAINT_NEW, PAINT_RETAINED };
termole_status termole_painted_text(const termole_paint_cache *cache, uint64_t live_serial, int row, int col,
                                  int end_row, int end_col, char **text, size_t *size);
/* The returned frame borrows its cells and extra text until the next paint. */
int termole_session_paint(termole_session *session,int offset,termole_paint_cache **cache,termole_frame *frame);
termole_links *session_match_links(termole_session *,int,const termole_alphabet *,bool,const char *,bool);
int termole_session_find(termole_session*,termole_find*,int,const char*,size_t,int);
termole_status session_legacy_selection(termole_session*, int, int, int, int, char**, size_t*);
void termole_paint_free(termole_paint_cache *cache);
#ifdef __cplusplus
}
#endif
