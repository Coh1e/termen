#include "host.h"
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#include "check.h"
static char sent[2050];
static size_t used;
static bool capture(void *view,const char *data,size_t size)
{
    (void)view;
    if (size>sizeof sent-used) return false;
    memcpy(sent+used,data,size);
    used+=size;
    return true;
}

static bool binding(startup_config *cfg,unsigned key,const char *bytes,unsigned length)
{
    unsigned size=0;
    const char *actual=termole_shortcut_bytes(&cfg->shortcuts,termole_shortcut(&cfg->shortcuts,key,0),&size);
    return actual && length==size && !memcmp(bytes,actual,size);
}

int command_script(int argc,char **argv)
{
    startup_config cfg={.selection_target=TERMOLE_SELECTION_PRIMARY},next,other={0};
    script_host *host=NULL,*peer=NULL;
    const script_io io={.send=capture};
    CHECK(config_prepare_live(PATH("command-script.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(!config_prepare_live(PATH("command-broken.lua"),NULL,NULL,&other,host,&peer));
    CHECK(config_prepare_live(PATH("command-peer.lua"),NULL,NULL,&other,host,&peer));
    script_bind(peer,&other);
    CHECK(binding(&cfg,117,"\xed\xa0\x80\0",4) && binding(&cfg,116,"🚀",4));
    for (int i=0;i<2;++i) {
        CHECK(script_shortcut(host,119,0));
        script_tick(host,&io);
        CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==(i ? 19 : 7));
        cfg=next;
    }
    CHECK(script_shortcut(peer,119,0));
    script_tick(peer,&io);
    CHECK(script_take(peer,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==42);
    script_host *old=NULL,*bad=NULL;
    startup_config tmp={0};
    CHECK(config_prepare_live(PATH("command-script.lua"),NULL,NULL,&tmp,peer,&old));
    CHECK(script_queue(old,"blur",0,0));
    CHECK(!config_prepare_live(PATH("event-broken.lua"),NULL,NULL,&tmp,old,&bad));
    CHECK(script_wait(old,1000)==0);
    script_close(old);
    CHECK(script_queue(peer,"blur",0,0) && script_wait(peer,1000)==1000);
    CHECK(script_queue(peer,"reload",80,24));
    script_tick(peer,&io);
    CHECK(script_take(peer,&next)==SCRIPT_SETTINGS && !strcmp(next.title,"new"));
    script_close(peer);
    CHECK(!script_shortcut(host,'V',4));
    CHECK(script_shortcut(host,'V',5) && script_shortcut(host,'V',5));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==10);
    cfg=next;
    CHECK(!script_shortcut(host,'V',5) && script_wait(host,1000)==1000);
    CHECK(script_shortcut(host,120,0));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==11);
    cfg=next;
    CHECK(script_shortcut(host,45,1));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.selection_target==TERMOLE_SELECTION_NONE);
    cfg=next;
    for (unsigned key=121;key<=122;++key) {
        CHECK(script_shortcut(host,key,0));
        script_tick(host,&io);
        CHECK(script_take(host,&next)==SCRIPT_NONE && binding(&cfg,118,"hello",5));
    }
    CHECK(script_queue(host,"focus",0,0));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==23);
    cfg=next;
    CHECK(script_queue(host,"resize",80,20) && script_queue(host,"resize",90,21));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE && cfg.scroll_multiplier==23);
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==111);
    CHECK(!used && script_wait(host,1000)==1000);
    CHECK(script_queue(host,"resize",50,10));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==60);
    script_close(host);

    CHECK(config_prepare_live(PATH("queue-script.lua"),NULL,NULL,&other,NULL,&host));
    script_bind(host,&other);
    CHECK(script_queue(host,"reload",99,37));
    CHECK(!script_queue(host,"ready",0,0));
    for (int i=0;i<1024;++i) script_tick(host,&io);
    CHECK(used==1024 && script_wait(host,1000)==1000);
    for (int i=0;i<1024;++i) CHECK(sent[i]=='R');
    CHECK(script_queue(host,"resize",20,5));
    for (int i=0;i<600;++i) CHECK(script_queue(host,"focus",0,0));
    CHECK(script_shortcut(host,119,0) && script_shortcut(host,119,0));
    CHECK(script_queue(host,"resize",90,32));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==122);
    CHECK(script_shortcut(host,119,0));
    for (int i=0;i<1024;++i) script_tick(host,&io);
    CHECK(used==2048 && script_wait(host,1000)==1000);
    for (int i=1024;i<2046;i+=2) CHECK(sent[i]=='A' && sent[i+1]=='B');
    CHECK(sent[2046]=='K' && sent[2047]=='K');
    script_close(host);
    return 0;
}
