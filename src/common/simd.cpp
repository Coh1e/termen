#include "common/simd.h"
#if defined(TERMOLE_X86_SIMD)
#ifdef _MSC_VER
#include <intrin.h>
#endif
#elif defined(TERMOLE_ARM64_SIMD)
#if defined(__linux__)
#include <sys/auxv.h>
#include <asm/hwcap.h>
#endif
#endif

simd_path simd_resolve(simd_path path)
{
    if (path==SIMD_SCALAR) return SIMD_SCALAR;
#if defined(TERMOLE_X86_SIMD)
#ifdef _MSC_VER
    int regs[4];
    __cpuid(regs,0);
    int max_leaf=regs[0];
    __cpuid(regs,1);
    bool sse2=(regs[3] & (1<<26))!=0;
    bool avx2=false;
    constexpr int avx_osxsave=(1<<28)|(1<<27);
    if (max_leaf>=7 && (regs[2]&avx_osxsave)==avx_osxsave && (_xgetbv(0)&6)==6) {
        __cpuidex(regs,7,0);
        avx2=(regs[1] & (1<<5))!=0;
    }
#else
    // The compiler's AVX2 check includes OS support for saving YMM state.
    bool avx2=__builtin_cpu_supports("avx2");
    bool sse2=__builtin_cpu_supports("sse2");
#endif
    if (avx2 && (path==SIMD_AUTO || path==SIMD_AVX2)) return SIMD_AVX2;
    if (sse2 && (path==SIMD_AUTO || path==SIMD_SSE2)) return SIMD_SSE2;
#elif defined(TERMOLE_ARM64_SIMD)
#if defined(__linux__)
    if (!(getauxval(AT_HWCAP)&HWCAP_ASIMD)) return path==SIMD_AUTO ? SIMD_SCALAR : SIMD_AUTO;
#endif
    if (path==SIMD_AUTO || path==SIMD_NEON) return SIMD_NEON;
#endif
    return path==SIMD_AUTO ? SIMD_SCALAR : SIMD_AUTO;
}
