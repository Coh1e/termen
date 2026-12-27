#pragma once
#include <stddef.h>
#include "common/simd.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef size_t (*ascii_scan)(const char *bytes, size_t size);
/* Explicit requests for unavailable instruction sets return NULL. */
ascii_scan ascii_scanner(simd_path path);

static inline size_t ascii_scalar_prefix(const char *bytes, size_t size)
{
    size_t i=0;
    while (i<size && (unsigned char)bytes[i]-32u<95u) ++i;
    return i;
}

#ifdef __cplusplus
}
#endif
