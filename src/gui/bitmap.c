#include "gui/bitmap.h"
#include <math.h>
#include <stdlib.h>

typedef struct { float v[4]; } sample4;
typedef struct {
    int first,count;
    float *weights;
} kernel;

static double sinc(double x)
{
    double a=3.141592653589793*x;
    return a ? sin(a)/a : 1;
}

static double weight(bitmap_filter filter,double x)
{
    switch (filter) {
    case FILTER_BOX: return x<=0.5;
    case FILTER_LINEAR:
    case FILTER_BILINEAR: return fmax(0,1-x);
    case FILTER_CUBIC: return x<1 ? 1+x*x*(1.5*x-2.5) : 2+x*(-4+x*(2.5-0.5*x));
    case FILTER_GAUSSIAN: return exp(-2*x*x);
    case FILTER_LANCZOS2: return sinc(x)*sinc(x/2);
    case FILTER_LANCZOS3: return sinc(x)*sinc(x/3);
    case FILTER_STRETCHED: return sinc(0.75*x)*sinc(x/3);
    default: return 0;
    }
}

/* One allocation per axis. Each destination sample needs at most
   2*radius*ratio+1 taps, clipped to the available source interval. */
static kernel *axis(bitmap_filter filter,int src,int dst)
{
    size_t taps=6*(size_t)src+dst;
    kernel *kernels=malloc(sizeof(kernel)*dst+taps*sizeof(float));
    if (!kernels) return NULL;
    float *next=(float *)(kernels+dst);
    double ratio=(double)src/dst;
    double scale=filter==FILTER_BILINEAR ? 1 : ratio;
    double radius=filter==FILTER_BOX ? 0.5 :
        filter==FILTER_BILINEAR || filter==FILTER_LINEAR ? 1 :
        filter==FILTER_CUBIC || filter==FILTER_GAUSSIAN || filter==FILTER_LANCZOS2 ? 2 : 3;
    for (int i=0;i<dst;++i) {
        double center=(i+0.5)*ratio;
        kernel k={.first=(int)center,.count=1,.weights=next};
        if (src!=dst && filter!=FILTER_NEAREST && filter!=FILTER_IMPULSE) {
            int first=(int)fmax(0,ceil(center-radius*scale-0.5));
            int end=(int)fmin(src,floor(center+radius*scale+0.5));
            double sum=0;
            for (int j=first;j<end;++j) {
                next[j-first]=(float)weight(filter,fabs(j+0.5-center)/scale);
                sum+=next[j-first];
            }
            if (sum>0.00001) {
                k.first=first;
                k.count=end-first;
                for (int j=0;j<k.count;++j) next[j]=(float)(next[j]/sum);
            }
        }
        if (k.count==1) next[0]=1;
        kernels[i]=k;
        next+=k.count;
    }
    return kernels;
}

typedef struct {
    const uint32_t *src;
    uint32_t *dst;
    sample4 *tmp;
    kernel *x,*y;
    int pitch,width,stride;
} scaling;

static void horizontal(void *context,size_t first,size_t end)
{
    const scaling *s=context;
    for (size_t y=first;y<end;++y) {
        const uint32_t *row=s->src+y*s->pitch;
        for (int x=0;x<s->width;++x) {
            kernel k=s->x[x];
            sample4 sum={0};
            for (int j=0;j<k.count;++j) {
                uint32_t pixel=row[k.first+j];
                for (int c=0;c<4;++c) sum.v[c]+=((pixel>>(8*c))&255)*k.weights[j];
            }
            s->tmp[y*s->width+x]=sum;
        }
    }
}

static void vertical(void *context,size_t first,size_t end)
{
    const scaling *s=context;
    for (size_t y=first;y<end;++y) {
        kernel k=s->y[y];
        for (int x=0;x<s->width;++x) {
            sample4 sum={0};
            for (int j=0;j<k.count;++j) {
                sample4 pixel=s->tmp[(size_t)(k.first+j)*s->width+x];
                for (int c=0;c<4;++c) sum.v[c]+=pixel.v[c]*k.weights[j];
            }
            /* Negative filter lobes must not leave RGB above alpha. */
            float alpha=fminf(255,fmaxf(0,sum.v[3]));
            uint32_t pixel=0;
            for (int c=0;c<4;++c)
                pixel|=(uint32_t)(fminf(alpha,fmaxf(0,sum.v[c]))+0.5f)<<(8*c);
            s->dst[y*s->stride+x]=pixel;
        }
    }
}

bool bitmap_shrink(bitmap_filter filter,const uint32_t *src,int sw,int sh,int pitch,
                   uint32_t *dst,int dw,int dh,int stride,uint32_t workers)
{
    if (!src || !dst || (unsigned)filter>=FILTER_COUNT || filter==FILTER_NONE ||
        dw<=0 || dh<=0 || sw<dw || sh<dh || pitch<sw || stride<dw ||
        sw>65535 || sh>65535 || (size_t)dw>SIZE_MAX/sizeof(sample4)/sh ||
        (size_t)pitch>SIZE_MAX/sizeof(uint32_t)/sh || (size_t)stride>SIZE_MAX/sizeof(uint32_t)/dh) return false;
    scaling s={src,dst,malloc((size_t)dw*sh*sizeof(sample4)),axis(filter,sw,dw),axis(filter,sh,dh),pitch,dw,stride};
    bool ok=s.tmp && s.x && s.y;
    if (ok) {
        render_rows(horizontal,&s,sh,(size_t)dw*sh/16384,workers);
        render_rows(vertical,&s,dh,(size_t)dw*dh/16384,workers);
    }
    free(s.x);
    free(s.y);
    free(s.tmp);
    return ok;
}
