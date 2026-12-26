#pragma once
#include <termole/core.h>
#include <termole/shortcuts.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { FIND_BEGIN=100, FIND_INSERT, FIND_REFRESH, FIND_CAP=4096 };
typedef struct termole_find {
    bool active;
    char query[FIND_CAP], previous[FIND_CAP];
    size_t length, cursor, saved;
    uint64_t revision, generation;
    termole_search_result hit;
} termole_find;
/* Read one complete query cluster. Advances over all bytes even when the
   glyph provider's inline codepoint capacity is smaller than the cluster. */
/* Optional full output holds FIND_CAP scalars, bounded by query bytes. */
size_t find_cluster_text(const char **text,size_t *remaining,termole_cell *cell,uint32_t *points);
bool find_cluster(const char **text,size_t *remaining,termole_cell *cell);
bool find_apply(termole_vt *vt,termole_find *f,int op,const char *input,size_t n,int offset);
int find_binding(const termole_shortcuts *keys,unsigned key,unsigned mods);
#ifdef __cplusplus
}
#endif
