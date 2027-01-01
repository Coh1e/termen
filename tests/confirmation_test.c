#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define WIDEN(s) L##s
#define PATH_TEXT(s) WIDEN(s)
#else
#include <time.h>
#define PATH_TEXT(s) s
#endif
#include "check.h"
#define SCRIPT "confirmation-request-test.lua"
#define CONFIG "confirmation-request-test-config.lua"
static startup_config config;

static int run(const char *source,enum confirmation_kind kind,const char *detail,int grant)
{
    FILE *file=fopen(SCRIPT,"wbx");
    CHECK(file && fputs("local t=require('termen') local exit=t.app.exit ",file)>=0 && fputs(source,file)>=0 && !fclose(file));
    termole_vt *vt=NULL;
    CHECK(termole_vt_create(40,10,&vt)==TERMOLE_CORE_OK);
    confirmation_request request={kind,detail,strlen(detail)};
    tui_program *app=confirmation_open(config.confirmations[kind],vt,40,10,&request);
    int code=-1;
    CHECK(!remove(SCRIPT));
    CHECK(app);
    for (int i=0;i<50 && tui_poll(app,&code);i++) {
#ifdef _WIN32
        Sleep(2);
#else
        nanosleep(&(struct timespec){.tv_nsec=2000000},NULL);
#endif
    }
    CHECK(!tui_poll(app,&code) && (code==0)==grant);
    tui_close(app);
    termole_vt_free(vt);
    return 0;
}

int confirmation_test(int argc,char **argv)
{
    const char *names[]={"paste","url","launcher","command","clipboard","primary"};
    FILE *file=fopen(CONFIG,"wbx");
    CHECK(file && fputs("return { tui = {\n",file)>=0);
    for (int i=0;i<CONFIRM_COUNT;i++)
        CHECK(fprintf(file,"%s='%s',\n",names[i],SCRIPT)>0);
    CHECK(fputs("} }",file)>=0 && !fclose(file));
    int loaded=config_load(PATH_TEXT(CONFIG),&config);
    CHECK(!remove(CONFIG) && loaded);
    for (int i=0;i<CONFIRM_COUNT;i++) {
        char script[1024];
        int empty=i>=CONFIRM_CLIPBOARD;
        snprintf(script,sizeof script,
            "local r=t.app.request() "
            "assert(r.type=='%s' and r.title and r.preview=='%s' and r.lines==%d and r.bytes==%d) "
            "assert(not termen and not used) used=true exit(0)",
            names[i],empty ? "" : "␛[31m中\\nB␇",empty ? 0 : 2,empty ? 0 : 15);
        CHECK(!run(script,i,empty ? "do not disclose" : "\033[31m中\r\nB\a",1));
    }
    const char *reject[]={"exit(1)","exit(130)","exit(2)","t.stdout.write('yes')",
        "exit(0) error('reject')","exit()","exit(0/0)","exit(0.5)","exit(4294967296)",
        "exit(0) exit(1)","exit(0) while true do end","error('reject')",
        "t.timer.after(0,function() exit(0) error('reject') end)"};
    for (size_t i=0;i<sizeof reject/sizeof *reject;i++) CHECK(!run(reject[i],CONFIRM_PASTE,"x\ny",0));
    CHECK(!run("exit(0)",CONFIRM_PASTE,"\xff",0));
    CHECK(!run("t.timer.after(0,function() exit(0) end)",CONFIRM_URL,"https://example.invalid",1));
    termole_vt *vt=NULL;
    CHECK(termole_vt_create(40,10,&vt)==TERMOLE_CORE_OK);
    confirmation_request request={CONFIRM_PASTE,"abc",3};
    CHECK(!confirmation_open(config.confirmations[CONFIRM_PASTE],vt,40,10,&request));
    file=fopen(SCRIPT,"wbx");
    CHECK(file && fputs("function broken(",file)>=0 && !fclose(file));
    CHECK(!confirmation_open(config.confirmations[CONFIRM_PASTE],vt,40,10,&request));
    CHECK(!remove(SCRIPT));
    termole_vt_free(vt);
    return 0;
}
