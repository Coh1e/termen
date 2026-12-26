#pragma once
#include "gui/render_rows.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FILTER_LANCZOS3, FILTER_NONE, FILTER_NEAREST, FILTER_BILINEAR, FILTER_IMPULSE,
    FILTER_BOX, FILTER_LINEAR, FILTER_CUBIC, FILTER_GAUSSIAN, FILTER_LANCZOS2,
    FILTER_STRETCHED, FILTER_COUNT
} bitmap_filter;

/* Strides in pixels, premultiplied ARGB. Padding is never sampled or written. */
bool bitmap_shrink(bitmap_filter filter,const uint32_t *src,int sw,int sh,int pitch,
                   uint32_t *dst,int dw,int dh,int stride,uint32_t workers);

#ifdef __cplusplus
}
#endif
