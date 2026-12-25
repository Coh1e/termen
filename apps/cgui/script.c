#define _POSIX_C_SOURCE 200809L
#include "modules.h"
#include <quickjs.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

/* Runtime limits and evaluation lifetime follow the v0.1.1 C script host. */
static uint64_t now_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static int interrupt_eval(JSRuntime *runtime, void *opaque)
{
    (void)runtime;
    return now_ms() >= *(uint64_t *)opaque;
}

typedef struct listener {
    struct listener *next;
    int id;
    const char *event;
    JSValue callback;
} listener;

struct script_host {
    JSContext *ctx;
    uint64_t deadline;
    startup_config *config;
    const script_io *io;
    listener *listeners;
    int last_id;
};

static JSValue listen_event(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (argc!=2 || !JS_IsString(argv[0]) || !JS_IsFunction(ctx,argv[1]))
        return JS_ThrowTypeError(ctx,"expected event name and callback");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!name) return JS_EXCEPTION;
    const char *event=NULL;
    static const char *events[]={"ready","reload","focus","blur","resize"};
    for (size_t i=0;i<sizeof events/sizeof *events;++i)
        if (strlen(events[i])==length && !memcmp(events[i],name,length)) event=events[i];
    JS_FreeCString(ctx,name);
    if (!event) return JS_ThrowTypeError(ctx,"unknown event");
    if (host->last_id==INT32_MAX) return JS_ThrowRangeError(ctx,"listener IDs exhausted");
    listener *entry=js_malloc(ctx,sizeof *entry);
    if (!entry) return JS_EXCEPTION;
    *entry=(listener){NULL,++host->last_id,event,JS_DupValue(ctx,argv[1])};
    listener **tail=&host->listeners;
    while (*tail) tail=&(*tail)->next;
    *tail=entry;
    return JS_NewInt32(ctx,entry->id);
}

static JSValue unlisten(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    double id;
    if (argc!=1 || !JS_IsNumber(argv[0]) || JS_ToFloat64(ctx,&id,argv[0])<0 ||
        !(id>=1 && id<=INT32_MAX) || (int)id!=id)
        return JS_ThrowTypeError(ctx,"expected listener ID");
    for (listener **p=&host->listeners;*p;p=&(*p)->next) {
        listener *entry=*p;
        if (entry->id!=id) continue;
        *p=entry->next;
        JS_FreeValue(ctx,entry->callback);
        js_free(ctx,entry);
        break;
    }
    return JS_UNDEFINED;
}

static JSValue read_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"session not active");
    int source=SCRIPT_VISIBLE;
    if (argc) {
        if (argc>2 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected text source");
        const char *names[]={"visible","scrollback","selected","command-output"};
        size_t n;
        const char *name=JS_ToCStringLen(ctx,&n,argv[0]);
        if (!name) return JS_EXCEPTION;
        for (;source<4;++source)
            if (strlen(names[source])==n && !memcmp(names[source],name,n)) break;
        JS_FreeCString(ctx,name);
        if (source==4) return JS_ThrowTypeError(ctx,"unknown text source");
        if (argc==2) return JS_ThrowRangeError(ctx,"unknown session");
    }
    size_t size=0;
    char *bytes=host->io->read(host->io->view,source,&size);
    if (!bytes) {
        if (source==SCRIPT_OUTPUT || source==SCRIPT_SELECTED) return JS_NULL;
        return JS_ThrowInternalError(ctx,"cannot read terminal text");
    }
    JSValue result=JS_NewStringLen(ctx,bytes,size);
    host->io->release(bytes);
    return result;
}

static JSValue select_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int block)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"session not active");
    if (argc==1 || argc==5) return JS_ThrowRangeError(ctx,"unknown session");
    if (argc!=0 && argc!=4) return JS_ThrowTypeError(ctx,"expected x1, y1, x2, y2");
    int coords[4];
    for (int i=0;i<argc;++i) {
        double n;
        if (!JS_IsNumber(argv[i]) || JS_ToFloat64(ctx,&n,argv[i])<0 ||
            !(n>=0 && n<=65535) || (int)n!=n)
            return JS_ThrowRangeError(ctx,"invalid cell coordinate");
        coords[i]=(int)n;
    }
    if (!host->io->select(host->io->view,argc ? coords : NULL,block!=0))
        return JS_ThrowRangeError(ctx,"cannot select terminal cells");
    return JS_UNDEFINED;
}

static JSValue send_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"session not active");
    if (argc==2) return JS_ThrowRangeError(ctx,"unknown session");
    if (argc!=1) return JS_ThrowTypeError(ctx,"expected input data");
    size_t size=0;
    bool ok=false;
    if (JS_IsString(argv[0])) {
        const char *bytes=JS_ToCStringLen(ctx,&size,argv[0]);
        if (!bytes) return JS_EXCEPTION;
        // QuickJS encodes unpaired UTF-16 surrogates as WTF-8. Reject these
        // in strings while preserving arbitrary bytes in binary inputs.
        for (size_t i=0;i+2<size;++i) {
            if ((unsigned char)bytes[i]==0xed && (unsigned char)bytes[i+1]>=0xa0) {
                JS_FreeCString(ctx,bytes);
                return JS_ThrowTypeError(ctx,"invalid Unicode string");
            }
        }
        ok=!size || host->io->send(host->io->view,bytes,size);
        JS_FreeCString(ctx,bytes);
    } else {
        size_t offset=0,length=0;
        JSValue buffer=JS_GetTypedArrayBuffer(ctx,argv[0],&offset,&length,NULL);
        bool typed=!JS_IsException(buffer);
        if (!typed) {
            JS_FreeValue(ctx,JS_GetException(ctx));
            buffer=JS_DupValue(ctx,argv[0]);
        }
        uint8_t *bytes=JS_GetArrayBuffer(ctx,&size,buffer);
        if (!typed) length=size;
        if (bytes && offset<=size && length<=size-offset)
            ok=!length || host->io->send(host->io->view,(const char *)bytes+offset,length);
        JS_FreeValue(ctx,buffer);
        if (!bytes) return JS_EXCEPTION;
    }
    if (!ok) return JS_ThrowInternalError(ctx,"cannot queue terminal input");
    return JS_UNDEFINED;
}

static JSValue set_option(JSContext *ctx, JSValueConst receiver, int argc, JSValueConst *argv)
{
    (void)receiver;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->config) return JS_ThrowTypeError(ctx,"configuration is inactive");
    if (argc == 2 && JS_IsString(argv[0]) && JS_IsBool(argv[1])) {
        size_t length;
        const char *key = JS_ToCStringLen(ctx,&length,argv[0]);
        if (!key) return JS_EXCEPTION;
        bool blink = length == strlen("cursor.blink") && !strcmp(key,"cursor.blink");
        JS_FreeCString(ctx,key);
        if (!blink) return JS_ThrowTypeError(ctx,"unsupported boolean configuration option");
        startup_config *cfg = host->config;
        cfg->style.blink = JS_ToBool(ctx,argv[1]);
        return JS_UNDEFINED;
    }
    if (argc != 2 || !JS_IsString(argv[0]) || !JS_IsString(argv[1]))
        return JS_ThrowTypeError(ctx, "termole.set expects a string key and value");
    size_t n, m;
    const char *key = JS_ToCStringLen(ctx, &n, argv[0]);
    if (!key) return JS_EXCEPTION;
    const char *value = JS_ToCStringLen(ctx, &m, argv[1]);
    if (!value) {
        JS_FreeCString(ctx, key);
        return JS_EXCEPTION;
    }
    startup_config *config = host->config;
    startup_config next = *config;
    const char *section = !strncmp(key, "main.", 5) ? "main" :
                          !strncmp(key, "text-bindings.", 14) ? "text-bindings" :
                          !strncmp(key, "key-bindings.", 13) ? "key-bindings" :
                          !strncmp(key, "colors.", 7) ? "colors" : NULL;
    bool ok = section && strlen(key) == n && strlen(value) == m &&
              config_assign(&next, section, key + strlen(section) + 1, value);
    JS_FreeCString(ctx, key);
    JS_FreeCString(ctx, value);
    if (!ok) return JS_ThrowTypeError(ctx, "invalid or unsupported configuration option");
    *config = next;
    return JS_UNDEFINED;
}

static bool evaluate(JSContext *ctx, const char *source, size_t length, const char *name)
{
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue api = JS_NewObject(ctx);
    bool ok = !JS_IsException(api) && JS_SetPropertyStr(ctx, api, "set",
        JS_NewCFunction(ctx, set_option, "set", 2)) >= 0;
    if (ok) ok=JS_SetPropertyStr(ctx,api,"on",JS_NewCFunction(ctx,listen_event,"on",2))>=0 &&
        JS_SetPropertyStr(ctx,api,"off",JS_NewCFunction(ctx,unlisten,"off",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"text",JS_NewCFunction(ctx,read_text,"text",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"select",JS_NewCFunctionMagic(ctx,select_text,"select",4,JS_CFUNC_generic_magic,0))>=0 &&
        JS_SetPropertyStr(ctx,api,"selectBlock",JS_NewCFunctionMagic(ctx,select_text,"selectBlock",4,JS_CFUNC_generic_magic,1))>=0 &&
        JS_SetPropertyStr(ctx,api,"send",JS_NewCFunction(ctx,send_text,"send",1))>=0;
    if (ok) ok = JS_SetPropertyStr(ctx, global, "termole", api) >= 0;
    else JS_FreeValue(ctx, api);
    JS_FreeValue(ctx, global);
    if (!ok) return false;
    JSValue result = JS_Eval(ctx, source, length, name, JS_EVAL_TYPE_MODULE);
    JSContext *job_ctx = ctx;
    int pending = 0;
    if (!JS_IsException(result)) {
        while ((pending = JS_ExecutePendingJob(rt, &job_ctx)) > 0) {
            if (interrupt_eval(rt, JS_GetRuntimeOpaque(rt))) {
                fputs("termole: startup script timed out\n", stderr);
                JS_FreeValue(ctx, result);
                return false;
            }
        }
    }
    if (JS_IsException(result) || pending < 0 ||
        JS_PromiseState(ctx, result) == JS_PROMISE_REJECTED) {
        JSValue exception = pending < 0 ? JS_GetException(job_ctx) :
            JS_IsException(result) ? JS_GetException(ctx) : JS_PromiseResult(ctx, result);
        const char *message = JS_ToCString(ctx, exception);
        fprintf(stderr, "termole: startup script: %s\n", message ? message : "evaluation failed");
        if (message) JS_FreeCString(ctx, message);
        JS_FreeValue(ctx, exception);
        ok = false;
    } else if (JS_PromiseState(ctx, result) == JS_PROMISE_PENDING) {
        fputs("termole: unresolved startup promise\n", stderr);
        ok = false;
    }
    JS_FreeValue(ctx, result);
    return ok;
}

void script_close(script_host *host)
{
    if (!host) return;
    JSContext *ctx=host->ctx;
    JSRuntime *rt=JS_GetRuntime(ctx);
    while (host->listeners) {
        listener *entry=host->listeners;
        host->listeners=entry->next;
        JS_FreeValue(ctx,entry->callback);
        js_free(ctx,entry);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    free(host);
}

static void report_exception(JSContext *ctx,JSValue error)
{
    const char *message=JS_ToCString(ctx,error);
    fprintf(stderr,"termole: script callback: %s\n",message ? message : "failed");
    if (message) JS_FreeCString(ctx,message);
    JS_FreeValue(ctx,error);
}

void script_emit(script_host *host,const script_io *io,const char *event,int cols,int rows)
{
    if (!host || !host->listeners) return;
    JSContext *ctx=host->ctx;
    JSRuntime *rt=JS_GetRuntime(ctx);
    host->io=io;
    host->deadline=now_ms()+1000;
    // Callbacks may remove themselves and other listeners, or append new ones.
    int last=0,limit=host->last_id;
    while (last<limit && now_ms()<host->deadline) {
        listener *entry=host->listeners;
        while (entry && (entry->id<=last || strcmp(entry->event,event))) entry=entry->next;
        if (!entry || entry->id>limit) break;
        last=entry->id;
        JSValue callback=JS_DupValue(ctx,entry->callback);
        JSValue arg=JS_NewObject(ctx);
        JSValue result=JS_EXCEPTION;
        if (!JS_IsException(arg) &&
            JS_DefinePropertyValueStr(ctx,arg,"type",JS_NewString(ctx,event),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"cols",JS_NewInt32(ctx,cols),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"rows",JS_NewInt32(ctx,rows),JS_PROP_C_W_E)>=0)
            result=JS_Call(ctx,callback,JS_UNDEFINED,1,&arg);
        JS_FreeValue(ctx,arg);
        JS_FreeValue(ctx,callback);
        if (JS_IsException(result)) report_exception(ctx,JS_GetException(ctx));
        JSContext *job=ctx;
        while (now_ms()<host->deadline) {
            int pending=JS_ExecutePendingJob(rt,&job);
            if (!pending) break;
            if (pending<0) report_exception(job,JS_GetException(job));
        }
        if (!JS_IsException(result) && JS_PromiseState(ctx,result)==JS_PROMISE_REJECTED)
            report_exception(ctx,JS_PromiseResult(ctx,result));
        JS_FreeValue(ctx,result);
    }
    host->io=NULL;
}

bool config_script(const config_char *path, startup_config *out)
{
    return script_load(path,out,NULL);
}

bool script_load(const config_char *path, startup_config *out,script_host **keep)
{
    char *name = script_path(path);
    size_t length;
    char *source = name ? script_source(name, &length) : NULL;
    if (!source) {
        fputs("termole: unreadable, oversized or invalid script\n", stderr);
        free(name);
        return false;
    }
    JSRuntime *rt = JS_NewRuntime();
    if (!rt) { free(source); free(name); return false; }
    script_enable_imports(rt);
    JS_SetMemoryLimit(rt, 16 * 1024 * 1024);
    JS_SetMaxStackSize(rt, 256 * 1024);
    JSContext *ctx = JS_NewContext(rt);
    startup_config next = *out;
    script_host *host=ctx ? calloc(1,sizeof *host) : NULL;
    bool ok=false;
    if (host) {
        host->ctx=ctx;
        host->config=&next;
        host->deadline=now_ms()+1000;
        JS_SetContextOpaque(ctx,host);
        JS_SetRuntimeOpaque(rt,&host->deadline);
        JS_SetInterruptHandler(rt,interrupt_eval,&host->deadline);
        ok=evaluate(ctx,source,length,name);
        host->config=NULL;
        if (ok && keep) *keep=host;
        else script_close(host);
    } else {
        if (ctx) JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    free(name);
    free(source);
    if (ok) *out = next;
    return ok;
}
