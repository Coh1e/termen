#include "gui/surface.h"
#include "gui/pixel_ops.h"
#include <string.h>
#include <math.h>

/* Positive infinity saturates. Negative values and NaNs map to zero. */
static unsigned channel(uint16_t bits,unsigned max)
{
    if (bits>0x7c00) return 0;
    if (bits>=0x3c00) return max;
    unsigned exponent=bits>>10;
    unsigned fraction=(bits&1023)+(exponent ? 1024 : 0);
    unsigned shift=exponent ? 25-exponent : 24;
    return (fraction*max+(1u<<(shift-1)))>>shift;
}

static uint32_t pack(const uint16_t p[4])
{
    return channel(p[0],1023)|(channel(p[1],1023)<<10)|
           (channel(p[2],1023)<<20)|(channel(p[3],3)<<30);
}

typedef struct {
    const unsigned char *src;
    unsigned char *dst;
    size_t pitch,stride,width;
} half_job;

static void half_rows(void *data,size_t first,size_t end)
{
    const half_job *j=data;
    for (size_t y=first;y<end;++y) {
        const unsigned char *src=j->src+y*j->pitch;
        unsigned char *dst=j->dst+y*j->stride;
        for (size_t x=0;x<j->width;++x) {
            uint16_t pixel[4];
            memcpy(pixel,src+8*x,8);
            uint32_t out=pack(pixel);
            memcpy(dst+4*x,&out,4);
        }
    }
}

bool pack_half10(const void *src,size_t pitch,void *dst,size_t stride,
                 size_t width,size_t height,uint32_t workers)
{
    if (!src || !dst || !width || !height || width>pitch/8 || width>stride/4 ||
        pitch>SIZE_MAX/height || stride>SIZE_MAX/height) return false;
    half_job job={src,dst,pitch,stride,width};
    render_rows(half_rows,&job,height,width*height/65536,workers);
    return true;
}

static unsigned expand10(unsigned c) { return (c*1023+127)/255; }

uint32_t xrgb_to_rgb30(uint32_t rgb)
{
    return (expand10((rgb>>16)&255)<<20)|(expand10((rgb>>8)&255)<<10)|expand10(rgb&255);
}

/* The lowest nonzero sRGB code maps to a normal binary16 value. */
static uint16_t linear_half(unsigned c)
{
    if (!c) return 0;
    double value=c/255.0;
    value=value<=0.04045 ? value/12.92 : pow((value+0.055)/1.055,2.4);
    int exponent;
    double mantissa=frexp(value,&exponent);
    return (uint16_t)(((exponent+13)<<10)+(int)(mantissa*2048+0.5));
}

typedef struct {
    const uint32_t *src;
    void *dst;
    int width;
    unsigned depth;
    bool x11;
    uint16_t linear[256];
} convert_job;

static void convert_rows(void *data,size_t first,size_t end)
{
    const convert_job *job=data;
    if (job->depth!=16) {
        size_t offset=first*job->width;
        pixel_ops_native()->rgb30((uint32_t *)job->dst+offset,job->src+offset,
                                  (end-first)*job->width,job->x11);
        return;
    }
    for (size_t i=first*job->width;i<end*job->width;++i) {
        uint32_t rgb=job->src[i];
        uint16_t *out=(uint16_t *)job->dst+4*i;
        out[0]=job->linear[(rgb>>16)&255];
        out[1]=job->linear[(rgb>>8)&255];
        out[2]=job->linear[rgb&255];
        out[3]=0x3c00;
    }
}

void surface_convert(const uint32_t *src,void *dst,int width,int height,
                     unsigned depth,bool x11,uint32_t workers)
{
    convert_job job={src,dst,width,depth,x11,{0}};
    if (depth==16) for (unsigned i=0;i<256;++i) job.linear[i]=linear_half(i);
    render_rows(convert_rows,&job,height,(size_t)width*height/65536,workers);
}
