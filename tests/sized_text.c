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

static void check_cell(int row,int col,const char *expected)
{
    size_t size=0;
    char buf[4097];
    CHECK(termole_vt_cell_text(vt,row,col,NULL,0,&size)==TERMOLE_CORE_OUT_OF_SPACE);
    CHECK(size==strlen(expected) && size<sizeof buf);
    buf[0]='?';
    CHECK(termole_vt_cell_text(vt,row,col,buf,size,NULL)==TERMOLE_CORE_OUT_OF_SPACE);
    CHECK(buf[0]=='?');
    CHECK(termole_vt_cell_text(vt,row,col,buf,size+1,NULL)==TERMOLE_CORE_OK);
    CHECK(!strcmp(buf,expected));
}

static void document_cells(void)
{
    CHECK(termole_vt_create(14,4,&vt)==TERMOLE_CORE_OK);
    CHECK(termole_vt_cell_text(vt,-1,0,NULL,0,NULL)==TERMOLE_CORE_INVALID_ARGUMENT);
    CHECK(termole_vt_cell_text(vt,0,14,NULL,0,NULL)==TERMOLE_CORE_INVALID_ARGUMENT);
    CHECK(termole_vt_cell_text(vt,4,0,NULL,0,NULL)==TERMOLE_CORE_INVALID_ARGUMENT);
    feed("123\033]66;w=5;组合\a!");
    for (int i=3;i<8;i++) {
        check_cell(0,i,"组合");
        CHECK(termole_vt_select(vt,0,i,0,i)==TERMOLE_CORE_OK);
        char copy[32];
        CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
        CHECK(!strcmp(copy,"组合"));
        const termole_frame *frame=feed("");
        for (int j=0;j<14;j++) CHECK(frame->cells[j].selected==(j>=3 && j<8));
    }
    check_cell(0,8,"!");
    check_cell(0,9,"");
    feed("\r\n\033]66;w=4;跨列组合文本-abcdefghijklmnopqrstuvwxyz\033\\\r\n界e\u0301 \r\n\r\n");
    check_cell(0,6,"组合");
    check_cell(1,3,"跨列组合文本-abcdefghijklmnopqrstuvwxyz");
    check_cell(2,1,"界");
    check_cell(2,2,"e\u0301");
    check_cell(2,3," ");
    termole_vt_free(vt);
}

static const uint32_t *coverage(void *ctx,const termole_cell *cell)
{
    static uint32_t scratch[8*6];
    (void)ctx;
    CHECK(cell->width<=2 && !cell->sized);
    for (int i=0;i<48;i++) scratch[i]=cell->codepoints[0]=='X' ? 255 : 0;
    return scratch;
}

static const uint32_t *blank_mask(void *ctx,const termole_cell *cell)
{
    (void)ctx;
    (void)cell;
    return NULL;
}

static void check_unit(int cols,int anchor,int tip,int unit,const char *expected)
{
    char copy[128];
    CHECK(termole_vt_drag(vt,anchor/cols,anchor%cols,unit)==TERMOLE_CORE_OK);
    if (anchor!=tip)
        CHECK(termole_vt_drag(vt,tip/cols,tip%cols,TERMOLE_DRAG_UPDATE)==TERMOLE_CORE_OK);
    CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
    if (strcmp(copy,expected)) fprintf(stderr,"unit %d at %d..%d got [%s], expected [%s]\n",
                                      unit,anchor,tip,copy,expected);
    CHECK(!strcmp(copy,expected));
    CHECK(termole_vt_drag(vt,0,0,TERMOLE_DRAG_END)==TERMOLE_CORE_OK);
}

static void sized_selection(void)
{
    CHECK(termole_vt_create(24,3,&vt)==TERMOLE_CORE_OK);
    feed("a\033]66;w=4;中文\ab\033]66;w=2;:\ac d");
    for (int x=0;x<9;x++) {
        check_unit(24,x,x,TERMOLE_DRAG_WORD,x<6 ? "a中文b" : x<8 ? ":" : "c");
        check_unit(24,x,x,TERMOLE_DRAG_TOKEN,"a中文b:c");
    }
    check_unit(24,3,8,TERMOLE_DRAG_WORD,"a中文b:c");
    check_unit(24,8,3,TERMOLE_DRAG_WORD,"a中文b:c");
    termole_vt_free(vt);
    CHECK(termole_vt_create(10,5,&vt)==TERMOLE_CORE_OK);
    feed("pre \033]66;w=3;\"\aa中\033]66;w=3;文\ab\033]66;w=2;\"\a end");
    for (int pos=4;pos<=15;pos++) {
        int64_t first,last;
        int inside=pos>=7 && pos<=13;
        check_unit(10,pos,pos,TERMOLE_DRAG_QUOTE,inside ? "a中文b" : "pre \"a中文b\" end");
        CHECK(termole_vt_unit_range(vt,pos,pos,TERMOLE_RANGE_INNER,&first,&last)==
              (inside ? TERMOLE_CORE_OK : TERMOLE_CORE_INVALID_STATE));
        if (inside) CHECK(first==7 && last==13);
    }
    termole_vt_free(vt);
    CHECK(termole_vt_create(20,2,&vt)==TERMOLE_CORE_OK);
    feed("p '\033]66;w=3;'abc\axyz' q");
    check_unit(20,7,7,TERMOLE_DRAG_QUOTE,"'abcxyz");
    termole_vt_free(vt);
    CHECK(termole_vt_create(12,3,&vt)==TERMOLE_CORE_OK);
    feed("abc\r\n\033]66;w=5;zzzzzzzzzzzzzzzzzzzzzzzzz\a!\r\nabc");
    CHECK(termole_vt_select_range(vt,0,2,2,2,1)==TERMOLE_CORE_OK);
    const termole_frame *frame=feed("");
    for (int x=0;x<12;x++) CHECK(frame->cells[12+x].selected==(x<5));
    char copy[128];
    CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
    CHECK(!strcmp(copy,"c\nzzzzzzzzzzzzzzzzzzzzzzzzz\nc"));
    termole_vt_free(vt);
}

static void rectangular_selection(void)
{
    CHECK(termole_vt_create(12,3,&vt)==TERMOLE_CORE_OK);
    termole_font font={4,12,0xffffff,0x101010,NULL,blank_mask};
    font.style.has_selection_fg=font.style.has_selection_bg=1;
    font.style.selection_fg=0x787878;
    font.style.selection_bg=0x213345;
    font.style.dim_amount=font.style.bold_amount=2;
    font.style.bold_bright=1;
    uint32_t pixels[48*36];
    feed("\033[8;4;53mA中\033]66;w=5;组合\aZ\033[0m!");
    for (int start=2;start<=5;start+=3) {
        CHECK(termole_vt_select_range(vt,0,start,0,5,1)==TERMOLE_CORE_OK);
        char copy[32];
        CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
        CHECK(!strcmp(copy,start==2 ? "中组合" : "组合"));
        CHECK(termole_render(pixels,48,36,&font,feed(""),false));
        for (int x=0;x<36;x++) {
            int selected=x>=(start==2 ? 4 : 12) && x<32;
            CHECK(pixels[x]==(selected ? font.style.selection_fg : font.background));
            CHECK(pixels[48+x]==(selected ? font.style.selection_bg : font.background));
            CHECK(pixels[480+x]==pixels[x]);
        }
        termole_vt_clear_selection(vt);
        CHECK(termole_render(pixels,48,36,&font,feed(""),false));
        for (int i=0;i<48*12;i++) CHECK(pixels[i]==font.background);
    }
    feed("\033c\033[2;4;9m\033]66;w=5;组合\a\033[0m!\r\n\033[1;53m\033]66;w=5;组合\a\033[0m!");
    for (int col=0;col<5;col++) {
        CHECK(termole_vt_select_range(vt,0,col,1,col,1)==TERMOLE_CORE_OK);
        CHECK(termole_render(pixels,48,36,&font,feed(""),false));
        for (int x=0;x<20;x++) {
            CHECK(pixels[6*48+x]==0x3c3c3c && pixels[10*48+x]==0x3c3c3c);
            CHECK(pixels[12*48+x]==0xbbbbbb);
            CHECK(pixels[48+x]==font.style.selection_bg && pixels[13*48+x]==font.style.selection_bg);
        }
        CHECK(pixels[48+20]==font.background && pixels[13*48+20]==font.background);
    }
    termole_vt_free(vt);
    CHECK(termole_vt_create(16,3,&vt)==TERMOLE_CORE_OK);
    feed("\033[4:3;53;9;58:2::17:34:51m中😀\033]66;w=4;组合\a\033[0m!");
    uint32_t decorated[64*36];
    for (int selected=0;selected<2;selected++) {
        if (selected) CHECK(termole_vt_select_range(vt,0,1,0,5,1)==TERMOLE_CORE_OK);
        CHECK(termole_render(decorated,64,36,&font,feed(""),false));
        for (int x=0;x<32;x++) {
            const int wave[]={0,1,1,0,-1,-1};
            CHECK(decorated[(10+wave[x%6])*64+x]==0x112233);
            CHECK(decorated[x]==(selected ? font.style.selection_fg : font.foreground));
            CHECK(decorated[6*64+x]==decorated[x]);
            CHECK(decorated[64+x]==(selected ? font.style.selection_bg : font.background));
        }
        for (int y=0;y<12;y++) CHECK(decorated[y*64+32]==font.background);
    }
    termole_vt_free(vt);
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
    sized_selection();
    rectangular_selection();
    document_cells();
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
    char title[32];
    CHECK(termole_vt_title(vt,title,sizeof title,NULL)==TERMOLE_CORE_OK && !strcmp(title,"after"));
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
    check_cell(0,0,payload);
    check_cell(0,1,payload);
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
