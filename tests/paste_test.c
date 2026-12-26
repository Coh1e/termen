#include "gui/paste.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "paste failure at %d\n", __LINE__); return 1; } } while (0)

int main(void)
{
    termole_vt *vt = NULL;
    CHECK(termole_vt_create(80, 24, &vt) == TERMOLE_CORE_OK);
    termole_modes modes = {0};
    char out[128];
    size_t n;
#define TEST(input, confirmed, status, expected) do { \
    CHECK(termole_vt_modes(vt, &modes) == TERMOLE_CORE_OK); \
    CHECK(paste_encode(input, sizeof(input)-1, modes.bracketed_paste, confirmed, out, sizeof out, &n) == status); \
    CHECK(n == sizeof(expected)-1 && !memcmp(out,expected,n)); \
} while (0)
    TEST("中文\r\nb\nc\r",false,PASTE_CONFIRM,"");
    TEST("中文\r\nb\nc\r",true,PASTE_READY,"中文\rb\rc\r");
    CHECK(termole_vt_feed(vt,"\033[?2004h",8) == TERMOLE_CORE_OK);
    char payload[] = "x\r\ny\033[201~";
    TEST(payload,false,PASTE_CONFIRM,"");
    CHECK(!strcmp(payload,"x\r\ny\033[201~"));
    TEST(payload,true,PASTE_READY,"\033[200~x\ny[201~\033[201~");
    TEST("a\r",false,PASTE_CONFIRM,"");
    TEST("a\n",false,PASTE_CONFIRM,"");
    TEST("a\r",true,PASTE_READY,"\033[200~a\n\033[201~");
    TEST("a\n",true,PASTE_READY,"\033[200~a\n\033[201~");
    TEST("中文🦀\xc2\x80\xc2\x9b" "201~\xc2\x9f\xc2\xa0尾",false,PASTE_READY,"\033[200~中文🦀201~\xc2\xa0尾\033[201~");
    TEST("",false,PASTE_READY,"");
    CHECK(paste_encode("abc",3,true,false,out,1,&n) == PASTE_ERROR && !n);
    CHECK(termole_vt_feed(vt,"\033[?2004l",8) == TERMOLE_CORE_OK);
    TEST("abc",false,PASTE_READY,"abc");
    TEST("run\r",false,PASTE_CONFIRM,"");
    TEST("a\0\003\007\b\033\037\177b\t中文",true,PASTE_READY,"ab\t中文");
    TEST("\003\033",true,PASTE_READY,"");
    TEST("\xff",true,PASTE_ERROR,"");
    termole_vt_free(vt);

    termole_style style={0};
    termole_cell cells[4*22] = {0};
    termole_frame f = {.columns=22,.rows=4,.cells=cells,.cursor_visible=1};
    paste_prompt p = {.text="中文\r\nb\nc",.size=sizeof("中文\r\nb\nc")-1};
    paste_draw(&p,&f,&style);
    CHECK(!f.cursor_visible && !p.accept && p.next == p.size-1);
    CHECK(cells[24].width == 2 && cells[25].continuation);
    CHECK(paste_click(&p,3,3) == -1 && paste_click(&p,11,3) == 1 && !paste_click(&p,11,1));
    paste_page(&p,true);
    paste_draw(&p,&f,&style);
    CHECK(cells[24].codepoints[0] == 'c' && p.next == p.size);
    paste_page(&p,false);
    CHECK(!p.page);
    static termole_cell grid[120*30];
    f=(termole_frame){.cells=grid,.columns=120,.rows=30};
    char wide[]="short\n中文中文中文中文中文";
    p=(paste_prompt){.text=wide,.size=strlen(wide)};
    paste_draw(&p,&f,&style);
    CHECK(p.width==24 && p.lines==2);
    f.columns=16; f.rows=5;
    paste_draw(&p,&f,&style);
    CHECK(p.width==16 && p.lines==3 && p.row==4);
    f.columns=120; f.rows=30;
    paste_draw(&p,&f,&style);
    CHECK(p.width==24 && p.lines==2);
    char raw[]="第1行\r\n第2行\rabc\033\u202e🙂";
    p=(paste_prompt){.text=raw,.size=strlen(raw)};
    f.columns=10; f.rows=2;
    paste_draw(&p,&f,&style);
    CHECK(!p.button && !paste_click(&p,0,0));
    f.rows=12;
    for (int cols=7;cols<90;cols++) {
        f.columns=cols;
        memset(grid,0,sizeof grid);
        paste_draw(&p,&f,&style);
        CHECK(p.lines>=3 && p.next==p.size && p.width<=cols && p.row<12);
        int no=p.left,yes=no+p.button+1;
        CHECK(no>=0 && yes+p.button<=cols);
        CHECK(!paste_pointer(&p,yes,p.row,true));
        CHECK(!paste_pointer(&p,no,p.row,false));
        for (int i=0;i<2;i++) {
            int pos=i ? yes : no;
            CHECK(!paste_pointer(&p,pos,p.row,true));
            CHECK(paste_pointer(&p,pos,p.row,false)==(i ? 1 : -1));
        }
        int esc=0,bidi=0,emoji=0;
        for (int j=0;j<cols*12;j++) {
            uint32_t cp=grid[j].codepoints[0];
            CHECK(cp!=27 && cp!=0x202e);
            esc+=cp==0x241b;
            bidi+=cp==0xfffd;
            if (cp==0x1f642) {
                CHECK(j%cols<cols-1 && grid[j].width==2 && grid[j+1].continuation);
                emoji++;
            }
        }
        CHECK(esc==1 && bidi==1 && emoji==1);
    }
    p=(paste_prompt){.text="a\nb\nc\nd\ne",.size=9};
    f.columns=22; f.rows=4;
    paste_draw(&p,&f,&style);
    paste_page(&p,true);
    paste_draw(&p,&f,&style);
    CHECK(p.page==4);
    paste_page(&p,true);
    paste_draw(&p,&f,&style);
    CHECK(p.page==8);
    paste_page(&p,false);
    CHECK(p.page==4);
    for (int i=0;i<2;i++) {
        char *question=i ? "Send primary selection to the running program?" :
                           "Send clipboard text to the running program?";
        p=(paste_prompt){.text=question,.size=strlen(question),.osc52_target=i ? 'p' : 'c'};
        f.columns=60; f.rows=1;
        paste_draw(&p,&f,&style);
        CHECK(p.width==60 && p.lines==0 && p.row==0 && !p.accept);
        CHECK(!paste_pointer(&p,p.left+8,0,true));
        f.columns=18; f.rows=8;
        paste_draw(&p,&f,&style);
        CHECK(p.width<=18 && p.lines>=3 && !paste_pointer(&p,p.left+8,p.row,false));
        f.rows=1;
        paste_draw(&p,&f,&style);
        CHECK(!p.button && !paste_click(&p,10,0));
    }
    return 0;
}
