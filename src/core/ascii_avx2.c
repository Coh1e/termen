#include "core/ascii.h"
#include <immintrin.h>

size_t ascii_avx2(const char *bytes,size_t size)
{
    size_t i=0;
    for (;size-i>=32;i+=32) {
        __m256i v=_mm256_loadu_si256((const __m256i *)(bytes+i));
        __m256i stop=_mm256_or_si256(_mm256_cmpgt_epi8(_mm256_set1_epi8(32),v),
                                     _mm256_cmpeq_epi8(v,_mm256_set1_epi8(127)));
        if (_mm256_movemask_epi8(stop)) break;
    }
    return i+ascii_scalar_prefix(bytes+i,size-i);
}
