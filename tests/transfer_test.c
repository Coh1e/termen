#include "config.h"
#include "core/frame_text.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#define CHILD "process_reload_test.exe identity"
#else
#define PATH(s) s
#define CHILD "./process_reload_test identity"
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
int main(void)
{
    static startup_config cfg,next;
    script_host *host=NULL,*replacement=NULL;
    termole_vt *vt=NULL;
    int failed=1;
    const script_io io={0};
    FILE *file=fopen("transfer.js","wb");
    CHECK(file);
    fputs("let id; termole.on('ready',()=>{id=termole.run('" CHILD "',{pipe:true},()=>{});});"
          "termole.on('bell',()=>{if(termole.writeTask(id,'live',true))"
          "termole.set('scrollback.multiplier',17);});",file);
    CHECK(!fclose(file));
    file=fopen("transfer.toml","wb");
    CHECK(file);
    fputs("[tweak]\nsixel=false\n",file);
    CHECK(!fclose(file));
    CHECK(config_read_text("",&cfg) && script_load(PATH("transfer.js"),&cfg,&host));
    script_bind(host,&cfg);
    CHECK(config_prepare_live(PATH("transfer.toml"),NULL,NULL,&cfg,&next,host,&replacement));
    CHECK(!replacement && next.disable_sixel);
    next=cfg;
    CHECK(script_queue(host,"ready",40,10));
    script_tick(host,&io);
    CHECK(termole_vt_create(40,10,&vt)==TERMOLE_CORE_OK);
    CHECK(termole_vt_resize_grid(vt,40,10,8,16)==TERMOLE_CORE_OK);
    vt_configure_sixel(vt,config_sixel(&cfg),0);
    /* The C grid composites overlapping images. Advance to distinct tiles so
       a dropped first image or an interrupted second DCS is observable. */
    const char start[]="\033[?8452h\033P7q#2!6~\033\\\033P7q#2!6";
    CHECK(termole_vt_feed(vt,start,sizeof start-1)==TERMOLE_CORE_OK);
    CHECK(!config_prepare_live(PATH("transfer.toml"),NULL,NULL,&cfg,&next,host,&replacement));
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
    remove("transfer.js");
    remove("transfer.toml");
    return failed;
}
