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
        printf("frame=%d atlas_bytes=%llu\n",iteration,(unsigned long long)bytes);
        CHECK(bytes==((!iteration || lost || iteration==3) ? 3072 : 0));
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
    for (int step=0;step<4;step++) {
        if (step==1) list.items[list.count-1].x-=5;
        if (step==2) list.count--;
        CHECK(gl_glyph_present(g,&list,step==0));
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
