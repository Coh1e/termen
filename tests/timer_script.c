#include "host.h"
#include "common/diagnostic.h"
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#include "check.h"
static int sends;
static char diagnostic[4096];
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

static bool copy_text(void *opaque,const char *text,size_t size)
{
    int *count=opaque;
    const char *expected=*count ? "脚本 🦀" : "";
    if (*count>=2 || size!=strlen(expected) || memcmp(text,expected,size)) return false;
    ++*count;
    return true;
}

int timer_script(int argc,char **argv)
{
    startup_config cfg={0},next;
    cfg.scroll_multiplier=3;
    script_host *host=NULL,*candidate=NULL;
    script_window endpoint={0};
    const script_io io={.send=capture,.window=&endpoint,.hosted=true};
    CHECK(config_prepare_live(PATH("timer-script.lua"),NULL,NULL,&cfg,NULL,&host));
    static const char env[]="TEST.name=中文\0TERM=original";
    CHECK(cfg.child_env_count==2 && !memcmp(cfg.child_env,env,sizeof env));
    CHECK(cfg.style.beam==1 && !cfg.style.beam_points);
    script_bind(host,&cfg);
    app_log_route(record,NULL);
    CHECK(!config_prepare_live(PATH("rejected-script.lua"),NULL,NULL,&cfg,host,&candidate) && !candidate);
    CHECK(strstr(diagnostic,"candidate failure"));
    diagnostic[0]=0;
    CHECK(!config_prepare_live(PATH("rejected-script.lua"),NULL,&cfg,&next,host,&candidate));
    CHECK(!candidate && strstr(diagnostic,"candidate failure"));
    script_host *peer=NULL;
    startup_config peer_cfg={0};
    CHECK(config_prepare_live(PATH("shared-script.lua"),NULL,NULL,&peer_cfg,host,&peer));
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
        if (i==1) CHECK(strstr(diagnostic,"Lua error"));
        if (i==2) CHECK(strstr(diagnostic,"detached callback"));
        if (i==3) CHECK(!*diagnostic);
        if (i==4 || i==5) CHECK(strstr(diagnostic,"timed out"));
        if (i==5) app_log_route(NULL,NULL);
        enum script_update update=script_take(host,&next);
        CHECK(!sends);
        if (changes[i]) {
            CHECK(update==SCRIPT_SETTINGS && next.scroll_multiplier==changes[i]);
            CHECK(!next.has_title && next.face_sizes.surface_depth==10);
            CHECK(!strcmp(next.shell,"custom.exe") && next.child_env_count==2 &&
                  !memcmp(next.child_env,env,sizeof env));
            CHECK(!strcmp(next.word_delimiters,"/。") && !strcmp(next.style.indicator_format,"历史"));
            CHECK(!strcmp(next.family,"Consolas") && next.face_sizes.lists[0].faces[0].weight==500 &&
                  next.face_sizes.lists[0].faces[0].slant==1);
            CHECK(!strcmp(next.face_sizes.lists[1].names,"Courier New"));
            CHECK(next.face_sizes.lists[1].faces[0].points==12 && next.face_sizes.lists[1].faces[0].weight==700);
            const termole_shortcuts *keys=&next.shortcuts;
            CHECK(termole_mode_lookup(keys,0,119,0)==MODE_CURSOR_HOME);
            CHECK(termole_mode_lookup(keys,1,120,0)==MODE_URL_TOGGLE_URL_VISIBLE);
            unsigned length=0;
            const char *bytes=termole_shortcut_bytes(keys,termole_shortcut(keys,117,0),&length);
            CHECK(bytes && length==4 && !memcmp(bytes,"a.\0b",4));
            const regex_rule *rule=regex_bound_rule(&next.rules,termole_shortcut(keys,121,0));
            CHECK(rule && rule->pattern && !strcmp(regex_value(&next.rules,rule->pattern),"id:([0-9]+)"));
            CHECK(next.rules.url && !strcmp(regex_value(&next.rules,next.rules.url),"(https://[[:alpha:]]+)"));
            const unsigned chords[]={118,112,113,114};
            const char *commands[]={"example.exe","a.exe","a.exe","b.exe"};
            for (unsigned j=0;j<4;++j) {
                unsigned action=termole_shortcut(keys,chords[j],0);
                CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&next,action),commands[j]));
            }
            unsigned mouse=mouse_lookup(&next.mouse,2,2,1);
            CHECK(termole_pipe_action(mouse) && !strcmp(config_pipe_command(&next,mouse),"alternate.exe"));
            mouse=mouse_lookup(&next.mouse,0,2,3);
            CHECK(termole_pipe_action(mouse) && !strcmp(config_pipe_command(&next,mouse),"two.exe"));
            cfg=next;
        } else {
            CHECK(update==SCRIPT_NONE);
            CHECK(cfg.child_env_count==2 && !memcmp(cfg.child_env,env,sizeof env));
        }
    }
    CHECK(script_wait(host,5000)==5000);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.style.beam==4);
    cfg=next;
    CHECK(script_queue(host,"promptStart",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_NONE && cfg.style.beam==4 && !cfg.locked_title);
    CHECK(script_queue(host,"inputStart",80,24));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.has_title && next.style.beam==4 &&
          next.locked_title && !strcmp(next.title,"input-queued"));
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
    script_clear_server(0);
    script_window_close(&endpoint);
    int copies=0;
    script_window window={.clipboard_context=&copies,.clipboard_write=copy_text};
    script_io clip={.visible=true,.window=&window,.send=capture};
    sends=0;
    CHECK(config_prepare_live(PATH("clipboard-script.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(script_queue(host,"ready",80,24));
    script_tick(host,&clip);
    CHECK(copies==1 && sends==2);
    script_tick(host,&clip);
    CHECK(copies==2 && sends==2 && window.readback.state==CLIP_REQUEST);
    static const char copied[]="中文 🦀\r\nsecond";
    window.readback.text=malloc(sizeof copied);
    CHECK(window.readback.text);
    memcpy(window.readback.text,copied,sizeof copied);
    window.readback.state=CLIP_DONE;
    script_tick(host,&clip);
    CHECK(sends==4 && window.readback.state==CLIP_REQUEST);
    window.readback.state=CLIP_DONE;
    script_tick(host,&clip);
    CHECK(sends==5 && window.readback.state==CLIP_IDLE);
    clip.visible=false;
    CHECK(script_queue(host,"blur",80,24));
    script_tick(host,&clip);
    CHECK(copies==2 && sends==6);
    script_window_close(&window);
    script_close(host);
    return 0;
}
