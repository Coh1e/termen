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

    termole_cell cells[4*22] = {0};
    termole_frame f = {.columns=22,.rows=4,.cells=cells,.cursor_visible=1};
    paste_prompt p = {.text="中文\r\nb\nc",.size=sizeof("中文\r\nb\nc")-1};
    paste_draw(&p,&f);
    CHECK(!f.cursor_visible && !p.accept && p.next == p.size-1);
    CHECK(cells[22].width == 2 && cells[23].continuation);
    CHECK(paste_click(&p,0,3) == -1 && paste_click(&p,11,3) == 1 && !paste_click(&p,11,1));
    paste_page(&p,true);
    paste_draw(&p,&f);
    CHECK(cells[22].codepoints[0] == 'c' && p.next == p.size);
    paste_page(&p,false);
    CHECK(!p.page);
    return 0;
}
