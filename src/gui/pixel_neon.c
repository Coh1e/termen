#include "gui/pixel_ops.h"
#include <arm_neon.h>

static void fill(uint32_t *dst,size_t n,uint32_t value)
{
    size_t i=0;
    for (;n-i>=4;i+=4) vst1q_u32(dst+i,vdupq_n_u32(value));
    for (;i<n;++i) dst[i]=value;
}

static uint8x8_t mix(uint16x8_t paper,uint16x8_t delta,uint8x8_t alpha)
{
    uint16x8_t t=vmlaq_u16(paper,delta,vmovl_u8(alpha));
    t=vaddq_u16(t,vdupq_n_u16(128));
    return vshrn_n_u16(vsraq_n_u16(t,t,8),8);
}

static void ink(uint32_t *dst,const uint32_t *mask,size_t n,uint32_t bg,uint32_t fg,bool rgb)
{
    uint16x8_t base=vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(bg)));
    uint16x8_t pen=vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(fg&0xffffff)));
    uint16x8_t delta=vsubq_u16(pen,base),paper=vmulq_n_u16(base,255);
    size_t i=0;
    for (;n-i>=4;i+=4) {
        uint32x4_t a=vld1q_u32(mask+i);
        if (!rgb) a=vmulq_n_u32(vandq_u32(a,vdupq_n_u32(255)),0x01010101u);
        uint8x16_t bytes=vreinterpretq_u8_u32(a);
        uint8x8_t lo=mix(paper,delta,vget_low_u8(bytes));
        uint8x8_t hi=mix(paper,delta,vget_high_u8(bytes));
        vst1q_u32(dst+i,vreinterpretq_u32_u8(vcombine_u8(lo,hi)));
    }
    if (i<n) pixel_scalar.ink(dst+i,mask+i,n-i,bg,fg,rgb);
}

static uint32x4_t expand(uint32x4_t v)
{
    uint32x4_t c=vandq_u32(v,vdupq_n_u32(255));
    uint32x4_t t=vmlaq_n_u32(vdupq_n_u32(128),c,3);
    return vsraq_n_u32(vshlq_n_u32(c,2),vsraq_n_u32(t,t,8),8);
}

static void rgb30(uint32_t *dst,const uint32_t *src,size_t n,bool x11)
{
    size_t i=0;
    for (;n-i>=4;i+=4) {
        uint32x4_t p=vld1q_u32(src+i),r=expand(vshrq_n_u32(p,16));
        uint32x4_t g=expand(vshrq_n_u32(p,8)),b=expand(p);
        uint32x4_t rb=x11 ? vorrq_u32(vshlq_n_u32(r,20),b) :
            vorrq_u32(vdupq_n_u32(0xc0000000u),vorrq_u32(vshlq_n_u32(b,20),r));
        vst1q_u32(dst+i,vorrq_u32(rb,vshlq_n_u32(g,10)));
    }
    if (i<n) pixel_scalar.rgb30(dst+i,src+i,n-i,x11);
}

const pixel_ops pixel_neon={fill,ink,rgb30};
