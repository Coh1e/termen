#include "config.h"
#include "common/diagnostic.h"
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); return 1; } } while (0)
static int sends;
static char diagnostic[256];
static void record(void *unused,const char *data,size_t size)
{
    (void)unused;
    size_t used=strlen(diagnostic);
    if (size>=sizeof diagnostic-used) { strcpy(diagnostic,"overflow"); return; }
    memcpy(diagnostic+used,data,size);
    diagnostic[used+size]=0;
}
static bool capture(void *view,const char *data,size_t size)
{
    (void)view;
    if (size==7 && !memcmp(data,"written",7)) sends+=2;
    else if (size==5 && !memcmp(data,"focus",5)) ++sends;
    else sends+=100;
    return true;
}

int main(void)
{
    startup_config cfg={0},next;
    cfg.scroll_multiplier=3;
    script_host *host=NULL,*candidate=NULL;
    const script_io io={.send=capture};
    CHECK(script_load(PATH("timer-script.js"),&cfg,&host));
    CHECK(cfg.style.beam==1 && !cfg.style.beam_points);
    script_bind(host,&cfg);
    app_log_route(record,NULL);
    CHECK(!script_load_peer(host,PATH("rejected-script.js"),&cfg,&candidate) && !candidate);
    CHECK(!strcmp(diagnostic,"termole: ScriptEvaluation: candidate failure\n"));
    script_host *peer=NULL;
    startup_config peer_cfg={0};
    CHECK(script_load_peer(host,PATH("shared-script.js"),&peer_cfg,&peer));
    script_bind(peer,&peer_cfg);
    CHECK(script_queue(peer,"ready",80,24));
    script_tick(peer,&io);
    CHECK(sends==2);
    sends=0;
    const int changes[]={7,0,0,17,0,0,13,8};
    for (size_t i=0;i<sizeof changes/sizeof *changes;++i) {
        CHECK(script_wait(host,5000)==0);
        diagnostic[0]=0;
        script_tick(host,&io);
        if (i==1) CHECK(!strcmp(diagnostic,"termole: ScriptEvaluation\n"));
        if (i==2) CHECK(!strcmp(diagnostic,"termole: ScriptEvaluation: detached callback\n"));
        if (i==3) CHECK(!*diagnostic);
        if (i==3) app_log_route(NULL,NULL);
        enum script_update update=script_take(host,&next);
        CHECK(!sends);
        if (changes[i]) {
            CHECK(update==SCRIPT_SETTINGS && next.scroll_multiplier==changes[i]);
            CHECK(!next.has_title && next.face_sizes.surface_depth==10);
            cfg=next;
        } else CHECK(update==SCRIPT_NONE);
    }
    CHECK(script_wait(host,5000)==5000);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.style.beam==4);
    cfg=next;
    CHECK(script_queue(host,"promptStart",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE && cfg.style.beam==4);
    CHECK(script_queue(host,"inputStart",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.has_title && next.style.beam==4);
    CHECK(script_queue(host,"reload",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE);
    CHECK(script_queue(host,"focus",80,24));
    script_tick(host,&io);
    CHECK(sends==1 && script_take(host,&next)==SCRIPT_NONE);
    CHECK(script_queue(host,"blur",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_RELOAD);
    CHECK(script_take(host,&next)==SCRIPT_NONE && cfg.scroll_multiplier==8);
    CHECK(script_queue(host,"resize",90,25));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_RELOAD);
    script_close(host);
    CHECK(script_queue(peer,"blur",80,24));
    script_tick(peer,&io);
    CHECK(script_take(peer,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
    script_close(peer);
    return 0;
}
