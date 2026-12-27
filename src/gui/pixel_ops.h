#pragma once
#include "common/simd.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    void (*fill)(uint32_t *dst,size_t count,uint32_t value);
    // Opaque RGB masks or gray masks on premultiplied paper (inverse alpha).
    void (*ink)(uint32_t *dst,const uint32_t *mask,size_t count,uint32_t bg,uint32_t fg,bool rgb);
    void (*rgb30)(uint32_t *dst,const uint32_t *src,size_t count,bool x11);
} pixel_ops;

#ifdef __cplusplus
extern "C" {
#endif
extern const pixel_ops pixel_scalar,pixel_sse2,pixel_avx2,pixel_neon;
const pixel_ops *pixel_ops_for(simd_path path);
const pixel_ops *pixel_ops_native(void);
#ifdef __cplusplus
}
#endif
