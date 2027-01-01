#include "host.h"
#include <stdlib.h>
#include <string.h>
#include "check.h"

static char *read_snapshot(void *vt,enum script_text source,size_t *size)
{
    char *data=malloc(256);
    if (!data) return NULL;
    termole_core_status status=source==SCRIPT_SELECTED ? termole_vt_selected_text(vt,data,256,size) :
        source==SCRIPT_OUTPUT ? termole_vt_command_output(vt,data,256,size) :
        termole_vt_text_at(vt,source==SCRIPT_SCROLLBACK ? -1 : 0,data,256,size);
    if (status==TERMOLE_CORE_OK) return data;
    free(data);
    return NULL;
}

static bool alternate_metadata(void *view,script_info *out)
{
    (void)view;
    out->alternate=true;
    return true;
}

static bool unavailable(void *view,script_info *out)
{
    (void)view;
    (void)out;
    return false;
}

static bool metadata(void *view,script_info *out)
{
    (void)view;
    strcpy(out->title,"窗口");
    strcpy(out->directory,"file:///D:/demo");
    return true;
}

static char sent[256];
static size_t used;
static bool capture(void *vt,const char *bytes,size_t n)
{
    (void)vt;
    if (n>sizeof sent-used) return false;
    memcpy(sent+used,bytes,n);
    used+=n;
    return true;
}

static bool select_cells(void *vt,const int *coords,bool block)
{
    if (!coords) { termole_vt_clear_selection(vt); return true; }
    return termole_vt_select_range(vt,coords[1],coords[0],coords[3],coords[2],block)==TERMOLE_CORE_OK;
}

static int registry_test(void)
{
    startup_config cfg={0};
    script_host *host=NULL;
#ifdef _WIN32
    const config_char *path=L"session-registry.lua";
#else
    const config_char *path="session-registry.lua";
#endif
    CHECK(config_prepare_live(path,NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    script_window current={0},remote={.pipe=true},solo={0};
    script_io local={.send=capture,.info=alternate_metadata,.cols=20,.rows=2,
                     .hosted=true,.window=&current};
    script_io peer={.info=metadata,.cols=10,.rows=2,.hosted=true,.window=&remote};
    script_io independent={.send=capture,.info=metadata,.cols=20,.rows=2,.window=&solo};
    used=0;
    script_tick(NULL,&local);
    script_tick(NULL,&peer);
    initial_window_mode mode;
    CHECK(script_queue(host,"ready",20,2));
    script_tick(host,&local);
    CHECK(used==1 && sent[0]=='1');
    CHECK(script_window_take(&current,&mode) && mode==START_MAXIMIZED);
    CHECK(!script_window_take(&current,&mode));
    for (unsigned i=0;i<SCRIPT_MODE_LIMIT;i++) {
        CHECK(script_window_take(&remote,&mode));
        CHECK(mode==(i%2 ? START_WINDOWED : START_FULLSCREEN));
    }
    CHECK(!script_window_take(&remote,&mode));
    char *line=script_window_launch(&remote);
    CHECK(line && !strcmp(line,"echo ok"));
    free(line);
    CHECK(!script_window_launch(&remote) && !remote.request);
    peer.send=capture;
    CHECK(script_queue(host,"reload",10,2));
    script_tick(host,&peer);
    CHECK(used==3 && !memcmp(sent,"1ok",3));
    used=1;
    script_clear_server(remote.id);
    peer.info=unavailable;
    script_tick(NULL,&peer);
    CHECK(script_queue(host,"ready",20,2));
    script_tick(host,&local);
    CHECK(script_window_take(&remote,&mode) && mode==START_MAXIMIZED);
    script_window_close(&remote);
    peer.info=metadata;
    script_tick(NULL,&peer);
    CHECK(script_queue(host,"ready",20,2));
    script_tick(host,&local);
    CHECK(script_queue(host,"ready",20,2));
    script_tick(host,&independent);
    CHECK(used==4 && !memcmp(sent,"1234",4));
    CHECK(script_window_take(&solo,&mode) && mode==START_WINDOWED);
    CHECK(!script_window_take(&remote,&mode) && !script_window_take(&current,&mode));
    script_clear_server(0);
    script_window_close(&solo);
    script_window_close(&remote);
    script_window_close(&current);
    script_close(host);
    return 0;
}

int session_script(int argc,char **argv)
{
    startup_config cfg={0};
    script_host *host=NULL;
    termole_vt *vt=NULL;
#ifdef _WIN32
    const config_char *path=L"session-script.lua";
#else
    const config_char *path="session-script.lua";
#endif
    CHECK(config_prepare_live(path,NULL,NULL,&cfg,NULL,&host));
    CHECK(termole_vt_create(20,2,&vt)==TERMOLE_CORE_OK);
    const script_io io={vt,read_snapshot,free,capture,select_cells,false,metadata,20,2,true};
    const char text[]="history\r\nhello 世界\r\nlast";
    CHECK(termole_vt_feed(vt,text,sizeof text-1)==TERMOLE_CORE_OK);
    CHECK(script_queue(host,"ready",20,2));
    script_tick(host,&io);
    script_tick(host,&io);
    CHECK(script_wait(host,1000)==1000);
    CHECK(script_queue(host,"ready",20,2));
    script_io changed_io=io;
    changed_io.visible=false;
    changed_io.info=alternate_metadata;
    script_tick(host,&changed_io);
    const char result[]="\r\n\033]133;C\aresult\033]133;D\a";
    CHECK(termole_vt_feed(vt,result,sizeof result-1)==TERMOLE_CORE_OK);
    CHECK(script_queue(host,"reload",20,2));
    changed_io.info=unavailable;
    script_tick(host,&changed_io);
    termole_vt_reset_shell_events(vt,1);
    startup_config other={0};
    script_host *peer=NULL;
#ifdef _WIN32
    CHECK(config_prepare_live(L"notice-peer.lua",NULL,NULL,&other,NULL,&peer));
#else
    CHECK(config_prepare_live("notice-peer.lua",NULL,NULL,&other,NULL,&peer));
#endif
    const char notice[]="\033]99;f=5bel5YW3:t=am9i:s=aW5mbw==:d=0;标题\a\033]99;p=body;消息🦀\a";
    termole_shell_batch notices;
    CHECK(termole_vt_feed(vt,notice,sizeof notice-1)==TERMOLE_CORE_OK);
    termole_vt_take_shell_events(vt,&notices);
    script_shell_events(host,&notices,80,24);
    CHECK(script_wait(peer,1000)==1000);
    const char next[]="\033]777;notify;next;second\a";
    CHECK(termole_vt_feed(vt,next,sizeof next-1)==TERMOLE_CORE_OK);
    termole_vt_take_shell_events(vt,&notices);
    script_shell_events(peer,&notices,80,24);
    script_shell_events(host,&notices,80,24);
    memset(&notices,0,sizeof notices);
    script_tick(host,&io);
    script_tick(host,&io);
    script_tick(peer,&io);
    CHECK(script_wait(peer,1000)==1000);
    script_close(peer);
#ifdef _WIN32
    CHECK(config_prepare_live(L"notice-click.lua",NULL,NULL,&other,NULL,&peer));
#else
    CHECK(config_prepare_live("notice-click.lua",NULL,NULL,&other,NULL,&peer));
#endif
    script_bind(peer,&other);
    termole_notification clicked={.title="A",.body="B",.app_name="工具",.category="job,done",
        .labels="A&B\0打开🦀",.label_offsets={0,4},.button_count=2,.button=2};
    CHECK(script_notification_click(peer,&clicked,90,32));
    CHECK(script_notification_click(peer,&clicked,90,32));
    memset(&clicked,0,sizeof clicked);
    script_tick(peer,&io);
    startup_config changed;
    CHECK(script_take(peer,&changed)==SCRIPT_SETTINGS && !strcmp(changed.title,"clicked"));
    CHECK(script_notification_click(peer,&clicked,90,32) && script_wait(peer,1000)==1000);
    script_close(peer);
#ifdef _WIN32
    CHECK(config_prepare_live(L"notice-config.lua",NULL,NULL,&other,NULL,&peer));
#else
    CHECK(config_prepare_live("notice-config.lua",NULL,NULL,&other,NULL,&peer));
#endif
    script_bind(peer,&other);
    for (int i=0;i<3;++i) {
        CHECK(script_queue(peer,"focus",20,2));
        script_tick(peer,&io);
        CHECK(script_take(peer,&changed)==SCRIPT_SETTINGS);
        memset(&other,0,sizeof other);
        CHECK(!strcmp(changed.app_id,"Termen.Test") && !strcmp(changed.title,"updated"));
        CHECK(!strcmp(changed.notice_command,"notify.exe ${title} ${action-argument}"));
        CHECK(!strcmp(changed.notice_action,"--button ${action-label}"));
        CHECK(!strcmp(changed.notice_close,"close.exe ${id}"));
        other=changed;
    }
    script_close(peer);
    const char markers[]="\a\a\033]777;notify;标题;消息🦀\a\033]9;next;second\a"
                         "\033]133;A\a\033]133;B\a\033]133;C;cmdline_url=echo%20%E4%B8%AD\a"
                         "\033]133;C;cmdline=skip\a\033]133;D;;err=failure\a";
    CHECK(termole_vt_feed(vt,markers,sizeof markers-1)==TERMOLE_CORE_OK);
    termole_shell_batch batch;
    termole_vt_take_shell_events(vt,&batch);
    script_shell_events(host,&batch,80,24);
    memset(&batch,0,sizeof batch);
    batch.script_ring=1;
    script_shell_events(host,&batch,80,24); /* A second batch within the bell interval. */
    for (int i=0;i<7;++i) script_tick(host,&io);
    CHECK(script_wait(host,1000)==1000);
    CHECK(termole_vt_feed(vt,markers,sizeof markers-1)==TERMOLE_CORE_OK);
    termole_vt_take_shell_events(vt,&batch);
    script_shell_events(host,&batch,80,24);
    script_close(host);
    termole_vt_free(vt);
    const char expected[]="hello\0世界\r\0\xff\x80\033[A\x34\x12\x11\x22\x33\x44\x11\x22"
                          "🙂\xed\xa0\x80" "donelaterresult工具标题/消息🦀jobnext/secondpeer/secondpromptStartinputStartecho 中failurebell标题/消息🦀next/second";
    if (used!=sizeof expected-1 || memcmp(sent,expected,used)) {
        for (size_t i=0;i<used;++i) fprintf(stderr,"%02x ",(unsigned char)sent[i]);
        return 1;
    }
    return registry_test();
}
