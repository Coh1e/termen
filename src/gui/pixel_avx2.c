#include <immintrin.h>
#define V(name) _mm256_##name
#define LOAD(p) _mm256_loadu_si256((const __m256i *)(p))
#define STORE(p,v) _mm256_storeu_si256((__m256i *)(p),v)
#define AND _mm256_and_si256
#define OR _mm256_or_si256
#define TABLE pixel_avx2
typedef __m256i vec;
#include "gui/pixel_x86.h"
