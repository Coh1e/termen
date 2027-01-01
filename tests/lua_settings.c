#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#else
#include <windows.h>
#endif
#include "host.h"
#include "check.h"
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#define NAME(s) L##s
#else
#define NAME(s) s
#endif

static char sent[128];
static bool selected;
static bool select_cells(void *view,const int *coords,bool block)
{
    (void)view;
    selected=block && coords && !memcmp(coords,(int[]){0,1,2,3},4*sizeof(int));
    return selected;
}
static char *selection(void *view,enum script_text source,size_t *length)
{
    (void)view;
    if (source!=SCRIPT_SELECTED) return NULL;
    const char text[]="one  \r\ntwo ";
    char *copy=malloc(sizeof text);
    if (copy) memcpy(copy,text,sizeof text);
    *length=sizeof text-1;
    return copy;
}
static bool record(void *view,const char *text,size_t length)
{
    (void)view;
    if (length>=sizeof sent) return false;
    memcpy(sent,text,length);
    sent[length]=0;
    return true;
}

int main(void)
{
    static startup_config current, next;
    config_source input = {.path=NAME("init.lua"), .checking=true};
    CHECK(config_begin(input,NULL,&current));
    CHECK(current.file_loaded && !strcmp(current.title,"Termen"));
    CHECK(current.columns==93 && current.rows==27);
    CHECK(!strcmp(current.shell,"\"shell\" \"two words\""));
    CHECK(current.points==14 && current.scrollback_lines==2000);
    const config_char *overrides[] = {
        NAME("scrollback.lines=3000"), NAME("scrollback_lines=4000"), NAME("font_size=18")
    };
    CHECK(config_finish(&current,NULL,NULL,overrides,3));
    CHECK(current.scrollback_lines==4000 && current.points==18);
    const config_char *bindings[]={NAME("key-bindings.pipe-visible=['''[one] F7''','''[two] F8 F9''']")};
    CHECK(config_finish(&current,NULL,NULL,bindings,1));
    unsigned action=termole_shortcut(&current.shortcuts,119,0);
    CHECK(termole_pipe_action(action) && !strcmp(config_pipe_command(&current,action),"two"));
    input.path=NAME("invalid.lua");
    CHECK(!config_begin(input,&current,&next));
    CHECK(current.scrollback_lines==4000 && current.points==18);
    script_host *host=NULL,*replacement=NULL;
    script_window window={.clipboard_write=record};
    script_io io={.select=select_cells,.send=record,.read=selection,.release=free,.window=&window,.visible=true};
    CHECK(config_prepare_live(NAME("host.lua"),NULL,NULL,&current,NULL,&host));
    CHECK(host && !strcmp(current.title,"host"));
    script_bind(host,&current);
    CHECK(script_queue(host,"ready",80,25));
    CHECK(script_wait(host,500)==0);
    script_tick(host,&io);
    CHECK(!strcmp(sent,"ready") && selected);
    initial_window_mode mode;
    CHECK(script_window_take(&window,&mode) && mode==START_MAXIMIZED);
    char *line=script_window_launch(&window);
    CHECK(line && !strcmp(line,"test-session"));
    free(line);
    CHECK(script_wait(host,500)==0);
    script_tick(host,&io);
    CHECK(!strcmp(sent,"timer"));
    CHECK(script_queue(host,"resize",90,40) && script_queue(host,"resize",95,42));
    script_tick(host,&io);
    CHECK(!strcmp(sent,"95x42") && script_wait(host,500)==500);
    CHECK(!config_prepare_live(NAME("invalid.lua"),NULL,&current,&next,host,&replacement));
    CHECK(!replacement && script_queue(host,"blur",80,25));
    script_tick(host,&io);
    CHECK(!strcmp(sent,"95x42"));
    CHECK(script_shortcut(host,120,0));
    script_tick(host,&io);
    CHECK(!strcmp(sent,"> one\r\n> two "));
    CHECK(script_queue(host,"bell",80,25));
    script_tick(host,&io);
    CHECK(!script_shortcut(host,120,0));
    CHECK(script_queue(host,"promptStart",80,25));
    script_tick(host,&io);
    script_tick(host,&io);
    CHECK(window.readback.state==CLIP_REQUEST);
    window.readback.state=CLIP_DONE;
    window.readback.text=malloc(sizeof "中文 🦀");
    CHECK(window.readback.text);
    strcpy(window.readback.text,"中文 🦀");
    script_tick(host,&io);
    CHECK(window.readback.state==CLIP_REQUEST);
    window.readback.state=CLIP_DONE;
    io.visible=false;
    script_tick(host,&io);
    CHECK(!strcmp(sent,"denied") && window.readback.state==CLIP_IDLE);
    io.visible=true;
    CHECK(script_queue(host,"inputStart",80,25));
    for (int i=0;i<1000 && strcmp(sent,"two words");++i) {
        script_tick(host,&io);
#ifdef _WIN32
        Sleep(5);
#else
        nanosleep(&(struct timespec){0,5000000},NULL);
#endif
    }
    CHECK(!strcmp(sent,"two words"));
    CHECK(script_shortcut(host,119,0) && !script_shortcut(host,118,0));
    script_tick(host,&io);
    CHECK(!strcmp(sent,"command"));
    CHECK(script_queue(host,"focus",80,25));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_RELOAD);
    CHECK(script_wait(host,500)==500);
    CHECK(config_prepare_live(NAME("init.lua"),NULL,&current,&next,host,&replacement));
    script_close(host);
    CHECK(replacement && !script_shortcut(replacement,119,0));
    script_close(replacement);
    script_window_close(&window);
    return 0;
}
