#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "gui/gpu_retry.h"
#include "gui/software.h"
#include "gui/find.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while (0)

enum { cw=9,ch=16,w=10*cw+8,h=4*ch+6 };
static uint32_t scratch[2*cw*ch];
static unsigned variant,loads;

static const uint32_t *mask(void *ctx,const termole_cell *c)
{
    (void)ctx;
    loads++;
    memset(scratch,0,sizeof scratch);
    int width=c->width*cw+(c->codepoints[0]=='f');
    for (int y=0;y<ch;++y)
        for (int x=0;x<width;++x)
            scratch[y*2*cw+x]=(c->codepoints[0]+x*17+y+variant)*0x010307u;
    return scratch;
}

int main(void)
{
    gpu_retry r={0};
    CHECK(gpu_ready(&r,0));
    for (unsigned i=0;i<3;i++) {
        uint64_t now=r.due, next=now+(100u<<(2*i));
        gpu_lost(&r,now);
        CHECK(!gpu_ready(&r,next-1) && gpu_ready(&r,next));
        gpu_presented(&r);
    }
    gpu_lost(&r,r.due);
    CHECK(!gpu_ready(&r,UINT64_MAX));
    r=(gpu_retry){0};
    gpu_lost(&r,0);
    for (unsigned i=0;i<60;i++) gpu_presented(&r);
    CHECK(!r.failures && !r.due);
    draw_list list;
    CHECK(draw_list_init(&list,512));
    termole_cell cells[40];
    termole_frame f={.columns=10,.rows=4,.cells=cells};
    termole_font font={.width=cw,.height=ch,.glyph=mask,.background=0x123456,
                       .style={.pad_x=4,.pad_y=3}};
    for (int i=0;i<40;++i)
        cells[i]=(termole_cell){.width=1,.codepoints={'A'+i%10},.codepoint_count=1,
                                .foreground=0x01fe87,.background=0x143658};
    uint32_t ref[w*h],output[w*h],replay[w*h];
    termole_find find={.query="term",.length=4};
    for (int step=0;step<14;++step) {
        if (step==9) {
            font.border.width=2;
            f.find=&find;
        }
        if (step==10) {
            f.find=NULL;
            f.unicode_input=(termole_unicode_input){.active=true,.value=0x4e2d,.digits=4};
            font.border.open_top=true;
        }
        if (step==11) {
            f.unicode_input.active=false;
            f.scroll_offset=7;
            f.history_rows=40;
            font.style.indicator_position=TERMOLE_INDICATOR_RELATIVE;
            strcpy(font.style.indicator_format,"42");
        }
        if (step==12) {
            font.effect.alpha=0.5f;
            font.effect.mode=ALPHA_ALL;
        }
        if (step==13) font.rgb_coverage=false;
        if (step==2) font.rgb_coverage=true;
        if (step==3) variant=1;
        if (step==4) cells[3].selected=1;
        if (step==5) {
            cells[5].codepoints[0]='f';
            cells[11].attributes=TERMOLE_CELL_UNDERLINE;
            cells[13].width=2;
            cells[14].continuation=1;
            cells[18].codepoints[0]=0x2500;
            cells[19].codepoints[0]=' ';
        }
        if (step==6) { f.cursor_visible=1;f.cursor_column=4;f.cursor_row=2; }
        if (step==7) { f.cursor_row=1;cells[22].background=0x884433; }
        int width=w-(step==8 ? 5 : 0),height=h-(step==8 ? 9 : 0);
        if (step==8) {
            font.argb=true;
            font.effect=(background_effect){.specified=true,.alpha=1};
        }
        font.scene=NULL;
        CHECK(termole_render(ref,width,height,&font,&f,true));
        loads=0;
        font.scene=&list;
        CHECK(termole_render(output,width,height,&font,&f,true));
        CHECK(list.valid && list.count && list.hits);
        if (!step) CHECK(list.misses==10 && list.hits==30 && loads==10 && list.count==40);
        if (step==1) CHECK(list.misses==0);
        if (step==2 || step==3) CHECK(list.misses>0);
        memset(scratch,0,sizeof scratch);
        draw_list_software(&list,replay);
        CHECK(!memcmp(ref,output,width*height*4));
        CHECK(!memcmp(ref,replay,width*height*4));
    }
    draw_list_destroy(&list);
    CHECK(draw_list_init(&list,16));
    draw_list_begin(&list,32,16,0);
    draw_item item={0,0,16,16,1,2,DRAW_GRAY,scratch,16};
    draw_list_add(&list,&item,0);
    CHECK(list.valid && list.used==1);
    unsigned epoch=list.epoch;
    scratch[0]=1;
    draw_list_add(&list,&item,0);
    CHECK(!list.valid && list.reset && !list.pixels[0]);
    draw_list_begin(&list,32,16,0);
    draw_list_add(&list,&item,0);
    CHECK(list.valid && list.epoch!=epoch && list.used==1 && list.pixels[0]==1);
    draw_list_destroy(&list);
    return 0;
}
