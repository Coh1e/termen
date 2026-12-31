#include <termole/core.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uchar.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"line %d sample=%u split=%zu: %s\n",__LINE__,sample,split,#expr); \
    exit(1); } } while (0)

static unsigned sample;
static size_t split;

static termole_vt *create(unsigned cols,unsigned rows)
{
    termole_vt *vt=NULL;
    CHECK(termole_vt_create_with_history(cols,rows,1000,&vt)==TERMOLE_CORE_OK);
    return vt;
}

static void feed(termole_vt *vt,const char *s,size_t n)
{
    CHECK(termole_vt_feed(vt,s,n)==TERMOLE_CORE_OK);
}

static void compare(termole_vt *ref,termole_vt *vt)
{
    static char expected[65536],actual[65536];
    size_t a,b;
    CHECK(termole_vt_text_at(ref,-1,expected,sizeof expected,&a)==TERMOLE_CORE_OK);
    CHECK(termole_vt_text_at(vt,-1,actual,sizeof actual,&b)==TERMOLE_CORE_OK);
    CHECK(a==b && !memcmp(expected,actual,a));
    const termole_frame *left,*right;
    CHECK(termole_vt_frame(ref,&left)==TERMOLE_CORE_OK);
    CHECK(termole_vt_frame(vt,&right)==TERMOLE_CORE_OK);
    CHECK(left->columns==right->columns && left->rows==right->rows &&
          left->cursor_column==right->cursor_column && left->cursor_row==right->cursor_row &&
          left->history_rows==right->history_rows);
    for (size_t i=0;i<(size_t)left->rows*left->columns;i++) {
        const termole_cell *x=&left->cells[i],*y=&right->cells[i];
        CHECK(x->width==y->width && x->continuation==y->continuation && x->sized==y->sized &&
              x->underline_red==y->underline_red && x->underline_green==y->underline_green &&
              x->underline_blue==y->underline_blue &&
              x->codepoint_count==y->codepoint_count &&
              !memcmp(x->codepoints,y->codepoints,x->codepoint_count*sizeof(uint32_t)));
        CHECK(x->attributes==y->attributes && x->foreground_slot==y->foreground_slot &&
              x->background_slot==y->background_slot && x->foreground==y->foreground &&
              x->background==y->background && x->foreground_is_default==y->foreground_is_default &&
              x->background_is_default==y->background_is_default);
    }
}

/* Recorded from v0.2.9 vt.zig. '_' is an untouched cell and '~' the
 * continuation of a double-width glyph. Spaces are actual printed spaces.
 * Rows end at the last occupied cell. Remaining cells must be blank. */
static const struct {
    unsigned x,y;
    const char32_t *line[8];
} grids[]={
    {16,5,{U"0123456789abcdefghijklmn",U"INFO 中~文~é🙂~",U"color!",U"──────────────────",U"abc��Z",U"abcdefghijklmnop"}},
    {0,2,{U"0123456789abcdefgh",U"ijklmnopqrstuvwxyz"}},
    {0,1,{U"0123456789abcdefghijklmnopqrstuvwxyz"}},
    {2,3,{U"中~文~终~端~测~试~ abc数~",U"据~123",U"一~二~三~四~五~六~七~八~九~",U"十~"}},
    {20,1,{U"中~文~终~端~测~试~ abc数~据~123",U"一~二~三~四~五~六~七~八~九~十~"}},
    {7,1,{U"一\u0301~二~🙂~三~ abcdefghi",U"jklmnop"}},
    {25,0,{U"一\u0301~二~🙂~三~ abcdefghijklmnop"}},
    {14,1,{U"xycdefghijklmnop一~",U"abcdefghi中~xyz"}},
    {14,1,{U"xycdefghijklmnop一~",U"abcdefghi中~xyz"}},
    {5,1,{U"1234567890123456�A",U"����X"}},
    {23,0,{U"1234567890123456�A����X"}},
    {17,0,{U"中~文~终~端~测~试~abcdep"}},
    {28,0,{U"中~文~终~端~测~试~abcdefghijklmnop"}},
    {9,1,{U"_中~文~终~端~测~试~ ",U"_abcdefgh"}},
    {9,1,{U"_中~文~终~端~测~试~ ",U"_abcdefgh"}},
    {4,0,{U"_abc三~四~五~六~七~八~九~",U"x"}},
    {4,0,{U"_abc三~四~五~六~七~八~九~",U"x"}},
    {0,3,{U"INFO plain color end",U"INFO plain color end",U"INFO plain color end"}},
    {6,0,{U"A三~二~Z"}},
    {3,1,{U"__FGHIJ",U"__X"}},
    {4,1,{U"abcdefg",U"__hi"}},
    {5,1,{U"__abcd",U"__中~y"}},
    {3,1,{U"__B",U"__C"}},
    {6,1,{U"___abcd",U"__efghi"}},
    {6,1,{U"",U"______X"}},
    {2,1,{U"12cdefg890",U"ab_____hij"}},
    {1,1,{U"__12345",U"X"}},
    {9,0,{U"123456789X"}},
    {3,0,{U"12Y456X890",U"abcdefghij"}},
    {6,0,{U"123456Q890",U"abcdefghij"}},
    {4,0,{U"123Z567890",U"abcdefghij"}},
    {3,1,{U"1234567890",U"abc__dehij"}},
    {3,1,{U"1234567890",U"abcfg__hij"}},
    {3,1,{U"1234567890",U"abc"}},
    {2,0,{U"12_____890",U"ab34567hij"}},
    {2,0,{U"12cdefg890",U"ab_____hij"}},
    {3,0,{U"12Q4567890",U"abcdefghij"}},
    {2,0,{U"123___7890",U"abc___ghij"}},
    {9,0,{U"123456789Z",U"abcdefghij"}},
    {9,0,{U"1234567890",U"abcdefghij"}},
    {3,0,{U"12!4567890",U"abcdefghij"}},
    {6,0,{U"123456!890",U"abcdefghij"}},
    {6,0,{U"123456!890",U"abcdefghij"}},
};

static void check_grid(termole_vt *vt,unsigned index)
{
    const termole_frame *f;
    CHECK(index<sizeof grids/sizeof *grids && !termole_vt_frame(vt,&f));
    CHECK(f->cursor_column==grids[index].x && f->cursor_row==grids[index].y);
    for (unsigned y=0;y<f->rows;++y) {
        const char32_t *p=grids[index].line[y];
        if (!p) p=U"";
        for (unsigned x=0;x<f->columns;++x) {
            const termole_cell *c=f->cells+y*f->columns+x;
            uint32_t cp=*p ? *p++ : '_';
            int tail=cp=='~';
            if (cp=='_' || tail) cp=0;
            uint32_t mark=*p==0x301 ? *p++ : 0;
            unsigned width=*p=='~' ? 2 : 1;
            int info=(index==0 && y==1 && x<4) || (index==17 && y<3 && x<4);
            int color=(index==0 && y==2 && x<5) || (index==17 && y<3 && x>=11 && x<16);
            int rgb=index==0 && y==2 && x==5;
            if (c->codepoint_count!=(cp!=0)+(mark!=0) || c->codepoints[0]!=cp ||
                c->codepoints[1]!=mark || c->continuation!=tail || (!tail && c->width!=width) ||
                !!(c->attributes&TERMOLE_CELL_BOLD)!=info || !c->background_is_default ||
                c->foreground_slot!=(info ? 3 : color ? 209 : 0) ||
                c->foreground_is_default!=(!info && !color && !rgb) || (rgb && c->foreground!=0x05080c)) {
                fprintf(stderr,"grid=%u row=%u column=%u expected=%u got=%u\n",
                        index,y,x,cp,c->codepoints[0]);
                CHECK(0);
            }
        }
        CHECK(!*p);
    }
}

static void check_row(termole_vt *vt,int row,int start)
{
    const char text[]="INFO plain color end";
    for (int i=0;text[i];++i) {
        termole_cell cell;
        CHECK(termole_vt_cell(vt,row,start+i,&cell)==TERMOLE_CORE_OK);
        int slot=i<4 ? 3 : (i>=11 && i<16 ? 209 : 0);
        if (cell.codepoint_count!=1 || cell.codepoints[0]!=(uint32_t)text[i] ||
            cell.attributes!=(i<4 ? TERMOLE_CELL_BOLD : 0) ||
            cell.foreground_slot!=slot || cell.foreground_is_default!=(slot==0)) {
            fprintf(stderr,"row=%d column=%d cp=%u slot=%u attr=%u\n",row,start+i,
                    cell.codepoints[0],cell.foreground_slot,cell.attributes);
            CHECK(0);
        }
    }
}

static void run(const char *data,size_t n,unsigned cols,unsigned rows,int two_parts,unsigned grid)
{
    termole_vt *ref=create(cols,rows),*vt=create(cols,rows);
    feed(ref,data,n);
    if (two_parts) {
        CHECK(split<=n);
        feed(vt,data,split);
        feed(vt,data+split,n-split);
    } else {
        for (size_t i=0;i<n;i+=split) feed(vt,data+i,n-i<split ? n-i : split);
    }
    check_grid(vt,grid);
    compare(ref,vt);
    if (rows==4) {
        for (int i=0;i<800;++i) check_row(vt,i,i ? 0 : 16);
    } else {
        /* REP and the following printable expose the previous character and deferred wrap. */
        const char probe[]="\033[b!";
        feed(ref,probe,sizeof probe-1);
        feed(vt,probe,sizeof probe-1);
        compare(ref,vt);
    }
    termole_vt_free(ref);
    termole_vt_free(vt);
}

static void compare_ascii_runs(void)
{
    /* One-byte writes always use the scalar decoder. Compare after each
       transition, including partial UTF-8 and overwritten clusters. */
    const char *parts[]={
        "ASCII run at margin", "\033[3b\r\n", "中x\u0301中\rab", "cdefghijklmnop",
        "\033[4h\rinsert\033[4l", "\033[?7lno wrap beyond margin\033[?7h",
        "\033(0lqqqk\033(B ascii", "\033*0\033Nqqq", "\033(A###\033(B###",
        "\033[?69h\033[2;9s\033[?6hmargin text wraps\033[?69l",
        "\033[1;4;58;2;3;4;5munderlined\033[0m", "\033[1\"qprotect\033[0\"q\r\033[?0K",
        "\033]66;w=4;宽\a\rreplace", "\033]8;;https://example.invalid/\alink\033]8;;\a",
        "\xe4", "abcdef after incomplete UTF-8", "🙂\u200d", "end\r\n"
    };
    for (unsigned cols=1;cols<=32;cols*=2) {
        termole_vt *scalar=create(cols,5),*batch=create(cols,5);
        for (sample=0;sample<sizeof parts/sizeof *parts;++sample) {
            const char *p=parts[sample];
            for (split=0;p[split];++split) feed(scalar,p+split,1);
            feed(batch,p,split);
            compare(scalar,batch);
        }
        termole_vt_free(scalar);
        termole_vt_free(batch);
    }
    sample=0;
}

struct replies { unsigned char data[256]; size_t length; };

static void collect(void *user,const void *bytes,size_t count)
{
    struct replies *r=user;
    CHECK(count<=sizeof r->data-r->length);
    memcpy(r->data+r->length,bytes,count);
    r->length+=count;
}

static void check_printable_splits(void)
{
#define RUN " !0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz~"
    static const char stream[]=
        RUN RUN "\033[6n\r\n\033[1;34m" RUN "\x7f" RUN "\033[m\r\n"
        "中🙂\r" RUN "\033[2;1H\033[4h" RUN "\033[4l\033[6n"
        "\033(0" RUN "\033(B\033[?69h\033[4;40s\033[?6h" RUN "\033[?69l"
        "\r\n\xe4" RUN "\xc2\xa3" RUN "\033[6n";
#undef RUN
    const size_t n=sizeof stream-1;
    struct replies expected={0};
    termole_vt_callbacks cb={.userdata=&expected,.write_pty=collect};
    termole_vt *scalar=create(48,3);
    CHECK(termole_vt_set_callbacks(scalar,&cb)==TERMOLE_CORE_OK);
    for (size_t i=0;i<n;++i) feed(scalar,stream+i,1);
    CHECK(expected.length>0);
    uint32_t history=0;
    CHECK(termole_vt_history_rows(scalar,&history)==TERMOLE_CORE_OK && history>0);
    for (split=0;split<=n;++split) {
        termole_vt *vt=create(48,3);
        struct replies actual={0};
        termole_vt_callbacks sink={.userdata=&actual,.write_pty=collect};
        CHECK(termole_vt_set_callbacks(vt,&sink)==TERMOLE_CORE_OK);
        feed(vt,stream,split);
        feed(vt,stream+split,n-split);
        compare(scalar,vt);
        for (uint32_t offset=0;offset<history;offset+=3) {
            CHECK(termole_vt_scroll(vt,-3)==TERMOLE_CORE_OK);
            CHECK(termole_vt_scroll(scalar,-3)==TERMOLE_CORE_OK);
            compare(scalar,vt);
        }
        CHECK(termole_vt_scroll(scalar,(int32_t)history)==TERMOLE_CORE_OK);
        CHECK(actual.length==expected.length && !memcmp(actual.data,expected.data,expected.length));
        termole_vt_free(vt);
    }
    termole_vt_free(scalar);
}

static void check_repeat_scroll(void)
{
    // Compare REP against explicit characters across wraps, wide glyphs,
    // styled blanks, and repeated reuse of a two-row history.
    const char *prefixes[] = {
        "\033[31;44m中a", "\033[0m\r\033[2Kx", "\033[4h\rX",
        "\033[4l\033[H中文\033[Ha", "\033[?7l\033[9Gz", "\033[?7h\r\nA",
        "\033]8;;https://example.org\aQ", "\033]8;;\a\r\nZ"
    };
    termole_vt *ref=NULL,*vt=NULL;
    CHECK(!termole_vt_create_with_history(9,3,2,&ref));
    CHECK(!termole_vt_create_with_history(9,3,2,&vt));
    for (size_t i=0;i<sizeof prefixes/sizeof *prefixes;++i) {
        const char *s=prefixes[i];
        size_t len=strlen(s);
        for (split=0;split<len;++split) feed(ref,s+split,1);
        feed(vt,s,len);
        for (int j=0;j<23;++j) feed(ref,s+len-1,1);
        feed(vt,"\033[23b",5);
        compare(ref,vt);
    }
    termole_vt_free(ref);
    termole_vt_free(vt);
}

static void check_ascii_history(void)
{
    termole_vt *vt=NULL;
    CHECK(!termole_vt_create_with_history(12,2,16,&vt));
    const char *data="abcdefghi\r\nA\033[5GB\r\n\033[31mRED\033[0m\r\nlast";
    feed(vt,data,strlen(data));
    char text[256];
    const char *expected="abcdefghi\nA   B\nRED\nlast";
    const int widths[]={12,5,16};
    for (size_t i=0;i<3;++i) {
        if (i) CHECK(!termole_vt_resize(vt,widths[i],2));
        CHECK(!termole_vt_text_at(vt,-1,text,sizeof text,NULL));
        CHECK(!strcmp(text,expected));
    }
    termole_vt_free(vt);
    CHECK(!termole_vt_create_with_history(8,2,2,&vt));
    const char *lines="AAA\r\nBBB\r\nCCC\r\nDDD\r\nEEE\r\nFFF";
    feed(vt,lines,strlen(lines));
    CHECK(!termole_vt_history_text(vt,text,sizeof text,NULL));
    CHECK(!strcmp(text,"CCC\nDDD"));
    termole_vt_free(vt);
}

int vt_chunks(int argc,char **argv)
{
    check_ascii_history();
    check_repeat_scroll();
    check_printable_splits();
    compare_ascii_runs();
    const char printable[]="0123456789abcdefghijklmn\r\n\033[1;32mINFO\033[0m 中文é🙂\r\n"
        "\033[38;5;208mcolor\033[0m\033[38:2::5:8:12m!\033[m\r\n"
        "\033(0qqqqqqqqqqqqqqqqqq\033(B\r\n\033[4habc\033[4l\xff\xe4\xb8Z\r\n"
        "\033]8;;https://example.org\033\\abcdefghijklmnop\033]8;;\033\\";
    const size_t chunks[]={1,2,7,16,23,64,sizeof printable-1};
    for (size_t i=0;i<sizeof chunks/sizeof *chunks;i++) {
        split=chunks[i];
        run(printable,sizeof printable-1,28,8,0,0);
    }
    const char *runs[]={
        "0123456789abcdefghijklmnopqrstuvwxyz\r\n",
        "中文终端测试 abc数据123\r\n一二三四五六七八九十",
        "一\u0301二🙂三\ufe0f abcdefghijklmnop",
        "abcdefghijklmnop一\rxy\r\nabcdefghi中xyz",
        "1234567890123456\xe4\x41\x80\xe9\xff\x80X",
        "\033[?7l中文终端测试abcdefghijklmnop",
        "\033[?69h\033[2;14s\033[?6h中文终端测试 abcdefgh",
        "一二三四五六七八九\r\nx\033[1;2Habc"
    };
    unsigned grid=1;
    for (size_t i=0;i<sizeof runs/sizeof *runs;i++) {
        ++sample;
        size_t n=strlen(runs[i]);
        for (split=0;split<=n;++split) {
            run(runs[i],n,18,5,1,grid);
            run(runs[i],n,64,5,1,grid+1);
        }
        grid+=2;
    }
    ++sample;
    const char row[]="\033[1;32mINFO\033[0m plain \033[38;5;208mcolor\033[m end\r\n";
    char data[16+800*(sizeof row-1)];
    memset(data,' ',16);
    for (int i=0;i<800;i++) memcpy(data+16+i*(sizeof row-1),row,sizeof row-1);
    CHECK(!memcmp(data+16383,"\033[0m",4) && !memcmp(data+32766,"\033[m",3));
    const size_t reads[]={16384,32768,sizeof data};
    for (size_t i=0;i<sizeof reads/sizeof *reads;i++) {
        split=reads[i];
        run(data,sizeof data,48,4,0,grid);
    }
    ++grid;
#define WINDOW "1234567890\r\nabcdefghij\033[?69h\033[3;7s\033[?6h"
    const char *margins[]={
        "A\ufe0f三\ufe0f二\ufe0eZ",
        "\033[?69h\033[3;7s\033[?6habcdeFGHIJX",
        "\033[?69h\033[3;7sabcdefghi",
        "\033[?69h\033[3;7s\033[?6habcd中y",
        "\033[?69h\033[3;7s\033[?6hA\rB\r\nC",
        "\033[?69h\033[3;7s\033[?6h\033[2;2Habcdefghi",
        "\033[?69h\033[3;7s\033[?6h\033[99;99HX",
        "1234567890\r\nabcdefghij\033[?69h\033[3;7s\033[?6h\033[2;1H\n",
        "\033[?69h\033[3;7s\033[?6h12345\033[?69lX",
        "\033[?7l1234567890\033[?7hX",
        WINDOW "\033[99CX\033[99DY",
        WINDOW "\tQ",
        WINDOW "\033[2GZ",
        WINDOW "\033[2;2H\033[2@",
        WINDOW "\033[2;2H\033[2P",
        WINDOW "\033[2;2H\033[99X",
        WINDOW "\033[1;2H\033[L",
        WINDOW "\033[1;2H\033[M",
        WINDOW "\033[2;2H\033[99FQ",
        WINDOW "\033[1;2;2;4$z",
        WINDOW "\033[?6l\033[10GZ",
        WINDOW "\033[?6l\033[10G\033[3P",
        WINDOW "\033[?6l\033[10G\033[99D!",
        WINDOW "\033[?6l\033[99C!",
        WINDOW "\033[?6l\033[5G\033[99C!",
    };
#undef WINDOW
    for (size_t i=0;i<sizeof margins/sizeof *margins;i++) {
        ++sample;
        termole_vt *vt=create(10,2);
        for (split=0;margins[i][split];++split) feed(vt,margins[i]+split,1);
        check_grid(vt,grid++);
        termole_vt_free(vt);
    }
    CHECK(grid==sizeof grids/sizeof *grids);
    return 0;
}
