#include "core/sixel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const uint32_t sixel_defaults[16]={
    0x000000,0x3333cc,0xcc2121,0x33cc33,0xcc33cc,0x33cccc,0xcccc33,0x878787,
    0x424242,0x545499,0x994242,0x549954,0x995499,0x549999,0x999954,0xcccccc
};

void sixel_init(sixel_state *state)
{
    *state=(sixel_state){.width=SIXEL_LIMIT,.height=SIXEL_LIMIT,.registers=SIXEL_REGISTERS};
}

enum { MAX_PIXELS=16*1024*1024 };
typedef struct { const char *p,*end; } input;

static unsigned max_u(unsigned a,unsigned b) { return a>b ? a : b; }
static unsigned min_u(unsigned a,unsigned b) { return a<b ? a : b; }

static sixel_result parameters(input *s,unsigned *values,unsigned count)
{
    memset(values,0,count*sizeof(*values));
    for (unsigned i=0;i<count;i++) {
        while (s->p<s->end && *s->p>='0' && *s->p<='9') {
            unsigned n=values[i]*10+(*s->p++-'0');
            if (n>65535) return SIXEL_OVERFLOW;
            values[i]=n;
        }
        if (s->p==s->end || *s->p!=';') return SIXEL_OK;
        if (count==1) return SIXEL_BAD_REPEAT;
        s->p++;
    }
    return SIXEL_EXTRA_PARAMS;
}

static uint32_t color_value(const unsigned p[5])
{
    uint32_t rgb=0;
    if (p[1]==2) {
        for (int i=2;i<5;i++) rgb=(rgb<<8)|((min_u(p[i],100)*255+50)/100);
    } else {
        /* DEC hue zero is blue. Rotate to conventional HSL before conversion. */
        double hue=((p[2]+240)%360)/30.0;
        double light=min_u(p[3],100)/100.0,sat=min_u(p[4],100)/100.0;
        const int offset[]={0,8,4};
        for (int i=0;i<3;i++) {
            double k=fmod(hue+offset[i],12);
            double ramp=fmax(-1,fmin(1,fmin(k-3,9-k)));
            double channel=light-sat*fmin(light,1-light)*ramp;
            rgb=(rgb<<8)|(unsigned)round(channel*255);
        }
    }
    return rgb;
}

/* First measure without allocating or touching the shared palette. Replaying
   the same immutable bytes then writes only into the validated rectangle. */
static sixel_result raster(input s,unsigned aspect,bool transparent,unsigned registers,
                           uint32_t *palette,sixel_image *out,uint32_t *fill)
{
    unsigned x=0,y=0,sx=1,sy=aspect,index=0;
    unsigned width=0,height=0,drawn=0,budget=MAX_PIXELS*8;
    while (s.p<s.end) {
        unsigned char ch=*s.p++;
        unsigned count=1;
        if (ch=='!') {
            sixel_result rc=parameters(&s,&count,1);
            if (rc) return rc;
            if (s.p==s.end || *s.p<'?' || *s.p>'~') return SIXEL_BAD_REPEAT;
            ch=*s.p++;
            count=max_u(count,1);
        }
        if (ch=='"' || ch=='#') {
            unsigned p[5];
            if (ch=='"' && (width || height || x || y)) return SIXEL_BAD_RASTER;
            sixel_result rc=parameters(&s,p,5);
            if (rc) return rc;
            if (ch=='"') {
                sy=min_u(5,max_u(p[0],1));
                sx=min_u(5,max_u(p[1],1));
                width=p[2]*sx;
                height=p[3]*sy;
            } else {
                index=min_u(p[0],registers-1);
                if (p[1]==1 || p[1]==2) {
                    if (out->pixels) palette[index]=color_value(p);
                    else if (!index && !width && !height) *fill=color_value(p);
                }
            }
        } else if (ch=='$') x=0;
        else if (ch=='-') {
            x=0;
            y+=6*sy;
            drawn=y;
            height=max_u(height,y);
        } else if (ch>='?' && ch<='~') {
            unsigned end=x+count*sx,bits=ch-'?';
            /* Bound repeated overpainting even if the image stays tiny. */
            unsigned work=count*sx*sy*6;
            if (work>budget || end>SIXEL_LIMIT) return SIXEL_TOO_LARGE;
            budget-=work;
            unsigned bottom=y;
            for (;bits;bits>>=1) {
                if ((bits&1) && out->pixels) {
                    for (unsigned row=bottom;row<bottom+sy;row++) {
                        uint32_t *line=out->pixels+(size_t)row*out->width;
                        for (unsigned col=x;col<end;col++) line[col]=0xff000000u|palette[index];
                    }
                }
                bottom+=sy;
            }
            x=end;
            width=max_u(width,x);
            height=max_u(height,bottom);
            drawn=max_u(drawn,bottom);
        }
        if (width>SIXEL_LIMIT || height>SIXEL_LIMIT || width*height>MAX_PIXELS) return SIXEL_TOO_LARGE;
    }
    if (!out->pixels) {
        out->width=width;
        out->height=transparent && x && y+6*sy>=height ? drawn : height;
        out->drawn=drawn;
    }
    return SIXEL_OK;
}

sixel_result sixel_decode(sixel_state *state,bool shared,const uint32_t colors[16],
                          const uint32_t *background,const char *data,size_t length,sixel_image *out)
{
    *out=(sixel_image){0};
    if (!length || !data) return SIXEL_NOT_IMAGE;
    input s={data,data+length};
    unsigned p[5];
    sixel_result rc=parameters(&s,p,5);
    if (rc) return rc;
    if (s.p==s.end || *s.p++!='q') return SIXEL_NOT_IMAGE;
    unsigned aspect=p[0]==2 ? 5 : p[0]==3 || p[0]==4 ? 3 : p[0]>=7 && p[0]<=9 ? 1 : 2;
    bool transparent=p[1]==1;
    uint32_t palette[SIXEL_REGISTERS]={0};
    if (shared && state->shared_valid) memcpy(palette,state->shared,sizeof palette);
    else memcpy(palette,colors,sizeof sixel_defaults);
    unsigned registers=min_u(SIXEL_REGISTERS,max_u(2,state->registers));
    uint32_t fill=palette[0];
    sixel_image image={0};
    rc=raster(s,aspect,transparent,registers,palette,&image,&fill);
    if (rc) return rc;
    if (image.width>state->width || image.height>state->height) return SIXEL_TOO_LARGE;
    if (!image.width || !image.height) return SIXEL_EMPTY;
    size_t count=(size_t)image.width*image.height;
    image.pixels=malloc(count*sizeof(*image.pixels));
    if (!image.pixels) return SIXEL_NO_MEMORY;
    fill=transparent ? 0 : 0xff000000u|(background ? *background : fill);
    for (size_t i=0;i<count;i++) image.pixels[i]=fill;
    rc=raster(s,aspect,transparent,registers,palette,&image,&fill);
    if (rc) {
        free(image.pixels);
        return rc;
    }
    if (shared) {
        memcpy(state->shared,palette,sizeof palette);
        state->shared_valid=true;
    }
    *out=image;
    return SIXEL_OK;
}
