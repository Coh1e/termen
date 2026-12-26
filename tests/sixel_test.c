#include "core/sixel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr,"%d: %s\n",__LINE__,#test); return 1; } } while (0)
#define DECODE(s) sixel_decode(&state,shared,sixel_defaults,bg,(s),strlen(s),&im)

int main(void)
{
    sixel_state state;
    sixel_init(&state);
    bool shared=false;
    const uint32_t *bg=NULL;
    sixel_image im;
    CHECK(DECODE("7;1q\"1;1;4;7#1;2;100;0;0!3@$#2;1;0;50;100A-#3@")==SIXEL_OK);
    const uint32_t first[]={0xffff0000,0xffff0000,0xffff0000,0,0xff0000ff};
    CHECK(im.width==4 && im.height==7 && im.drawn==7);
    CHECK(!memcmp(im.pixels,first,sizeof first) && im.pixels[24]==0xff33cc33);
    free(im.pixels);

    shared=true;
    const char *fills[]={"7q#0;2;100;0;0?#0;2;0;100;0@","7;2q?#0@","7;1q?#0@","7q?#0@"};
    const uint32_t expected[]={0xffff0000,0xff00ff00,0,0xff000000};
    uint32_t paper=0;
    for (int i=0;i<4;i++) {
        if (i==3) bg=&paper;
        CHECK(DECODE(fills[i])==SIXEL_OK && im.width==2 && im.height==1);
        CHECK(im.pixels[0]==expected[i] && im.pixels[1]==0xff00ff00);
        free(im.pixels);
    }
    CHECK(DECODE("7q#0;2;100;0;0!99999@")==SIXEL_OVERFLOW && !im.pixels);
    CHECK(state.shared[0]==0x00ff00);
    shared=false;
    CHECK(DECODE("7q#0;2;100;0;0@")==SIXEL_OK && state.shared[0]==0x00ff00);
    free(im.pixels);

    const char *bands[]={"7;1q\"2;1;1;12@-C$@","7;1q\"2;1;1;12@","7;1q\"2;1;1;12@-@$",
                         "7;1q\"2;1;1;12@-","7;1q\"2;1;1;12@-?"};
    const unsigned heights[]={18,24,24,24,12};
    for (int i=0;i<5;i++) {
        CHECK(DECODE(bands[i])==SIXEL_OK && im.height==heights[i]);
        free(im.pixels);
    }
    CHECK(DECODE("7;1q\"1;1;4;6!4?")==SIXEL_EMPTY);
    CHECK(DECODE("7;1q\"3;2;3;7#1!2@-#2@")==SIXEL_OK && im.width==6 && im.height==21);
    for (unsigned y=0;y<21;y++) for (unsigned x=0;x<6;x++) {
        uint32_t pixel=y<3 && x<4 ? 0xff3333cc : y>=18 && x<2 ? 0xffcc2121 : 0;
        CHECK(im.pixels[y*6+x]==pixel);
    }
    free(im.pixels);
    CHECK(DECODE("7q\"65535;99;1;1@")==SIXEL_OK && im.width==5 && im.height==5);
    free(im.pixels);
    CHECK(DECODE("7q\"3;2;5001;1@")==SIXEL_TOO_LARGE);

    paper=0x112233;
    CHECK(DECODE("q#1?@")==SIXEL_OK && im.width==2 && im.height==2);
    const uint32_t opaque[]={0xff112233,0xff3333cc,0xff112233,0xff3333cc};
    CHECK(!memcmp(im.pixels,opaque,sizeof opaque));
    free(im.pixels);
    CHECK(DECODE("q\"1;1;9999;9999")==SIXEL_TOO_LARGE);
    CHECK(DECODE("q!9999999999999~")==SIXEL_OVERFLOW);
    CHECK(DECODE("q!7")==SIXEL_BAD_REPEAT);
    CHECK(DECODE("7q#1024;2;100;0;0#1023@")==SIXEL_OK && im.pixels[0]==0xffff0000);
    free(im.pixels);
    CHECK(DECODE("$q")==SIXEL_NOT_IMAGE);
    CHECK(DECODE("q@\"1;1;2;2")==SIXEL_BAD_RASTER);
    CHECK(DECODE("q#1;2;3;4;5;6@")==SIXEL_EXTRA_PARAMS);
    state.width=1;
    CHECK(DECODE("7q!2@")==SIXEL_TOO_LARGE);
    state.width=SIXEL_LIMIT;
    char workload[8*2300+3]="7q";
    for (unsigned i=0;i<2300;i++) memcpy(workload+2+8*i,"!10000~$",8);
    CHECK(DECODE(workload)==SIXEL_TOO_LARGE && !im.pixels && !im.width && !im.height);
    return 0;
}
