#include "core/ascii.h"
#include <arm_neon.h>

size_t ascii_neon(const char *bytes,size_t size)
{
    size_t i=0;
    for (;size-i>=16;i+=16) {
        uint8x16_t v=vld1q_u8((const uint8_t *)(bytes+i));
        if (vmaxvq_u8(vsubq_u8(v,vdupq_n_u8(32)))>=95) break;
    }
    return i+ascii_scalar_prefix(bytes+i,size-i);
}
