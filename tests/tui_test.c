#include <termole/tui.h>
#include "confirmation.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define PATH_TEXT(s) L##s
#else
#define PATH_TEXT(s) s
#endif
#include "check.h"

static bool contains(termole_vt *vt, const char *expected)
{
    char text[4096];
    size_t len;
    return termole_vt_text(vt, text, sizeof(text), &len) == TERMOLE_CORE_OK &&
           strstr(text, expected) != NULL;
}

int tui_test(int argc,char **argv)
{
    termole_vt *vt = NULL;
    CHECK(termole_vt_create(80, 24, &vt) == TERMOLE_CORE_OK);
    tui_options options = {0};
    tui_program *app;
    int code = -1;
    options.path = PATH_TEXT("examples/tui/hello.lua");
    app = tui_open(&options, vt, 80, 24);
    CHECK(app && tui_poll(app, &code));
    CHECK(contains(vt, "Hello Termen!") && contains(vt, "80 x 24"));
    CHECK(termole_vt_resize(vt, 60, 12) == TERMOLE_CORE_OK);
    tui_resize(app, 60, 12);
    CHECK(contains(vt, "60 x 12"));
    tui_key(app, "\033", 1);
    CHECK(!tui_poll(app, &code) && code == 0);
    tui_close(app);

    options.path = PATH_TEXT("examples/tui/confirm.lua");
    for (int choose = 0; choose < 2; ++choose) {
        app = tui_open(&options, vt, 60, 12);
        CHECK(app && tui_poll(app, &code) && contains(vt, "Continue?"));
        if (choose) tui_key(app, "\t", 1);
        tui_key(app, "\r", 1);
        CHECK(!tui_poll(app, &code) && code == (choose ? 0 : 1));
        CHECK(contains(vt, choose ? "yes" : "no"));
        tui_close(app);
    }
    options.path = PATH_TEXT("tests/tui-mouse.lua");
    app = tui_open(&options, vt, 60, 12);
    CHECK(app && tui_poll(app, &code));
    tui_mouse(app, "down", 3, 2);
    tui_mouse(app, "up", 3, 2);
    CHECK(!tui_poll(app, &code) && code == 42);
    tui_close(app);
    const char detail[]="\033[31m中\r\nsecond\a";
    confirmation_request request={CONFIRM_PASTE,detail,sizeof detail-1};
    for (int i=0;i<3;i++) {
        app=confirmation_open(PATH_TEXT("examples/tui/paste.lua"),vt,60,12,&request);
        CHECK(app && tui_poll(app,&code));
        CHECK(contains(vt,"Paste text that may run commands?"));
        CHECK(contains(vt,"␛[31m中") && contains(vt,"second␇"));
        if (i==1) tui_key(app,"\t",1);
        tui_key(app,i==2 ? "\033" : "\r",1);
        CHECK(!tui_poll(app,&code) && code==(i==0 ? 1 : i==1 ? 0 : 130));
        tui_close(app);
    }
    options.path=PATH_TEXT("tests/tui-ui.lua");
    app=tui_open(&options,vt,60,12);
    CHECK(app && tui_poll(app,&code));
    CHECK(contains(vt,"Choose") && contains(vt,"Ready") && contains(vt,"first"));
    uint64_t revision=tui_revision(app);
    tui_key(app,"\033[A",3);
    CHECK(tui_revision(app)==revision);
    tui_key(app,"\033[B",3);
    CHECK(tui_revision(app)>revision);
    tui_key(app,"\r",1);
    CHECK(!tui_poll(app,&code) && code==2);
    tui_close(app);
    termole_vt_free(vt);
    return 0;
}
