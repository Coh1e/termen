#include "core/ascii.h"
#if defined(TERMOLE_X86_SCAN)
#ifdef _MSC_VER
#include <intrin.h>
#endif
extern "C" size_t ascii_sse2(const char *,size_t);
extern "C" size_t ascii_avx2(const char *,size_t);
#elif defined(TERMOLE_ARM64_SCAN)
#if defined(__linux__)
#include <sys/auxv.h>
#include <asm/hwcap.h>
#endif
extern "C" size_t ascii_neon(const char *,size_t);
#endif

ascii_scan ascii_scanner(ascii_path path)
{
    if (path==ASCII_SCALAR) return ascii_scalar_prefix;
#if defined(TERMOLE_X86_SCAN)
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
    if (avx2 && (path==ASCII_AUTO || path==ASCII_AVX2)) return ascii_avx2;
    if (sse2 && (path==ASCII_AUTO || path==ASCII_SSE2)) return ascii_sse2;
#elif defined(TERMOLE_ARM64_SCAN)
#if defined(__linux__)
    if (!(getauxval(AT_HWCAP)&HWCAP_ASIMD)) return path==ASCII_AUTO ? ascii_scalar_prefix : nullptr;
#endif
    if (path==ASCII_AUTO || path==ASCII_NEON) return ascii_neon;
#endif
    return path==ASCII_AUTO ? ascii_scalar_prefix : nullptr;
}
