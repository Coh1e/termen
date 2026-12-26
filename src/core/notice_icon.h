#pragma once
#include <termole/core.h>

/* Snapshot of one icon from the last shell batch. Free with free(). */
typedef struct notice_icon {
    uint64_t serial;
    char symbol[16];
    size_t size;
    const unsigned char *png;
} notice_icon;

#ifdef __cplusplus
extern "C" {
#endif
notice_icon *vt_notice_icon(termole_vt *vt,unsigned index);
#ifdef __cplusplus
}
#endif
