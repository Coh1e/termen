#include <emmintrin.h>
#define V(name) _mm_##name
#define LOAD(p) _mm_loadu_si128((const __m128i *)(p))
#define STORE(p,v) _mm_storeu_si128((__m128i *)(p),v)
#define AND _mm_and_si128
#define OR _mm_or_si128
#define TABLE pixel_sse2
typedef __m128i vec;
#include "gui/pixel_x86.h"
