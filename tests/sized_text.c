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

static void reverse_after_reflow(void)
{
    CHECK(termole_vt_create(14,4,&vt)==TERMOLE_CORE_OK);
    feed("123\033]66;w=5;组合\a!");
    CHECK(termole_vt_resize(vt,6,4)==TERMOLE_CORE_OK);
    check_cell(1,5,"!");
    /* Dragging backwards inside the same span must not select its neighbour. */
    for (int start=1;start<5;start++) {
        for (int end=0;end<start;end++) {
            CHECK(termole_vt_select(vt,1,start,1,end)==TERMOLE_CORE_OK);
            char copy[32];
            CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
            CHECK(!strcmp(copy,"组合"));
            const termole_frame *frame=feed("");
            for (int i=0;i<24;i++) CHECK(frame->cells[i].selected==(i>=6 && i<11));
        }
    }
    CHECK(termole_vt_select(vt,1,5,1,1)==TERMOLE_CORE_OK);
    char copy[32];
    CHECK(termole_vt_selected_text(vt,copy,sizeof copy,NULL)==TERMOLE_CORE_OK);
    CHECK(!strcmp(copy,"组合!"));
    termole_vt_free(vt);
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

static const uint32_t *joined_ink(void *ctx,const termole_cell *cell)
{
    static const uint32_t ink[2]={255,255};
    if (cell->codepoints[0]<128) return NULL;
    CHECK(cell->width==2 && cell->codepoint_count==7);
    ++*(int*)ctx;
    return ink;
}

static void summed_and_rectangular(void)
{
    CHECK(!termole_vt_create(12,4,&vt));
    feed("a\033]66;w=5;组合\az\r\n0123456\r\n中a文z");
    CHECK(!termole_vt_select_range(vt,2,3,0,2,1));
    char copy[128];
    CHECK(!termole_vt_selected_text(vt,copy,sizeof copy,NULL));
    CHECK(!strcmp(copy,"组合\n23\na文"));
    const termole_frame *f=feed("");
    CHECK(f->cells[1].width==5);
    for (int i=0;i<7;i++) CHECK(f->cells[i].selected==(i>=1 && i<=5));
    termole_vt_set_width(vt,(termole_width_policy){.method=2});
    CHECK(!termole_vt_resize(vt,20,3));
    feed("\033cleftRight\033[5G\033[4h👩‍💻\033[4l");
    text("left👩‍💻Right");
    CHECK(!termole_vt_resize(vt,12,4));
    f=feed("\033c123456👨‍👩‍👧‍👦!");
    CHECK(f->cursor_column==9 && f->cursor_row==1);
    CHECK(f->cells[12].width==8 && f->cells[19].continuation);
    int calls=0;
    termole_font font={.width=1,.height=1,.glyph=joined_ink,.context=&calls,.foreground=0xffffff};
    uint32_t pixels[48];
    CHECK(termole_render(pixels,12,4,&font,f,false));
    CHECK(calls==1 && pixels[12] && pixels[13]);
    for (int x=2;x<8;x++) CHECK(!pixels[12+x]);
    CHECK(!termole_vt_select(vt,1,7,1,7));
    CHECK(!termole_vt_selected_text(vt,copy,sizeof copy,NULL));
    CHECK(!strcmp(copy,"👨‍👩‍👧‍👦"));
    termole_vt_set_width(vt,(termole_width_policy){.method=1});
    CHECK(feed("👩‍💻")->cursor_column==11);
    text("123456👨‍👩‍👧‍👦!👩‍💻");
    termole_vt_free(vt);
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

static const uint32_t *long_mask(void *ctx,const termole_cell *cell,const uint32_t *text,
                                 size_t count,bool *colored)
{
    static uint32_t mask[48];
    (void)ctx;
    CHECK(cell->codepoint_count==8 && count==17 && text[0]=='e' && text[16]==0x303);
    for (size_t i=1;i<16;++i) CHECK(text[i]==0x301);
    *colored=false;
    mask[0]=255;
    return mask;
}

static const uint32_t *emoji_ink(void *ctx,const termole_cell *cell)
{
    (void)ctx;
    static uint32_t ink[8*6];
    if (cell->codepoints[0]!=0x1f600) return NULL;
    for (unsigned i=0;i<48;i++) ink[i]=0xffffcc00;
    return ink;
}

static void blink_clusters(void)
{
    termole_font font={4,6,0xffffff,0,NULL,coverage};
    font.style.dim_amount=2;
    font.color_glyph=emoji_ink;
    uint32_t pixels[160*18];
    for (int order=0;order<2;order++) for (int cols=2;cols<=5;cols+=3) {
        char bytes[128];
        snprintf(bytes,sizeof bytes,"\033c\033[?25l\033[5m\033]66;w=%d;%s\a",cols,order?"X😀":"😀X");
        termole_frame frame=*feed(bytes);
        CHECK(frame.cells[0].sized && frame.cells[0].width==cols);
        for (int off=0;off<2;off++) {
            frame.text_dim=off;
            CHECK(termole_render(pixels,160,18,&font,&frame,false));
            for (int x=0;x<4*cols;++x) {
                int emoji=order ? x>=4*cols/3 : x<8*cols/3;
                CHECK(pixels[x]==(emoji ? (off ? 0 : 0xffcc00) : (off ? 0x7f7f7f : 0xffffff)));
            }
        }
    }
}

static void pixels(void)
{
    const termole_frame *f=feed("\033c\033[?25l\033]66;w=7;X \a!\033]66;w=1; X\a");
    termole_font font={4,6,0xaabbcc,0x112233,NULL,coverage};
    uint32_t surface[40*4*6*3];
    CHECK(termole_render(surface,160,18,&font,f,true));
    for (int y=0;y<6;y++) for (int x=0;x<160;x++)
        CHECK(surface[y*160+x]==((x<14 || (x>=34 && x<36)) ? font.foreground : font.background));
    termole_font lcd=font;
    lcd.rgb_coverage=true;
    lcd.foreground=0xffffff;
    lcd.background=0;
    CHECK(termole_render(surface,160,18,&lcd,f,true));
    /* Scaled blue-only coverage becomes neutral ink, not a stretched blue fringe. */
    CHECK(surface[0]==0x404040 && surface[13]==0x404040 && !surface[14]);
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
    font.cluster=long_mask;
    feed("\033c\033[?25le");
    for (int i=0;i<15;i++) feed("\u0301");
    f=feed("\u0303 https://x");
    points=termole_frame_codepoints(f,0,&count);
    CHECK(count==17 && points[16]==0x303 && !f->cells[0].sized);
    CHECK(termole_render(surface,160,18,&font,f,true) && surface[0]==font.foreground);
    frozen=termole_links_capture(vt,-1,&letters,true);
    CHECK(frozen);
    overlay=*f;
    feed("\033c");
    CHECK(termole_links_frame(frozen,&font.style,&overlay,false));
    points=termole_frame_codepoints(&overlay,0,&count);
    CHECK(count==17 && points[16]==0x303);
    CHECK(termole_render(surface,160,18,&font,&overlay,true) && surface[0]==font.foreground);
    termole_links_free(frozen);
}

static void repeat_character(void)
{
    CHECK(!termole_vt_create(20,4,&vt));
    const char *inputs[]={"A","中","e\u0301","\033]66;w=3;AB\a","👩‍💻","❤️"};
    const char *glyphs[]={"A","中","e\u0301","AB","👩‍💻","❤️"};
    const int widths[]={1,2,1,3,2,2};
    for (int i=0;i<6;++i) {
        feed("\033c");
        feed(inputs[i]);
        const termole_frame *f=feed("\033[2b");
        CHECK(f->cursor_column==3*widths[i]);
        for (int j=0;j<3;++j) check_cell(0,j*widths[i],glyphs[i]);
        char expected[128];
        snprintf(expected,sizeof expected,"%s%s%s",glyphs[i],glyphs[i],glyphs[i]);
        text(expected);
    }
    for (int i=0;i<3;++i) {
        feed("\033c");
        CHECK(!termole_vt_resize(vt,20,8) && !termole_vt_resize(vt,6,3));
        feed(inputs[i]);
        feed("\033[999");
        feed("99b!");
        char all[256],expected[256]={0};
        for (int j=0;j<19;++j) strcat(expected,glyphs[i]);
        strcat(expected,"!");
        CHECK(!termole_vt_text_at(vt,-1,all,sizeof all,NULL) && !strcmp(all,expected));
    }
    const termole_frame *f=feed("\033c\033]66;w=3;abcdefghijklmnopqrstuvwxyz\033\\\033[b\033[0b!");
    CHECK(f->cursor_column==4 && f->cursor_row==1);
    text("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz!");
    f=feed("\033ce\u0301\033[99999999b");
    CHECK(f->cursor_column==1 && f->cursor_row==2);
    char all[128];
    CHECK(!termole_vt_text_at(vt,-1,all,sizeof all,NULL) && strlen(all)==19*3);
    for (int i=0;i<19;++i) CHECK(!memcmp(all+i*3,"e\u0301",3));
    CHECK(!termole_vt_resize(vt,256,257));
    f=feed("\033cx\033[99999999b");
    CHECK(f->cursor_column==255 && f->cursor_row==255 && !f->history_rows);
    CHECK(f->cells[65535].codepoints[0]=='x' && !f->cells[65536].codepoint_count);
    termole_vt_free(vt);
}

static const uint32_t *half_ink(void *context,const termole_cell *cell)
{
    (void)context;
    (void)cell;
    static const uint32_t ink[32]={255};
    return ink;
}

static void grid_clusters(void)
{
    CHECK(!termole_vt_create(12,2,&vt));
    const termole_frame *f=feed("\033[1;3;4;9;38;2;255;64;32;48;2;10;20;30mA\033[7mB\033[0m中e\u0301!");
    const termole_cell *c=f->cells;
    const unsigned style=TERMOLE_CELL_BOLD|TERMOLE_CELL_ITALIC|TERMOLE_CELL_UNDERLINE|TERMOLE_CELL_STRIKETHROUGH;
    CHECK((c[0].attributes&style)==style && c[0].foreground==0xff4020 && c[0].background==0x0a141e);
    CHECK((c[1].attributes&TERMOLE_CELL_INVERSE) && c[2].width==2 && c[3].continuation);
    check_cell(0,4,"e\u0301");
    check_cell(0,5,"!");
    termole_font font={2,8,0xffffff,0,NULL,half_ink};
    uint32_t pixels[24*16];
    CHECK(termole_render(pixels,24,16,&font,f,true));
    CHECK(pixels[0]==0xff4020 && pixels[1]==0x0a141e && pixels[2]==pixels[1] && pixels[3]==pixels[0]);
    CHECK(!termole_vt_resize(vt,40,4));
    f=feed("\033c©︎©️👩🏽‍💻!");
    CHECK(f->cells[0].width==1 && f->cells[1].width==2 && f->cells[3].width==2 && f->cells[5].width==1);
    check_cell(0,0,"©︎");
    check_cell(0,1,"©️");
    check_cell(0,3,"👩🏽‍💻");
    check_cell(0,5,"!");
    feed("\033c👩");
    f=feed("‍💻!");
    CHECK(f->cells[0].width==2 && f->cells[2].width==1);
    check_cell(0,0,"👩‍💻");
    check_cell(0,2,"!");
    CHECK(feed("\033[?2027l\r\n👩‍💻!")->cursor_column==5);
    CHECK(feed("\033c👩‍💻!")->cursor_column==3);
    termole_vt_set_width(vt,(termole_width_policy){.disable_shaping=true});
    CHECK(feed("\r\n👩‍💻!")->cursor_column==5);
    CHECK(feed("\033[?2027h\r\n👩‍💻!")->cursor_column==3);
    CHECK(feed("\033c👩‍💻!")->cursor_column==5);
    for (int method=0;method<3;++method) {
        termole_vt_set_width(vt,(termole_width_policy){.method=method});
        int joined=method==2 ? 4 : 2;
        CHECK(feed("\033c👩‍💻")->cursor_column==joined);
        CHECK(feed("\033]2;👩‍💻\a❤️")->cursor_column==joined+(method ? 1 : 2));
        char title[64];
        CHECK(!termole_vt_title(vt,title,sizeof title,NULL) && !strcmp(title,"👩‍💻"));
        text("👩‍💻❤️");
        CHECK(feed("\033c👩‍💻")->cursor_column==joined);
        CHECK(feed("\033[?2027l\r👩‍💻")->cursor_column==4);
    }
    termole_vt_free(vt);
}

static void composition_boundaries(void)
{
    /* The legacy inline payload ended at 25 bytes. Check both sides and
       split a multi-codepoint cluster at every UTF-8 byte boundary. */
    CHECK(!termole_vt_create(12,3,&vt));
    const termole_frame *f=feed("\033]66;w=1;多字abc\a!\033]66;w=2;zzzzzzzzzzzzzzzzzzzzzzzzz\a");
    CHECK(f->cursor_column==4 && f->cells[0].sized && f->cells[0].width==1 &&
          f->cells[2].width==2 && f->cells[3].continuation);
    text("多字abc!zzzzzzzzzzzzzzzzzzzzzzzzz");
    check_cell(0,2,"zzzzzzzzzzzzzzzzzzzzzzzzz");
    feed("\033]66;w=1;zzzzzzzzzzzzzzzzzzzzzzzzzq\a");
    text("多字abc!zzzzzzzzzzzzzzzzzzzzzzzzz" "zzzzzzzzzzzzzzzzzzzzzzzzzq");
    const char packet[]="\033c\033]66;w=1;👩🏽‍💻e\u0301👨‍👩‍👧‍👦\033\\!";
    for (size_t i=0;i<sizeof packet;i++) {
        CHECK(!termole_vt_feed(vt,packet,i));
        CHECK(!termole_vt_feed(vt,packet+i,sizeof packet-1-i));
        f=feed("");
        CHECK(f->cursor_column==2 && f->cells[0].sized && f->cells[0].width==1);
        check_cell(0,0,"👩🏽‍💻e\u0301👨‍👩‍👧‍👦");
        text("👩🏽‍💻e\u0301👨‍👩‍👧‍👦!");
    }
    termole_vt_free(vt);
}

int sized_text(int argc,char **argv)
{
    composition_boundaries();
    grid_clusters();
    repeat_character();
    summed_and_rectangular();
    sized_selection();
    for (int clusters=0;clusters<2;++clusters) {
        CHECK(!termole_vt_create(20,3,&vt));
        feed(clusters ? "\033[?2027h" : "\033[?2027l");
        feed("a  \xc2\xa0\033]66;w=5;X\ayz");
        CHECK(!termole_vt_select(vt,0,0,0,10));
        char copy[128];
        CHECK(!termole_vt_selected_text(vt,copy,sizeof copy,NULL));
        CHECK(!strcmp(copy,"a  \xc2\xa0Xyz"));
        CHECK(!termole_vt_resize(vt,7,3));
        termole_search_result hit;
        CHECK(!termole_vt_search(vt,TERMOLE_SEARCH_UPDATE,"xyz",3,-1,&hit) && hit.total==1);
        CHECK(!termole_vt_selected_text(vt,copy,sizeof copy,NULL));
        CHECK(!strcmp(copy,"Xyz"));
        termole_vt_free(vt);
    }
    {
        CHECK(!termole_vt_create(12,3,&vt));
        CHECK(feed("\033]66;w=3;跨列组合文本-abcdefghijklmnopqrstuvwxyz\a"
                   "\033]66;w=1;跨列组合文本-abcdefghijklmnopqrstuvwxyz\033\\!")->cursor_column==5);
        CHECK(!termole_vt_resize(vt,9,3));
        termole_search_result hit;
        CHECK(!termole_vt_search(vt,TERMOLE_SEARCH_UPDATE,"xyz!",4,-1,&hit) && hit.total==1);
        char copy[128];
        CHECK(!termole_vt_selected_text(vt,copy,sizeof copy,NULL));
        CHECK(!strcmp(copy,"跨列组合文本-abcdefghijklmnopqrstuvwxyz!"));
        termole_vt_free(vt);
    }
    rectangular_selection();
    document_cells();
    reverse_after_reflow();
    CHECK(termole_vt_create(40,3,&vt)==TERMOLE_CORE_OK);
    replacements();
    blink_clusters();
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
