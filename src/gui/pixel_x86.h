/* Compiled twice with per-source instruction flags. AVX2 unpack and pack
   both operate within 128-bit lanes, preserving the original pixel order. */
#include "gui/pixel_ops.h"
enum { lanes=sizeof(vec)/sizeof(uint32_t) };

static void fill(uint32_t *dst,size_t n,uint32_t value)
{
    vec color=V(set1_epi32)((int)value);
    size_t i=0;
    for (;n-i>=lanes;i+=lanes) STORE(dst+i,color);
    for (;i<n;++i) dst[i]=value;
}

static inline vec mix(vec paper,vec delta,vec a)
{
    // The signed difference and product may wrap in 16 bits. Their sum
    // bg*255+(fg-bg)*a is always in [0,65025] modulo 65536.
    vec t=V(add_epi16)(paper,V(mullo_epi16)(delta,a));
    t=V(add_epi16)(t,V(set1_epi16)(128));
    return V(srli_epi16)(V(add_epi16)(t,V(srli_epi16)(t,8)),8);
}

static void ink(uint32_t *dst,const uint32_t *mask,size_t n,uint32_t bg,uint32_t fg,bool rgb)
{
    vec zero=V(set1_epi32)(0);
    vec base=V(unpacklo_epi8)(V(set1_epi32)((int)bg),zero);
    vec delta=V(sub_epi16)(V(unpacklo_epi8)(V(set1_epi32)(fg&0xffffff),zero),base);
    vec paper=V(mullo_epi16)(base,V(set1_epi16)(255));
    size_t i=0;
    // A typical glyph row has 10 or 20 pixels. For a separate mask the
    // final vector may overlap previous stores without reading modified data.
    while (n-i>=lanes) {
        vec a=LOAD(mask+i);
        if (!rgb) {
            a=V(mullo_epi16)(AND(a,V(set1_epi32)(255)),V(set1_epi16)(257));
            a=OR(a,V(slli_epi32)(a,16));
        }
        vec lo=mix(paper,delta,V(unpacklo_epi8)(a,zero));
        vec hi=mix(paper,delta,V(unpackhi_epi8)(a,zero));
        STORE(dst+i,V(packus_epi16)(lo,hi));
        i+=lanes;
        if (dst!=mask && i<n && n-i<lanes) i=n-lanes;
    }
    if (i<n) pixel_scalar.ink(dst+i,mask+i,n-i,bg,fg,rgb);
}

static inline vec expand(vec channel)
{
    vec c=AND(channel,V(set1_epi32)(255));
    // round(1023*c/255) = 4*c + round(3*c/255).
    vec t=V(add_epi32)(V(add_epi32)(c,V(slli_epi32)(c,1)),V(set1_epi32)(128));
    return V(add_epi32)(V(slli_epi32)(c,2),V(srli_epi32)(V(add_epi32)(t,V(srli_epi32)(t,8)),8));
}

static void rgb30(uint32_t *dst,const uint32_t *src,size_t n,bool x11)
{
    size_t i=0;
    for (;n-i>=lanes;i+=lanes) {
        vec p=LOAD(src+i);
        vec r=expand(V(srli_epi32)(p,16)),g=expand(V(srli_epi32)(p,8)),b=expand(p);
        vec rb=x11 ? OR(V(slli_epi32)(r,20),b) :
            OR(V(set1_epi32)((int)0xc0000000u),OR(V(slli_epi32)(b,20),r));
        STORE(dst+i,OR(rb,V(slli_epi32)(g,10)));
    }
    if (i<n) pixel_scalar.rgb30(dst+i,src+i,n-i,x11);
}

const pixel_ops TABLE={fill,ink,rgb30};
