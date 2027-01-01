#include "host.h"

#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#include "check.h"
static char sent[64];
static size_t used;

static bool capture(void *view,const char *data,size_t size)
{
    (void)view;
    if (size>=sizeof sent-used) return false;
    memcpy(sent+used,data,size);
    used+=size;
    return true;
}

int shared_script(int argc,char **argv)
{
    startup_config config={0},other={0},next;
    script_host *writer=NULL,*reader=NULL,*candidate=NULL,*isolated=NULL;
    script_window first={0},second={0};
    script_io io={.send=capture,.hosted=true,.window=&first};
    const script_io standalone={.send=capture};
    CHECK(config_prepare_live(PATH("shared-script.lua"),NULL,NULL,&config,NULL,&writer));
    script_bind(writer,&config);
    CHECK(config.scroll_multiplier==5 && !config.families[0] && !strcmp(config.shell,"pwsh.exe"));
    CHECK(script_queue(writer,"ready",80,24));
    script_tick(writer,&io);
    CHECK(!strcmp(sent,"written"));
    CHECK(script_queue(writer,"bell",80,24) && script_wait(writer,1000)==0);
    io.window=&second;
    CHECK(config_prepare_live(PATH("shared-script.lua"),NULL,NULL,&other,writer,&reader));
    CHECK(reader!=writer && script_wait(writer,1000)==0);
    script_bind(reader,&other);
    CHECK(!config_prepare_live(PATH("invalid-config.lua"),NULL,NULL,&other,reader,&candidate));
    CHECK(!config_prepare_live(PATH("shared-syntax-error.lua"),NULL,NULL,&other,reader,&candidate));
    CHECK(!config_prepare_live(PATH("shared-invalid.lua"),NULL,NULL,&other,reader,&candidate));
    CHECK(!other.has_title && other.scroll_multiplier==5 && !other.families[0]);
    CHECK(!candidate && script_wait(writer,1000)==0);
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
    CHECK(script_wait(writer,1000)==0);
    script_close(writer);
    script_window_close(&first);
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
    CHECK(config_prepare_live(PATH("shared-script.lua"),NULL,NULL,&config,NULL,&isolated));
    script_bind(isolated,&config);
    CHECK(script_queue(isolated,"focus",80,24));
    script_tick(isolated,&standalone);
    CHECK(!strcmp(sent,"writtenempty"));
    script_close(isolated);
    script_clear_server(0);
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_NONE && !strcmp(sent,"writtenemptyempty"));
    script_window_close(&second);
    script_close(reader);
    return 0;
}
