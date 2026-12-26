#include "core/links.h"
#include "gui/software.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static termole_vt *vt;
static const termole_frame *feed(const char *p)
{
    for (;*p;p++) CHECK(termole_vt_feed(vt,p,1)==TERMOLE_CORE_OK);
    const termole_frame *frame;
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
    return frame;
}
static void text(const char *expected)
{
    char buf[8192];
    CHECK(termole_vt_text(vt,buf,sizeof buf,NULL)==TERMOLE_CORE_OK);
    CHECK(!strcmp(buf,expected));
}
static void replacements(void)
{
    const char packet[]="\033c\033]66;w=2;A\xef\xbf\xbd" "B\a"
        "\033]66;;\xef\xbf\xbd\033\\"
        "\033]66;w=2;x\xff" "y\a\033]66;;\xe2\x82\a"
        "\033]66;;\xc0\xaf\a\033]66;;\xed\xa0\x80\a\033]66;;\xf4\x90\x80\x80\a"
        "\xff!";
    for (size_t split=0;split<sizeof packet;split++) {
        CHECK(termole_vt_feed(vt,packet,split)==TERMOLE_CORE_OK);
        CHECK(termole_vt_feed(vt,packet+split,sizeof packet-1-split)==TERMOLE_CORE_OK);
        text("A\uFFFDB\uFFFD\uFFFD!");
    }
    feed("\033c");
}

static const uint32_t *coverage(void *ctx,const termole_cell *cell)
{
    static uint32_t scratch[8*6];
    (void)ctx;
    CHECK(cell->width<=2 && !cell->sized);
    for (int i=0;i<48;i++) scratch[i]=cell->codepoints[0]=='X' ? 255 : 0;
    return scratch;
}

static void pixels(void)
{
    const termole_frame *f=feed("\033c\033[?25l\033]66;w=7;X \a!\033]66;w=1; X\a");
    termole_font font={4,6,0xaabbcc,0x112233,NULL,coverage};
    uint32_t surface[40*4*6*3];
    CHECK(termole_render(surface,160,18,&font,f,true));
    for (int y=0;y<6;y++) for (int x=0;x<160;x++)
        CHECK(surface[y*160+x]==((x<14 || (x>=34 && x<36)) ? font.foreground : font.background));
    f=feed("\033c\033[?25l\033]66;w=7;        X\a https://x");
    size_t count;
    const uint32_t *points=termole_frame_codepoints(f,0,&count);
    CHECK(count==9 && points[8]=='X');
    CHECK(termole_render(surface,160,18,&font,f,true));
    CHECK(surface[23]==font.background && surface[24]==font.foreground && surface[27]==font.foreground);
    termole_alphabet letters;
    CHECK(termole_parse_alphabet("SA",&letters));
    termole_links *frozen=termole_links_capture(vt,-1,&letters,true);
    CHECK(frozen);
    termole_frame overlay=*f;
    feed("\033c");
    CHECK(termole_links_frame(frozen,&font.style,&overlay,false));
    points=termole_frame_codepoints(&overlay,0,&count);
    CHECK(count==9 && points[8]=='X');
    CHECK(termole_render(surface,160,18,&font,&overlay,true) && surface[27]==font.foreground);
    termole_links_free(frozen);
}

int main(void)
{
    CHECK(termole_vt_create(40,3,&vt)==TERMOLE_CORE_OK);
    replacements();
    pixels();
    CHECK(feed("\033]66;w=0;abc\a")->cursor_column==3);
    CHECK(feed("\033]66;w=7;X\033\\")->cursor_column==10);
    CHECK(feed("\033]66;s=2:w=3;界\033\\!\033]66;w=8;a;b\a")->cursor_column==17);
    CHECK(feed("\033]66;;bad\rtext\a\033]66;;\xff\a")->cursor_column==17);
    text("abcX界!a;b");
    termole_vt_set_width(vt,(termole_width_policy){.method=2});
    CHECK(feed("\033c\033]66;w=0;👩‍💻\033\\")->cursor_column==4);
    CHECK(feed("\033]66;;X👩‍💻\a\033]66;w=1;👩‍💻\a!")->cursor_column==11);
    termole_vt_set_width(vt,(termole_width_policy){.method=1});
    CHECK(feed("\033]66;w=0;❤️\a\033]2;after\a")->cursor_column==12);
    text("👩‍💻X👩‍💻👩‍💻!❤️");
    termole_vt_free(vt);
    CHECK(termole_vt_create(12,4,&vt)==TERMOLE_CORE_OK);
    termole_alphabet a;
    CHECK(termole_parse_alphabet("SA",&a));
    feed("\033]66;w=2;https://\aa\033]66;w=5;.org\a/path!");
    termole_links *links=termole_links_capture(vt,-1,&a,false);
    CHECK(termole_links_count(links)==1);
    for (int i=0;i<13;i++) {
        const char *hit=termole_links_hit(links,i%12,i/12);
        CHECK(hit && !strcmp(hit,"https://a.org/path"));
    }
    CHECK(!termole_links_hit(links,1,1));
    termole_links_free(links);
    feed("\r\nhttps://a\033]66;w=1;中\a");
    links=termole_links_capture(vt,-1,&a,false);
    CHECK(!termole_links_hit(links,2,2));
    termole_links_free(links);
    feed("\033c https://ab\033]66;w=4;.org\a");
    links=termole_links_capture(vt,-1,&a,false);
    CHECK(termole_links_count(links)==1 && termole_links_hit(links,2,1));
    CHECK(!strcmp(termole_links_hit(links,2,1),"https://ab.org"));
    termole_links_free(links);
    const char *edits[]={"\033[4G\033[X","\033[4G\033[P","\033[4G\033[@"};
    const char *remaining[]={"a     b","a    b","a      b"};
    for (size_t i=0;i<3;i++) {
        feed("\033ca\033]66;w=5;XYZ\ab");
        const termole_frame *edited=feed(edits[i]);
        text(remaining[i]);
        for (int j=0;j<12;j++) CHECK(!edited->cells[j].continuation && edited->cells[j].width==1);
    }
    feed("\033c");
    char payload[4091];
    memset(payload,'x',4089);
    payload[4089]=0;
    feed("\033]66;w=2;");
    feed(payload);
    feed("\a\033]66;w=2;");
    feed(payload);
    CHECK(feed("z\a!")->cursor_column==3);
    strcpy(payload+4089,"!");
    text(payload);
    const termole_frame *f=feed("\033c\033]66;w=1;多字abc\a!\033]66;w=5;组合\a");
    CHECK(f->cursor_column==7 && f->cells[0].width==1 && f->cells[0].codepoint_count==5);
    text("多字abc!组合");
    CHECK(termole_vt_select(vt,0,6,0,6)==TERMOLE_CORE_OK);
    f=feed("");
    for (int i=0;i<7;i++) CHECK(f->cells[i].selected==(i>=2));
    char selection[128];
    CHECK(termole_vt_selected_text(vt,selection,sizeof selection,NULL)==TERMOLE_CORE_OK);
    CHECK(!strcmp(selection,"组合"));
    CHECK(termole_vt_resize(vt,6,4)==TERMOLE_CORE_OK);
    text("多字abc!组合");
    feed("\033[2;4HZ");
    text("多字abc!   Z");
    termole_vt_free(vt);
    CHECK(termole_vt_create(6,4,&vt)==TERMOLE_CORE_OK);
    f=feed("header\033[4;1Hfooter\033[2;3r\033[3;1H12345\033]66;w=3;A\a\033]66;w=3;B\a");
    CHECK(f->cursor_row==2 && f->cursor_column==5);
    f=feed("!");
    CHECK(f->cursor_row==2 && f->cursor_column==1);
    text("header\nAB!\nfooter");
    termole_vt_free(vt);
    CHECK(termole_vt_create(6,2,&vt)==TERMOLE_CORE_OK);
    f=feed("1234\033]66;w=3;X\a");
    CHECK(f->cursor_row==1 && f->cursor_column==3);
    f=feed("abc\033]66;w=4;界\033\\!");
    CHECK(f->cursor_row==1 && f->cursor_column==5);
    text("Xabc界!");
    feed("\033[?7l\033]66;w=4;Z\a");
    text("Xabc界!Z");
    termole_vt_free(vt);
    return 0;
}
