#include "gui/pixel_ops.h"

static void fill(uint32_t *dst,size_t count,uint32_t value)
{
    for (size_t i=0;i<count;++i) dst[i]=value;
}

static void ink(uint32_t *dst,const uint32_t *mask,size_t count,uint32_t bg,uint32_t fg,bool rgb)
{
    for (size_t i=0;i<count;++i) {
        uint32_t pixel=0;
        for (unsigned shift=0;shift<32;shift+=8) {
            unsigned a=(mask[i]>>(rgb ? shift : 0))&255;
            unsigned paper=(bg>>shift)&255, pen=shift==24 ? 0 : (fg>>shift)&255;
            pixel|=((paper*(255-a)+pen*a+127)/255)<<shift;
        }
        dst[i]=pixel;
    }
}

static void rgb30(uint32_t *dst,const uint32_t *src,size_t count,bool x11)
{
    for (size_t i=0;i<count;++i) {
        uint32_t p=src[i];
        auto expand=[](unsigned c) {return ((c&255)*1023+127)/255;};
        unsigned r=expand(p>>16),g=expand(p>>8),b=expand(p);
        dst[i]=x11 ? (r<<20)|(g<<10)|b : 0xc0000000u|(b<<20)|(g<<10)|r;
    }
}

const pixel_ops pixel_scalar={fill,ink,rgb30};

const pixel_ops *pixel_ops_for(simd_path path)
{
    switch (simd_resolve(path)) {
#ifdef TERMOLE_X86_SIMD
    case SIMD_SSE2: return &pixel_sse2;
    case SIMD_AVX2: return &pixel_avx2;
#elif defined(TERMOLE_ARM64_SIMD)
    case SIMD_NEON: return &pixel_neon;
#endif
    default: return &pixel_scalar;
    }
}

const pixel_ops *pixel_ops_native()
{
    static const pixel_ops *ops=pixel_ops_for(SIMD_AUTO);
    return ops;
}
