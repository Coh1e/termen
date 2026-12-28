#include "gui/gl_glyph.h"
#include <GL/gl.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while (0)

int main(int argc,char **argv)
{
    CHECK(argc==2 || (argc==3 && !strcmp(argv[2],"resize")));
    bool recovery=argc==3;
    Display *d=XOpenDisplay(NULL);
    CHECK(d);
    Window window=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,320,180,0,0,0);
    XMapWindow(d,window);
    XSync(d,False);
    gl_glyph *g=NULL;
    draw_list list;
    CHECK(draw_list_init(&list,128));
    uint32_t mask[256],expected[320*180],actual[320*180];
    for (unsigned i=0;i<256;i++) mask[i]=i*0x179331u;
    for (int iteration=0;iteration<4;iteration++) {
        int width=iteration<2 ? 320 : 288;
        if (iteration==2) {
            XResizeWindow(d,window,width,180);
            XSync(d,False);
        }
        if (iteration==3) {
            gl_glyph_close(g);
            g=NULL;
        }
        if (!g) {
            g=gl_glyph_open(d,window);
            CHECK(g);
            const char *renderer=(const char *)glGetString(GL_RENDERER);
            CHECK(renderer);
            printf("GL_RENDERER=%s\n",renderer);
            CHECK(strstr(renderer,argv[1]));
        }
        draw_list_begin(&list,width,180,0x123456);
        for (int j=0;j<64;j++) {
            draw_item item={4+(j%16)*17,8+(j/16)*20,16,16,
                (0xfca080u+j*193u)^(iteration*97u),0x204081,j%4,mask,16};
            draw_list_add(&list,&item,0);
        }
        CHECK(list.valid && list.count==64);
        draw_list_software(&list,expected);
        uint64_t bytes;
        bool lost=recovery && iteration==2;
        if (lost) {
            CHECK(!gl_glyph_render(g,&list,&bytes));
            gl_glyph_close(g);
            g=gl_glyph_open(d,window);
            CHECK(g && strstr((const char *)glGetString(GL_RENDERER),argv[1]));
        }
        CHECK(gl_glyph_render(g,&list,&bytes));
        gl_upload_stats uploads=gl_glyph_uploads(g);
        printf("frame=%d atlas_bytes=%llu instance_bytes=%llu allocations=%u\n",iteration,
               (unsigned long long)bytes,(unsigned long long)uploads.instance_bytes,
               uploads.buffer_allocations);
        CHECK(bytes==((!iteration || lost || iteration==3) ? 3072 : 0));
        CHECK(uploads.atlas_bytes==bytes);
        CHECK(uploads.instance_bytes==list.count*sizeof(draw_instance));
        CHECK(uploads.buffer_allocations==(unsigned)(!iteration || lost || iteration==3));
        glReadBuffer(GL_BACK);
        glReadPixels(0,0,width,180,GL_BGRA,GL_UNSIGNED_BYTE,actual);
        CHECK(glGetError()==GL_NO_ERROR);
        for (int y=0;y<180;y++) for (int x=0;x<width;x++) {
            uint32_t a=actual[(179-y)*width+x],b=expected[y*width+x];
            if ((a^b)&0xffffff) {
                fprintf(stderr,"pixel %d,%d actual=%08x expected=%08x\n",x,y,a,b);
                return 1;
            }
        }
        CHECK(gl_glyph_swap(g));
    }
    // Exercise front-buffer preservation outside a narrow damage rectangle.
    // Moving the last tile must erase its old bounds as well as draw the new ones.
    size_t initial_capacity=list.capacity;
    for (int step=0;step<13;step++) {
        size_t changed=0;
        if (step==1) {
            list.items[list.count-1].x-=5;
            changed=1;
        } else if (step==2) {
            list.count--;
        } else if (step==4) {
            list.items[9].ink^=0xffffff;
            changed=1;
        } else if (step==5) {
            // Inserting before a common suffix shifts its slots. Force a
            // full redraw next to reveal any stale slots outside damage.
            CHECK(list.count<list.capacity);
            memmove(list.items+10,list.items+9,(list.count-9)*sizeof(draw_instance));
            list.items[9]=(draw_instance){.x=275,.y=110,.width=4,.height=4,
                                          .paper=0xddeeff,.kind=DRAW_PAPER};
            ++list.count;
            changed=list.count-9;
        } else if (step==7) {
            --list.count;
            changed=list.count-9;
            memmove(list.items+9,list.items+10,changed*sizeof(draw_instance));
        } else if (step==9) {
            draw_item p={.width=1,.height=1,.kind=DRAW_PAPER,.paper=0xabcdef};
            while (list.count<=initial_capacity) {
                p.x=(int)(list.count%list.width);
                p.y=120+(int)(list.count/list.width);
                draw_list_add(&list,&p,0);
                CHECK(list.valid);
            }
            changed=list.count;
        } else if (step==10) {
            list.count=0;
        } else if (step==11) {
            draw_item p={.x=14,.y=20,.width=19,.height=5,.kind=DRAW_PAPER,.paper=0xff2200};
            draw_list_add(&list,&p,0);
            CHECK(list.valid);
            changed=1;
        } else if (step==12) {
            list.valid=false;
            CHECK(!gl_glyph_present(g,&list,false));
            CHECK(!gl_glyph_uploads(g).instance_bytes && !gl_glyph_uploads(g).atlas_bytes);
            XClearWindow(d,window);
            XSync(d,False);
            list.valid=true;
        }
        CHECK(gl_glyph_present(g,&list,step==0 || step==6 || step==8));
        gl_upload_stats uploads=gl_glyph_uploads(g);
        printf("step=%d instance_bytes=%llu allocations=%u drawn=%zu partial=%d\n",step,
               (unsigned long long)uploads.instance_bytes,uploads.buffer_allocations,
               uploads.drawn_instances,uploads.partial);
        if (step==3) CHECK(!uploads.drawn_instances);
        else if (!uploads.partial) CHECK(uploads.drawn_instances==list.count);
        else if (step==1) CHECK(uploads.drawn_instances==2);
        else if (step==2) CHECK(uploads.drawn_instances==1);
        else if (step==4) CHECK(uploads.drawn_instances==1);
        CHECK(!uploads.atlas_bytes);
        CHECK(uploads.instance_bytes==changed*sizeof(draw_instance));
        CHECK(uploads.buffer_allocations==(unsigned)(step==9));
        glFinish();
        draw_list_software(&list,expected);
        XImage *front=XGetImage(d,window,0,0,list.width,list.height,AllPlanes,ZPixmap);
        CHECK(front);
        for (int y=0;y<list.height;y++) for (int x=0;x<list.width;x++) {
            unsigned long pixel=XGetPixel(front,x,y);
            if ((pixel^expected[y*list.width+x])&0xffffff) {
                fprintf(stderr,"front step=%d pixel=%d,%d actual=%06lx expected=%08x\n",
                        step,x,y,pixel,expected[y*list.width+x]);
                XDestroyImage(front);
                return 1;
            }
        }
        XDestroyImage(front);
    }
    gl_glyph_close(g);
    draw_list_destroy(&list);
    XDestroyWindow(d,window);
    XCloseDisplay(d);
    return 0;
}
