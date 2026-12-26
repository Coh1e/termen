#pragma once
#include <stdbool.h>

static inline bool box_supported(unsigned cp)
{
    return (cp>=0x2500 && cp<=0x259f) || (cp>=0x2800 && cp<=0x28ff) ||
           (cp>=0x1cd00 && cp<=0x1cde5) || (cp>=0x1fb00 && cp<=0x1fb8b) ||
           cp==0x1fb9a || cp==0x1fb9b;
}

int box_stroke(int w,int h,unsigned dpi,float factor);
/* Requires box_supported(cp), positive dimensions and stroke. */
unsigned box_coverage(unsigned cp,int x,int y,int w,int h,int stroke,bool patterned);
