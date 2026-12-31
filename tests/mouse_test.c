#include "gui/mouse.h"
#include <stdio.h>
#include "gui/touch.h"

static termole_vt *vt;
static char data[512];
static size_t used;
static int errors;

static void output(void *ctx,const void *bytes,size_t n)
{
    (void)ctx;
    if (n > sizeof data - used) { ++errors; return; }
    memcpy(data+used,bytes,n);
    used += n;
}

static void feed(const char *p)
{
    for (; *p; ++p)
        if (termole_vt_feed(vt,p,1) != TERMOLE_CORE_OK) ++errors;
}

static void expect(const char *s, int line)
{
    if (used != strlen(s) || memcmp(s,data,used)) {
        fprintf(stderr,"mouse line %d: received %zu, expected %zu bytes\n",line,used,strlen(s));
        ++errors;
    }
    used = 0;
}

#define REPORT(kind,b,px,py,mods,expected) do { \
    e.action = TERMOLE_MOUSE_##kind; e.button = (b); e.x = (px); e.y = (py); e.modifiers = (mods); \
    const char *s = (expected); \
    if (termole_vt_report_mouse(vt,&e) != (s != NULL)) ++errors; \
    expect(s ? s : "",__LINE__); \
} while (0)

int mouse_test(int argc,char **argv)
{
    touch_state touch={2,200,100,100,TOUCH_HELD};
    int cols,rows;
    touch_move(&touch,210,400,109,81,10,20,&cols,&rows);
    if (cols || rows || touch.mode!=TOUCH_HELD) return 1;
    touch_move(&touch,600,400,115,79,10,20,&cols,&rows);
    if (cols!=1 || rows!=-1 || touch.mode!=TOUCH_SCROLL) return 1;
    touch_move(&touch,701,400,120,79,10,20,&cols,&rows);
    if (cols!=1 || rows || touch.mode!=TOUCH_SCROLL) return 1;
    touch.start=UINT32_MAX;
    touch.mode=TOUCH_HELD;
    touch_move(&touch,400,400,touch.x,touch.y,10,20,&cols,&rows);
    if (touch.mode!=TOUCH_DRAG) return 1;
    touch_move(&touch,401,400,0,0,10,20,&cols,&rows);
    if (touch.mode!=TOUCH_DRAG || cols || rows) return 1;
    termole_mouse_event e = {0};
    termole_vt_callbacks cb = {.write_pty=output};
    if (termole_vt_create(300,250,&vt) != TERMOLE_CORE_OK) return 1;
    termole_vt_set_callbacks(vt,&cb);
    feed("\033[?1000;1006h");
    REPORT(PRESS,0,0,0,0,"\033[<0;1;1M");
    e.cell_width=8; e.cell_height=16;
    feed("\033c\033[?1000h");
    REPORT(PRESS,2,1783,3567,28,"\033[M>\xff\xff");
    REPORT(RELEASE,2,1783,3567,28,"\033[M#\xff\xff");
    REPORT(PRESS,2,1784,3567,28,"");
    REPORT(PRESS,2,1783,3568,28,"");
    feed("\033[?1015h");
    REPORT(PRESS,2,1783,3568,28,"\033[62;223;224M");
    REPORT(RELEASE,2,1783,3568,28,"\033[35;223;224M");
    feed("\033[?1006h");
    REPORT(RELEASE,2,1783,3568,28,"\033[<30;223;224m");
    feed("\033[?1016h");
    REPORT(RELEASE,2,1783,3568,28,"\033[<30;1784;3569m");
    REPORT(RELEASE,2,1783,3568,0,"\033[<2;1784;3569m");
    feed("\033[?1005h");
    REPORT(PRESS,0,1784,0,0,"\033[M \xc4\x80!");
    feed("\033c\033[?9h");
    REPORT(PRESS,0,0,0,28,"\033[M !!");
    REPORT(RELEASE,0,0,0,28,"");
    feed("\033c");
    const char *ids[] = {"9","67","1005"};
    for (int i=0;i<3;++i) {
        char input[128],reply[128];
        const char *id=ids[i];
        snprintf(input,sizeof input,"\033[?%s$p\033[?%sh\033[?%s$p\033[?%sl\033[?%s$p",id,id,id,id,id);
        snprintf(reply,sizeof reply,"\033[?%s;2$y\033[?%s;1$y\033[?%s;2$y",id,id,id);
        feed(input);
        expect(reply,__LINE__);
    }
    termole_vt_resize(vt,80,24);
    e.cell_width=9; e.cell_height=21;
    feed("\033[?1000;1006h\033[?1002h\033[?1003;1016h");
    feed("\033[?1000$p\033[?1002$p\033[?1003$p\033[?1006$p\033[?1016$p");
    expect("\033[?1000;2$y\033[?1002;2$y\033[?1003;1$y\033[?1006;2$y\033[?1016;1$y",__LINE__);
    feed("\033[?1002;1006l");
    REPORT(MOTION,3,18,21,0,"\033[<35;19;22M");
    REPORT(PRESS,0,-1,0,0,"\033[<0;1;1M");
    REPORT(RELEASE,0,719,503,0,"\033[<0;720;504m");
    feed("\033[?1003;1016s\033[?1002;1000;1002;1006h");
    REPORT(MOTION,3,18,21,0,"");
    REPORT(MOTION,0,18,21,0,"\033[<32;3;2M");
    feed("\033[?1003;1016r");
    REPORT(MOTION,3,18,21,0,"\033[<35;19;22M");
    feed("\033[?1003;1016l");
    REPORT(MOTION,3,18,21,0,NULL);
    REPORT(PRESS,0,18,21,0,NULL);
    feed("\033[?1002h\033[?1006h");
    REPORT(PRESS,0,18,21,0,"\033[<0;3;2M");
    REPORT(MOTION,0,27,21,0,"\033[<32;4;2M");
    REPORT(MOTION,0,27,21,0,"");
    REPORT(RELEASE,0,27,21,0,"\033[<0;4;2m");
    REPORT(PRESS,128,27,21,0,"\033[<128;4;2M");
    REPORT(MOTION,128,36,21,0,"\033[<160;5;2M");
    REPORT(RELEASE,128,36,21,0,"\033[<128;5;2m");
    REPORT(PRESS,129,27,21,16,"\033[<145;4;2M");
    REPORT(RELEASE,129,27,21,16,"\033[<145;4;2m");
    REPORT(PRESS,64,27,21,0,"\033[<64;4;2M");
    REPORT(MOTION,3,36,21,0,"");
    feed("\033[?1003h");
    REPORT(MOTION,3,45,21,0,"\033[<35;6;2M");
    feed("\033[?1003l\033[?1002l");
    REPORT(MOTION,3,45,21,0,NULL);
    feed("\033[?1002h\033[?1006h");
    mouse_capture held={0};
    int buttons[]={0,2,128,1,129,2,64};
    for (int i=0;i<7;++i) mouse_hold(&held,buttons[i]);
    if (held.count != 5 || !mouse_release(&held,1)) ++errors;
    const char *drag[]={"\033[<32;3;2M","\033[<34;4;2M","\033[<160;5;2M","\033[<161;6;2M",""};
    for (int i=0;i<5;++i) {
        unsigned b=mouse_first(&held);
        REPORT(MOTION,b,18+i*9,21,0,drag[i]);
        mouse_release(&held,b);
    }
    termole_vt_free(vt);
    return errors != 0;
}
