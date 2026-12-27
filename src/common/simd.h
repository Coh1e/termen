#pragma once

typedef enum { SIMD_AUTO, SIMD_SCALAR, SIMD_SSE2, SIMD_AVX2, SIMD_NEON } simd_path;

#ifdef __cplusplus
extern "C" {
#endif
/* SIMD_AUTO as a result means the explicit request is unsupported. */
simd_path simd_resolve(simd_path requested);
#ifdef __cplusplus
}
#endif
