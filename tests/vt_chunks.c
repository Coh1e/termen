#include <termole/core.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
        CHECK(x->width==y->width && x->continuation==y->continuation &&
              x->codepoint_count==y->codepoint_count &&
              !memcmp(x->codepoints,y->codepoints,x->codepoint_count*sizeof(uint32_t)));
        CHECK(x->attributes==y->attributes && x->foreground_slot==y->foreground_slot &&
              x->background_slot==y->background_slot && x->foreground==y->foreground &&
              x->background==y->background && x->foreground_is_default==y->foreground_is_default &&
              x->background_is_default==y->background_is_default);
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

static void run(const char *data,size_t n,unsigned cols,unsigned rows,int two_parts)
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

int main(void)
{
    const char printable[]="0123456789abcdefghijklmn\r\n\033[1;32mINFO\033[0m 中文é🙂\r\n"
        "\033[38;5;208mcolor\033[0m\033[38:2::5:8:12m!\033[m\r\n"
        "\033(0qqqqqqqqqqqqqqqqqq\033(B\r\n\033[4habc\033[4l\xff\xe4\xb8Z\r\n"
        "\033]8;;https://example.org\033\\abcdefghijklmnop\033]8;;\033\\";
    const size_t chunks[]={1,2,7,16,23,64,sizeof printable-1};
    for (size_t i=0;i<sizeof chunks/sizeof *chunks;i++) {
        split=chunks[i];
        run(printable,sizeof printable-1,28,8,0);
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
    for (size_t i=0;i<sizeof runs/sizeof *runs;i++) {
        ++sample;
        size_t n=strlen(runs[i]);
        for (split=0;split<=n;++split) {
            run(runs[i],n,18,5,1);
            run(runs[i],n,64,5,1);
        }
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
        run(data,sizeof data,48,4,0);
    }
    return 0;
}
