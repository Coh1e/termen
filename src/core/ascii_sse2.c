#include "core/ascii.h"
#include <emmintrin.h>

size_t ascii_sse2(const char *bytes,size_t size)
{
    size_t i=0;
    for (;size-i>=16;i+=16) {
        __m128i v=_mm_loadu_si128((const __m128i *)(bytes+i));
        // Signed comparison also excludes every byte with the high bit set.
        __m128i stop=_mm_or_si128(_mm_cmplt_epi8(v,_mm_set1_epi8(32)),
                                  _mm_cmpeq_epi8(v,_mm_set1_epi8(127)));
        if (_mm_movemask_epi8(stop)) break;
    }
    return i+ascii_scalar_prefix(bytes+i,size-i);
}
