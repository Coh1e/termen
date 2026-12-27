#include "core/ascii.h"

size_t ascii_sse2(const char *,size_t);
size_t ascii_avx2(const char *,size_t);
size_t ascii_neon(const char *,size_t);

ascii_scan ascii_scanner(simd_path path)
{
    switch (simd_resolve(path)) {
    case SIMD_SCALAR: return ascii_scalar_prefix;
#ifdef TERMOLE_X86_SIMD
    case SIMD_SSE2: return ascii_sse2;
    case SIMD_AVX2: return ascii_avx2;
#elif defined(TERMOLE_ARM64_SIMD)
    case SIMD_NEON: return ascii_neon;
#endif
    default: return NULL;
    }
}
