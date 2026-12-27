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
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"confirmation line %d: %s\n",__LINE__,#expr); return 1; } } while (0)
#define SCRIPT "confirmation-request-test.js"
#define CONFIG "confirmation-request-test.toml"
static startup_config config;

static int run(const char *source,enum confirmation_kind kind,const char *detail,int grant)
{
    FILE *file=fopen(SCRIPT,"wbx");
    CHECK(file && fputs(source,file)>=0 && !fclose(file));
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

int main(void)
{
    const char *names[]={"paste","url","launcher","command","clipboard","primary"};
    FILE *file=fopen(CONFIG,"wbx");
    CHECK(file && fputs("[tui]\n",file)>=0);
    for (int i=0;i<CONFIRM_COUNT;i++)
        CHECK(fprintf(file,"%s='%s'\n",names[i],SCRIPT)>0);
    CHECK(!fclose(file));
    int loaded=config_load(PATH_TEXT(CONFIG),&config);
    CHECK(!remove(CONFIG) && loaded);
    for (int i=0;i<CONFIRM_COUNT;i++) {
        char script[1024];
        int empty=i>=CONFIRM_CLIPBOARD;
        snprintf(script,sizeof script,
            "let data=''; stdin.onData(s=>data+=s); stdin.onEnd(()=>{"
            "const r=JSON.parse(data);"
            "if(r.type!=='%s'||!r.title||r.preview!=='%s'||r.lines!==%d||r.bytes!==%d||"
            "typeof termole!=='undefined'||globalThis.used) exit(1);"
            "globalThis.used=true; exit(0)})",
            names[i],empty ? "" : "␛[31m中\\nB␇",empty ? 0 : 2,empty ? 0 : 15);
        CHECK(!run(script,i,empty ? "do not disclose" : "\033[31m中\r\nB\a",1));
    }
    const char *reject[]={"exit(1)","exit(130)","exit(2)","stdout.write('yes')",
        "exit(0);throw Error('reject')","exit()","exit(NaN)","exit(0.5)","exit(4294967296)",
        "exit(0);exit(1)","exit(0);while(true){}","throw Error('reject')","Promise.reject('error');exit(0)","stdin.onEnd(()=>{exit(0);throw Error('reject')})"};
    for (size_t i=0;i<sizeof reject/sizeof *reject;i++) CHECK(!run(reject[i],CONFIRM_PASTE,"x\ny",0));
    CHECK(!run("exit(0)",CONFIRM_PASTE,"\xff",0));
    CHECK(!run("setTimeout(()=>exit(0),0)",CONFIRM_URL,"https://example.invalid",1));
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
