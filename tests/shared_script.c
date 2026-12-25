#include "modules.h"
#include <string.h>
#ifdef _WIN32
#define PATH(s) L##s
#else
#define PATH(s) s
#endif
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); return 1; } } while (0)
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

int main(void)
{
    startup_config config={0},other={0},next;
    script_host *writer=NULL,*reader=NULL,*candidate=NULL,*isolated=NULL;
    const script_io io={.send=capture};
    CHECK(script_load(PATH("shared-script.js"),&config,&writer));
    script_bind(writer,&config);
    CHECK(config.scroll_multiplier==5 && !config.families[0] && !strcmp(config.shell,"pwsh.exe"));
    CHECK(script_queue(writer,"ready",80,24));
    script_tick(writer,&io);
    CHECK(!strcmp(sent,"written"));
    JSContext *ctx=script_context(writer);
    JSRuntime *rt=JS_GetRuntime(ctx);
    const char job[]="Promise.resolve().then(()=>{throw Error('peer')});";
    JSValue pending=JS_Eval(ctx,job,sizeof job-1,"peer.js",JS_EVAL_TYPE_GLOBAL);
    CHECK(!JS_IsException(pending));
    JS_FreeValue(ctx,pending);
    CHECK(JS_IsJobPending(rt));
    CHECK(script_load_peer(writer,PATH("shared-script.js"),&other,&reader));
    CHECK(JS_GetRuntime(script_context(reader))==rt && JS_IsJobPending(rt));
    script_bind(reader,&other);
    CHECK(!script_load_peer(reader,PATH("invalid-config.js"),&other,&candidate));
    CHECK(!script_load_peer(reader,PATH("shared-syntax-error.js"),&other,&candidate));
    CHECK(!script_load_peer(reader,PATH("shared-invalid.js"),&other,&candidate));
    CHECK(!other.has_title && other.scroll_multiplier==5 && !other.families[0]);
    CHECK(!candidate && JS_IsJobPending(rt));
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
    CHECK(JS_IsJobPending(rt));
    script_close(writer);
    CHECK(!JS_IsJobPending(rt));
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_SETTINGS && next.scroll_multiplier==7);
    CHECK(script_load(PATH("shared-script.js"),&config,&isolated));
    script_bind(isolated,&config);
    CHECK(script_queue(isolated,"focus",80,24));
    script_tick(isolated,&io);
    CHECK(!strcmp(sent,"writtenempty"));
    script_close(isolated);
    script_clear_shared(reader);
    CHECK(script_queue(reader,"focus",80,24));
    script_tick(reader,&io);
    CHECK(script_take(reader,&next)==SCRIPT_NONE && !strcmp(sent,"writtenemptyempty"));
    script_close(reader);
    return 0;
}
