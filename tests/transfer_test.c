#include "host.h"
#include "bell.h"
#include "core/frame_text.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#define CHILD "process_reload_test.exe"
#else
#define PATH(s) s
#define CHILD "./process_reload_test"
#endif

static int tiles(termole_vt *vt)
{
    const termole_frame *frame=NULL;
    if (termole_vt_frame(vt,&frame)!=TERMOLE_CORE_OK) return -1;
    int count=0;
    for (size_t i=0;i<(size_t)frame->rows*frame->columns;i++) {
        unsigned w,h;
        if (frame_tile(frame,i,&w,&h)) ++count;
    }
    return count;
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); goto done; } } while (0)
static bool capture(void *view,const char *data,size_t n)
{
    unsigned *counts=view;
    if (n!=1 || *data<'0' || *data>'3') return false;
    counts[*data-'0']++;
    return true;
}

static int pending_alerts(void)
{
    static startup_config cfg,next;
    script_host *old=NULL,*host=NULL;
    termole_vt *vt=NULL;
    unsigned counts[4]={0};
    const script_io io={.view=counts,.send=capture};
    const char events[]="\a\033]9;hello\a\033]133;A\a";
    int failed=1;
    FILE *file=fopen("alerts-next.lua","wb");
    CHECK(file);
    fputs("local t=require('termen') for i,name in ipairs({'bell','notification','promptStart','notificationClick'}) do "
          "t.on(name,function(s) s:send(tostring(i-1)) end) end return {window={columns=80,rows=24}}",file);
    CHECK(!fclose(file));
    CHECK(config_prepare_live(PATH("alerts-next.lua"),NULL,NULL,&cfg,NULL,&old));
    CHECK(termole_vt_create(40,10,&vt)==TERMOLE_CORE_OK);
    termole_vt_reset_shell_events(vt,1);
    CHECK(termole_vt_feed(vt,events,sizeof events-1)==TERMOLE_CORE_OK);
    CHECK(config_prepare_live(PATH("alerts-next.lua"),NULL,&cfg,&next,old,&host));
    script_close(old);
    old=NULL;
    script_bind(host,&next);
    termole_vt_reset_shell_events(vt,1);
    for (unsigned fresh=0;fresh<2;fresh++) {
        if (fresh) CHECK(termole_vt_feed(vt,events,sizeof events-1)==TERMOLE_CORE_OK);
        termole_shell_batch batch;
        termole_vt_take_shell_events(vt,&batch);
        bell_state bell={0};
        unsigned effects=alert_update(&bell,&next,&batch,false,1000);
        int choice=bell_filter(&bell,&next,&batch,effects,false,true,1000);
        CHECK(bell.next && bell.next_notification && choice==0);
        script_shell_events(host,&batch,40,10);
        for (int i=0;i<4;i++) script_tick(host,&io);
        CHECK(counts[0]==fresh && counts[1]==fresh && counts[2]==fresh && !counts[3]);
        if (script_owns_notification(&batch,choice))
            CHECK(script_notification_click(host,&batch.notifications[choice],40,10));
        script_tick(host,&io);
        CHECK(counts[3]==fresh && script_wait(host,1000)==1000);
    }
    failed=0;
done:
    script_close(old);
    script_close(host);
    if (vt) termole_vt_free(vt);
    remove("alerts-next.lua");
    return failed;
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"alerts")) return pending_alerts();
    static startup_config cfg,next;
    script_host *host=NULL,*replacement=NULL;
    termole_vt *vt=NULL;
    int failed=1;
    const script_io io={0};
    FILE *file=fopen("transfer.lua","wb");
    CHECK(file);
    fputs("local t=require('termen') local pipe "
          "t.on('ready',function() pipe=t.process.open({'" CHILD "','identity'}, {}, function() end) end) "
          "t.on('bell',function() if pipe:write('live',true) then t.set('scrollback.multiplier',17) end end) "
          "return {}",file);
    CHECK(!fclose(file));
    file=fopen("transfer-base.lua","wb");
    CHECK(file);
    fputs("return { tweak = { sixel = false } }",file);
    CHECK(!fclose(file));
    CHECK(config_prepare_live(PATH("transfer.lua"),NULL,NULL,&cfg,NULL,&host));
    script_bind(host,&cfg);
    CHECK(config_prepare_live(PATH("transfer-base.lua"),NULL,&cfg,&next,host,&replacement));
    CHECK(replacement && next.disable_sixel);
    script_close(replacement);
    replacement=NULL;
    next=cfg;
    CHECK(script_queue(host,"ready",40,10));
    script_tick(host,&io);
    CHECK(termole_vt_create(40,10,&vt)==TERMOLE_CORE_OK);
    CHECK(termole_vt_resize_grid(vt,40,10,8,16)==TERMOLE_CORE_OK);
    termole_document_state state={0};
    CHECK(config_lua_text("return { colors = { alpha = 0.75 } }",&next));
    vt_configure_graphics(vt,config_graphics(&next),0);
    CHECK(termole_vt_feed(vt,"\033[#P",4)==TERMOLE_CORE_OK);
    vt_configure_graphics(vt,config_graphics(&cfg),0);
    CHECK(termole_vt_feed(vt,"\033[#Q",4)==TERMOLE_CORE_OK);
    CHECK(termole_vt_document_state(vt,&state)==TERMOLE_CORE_OK &&
          state.colors.has_alpha && state.colors.background_alpha==0.75f);
    CHECK(termole_vt_feed(vt,"\033]111\a",6)==TERMOLE_CORE_OK);
    CHECK(termole_vt_document_state(vt,&state)==TERMOLE_CORE_OK && !state.colors.has_alpha);
    next=cfg;
    /* The C grid composites overlapping images. Advance to distinct tiles so
       a dropped first image or an interrupted second DCS is observable. */
    const char start[]="\033[?8452h\033P7q#2!6~\033\\\033P7q#2!6";
    CHECK(termole_vt_feed(vt,start,sizeof start-1)==TERMOLE_CORE_OK);
    CHECK(!config_prepare_live(PATH("transfer.lua"),NULL,&cfg,&next,host,&replacement));
    CHECK(!replacement && !next.disable_sixel && tiles(vt)==1);
    CHECK(!config_prepare_live(PATH("transfer-base.lua"),NULL,&cfg,&next,host,&replacement));
    CHECK(!replacement && !next.disable_sixel && tiles(vt)==1);
    CHECK(termole_vt_feed(vt,"~\033\\",3)==TERMOLE_CORE_OK && tiles(vt)==2);
    CHECK(script_queue(host,"bell",40,10));
    script_tick(host,&io);
    CHECK(script_take(host,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==17);
    failed=0;
done:
    script_close(replacement);
    script_close(host);
    if (vt) termole_vt_free(vt);
    remove("transfer.lua");
    remove("transfer-base.lua");
    return failed;
}
