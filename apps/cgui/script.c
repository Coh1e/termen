#define _POSIX_C_SOURCE 200809L
#include "common/diagnostic.h"
#include "modules.h"
#include "pipe_job.h"
#include "terminal_spawn.h"
#include "http_task.h"
#include <quickjs.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#include <pthread.h>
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
    char *command;
    unsigned key,mods;
    struct script_timer *resize;
} listener;

typedef struct script_timer {
    struct script_timer *next;
    uint64_t due;
    int id, period;
    JSValue callback;
    listener *owner;
    int cols,rows;
    termole_shell_event shell;
    bool notification;
} script_timer;

typedef struct rejection {
    struct rejection *next;
    JSValue promise;
} rejection;

typedef struct script_runtime {
    JSRuntime *rt;
    uint64_t deadline;
    unsigned hosts;
    JSValue shared;
} script_runtime;

typedef struct script_process {
    struct script_process *next;
    pipe_job *job;
    JSValue callback;
    int id;
    bool stream;
} script_process;

typedef struct script_http {
    struct script_http *next;
    http_task *request;
    JSValue callback;
    int id;
} script_http;

struct script_host {
    script_http *requests;
    script_process *processes;
    unsigned reserved_streams;
    int last_process;
    JSContext *ctx;
    char *entry;
    script_runtime *runtime;
    startup_config *config;
    const startup_config *current;
    startup_config *pending;
    bool dirty, allow_reload, requested, reload, rejected;
    bool evaluating_reload,reading_clipboard;
    JSValue clipboard_callbacks[2];
    const script_io *io;
    listener *listeners;
    script_timer *timers;
    rejection *failures;
    int last_id,queued;
    uint64_t next_bell;
};

int termole_context_job(JSContext *ctx,int discard);

JSContext *script_context(script_host *host)
{
    return host->ctx;
}

static void discard_jobs(JSContext *ctx)
{
    while (termole_context_job(ctx,1)>0) {}
}

void script_clear_shared(script_host *host)
{
    if (!host) return;
    JS_FreeValue(host->ctx,host->runtime->shared);
    host->runtime->shared=JS_UNDEFINED;
}

static JSValue server_value(JSContext *,JSValueConst *,uint32_t,bool);

static JSValue shared_value(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int write)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"shared state requires a callback");
    if (argc!=(write ? 2 : 1) || !JS_IsString(argv[0]))
        return JS_ThrowTypeError(ctx,"expected a string key");
    script_runtime *runtime=host->runtime;
    if (host->io->hosted && host->io->window && host->io->window->id)
        return server_value(ctx,argv,host->io->window->id,write);
    if (!write && JS_IsUndefined(runtime->shared)) return JS_UNDEFINED;
    JSAtom key=JS_ValueToAtom(ctx,argv[0]);
    if (!key) return JS_EXCEPTION;
    JSValue result=JS_UNDEFINED;
    if (write) {
        // Convert before replacing the previous snapshot. A failed stringify
        // must leave the old value available to the other contexts.
        JSValue json=JS_JSONStringify(ctx,argv[1],JS_UNDEFINED,JS_UNDEFINED);
        if (JS_IsException(json)) result=JS_EXCEPTION;
        else if (!JS_IsString(json)) {
            JS_FreeValue(ctx,json);
            result=JS_ThrowTypeError(ctx,"expected a JSON value");
        } else {
            if (JS_IsUndefined(runtime->shared)) {
                JSValue store=JS_NewObjectProto(ctx,JS_NULL);
                if (!JS_IsException(store)) runtime->shared=store;
            }
            if (JS_IsUndefined(runtime->shared)) {
                JS_FreeValue(ctx,json);
                result=JS_EXCEPTION;
            } else if (JS_SetProperty(ctx,runtime->shared,key,json)<0) result=JS_EXCEPTION;
        }
    } else {
        JSValue json=JS_GetProperty(ctx,runtime->shared,key);
        if (!JS_IsString(json)) result=json;
        else {
            size_t length;
            const char *bytes=JS_ToCStringLen(ctx,&length,json);
            result=bytes ? JS_ParseJSON(ctx,bytes,length,"<shared>") : JS_EXCEPTION;
            if (bytes) JS_FreeCString(ctx,bytes);
            JS_FreeValue(ctx,json);
        }
    }
    JS_FreeAtom(ctx,key);
    return result;
}

static void track_rejection(JSContext *ctx,JSValueConst promise,JSValueConst reason,
                            int handled,void *opaque)
{
    (void)reason;
    (void)opaque;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host) return;
    if (!handled) {
        rejection *item=js_malloc_rt(JS_GetRuntime(ctx),sizeof *item);
        if (!item) { host->rejected=true; return; }
        *item=(rejection){host->failures,JS_DupValue(ctx,promise)};
        host->failures=item;
        return;
    }
    for (rejection **slot=&host->failures;*slot;slot=&(*slot)->next) {
        rejection *item=*slot;
        if (JS_VALUE_GET_PTR(item->promise)!=JS_VALUE_GET_PTR(promise)) continue;
        *slot=item->next;
        JS_FreeValue(ctx,item->promise);
        js_free(ctx,item);
        return;
    }
}

static bool valid_string(const char *bytes,size_t length);

// QuickJS emits UTF-8 except for unpaired surrogates. Keep diagnostics on one
// line, reserving room for a complete scalar at the legacy 208-byte boundary.
static void diagnostic_text(char *out,size_t capacity,const char *text,size_t length)
{
    size_t used=0;
    if (text && valid_string(text,length)) {
        for (size_t i=0;i<length && used+4<=capacity;) {
            const unsigned char *p=(const unsigned char *)text+i;
            size_t width=p[0]<128 ? 1 : p[0]<224 ? 2 : p[0]<240 ? 3 : 4;
            if (width>length-i) break;
            if (p[0]<32 || p[0]==127 || (p[0]==0xc2 && p[1]<=0x9f) ||
                (p[0]==0xe2 && p[1]==0x80 && (p[2]==0xa8 || p[2]==0xa9))) {
                out[used++]=' ';
            } else {
                memcpy(out+used,p,width);
                used+=width;
            }
            i+=width;
        }
    }
    out[used]=0;
}

// Formatting an arbitrary thrown value must not call back into the script.
static void report_error(JSContext *ctx,JSValue error)
{
    JSValue message=JS_UNDEFINED;
    if (JS_IsString(error)) message=JS_DupValue(ctx,error);
    else if (JS_IsError(ctx,error)) {
        JSAtom key=JS_NewAtom(ctx,"message");
        JSPropertyDescriptor desc;
        int found=JS_GetOwnProperty(ctx,&desc,error,key);
        JS_FreeAtom(ctx,key);
        if (found>0) {
            message=desc.value;
            JS_FreeValue(ctx,desc.getter);
            JS_FreeValue(ctx,desc.setter);
        } else if (found<0) JS_FreeValue(ctx,JS_GetException(ctx));
    }
    size_t length=0;
    const char *text=JS_IsString(message) ? JS_ToCStringLen(ctx,&length,message) : NULL;
    if (!text && JS_IsString(message)) JS_FreeValue(ctx,JS_GetException(ctx));
    enum { limit=208-(sizeof("ScriptEvaluation: ")-1) };
    char clean[limit+1];
    diagnostic_text(clean,sizeof clean-1,text,length);
    script_host *host=JS_GetContextOpaque(ctx);
    if (host && host->evaluating_reload)
        app_log(APP_ERROR,"termen: reload failed (ScriptEvaluation%s%s)\n",*clean ? ": " : "",clean);
    else
        app_log(APP_ERROR,"termen: ScriptEvaluation%s%s\n",*clean ? ": " : "",clean);
    if (text) JS_FreeCString(ctx,text);
    JS_FreeValue(ctx,message);
    JS_FreeValue(ctx,error);
}

static bool check_rejections(script_host *host,bool report)
{
    bool ok=!host->failures && !host->rejected;
    host->rejected=false;
    while (host->failures) {
        rejection *item=host->failures;
        host->failures=item->next;
        if (report && !host->failures) report_error(host->ctx,JS_PromiseResult(host->ctx,item->promise));
        JS_FreeValue(host->ctx,item->promise);
        js_free(host->ctx,item);
    }
    return ok;
}

static void insert_timer(script_host *host,script_timer *timer)
{
    script_timer **slot=&host->timers;
    while (*slot && (*slot)->due<=timer->due) slot=&(*slot)->next;
    timer->next=*slot;
    *slot=timer;
}

static JSValue schedule_timer(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int repeat)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!argc || !JS_IsFunction(ctx,argv[0])) return JS_ThrowTypeError(ctx,"expected callback");
    double ms=0;
    if (argc>1 && (!JS_IsNumber(argv[1]) || JS_ToFloat64(ctx,&ms,argv[1])<0 ||
                   !(ms>=0 && ms<=INT32_MAX))) return JS_ThrowRangeError(ctx,"invalid delay");
    if (host->last_id==INT32_MAX) return JS_ThrowRangeError(ctx,"timer IDs exhausted");
    script_timer *timer=js_malloc(ctx,sizeof *timer);
    if (!timer) return JS_EXCEPTION;
    int delay=(int)ms;
    *timer=(script_timer){NULL,now_ms()+delay,++host->last_id,repeat ? (delay ? delay : 1) : 0,
                          JS_DupValue(ctx,argv[0])};
    insert_timer(host,timer);
    return JS_NewInt32(ctx,timer->id);
}

static JSValue cancel_timer(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    double id;
    if (!argc || !JS_IsNumber(argv[0]) || JS_ToFloat64(ctx,&id,argv[0])<0 ||
        !(id>=1 && id<=INT32_MAX) || (int)id!=id) return JS_UNDEFINED;
    for (script_timer **slot=&host->timers;*slot;slot=&(*slot)->next) {
        script_timer *timer=*slot;
        if (timer->owner || timer->id!=id) continue;
        *slot=timer->next;
        JS_FreeValue(ctx,timer->callback);
        js_free(ctx,timer);
        break;
    }
    return JS_UNDEFINED;
}

static JSValue request_reload(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    (void)argv;
    script_host *host=JS_GetContextOpaque(ctx);
    if (argc || !host->allow_reload) return JS_ThrowTypeError(ctx,"reload requires a non-reload callback");
    host->requested=true;
    return JS_UNDEFINED;
}

void script_bind(script_host *host,const startup_config *current)
{
    if (host) host->current=current;
}

#ifdef _WIN32
unsigned script_stream_handles(script_host *host,void **handles)
{
    unsigned count=0;
    if (host) for (script_process *p=host->processes;p;p=p->next)
        if (p->stream && !JS_IsUndefined(p->callback)) handles[count++]=stream_event(p->job);
    return count;
}

unsigned script_http_handles(script_host *host,void **handles)
{
    unsigned count=0;
    if (host) for (script_http *r=host->requests;r;r=r->next)
        handles[count++]=http_event(r->request);
    return count;
}
#endif

int script_wait(script_host *host,int maximum)
{
    if (!host) return maximum;
    if (host->pending || host->reload) return 0;
    if (host->reading_clipboard && maximum>16) maximum=16;
    for (script_http *r=host->requests;r;r=r->next)
        if (http_poll(r->request)) return 0;
#ifndef _WIN32
    if (host->requests && maximum>16) maximum=16;
#endif
    for (script_process *p=host->processes;p;p=p->next) {
        if (JS_IsUndefined(p->callback)) continue;
#ifdef _WIN32
        if (p->stream) {
            if (WaitForSingleObject(stream_event(p->job),0)==WAIT_OBJECT_0) return 0;
            continue;
        }
#endif
        if (maximum>5) maximum=5;
    }
    if (!host->timers) return maximum;
    uint64_t now=now_ms();
    if (host->timers->due<=now) return 0;
    uint64_t remaining=host->timers->due-now;
    return remaining<(uint64_t)maximum ? (int)remaining : maximum;
}

enum script_update script_take(script_host *host,startup_config *next)
{
    if (!host) return SCRIPT_NONE;
    if (host->reload) {
        host->reload=false;
        return SCRIPT_RELOAD;
    }
    if (!host->pending) return SCRIPT_NONE;
    *next=*host->pending;
    free(host->pending);
    host->pending=NULL;
    return SCRIPT_SETTINGS;
}

enum { LISTEN_EVENT, LISTEN_COMMAND, LISTEN_CHORD, QUEUE_LIMIT=1024 };

static bool valid_string(const char *bytes,size_t length)
{
    // QuickJS encodes lone UTF-16 surrogates as WTF-8.
    for (size_t i=0;i+2<length;++i)
        if ((unsigned char)bytes[i]==0xed && (unsigned char)bytes[i+1]>=0xa0) return false;
    return true;
}

static JSValue read_file(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int text)
{
    (void)self;
    if (argc!=1 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected a file path");
    script_host *host=JS_GetContextOpaque(ctx);
    size_t length;
    const char *path=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!path) return JS_EXCEPTION;
    JSValue value=length && length==strlen(path) && valid_string(path,length) ?
        script_read_file(ctx,host->entry,path,text!=0) : JS_ThrowTypeError(ctx,"invalid file path");
    JS_FreeCString(ctx,path);
    return value;
}

static bool taken(const startup_config *cfg,unsigned key,unsigned mods)
{
    if (!cfg) return false;
    const termole_shortcuts *keys=&cfg->shortcuts;
    if (termole_bound_action(keys,key,mods)) return true;
    for (unsigned i=0;i<keys->count;++i)
        if (keys->text[i].key==key && keys->text[i].mods==mods) return true;
    return false;
}

static bool validate_script_keys(script_host *host,const startup_config *cfg)
{
    for (listener *p=host->listeners;p;p=p->next) {
        if (p->key && taken(cfg,p->key,p->mods)) {
            app_log(APP_ERROR,"termen: conflicting script shortcut\n");
            return false;
        }
    }
    return true;
}

static listener *find_command(script_host *host,const char *name,size_t length)
{
    for (listener *p=host->listeners;p;p=p->next)
        if (p->command && strlen(p->command)==length && !memcmp(p->command,name,length)) return p;
    return NULL;
}

static JSValue execute_command(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if (!argc || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected command name");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!name) return JS_EXCEPTION;
    listener *entry=find_command(JS_GetContextOpaque(ctx),name,length);
    JS_FreeCString(ctx,name);
    if (!entry) return JS_ThrowTypeError(ctx,"unknown command");
    JSValue callback=JS_DupValue(ctx,entry->callback);
    JSValue result=JS_Call(ctx,callback,JS_UNDEFINED,argc-1,argv+1);
    JS_FreeValue(ctx,callback);
    return result;
}

static JSValue register_listener(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int kind)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (argc!=2 || !JS_IsString(argv[0]) || !JS_IsFunction(ctx,argv[1]))
        return JS_ThrowTypeError(ctx,"expected name and callback");
    if (host->last_id==INT32_MAX) return JS_ThrowRangeError(ctx,"listener IDs exhausted");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!name) return JS_EXCEPTION;
    const char *error=NULL,*event=NULL;
    unsigned key=0,mods=0;
    int matches=0;
    if (kind==LISTEN_CHORD) {
        if (!config_chord(name,length,&key,&mods)) error="invalid shortcut";
        else if (host->io && (taken(host->current,key,mods) || taken(host->pending,key,mods) ||
                             taken(host->config,key,mods))) error="shortcut already assigned";
    } else if (kind==LISTEN_COMMAND) {
        if (!length || !valid_string(name,length)) error="invalid command name";
        for (size_t i=0;i<length;++i)
            if ((unsigned char)name[i]<=32 || name[i]==127) error="invalid command name";
        if (find_command(host,name,length)) error="duplicate command";
    } else {
        static const char *events[]={"ready","reload","focus","blur","resize","bell","notification","notificationClick","promptStart","inputStart","commandStart","commandEnd"};
        for (size_t i=0;i<sizeof events/sizeof *events;++i)
            if (strlen(events[i])==length && !memcmp(events[i],name,length)) event=events[i];
        if (!event) error="unknown event";
    }
    listener **tail=&host->listeners;
    while (*tail) {
        if (key && (*tail)->key==key && (*tail)->mods==mods) error="duplicate shortcut";
        if (event && (*tail)->event==event) ++matches;
        tail=&(*tail)->next;
    }
    if (error || matches>=QUEUE_LIMIT) {
        JS_FreeCString(ctx,name);
        if (error) return JS_ThrowTypeError(ctx,"%s",error);
        return JS_ThrowRangeError(ctx,"too many listeners for one event");
    }
    listener *entry=js_mallocz(ctx,sizeof *entry);
    if (entry && kind==LISTEN_COMMAND) {
        entry->command=js_strndup(ctx,name,length);
        if (!entry->command) { js_free(ctx,entry); entry=NULL; }
    }
    JS_FreeCString(ctx,name);
    if (!entry) return JS_EXCEPTION;
    entry->id=++host->last_id;
    entry->event=event;
    entry->key=key;
    entry->mods=mods;
    entry->callback=JS_DupValue(ctx,argv[1]);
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
        script_timer **slot=&host->timers;
        while (*slot) {
            script_timer *task=*slot;
            if (task->owner!=entry) { slot=&task->next; continue; }
            *slot=task->next;
            --host->queued;
            JS_FreeValue(ctx,task->callback);
            js_free(ctx,task);
        }
        JS_FreeValue(ctx,entry->callback);
        js_free(ctx,entry->command);
        js_free(ctx,entry);
        break;
    }
    return JS_UNDEFINED;
}

static bool session_field(JSContext *ctx,JSValueConst obj,const char *name,JSValue value)
{
    // Build a data snapshot without invoking setters on Object.prototype.
    return !JS_IsException(value) && JS_DefinePropertyValueStr(ctx,obj,name,value,JS_PROP_C_W_E)>0;
}

// One server per process. Only hosted windows join the shared list.
// Never expose a view or QuickJS value to a different window thread.
#ifdef _WIN32
static SRWLOCK registry_lock=SRWLOCK_INIT;
static void lock_windows(void) { AcquireSRWLockExclusive(&registry_lock); }
static void unlock_windows(void) { ReleaseSRWLockExclusive(&registry_lock); }
#else
static pthread_mutex_t registry_lock=PTHREAD_MUTEX_INITIALIZER;
static void lock_windows(void) { pthread_mutex_lock(&registry_lock); }
static void unlock_windows(void) { pthread_mutex_unlock(&registry_lock); }
#endif
/* Waiters also wake on an incoming request so two owners may call each
   other without either entering another QuickJS callback. */
#ifdef _WIN32
static CONDITION_VARIABLE request_changed=CONDITION_VARIABLE_INIT;
static void notify_requests(void) { WakeAllConditionVariable(&request_changed); }
static void wait_request(unsigned ms)
{
    SleepConditionVariableSRW(&request_changed,&registry_lock,ms,0);
}
#else
static pthread_cond_t request_changed=PTHREAD_COND_INITIALIZER;
static void notify_requests(void) { pthread_cond_broadcast(&request_changed); }
static void wait_request(unsigned ms)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME,&until);
    until.tv_nsec+=(long)ms*1000000;
    if (until.tv_nsec>=1000000000) { ++until.tv_sec; until.tv_nsec-=1000000000; }
    pthread_cond_timedwait(&request_changed,&registry_lock,&until);
}
#endif

// Only byte snapshots cross runtime boundaries. No QuickJS calls (including
// toJSON, which may re-enter sharedSet) are made while holding the lock.
typedef struct shared_entry {
    struct shared_entry *next;
    uint32_t owner;
    size_t key_size, size;
    char bytes[];
} shared_entry;

enum { SHARED_BUCKETS=256, SHARED_LIMIT=16*1024*1024 };
static shared_entry *shared_table[SHARED_BUCKETS];
static size_t shared_used;

void script_clear_server(uint32_t owner)
{
    lock_windows();
    for (unsigned i=0;i<SHARED_BUCKETS;++i) {
        shared_entry **slot=&shared_table[i];
        while (*slot) {
            shared_entry *item=*slot;
            if (owner && item->owner!=owner) { slot=&item->next; continue; }
            *slot=item->next;
            shared_used-=item->size;
            free(item);
        }
    }
    unlock_windows();
}

static JSValue server_value(JSContext *ctx,JSValueConst *argv,uint32_t owner,bool write)
{
    size_t n=0,len=0;
    JSValue json=JS_UNDEFINED;
    if (write) {
        json=JS_JSONStringify(ctx,argv[1],JS_UNDEFINED,JS_UNDEFINED);
        if (JS_IsException(json)) return JS_EXCEPTION;
        if (!JS_IsString(json)) {
            JS_FreeValue(ctx,json);
            return JS_ThrowTypeError(ctx,"expected a JSON value");
        }
    }
    const char *key=JS_ToCStringLen2(ctx,&n,argv[0],1);
    const char *value=key && write ? JS_ToCStringLen(ctx,&len,json) : NULL;
    JS_FreeValue(ctx,json);
    JSValue result=JS_UNDEFINED;
    if (!key || (write && !value)) result=JS_EXCEPTION;
    else {
        uint32_t hash=2166136261u;
        for (size_t i=0;i<n;++i) hash=(hash^(unsigned char)key[i])*16777619u;
        shared_entry **slot=&shared_table[hash%SHARED_BUCKETS];
        char *copy=NULL;
        bool failed=false;
        lock_windows();
        while (*slot && ((*slot)->key_size!=n || memcmp((*slot)->bytes,key,n)))
            slot=&(*slot)->next;
        shared_entry *old=*slot;
        if (write) {
            size_t base=shared_used-(old ? old->size : 0);
            size_t size=sizeof(shared_entry)+n+len+1;
            shared_entry *item=size<=SHARED_LIMIT-base ? malloc(size) : NULL;
            if (!item) failed=true;
            else {
                *item=(shared_entry){old ? old->next : NULL,owner,n,size};
                memcpy(item->bytes,key,n);
                memcpy(item->bytes+n,value,len+1);
                *slot=item;
                shared_used=base+size;
                free(old);
            }
        } else if (old) {
            len=old->size-sizeof(*old)-n-1;
            copy=malloc(len+1);
            if (copy) memcpy(copy,old->bytes+n,len+1);
            else failed=true;
        }
        unlock_windows();
        if (failed) result=JS_ThrowOutOfMemory(ctx);
        else if (copy) {
            result=JS_ParseJSON(ctx,copy,len,"<shared>");
            free(copy);
        }
    }
    if (value) JS_FreeCString(ctx,value);
    if (key) JS_FreeCString(ctx,key);
    return result;
}

static script_window *windows;
static uint32_t next_window=1;

static JSValue clipboard_read(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argv;
    if (argc) return JS_ThrowTypeError(ctx,"clipboardRead takes no arguments");
    script_host *host=JS_GetContextOpaque(ctx);
    const script_io *io=host->io;
    script_window *w=io && io->visible ? io->window : NULL;
    JSValue callbacks[2];
    JSValue promise=JS_NewPromiseCapability(ctx,callbacks);
    if (JS_IsException(promise)) return promise;
    if (!w || !w->clipboard_write || host->reading_clipboard || w->readback.state!=CLIP_IDLE) {
        JSValue reason=JS_NewString(ctx,"clipboard read unavailable");
        JS_FreeValue(ctx,JS_Call(ctx,callbacks[1],JS_UNDEFINED,1,&reason));
        JS_FreeValue(ctx,reason);
        JS_FreeValue(ctx,callbacks[0]);
        JS_FreeValue(ctx,callbacks[1]);
    } else {
        host->reading_clipboard=true;
        memcpy(host->clipboard_callbacks,callbacks,sizeof callbacks);
        w->readback.state=CLIP_REQUEST;
    }
    return promise;
}

static JSValue clipboard_write(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    const script_io *io=((script_host *)JS_GetContextOpaque(ctx))->io;
    if (argc!=1 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"clipboardWrite requires one string");
    size_t size;
    const char *text=JS_ToCStringLen(ctx,&size,argv[0]);
    if (!text) return JS_EXCEPTION;
    if (size>65536 || memchr(text,0,size)) {
        JS_FreeCString(ctx,text);
        return JS_ThrowTypeError(ctx,"invalid clipboard text");
    }
    script_window *window=io && io->visible ? io->window : NULL;
    bool ok=window && window->clipboard_write && window->clipboard_write(window->clipboard_context,text,size);
    JS_FreeCString(ctx,text);
    return ok ? JS_UNDEFINED : JS_ThrowInternalError(ctx,"clipboard write denied or unavailable");
}

static bool read_info(const script_io *io,script_info *out)
{
    *out=(script_info){.cols=io->cols,.rows=io->rows,.visible=io->visible};
    return io->info && io->info(io->view,out);
}

static void publish_window(const script_io *io)
{
    script_window *w=io->window;
    if (!io->hosted) {
        w->id=1;
        return;
    }
    script_info snapshot;
    bool valid=read_info(io,&snapshot);
    lock_windows();
    if (!w->id && next_window) {
        w->id=next_window++;
        w->hosted=true;
        w->next=windows;
        windows=w;
    }
    w->valid=valid;
    w->snapshot=snapshot;
    unlock_windows();
}

void script_window_close(script_window *w)
{
    if (!w) return;
    free(w->readback.text);
    if (w->hosted) {
        lock_windows();
        script_window **p=&windows;
        while (*p && *p!=w) p=&(*p)->next;
        if (*p) *p=w->next;
        if (w->request) notify_requests();
#ifdef _WIN32
        while (w->readers) wait_request(250);
#endif
        unlock_windows();
    }
    free(w->launch);
    *w=(script_window){0};
}

bool script_window_take(script_window *w,initial_window_mode *mode)
{
    if (!w->id) return false;
    if (w->hosted) lock_windows();
    bool pending=w->count!=0;
    if (pending) {
        *mode=w->modes[0];
        --w->count;
        memmove(w->modes,w->modes+1,w->count*sizeof(*mode));
    }
    if (w->hosted) unlock_windows();
    return pending;
}

static script_window *lookup_window(script_window *current,uint32_t id)
{
    if (current->id==id) return current;
    if (current->hosted)
        for (script_window *p=windows;p;p=p->next)
            if (p->id==id) return p;
    return NULL;
}

static uint32_t session_id(JSContext *ctx,JSValueConst arg)
{
    double id;
    if (!JS_IsNumber(arg) || JS_ToFloat64(ctx,&id,arg)<0 ||
        !(id>=1 && id<=UINT32_MAX) || id!=(uint32_t)id) return 0;
    return (uint32_t)id;
}

/* Host callbacks access thread-local sessions and GUI state. Execute them on
   the owner thread. Only the waiting caller owns the request and its buffers. */
typedef struct script_request {
    enum { PEER_READ, PEER_SEND, PEER_SELECT } action;
    int source;
    const char *input;
    size_t size;
    const int *coords;
    bool block,started,done,ok;
    const char *failure;
    char *output;
    void (*release)(void *);
} script_request;

static void service_request(const script_io *io)
{
    script_window *w=io->window;
    if (!w || !w->hosted) return;
    lock_windows();
    script_request *r=w->request;
    if (r) {
        w->request=NULL;
        r->started=true;
    }
    unlock_windows();
    if (!r) return;
    bool ok=false;
    switch (r->action) {
    case PEER_READ:
        if (io->read && io->release) {
            r->output=io->read(io->view,r->source,&r->size);
            r->release=io->release;
            ok=true;
        }
        break;
    case PEER_SEND:
        ok=io->send && (!r->size || io->send(io->view,r->input,r->size));
        break;
    case PEER_SELECT:
        ok=io->select && io->select(io->view,r->coords,r->block);
        break;
    }
    lock_windows();
    r->ok=ok;
    r->done=true;
    notify_requests();
    unlock_windows();
}

static void wake_owner(script_window *w)
{
#ifdef _WIN32
    /* A scriptless window may be blocked in GetMessage, including after
       its child has exited. Do not depend on a timer to run the next tick. */
    if (w->wake_window) PostMessageW((HWND)w->wake_window,WM_NULL,0,0);
#else
    (void)w;
#endif
}

static bool request_peer(const script_io *io,uint32_t id,script_request *r)
{
    script_window *w=io->window;
    if (!w || !w->hosted || !id) return false;
    uint64_t until=now_ms()+250;
    lock_windows();
    script_window *other=lookup_window(w,id);
    if (!other || other->request || other->closing) {
        r->failure=!other ? "unknown" : other->closing ? "closing" : "busy";
        unlock_windows();
        return false;
    }
#ifdef _WIN32
    /* The VT text API synchronizes with the reader thread. Use the latest
       published viewport offset without waiting on an activating window.
       Closing unlinks the endpoint before waiting for these readers. */
    if (r->action==PEER_READ && r->source==SCRIPT_VISIBLE && other->visible_text && other->valid) {
        int offset=other->snapshot.scroll_offset;
        ++other->readers;
        unlock_windows();
        r->output=other->visible_text(other->session,offset,&r->size);
        r->release=io->release;
        lock_windows();
        if (!--other->readers) notify_requests();
        unlock_windows();
        return r->output!=NULL;
    }
#endif
    other->request=r;
    wake_owner(other);
    notify_requests();
    for (;;) {
        if (r->done) break;
        uint64_t now=now_ms();
        if (!r->started) {
            /* Look up the ID anew. The peer can have exited since enqueue. */
            other=lookup_window(w,id);
            if (!other || other->request!=r) { r->failure="closed"; break; }
            if (now>=until) {
                other->request=NULL;
                r->failure="timed out";
                break;
            }
        }
        if (w->request) {
            unlock_windows();
            service_request(io);
            lock_windows();
        } else {
            /* Once the owner has taken the request its non-script callback
               finishes before the caller's stack storage can go away. */
            wait_request(r->started ? 250 : (unsigned)(until-now));
        }
    }
    unlock_windows();
    return r->done && r->ok;
}

static JSValue open_session(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    const script_io *io=((script_host *)JS_GetContextOpaque(ctx))->io;
    if (!io || !io->window || argc>2) return JS_ThrowTypeError(ctx,"expected optional command and session id");
    uint32_t id=argc==2 ? session_id(ctx,argv[1]) : io->window->id;
    size_t size=0;
    const char *command=NULL;
    if (argc && !JS_IsNull(argv[0])) {
        if (!JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected command or null");
        command=JS_ToCStringLen(ctx,&size,argv[0]);
        if (!command) return JS_EXCEPTION;
        if (size>=sizeof(((startup_config *)0)->shell) || strlen(command)!=size ||
            !command[strspn(command," \r\n\t")] || !valid_string(command,size)) {
            JS_FreeCString(ctx,command);
            return JS_ThrowTypeError(ctx,"invalid command line");
        }
    }
    char *line=malloc(size+1);
    if (line) memcpy(line,command ? command : "",size+1);
    if (command) JS_FreeCString(ctx,command);
    if (!line) return JS_ThrowOutOfMemory(ctx);
    lock_windows();
    script_window *target=id ? lookup_window(io->window,id) : NULL;
    bool ok=target && !target->closing && !target->launch;
    if (ok) { target->launch=line; wake_owner(target); }
    unlock_windows();
    if (ok) return JS_UNDEFINED;
    free(line);
    return JS_ThrowRangeError(ctx,"unknown or busy session");
}

char *script_window_launch(script_window *window)
{
    lock_windows();
    char *line=window->launch;
    window->launch=NULL;
    unlock_windows();
    return line;
}

static JSValue close_session(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    const script_io *io=((script_host *)JS_GetContextOpaque(ctx))->io;
    if (!io || !io->window || argc!=1) return JS_ThrowTypeError(ctx,"expected session id");
    uint32_t id=session_id(ctx,argv[0]);
    lock_windows();
    script_window *target=id ? lookup_window(io->window,id) : NULL;
    bool ok=target && !target->closing;
    if (ok) { target->closing=true; wake_owner(target); }
    unlock_windows();
    return ok ? JS_UNDEFINED : JS_ThrowRangeError(ctx,"unknown or closing session");
}

bool script_window_closing(script_window *window)
{
    lock_windows();
    bool closing=window->closing;
    unlock_windows();
    return closing;
}

static JSValue list_sessions(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self; (void)argv;
    const script_io *io=((script_host *)JS_GetContextOpaque(ctx))->io;
    if (!io || !io->window || !io->window->id) return JS_ThrowTypeError(ctx,"session not active");
    if (argc) return JS_ThrowTypeError(ctx,"expected no arguments");
    typedef struct { uint32_t id; bool pipe; } entry;
    script_window *w=io->window;
    entry local={w->id,w->pipe},*entries=&local;
    size_t count=1;
    if (w->hosted) {
        lock_windows();
        count=0;
        for (script_window *p=windows;p;p=p->next) ++count;
        entries=calloc(count,sizeof(*entries));
        size_t i=0;
        if (entries)
            for (script_window *p=windows;p;p=p->next)
                entries[i++]=(entry){p->id,p->pipe};
        unlock_windows();
        if (!entries) return JS_ThrowOutOfMemory(ctx);
    }
    JSValue result=JS_NewArray(ctx);
    if (!JS_IsException(result)) for (size_t i=0;i<count;i++) {
        JSValue item=JS_NewObject(ctx);
        if (JS_IsException(item) ||
            !session_field(ctx,item,"id",JS_NewUint32(ctx,entries[i].id)) ||
            !session_field(ctx,item,"current",JS_NewBool(ctx,entries[i].id==w->id)) ||
            !session_field(ctx,item,"pipe",JS_NewBool(ctx,entries[i].pipe))) {
            JS_FreeValue(ctx,item);
        } else if (JS_DefinePropertyValueUint32(ctx,result,(uint32_t)i,item,JS_PROP_C_W_E)>0) continue;
        JS_FreeValue(ctx,result);
        result=JS_EXCEPTION;
        break;
    }
    if (entries!=&local) free(entries);
    return result;
}

static JSValue set_window_mode(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    const script_io *io=((script_host *)JS_GetContextOpaque(ctx))->io;
    if (!io || !io->window || !io->window->id) return JS_ThrowTypeError(ctx,"session not active");
    if ((argc!=1 && argc!=2) || !JS_IsString(argv[0]))
        return JS_ThrowTypeError(ctx,"expected mode and optional session id");
    size_t length;
    const char *name=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!name) return JS_EXCEPTION;
    int mode=-1;
    if (length==8 && !memcmp(name,"windowed",8)) mode=START_WINDOWED;
    if (length==9 && !memcmp(name,"maximized",9)) mode=START_MAXIMIZED;
    if (length==10 && !memcmp(name,"fullscreen",10)) mode=START_FULLSCREEN;
    JS_FreeCString(ctx,name);
    if (mode<0) return JS_ThrowRangeError(ctx,"unknown window mode");
    uint32_t id=argc==2 ? session_id(ctx,argv[1]) : io->window->id;
    lock_windows();
    script_window *target=lookup_window(io->window,id);
    bool found=target!=NULL;
    bool full=found && target->count==SCRIPT_MODE_LIMIT;
    if (found && !full) {
        target->modes[target->count++]=(initial_window_mode)mode;
        wake_owner(target);
    }
    unlock_windows();
    if (!found) return JS_ThrowTypeError(ctx,"expected an active session id");
    if (full) return JS_ThrowInternalError(ctx,"window command queue full");
    return JS_UNDEFINED;
}

static JSValue session_info(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    const script_io *io=host->io;
    if (!io || !io->info) return JS_ThrowTypeError(ctx,"session not active");
    uint32_t current=io->window ? io->window->id : 1;
    uint32_t id=argc ? session_id(ctx,argv[0]) : current;
    if (!id || argc>1) return JS_ThrowTypeError(ctx,"expected an active session id");
    script_info data;
    bool valid;
    if (id==current) valid=read_info(io,&data);
    else {
        lock_windows();
        script_window *target=io->window ? lookup_window(io->window,id) : NULL;
        bool found=target!=NULL;
        valid=found && target->valid;
        if (valid) data=target->snapshot;
        unlock_windows();
        if (!found) return JS_ThrowTypeError(ctx,"expected an active session id");
    }
    if (!valid) return JS_ThrowInternalError(ctx,"session query failed");
    JSValue obj=JS_NewObject(ctx);
    if (JS_IsException(obj)) return obj;
    if (!session_field(ctx,obj,"id",JS_NewUint32(ctx,id)) ||
        !session_field(ctx,obj,"cols",JS_NewInt32(ctx,data.cols)) ||
        !session_field(ctx,obj,"rows",JS_NewInt32(ctx,data.rows)) ||
        !session_field(ctx,obj,"visible",JS_NewBool(ctx,data.visible)) ||
        !session_field(ctx,obj,"alternateScreen",JS_NewBool(ctx,data.alternate)) ||
        !session_field(ctx,obj,"title",*data.title ? JS_NewString(ctx,data.title) : JS_NULL) ||
        !session_field(ctx,obj,"directoryUri",*data.directory ? JS_NewString(ctx,data.directory) : JS_NULL)) {
        JS_FreeValue(ctx,obj);
        return JS_EXCEPTION;
    }
    return obj;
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
    }
    const script_io *io=host->io;
    script_request request={.action=PEER_READ,.source=source};
    uint32_t id=argc==2 ? session_id(ctx,argv[1]) : 0;
    if (argc==2 && (!id || !io->window)) return JS_ThrowRangeError(ctx,"unknown session");
    if (id && id!=io->window->id) {
        if (!request_peer(io,id,&request))
            return JS_ThrowRangeError(ctx,"cannot read session %u (%s)",(unsigned)id,
                                      request.failure ? request.failure : "unavailable");
    } else {
        request.output=io->read(io->view,source,&request.size);
        request.release=io->release;
    }
    char *bytes=request.output;
    if (!bytes) {
        if (source==SCRIPT_OUTPUT || source==SCRIPT_SELECTED) return JS_NULL;
        return JS_ThrowInternalError(ctx,"cannot read terminal text");
    }
    JSValue result=JS_NewStringLen(ctx,bytes,request.size);
    request.release(bytes);
    return result;
}

static JSValue select_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int block)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"session not active");
    uint32_t id=0;
    if (argc==1 || argc==5) {
        id=session_id(ctx,argv[--argc]);
        if (!id || !host->io->window) return JS_ThrowRangeError(ctx,"unknown session");
    }
    if (argc!=0 && argc!=4) return JS_ThrowTypeError(ctx,"expected x1, y1, x2, y2");
    int coords[4];
    for (int i=0;i<argc;++i) {
        double n;
        if (!JS_IsNumber(argv[i]) || JS_ToFloat64(ctx,&n,argv[i])<0 ||
            !(n>=0 && n<=65535) || (int)n!=n)
            return JS_ThrowRangeError(ctx,"invalid cell coordinate");
        coords[i]=(int)n;
    }
    script_request request={.action=PEER_SELECT,.coords=argc ? coords : NULL,.block=block!=0};
    if (id && id!=host->io->window->id) {
        if (!request_peer(host->io,id,&request)) return JS_ThrowRangeError(ctx,"cannot select peer cells");
    } else if (!host->io->select(host->io->view,request.coords,request.block))
        return JS_ThrowRangeError(ctx,"cannot select terminal cells");
    return JS_UNDEFINED;
}

static void release_http(JSContext *ctx,script_http *r)
{
    http_cancel(r->request);
    JS_FreeValue(ctx,r->callback);
    js_free(ctx,r);
}

static JSValue http_get(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (argc!=2 || !JS_IsString(argv[0]) || !JS_IsFunction(ctx,argv[1]))
        return JS_ThrowTypeError(ctx,"expected URL and callback");
    int count=0;
    for (script_http *r=host->requests;r;r=r->next) ++count;
    if (count>=SCRIPT_HTTP_LIMIT || host->last_id==INT32_MAX)
        return JS_ThrowRangeError(ctx,"HTTP task limit");
    size_t n;
    const char *url=JS_ToCStringLen(ctx,&n,argv[0]);
    if (!url) return JS_EXCEPTION;
    http_task *request=valid_string(url,n) ? http_start(url,n) : NULL;
    JS_FreeCString(ctx,url);
    if (!request) return JS_ThrowInternalError(ctx,"invalid URL or HTTP request unavailable");
    script_http *r=js_malloc(ctx,sizeof *r);
    if (!r) { http_cancel(request); return JS_EXCEPTION; }
    *r=(script_http){host->requests,request,JS_DupValue(ctx,argv[1]),++host->last_id};
    host->requests=r;
    return JS_NewInt32(ctx,r->id);
}

static JSValue start_process(JSContext *ctx,const char *command,JSValueConst callback,
                             const char *bytes,size_t length,bool stream)
{
    script_host *host=JS_GetContextOpaque(ctx);
    unsigned running=host->reserved_streams;
    for (script_process *p=host->processes;p;p=p->next) ++running;
    if (running>=SCRIPT_PROCESS_LIMIT) return JS_ThrowRangeError(ctx,"external task limit");
    if (host->last_id==INT32_MAX || length>4*1024*1024)
        return JS_ThrowRangeError(ctx,"process input or ID limit exceeded");
    if (host->config && host->config->directory_pending && !config_resolve_directory(host->config))
        return JS_ThrowInternalError(ctx,"invalid working directory");
    script_process *task=js_malloc(ctx,sizeof *task);
    if (!task) return JS_EXCEPTION;
    const startup_config *cfg=host->config ? host->config : host->current;
    pipe_job *job=stream ? stream_start(command,cfg) : process_start(command,bytes,length,cfg);
    if (!job) {
        js_free(ctx,task);
        return JS_ThrowInternalError(ctx,"cannot start external process");
    }
    *task=(script_process){NULL,job,JS_DupValue(ctx,callback),++host->last_id,stream};
    script_process **tail=&host->processes;
    while (*tail) tail=&(*tail)->next;
    *tail=task;
    return JS_NewInt32(ctx,task->id);
}

// Called only after the replacement has passed configuration and window checks.
bool script_can_transfer(const script_host *old,const script_host *next)
{
    if (!old || (next && old->runtime==next->runtime)) return true;
    for (const script_process *task=old->processes;task;task=task->next)
        if (task->stream) return false;
    return true;
}

void script_transfer_streams(script_host *old,script_host *next)
{
    if (!old || !next || next==old || old->runtime!=next->runtime) return;
    script_process **dest=&next->processes;
    while (*dest) dest=&(*dest)->next;
    for (script_process **src=&old->processes;*src;) {
        script_process *task=*src;
        if (!task->stream) { src=&task->next; continue; }
        *src=task->next;
        task->next=NULL;
        JS_FreeValue(old->ctx,task->callback);
        task->callback=JS_UNDEFINED;
        *dest=task;
        dest=&task->next;
    }
}

static void release_process(JSContext *ctx,script_process *task)
{
    process_close(task->job);
    JS_FreeValue(ctx,task->callback);
    js_free(ctx,task);
}

static JSValue cancel_task(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int http)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    double id;
    if (argc!=1 || !JS_IsNumber(argv[0]) || JS_ToFloat64(ctx,&id,argv[0])<0 ||
        !(id>=1 && id<=INT32_MAX) || (int)id!=id)
        return JS_ThrowRangeError(ctx,"invalid task id");
    if (http) {
        for (script_http **p=&host->requests;*p;p=&(*p)->next) {
            script_http *r=*p;
            if (r->id!=id) continue;
            *p=r->next;
            release_http(ctx,r);
            return JS_TRUE;
        }
        return JS_FALSE;
    }
    for (script_process **p=&host->processes;*p;p=&(*p)->next) {
        script_process *task=*p;
        if (task->id!=id) continue;
        *p=task->next;
        release_process(ctx,task);
        return JS_TRUE;
    }
    return JS_FALSE;
}

typedef struct {
    const char *path;
    JSValue callback;
    pipe_job *stream;
    bool notify;
    uint32_t peer;
} data_target;

static JSValue output_data(JSContext *ctx,data_target target,const char *bytes,size_t length)
{
    if (target.stream) {
        int rc=stream_write(target.stream,bytes,length,target.notify);
        if (rc>=0) return JS_NewBool(ctx,rc);
        return JS_ThrowInternalError(ctx,"%s",rc==-1 ? "InputClosed" : rc==-2 ? "InputTooLarge" : "WriteFailed");
    }
    const char *path=target.path;
    if (!JS_IsUndefined(target.callback)) return start_process(ctx,path,target.callback,bytes,length,false);
    script_host *host=JS_GetContextOpaque(ctx);
    if (path) return script_write_file(ctx,host->entry,path,bytes,length);
    if (target.peer && target.peer!=host->io->window->id) {
        if (length>1048576) return JS_ThrowRangeError(ctx,"peer input too large");
        char *copy=length ? malloc(length) : NULL;
        if (length && !copy) return JS_ThrowOutOfMemory(ctx);
        if (length) memcpy(copy,bytes,length);
        script_request request={.action=PEER_SEND,.input=copy,.size=length};
        bool ok=request_peer(host->io,target.peer,&request);
        free(copy);
        if (!ok)
            return JS_ThrowRangeError(ctx,"cannot queue peer input");
        return JS_UNDEFINED;
    }
    if (length && !host->io->send(host->io->view,bytes,length))
        return JS_ThrowInternalError(ctx,"cannot queue terminal input");
    return JS_UNDEFINED;
}

// All operations consume the view synchronously and never retain its buffer.
static JSValue send_data(JSContext *ctx,data_target target,JSValueConst data)
{
    size_t size=0;
    if (JS_IsString(data)) {
        const char *bytes=JS_ToCStringLen(ctx,&size,data);
        if (!bytes) return JS_EXCEPTION;
        JSValue result=valid_string(bytes,size) ? output_data(ctx,target,bytes,size) :
            JS_ThrowTypeError(ctx,"invalid Unicode string");
        JS_FreeCString(ctx,bytes);
        return result;
    }
    size_t offset=0,length=0;
    JSValue buffer=JS_GetTypedArrayBuffer(ctx,data,&offset,&length,NULL);
    bool typed=!JS_IsException(buffer);
    if (!typed) {
        JS_FreeValue(ctx,JS_GetException(ctx));
        buffer=JS_DupValue(ctx,data);
    }
    uint8_t *bytes=JS_GetArrayBuffer(ctx,&size,buffer);
    if (!typed) length=size;
    JSValue result=JS_EXCEPTION;
    if (bytes) {
        if (offset<=size && length<=size-offset)
            result=output_data(ctx,target,(const char *)bytes+offset,length);
        else result=JS_ThrowRangeError(ctx,"invalid data view");
    }
    JS_FreeValue(ctx,buffer);
    return result;
}

static JSValue run_stream(JSContext *ctx,const char *command,JSValueConst options,JSValueConst callback)
{
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"expected active session");
    JSValue flag=JS_GetPropertyStr(ctx,options,"pipe");
    if (JS_IsException(flag)) return flag;
    bool pipe=JS_IsBool(flag) && JS_ToBool(ctx,flag);
    JS_FreeValue(ctx,flag);
    if (!pipe) return JS_ThrowTypeError(ctx,"expected pipe: true");
    flag=JS_GetPropertyStr(ctx,options,"stderr");
    if (JS_IsException(flag)) return flag;
    if (!JS_IsUndefined(flag) && !JS_IsBool(flag)) {
        JS_FreeValue(ctx,flag);
        return JS_ThrowTypeError(ctx,"expected boolean stderr");
    }
    char *line=stream_command(command,JS_ToBool(ctx,flag),host->io->hosted);
    JS_FreeValue(ctx,flag);
    if (!line) return JS_ThrowInternalError(ctx,"invalid pipe command");
    JSValue result=start_process(ctx,line,callback,NULL,0,true);
    free(line);
    return result;
}

enum { TASK_WRITE,TASK_END,TASK_ATTACH,TASK_LIST };

static JSValue pipe_action(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int action)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (action==TASK_LIST) {
        if (argc || !host->io) return JS_ThrowTypeError(ctx,"expected active session and no arguments");
        JSValue ids=JS_NewArray(ctx);
        if (JS_IsException(ids)) return ids;
        uint32_t i=0;
        for (script_process *p=host->processes;p;p=p->next) {
            if (p->stream && JS_DefinePropertyValueUint32(ctx,ids,i++,JS_NewInt32(ctx,p->id),JS_PROP_C_W_E)<0) {
                JS_FreeValue(ctx,ids);
                return JS_EXCEPTION;
            }
        }
        return ids;
    }
    if ((action==TASK_END && argc!=1) ||
        (action==TASK_ATTACH && (argc!=2 || !JS_IsFunction(ctx,argv[1]))) ||
        (action==TASK_WRITE && argc!=2 && (argc!=3 || !JS_IsBool(argv[2]))))
        return JS_ThrowTypeError(ctx,"invalid pipe arguments");
    double id;
    if (!JS_IsNumber(argv[0]) || JS_ToFloat64(ctx,&id,argv[0])<0)
        return JS_ThrowRangeError(ctx,"unknown pipe");
    for (script_process *p=host->processes;p;p=p->next) {
        if (!p->stream || p->id!=id) continue;
        if (action==TASK_WRITE)
            return send_data(ctx,(data_target){.stream=p->job,.notify=argc==3 && JS_ToBool(ctx,argv[2])},argv[1]);
        if (action==TASK_END) stream_end(p->job);
        else {
            JSValue old=p->callback;
            p->callback=JS_DupValue(ctx,argv[1]);
            JS_FreeValue(ctx,old);
        }
        return JS_UNDEFINED;
    }
    return JS_ThrowRangeError(ctx,"unknown pipe");
}

static JSValue run_process(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if ((argc!=2 && argc!=3) || !JS_IsString(argv[0]) || !JS_IsFunction(ctx,argv[argc-1]))
        return JS_ThrowTypeError(ctx,"expected command, optional input and callback");
    size_t length;
    const char *command=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!command) return JS_EXCEPTION;
    JSValue result;
    if (!length || strlen(command)!=length || !valid_string(command,length))
        result=JS_ThrowTypeError(ctx,"invalid command");
    else if (argc==2) result=start_process(ctx,command,argv[1],NULL,0,false);
    else {
        JSValue plain=JS_NewObject(ctx);
        if (JS_IsException(plain)) result=JS_EXCEPTION;
        else if (JS_IsObject(argv[1]) && JS_GetClassID(argv[1])==JS_GetClassID(plain))
            result=run_stream(ctx,command,argv[1],argv[2]);
        else result=send_data(ctx,(data_target){.path=command,.callback=argv[2]},argv[1]);
        JS_FreeValue(ctx,plain);
    }
    JS_FreeCString(ctx,command);
    return result;
}

static JSValue send_text(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->io) return JS_ThrowTypeError(ctx,"session not active");
    uint32_t id=argc==2 ? session_id(ctx,argv[1]) : 0;
    if (argc==2 && (!id || !host->io->window)) return JS_ThrowRangeError(ctx,"unknown session");
    if (argc!=1 && argc!=2) return JS_ThrowTypeError(ctx,"expected input data");
    return send_data(ctx,(data_target){.callback=JS_UNDEFINED,.peer=id},argv[0]);
}

static JSValue write_file(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if (argc!=2 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected a file path and data");
    size_t length;
    const char *path=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!path) return JS_EXCEPTION;
    JSValue result=length && length==strlen(path) && valid_string(path,length) ?
        send_data(ctx,(data_target){.path=path,.callback=JS_UNDEFINED},argv[1]) : JS_ThrowTypeError(ctx,"invalid file path");
    JS_FreeCString(ctx,path);
    return result;
}

static JSValue lookup_env(JSContext *ctx,const char *key)
{
#ifdef _WIN32
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,key,-1,NULL,0);
    if (!n || n>32767) return JS_ThrowTypeError(ctx,"invalid environment variable name");
    wchar_t *wide=js_malloc(ctx,(32768+n)*sizeof *wide);
    if (!wide) return JS_EXCEPTION;
    wchar_t *value=wide+n;
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,key,-1,wide,n);
    SetLastError(ERROR_SUCCESS);
    DWORD length=GetEnvironmentVariableW(wide,value,32768);
    DWORD error=GetLastError();
    JSValue result;
    if (!length && error==ERROR_ENVVAR_NOT_FOUND) result=JS_NULL;
    else if (!length && !error) result=JS_NewString(ctx,"");
    else if (!length || length>=32768) result=JS_ThrowInternalError(ctx,"environment lookup failed");
    else {
        int cap=(int)length*3;
        char *bytes=js_malloc(ctx,cap);
        if (!bytes) result=JS_EXCEPTION;
        else {
            int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,(int)length,bytes,cap,NULL,NULL);
            result=size ? JS_NewStringLen(ctx,bytes,size) : JS_ThrowTypeError(ctx,"invalid environment value");
            js_free(ctx,bytes);
        }
    }
    js_free(ctx,wide);
    return result;
#else
    const char *value=getenv(key);
    return value ? JS_NewString(ctx,value) : JS_NULL;
#endif
}

static JSValue script_getenv(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;
    if (argc!=1 || !JS_IsString(argv[0])) return JS_ThrowTypeError(ctx,"expected environment variable name");
    size_t length;
    const char *key=JS_ToCStringLen(ctx,&length,argv[0]);
    if (!key) return JS_EXCEPTION;
    JSValue result=length && length==strlen(key) && !strchr(key,'=') && valid_string(key,length) ?
        lookup_env(ctx,key) : JS_ThrowTypeError(ctx,"invalid environment variable name");
    JS_FreeCString(ctx,key);
    return result;
}

static JSValue set_option_array(JSContext *ctx,script_host *host,JSValueConst name,JSValueConst array)
{
    JSValue length=JS_GetPropertyStr(ctx,array,"length");
    uint64_t count=0;
    int status=JS_ToIndex(ctx,&count,length);
    JS_FreeValue(ctx,length);
    if (status<0) return JS_EXCEPTION;
    size_t n;
    const char *key=JS_ToCStringLen(ctx,&n,name);
    if (!key) return JS_EXCEPTION;
    const char *items[TERMOLE_PIPE_TARGETS]={0};
    bool mouse=!strncmp(key,"mouse-bindings.",15);
    bool include=!strcmp(key,"main.include");
    if (include ? count>CONFIG_MAX_FILES : (!count || count>TERMOLE_PIPE_TARGETS)) {
        JS_FreeCString(ctx,key);
        return JS_ThrowRangeError(ctx,"invalid configuration array length");
    }
    bool valid=strlen(key)==n && (include || mouse || !strncmp(key,"key-bindings.",13));
    bool exception=false;
    for (uint32_t i=0;valid && i<count;++i) {
        JSValue line=JS_GetPropertyUint32(ctx,array,i);
        if (JS_IsString(line)) {
            items[i]=JS_ToCStringLen(ctx,&n,line);
            exception=!items[i];
            valid=items[i] && strlen(items[i])==n && valid_string(items[i],n);
        } else {
            exception=JS_IsException(line);
            valid=false;
        }
        JS_FreeValue(ctx,line);
    }
    if (valid && include) valid=config_import_paths(host->config,items,count);
    else if (valid) valid=mouse ? config_mouse_targets(host->config,key+15,items,count) :
                             config_pipe_targets(host->config,key+13,items,count);
    for (uint32_t i=0;i<count;++i) if (items[i]) JS_FreeCString(ctx,items[i]);
    JS_FreeCString(ctx,key);
    if (exception) return JS_EXCEPTION;
    if (!valid) return JS_ThrowTypeError(ctx,"invalid configuration array");
    host->dirty=true;
    return JS_UNDEFINED;
}

static JSValue set_option(JSContext *ctx, JSValueConst receiver, int argc, JSValueConst *argv)
{
    (void)receiver;
    script_host *host=JS_GetContextOpaque(ctx);
    if (!host->config && host->io && host->current) {
        host->config=malloc(sizeof *host->config);
        if (!host->config) return JS_ThrowOutOfMemory(ctx);
        *host->config=host->pending ? *host->pending : *host->current;
    }
    if (!host->config) return JS_ThrowTypeError(ctx,"configuration is inactive");
    if (argc==2 && JS_IsString(argv[0]) && JS_IsObject(argv[1])) {
        int array=JS_IsArray(ctx,argv[1]);
        if (array<0) return JS_EXCEPTION;
        if (array) return set_option_array(ctx,host,argv[0],argv[1]);
    }
    if (argc==2 && JS_IsString(argv[0]) && JS_IsNumber(argv[1])) {
        size_t length;
        const char *key=JS_ToCStringLen(ctx,&length,argv[0]);
        if (!key) return JS_EXCEPTION;
        if (length==strlen(key) && !strncmp(key,"csd.",4)) {
            double number;
            bool ok=JS_ToFloat64(ctx,&number,argv[1])==0 && config_frame_number(host->config,key+4,number);
            JS_FreeCString(ctx,key);
            if (!ok) return JS_ThrowTypeError(ctx,"invalid frame dimension");
            host->dirty=true;
            return JS_UNDEFINED;
        }
        bool multiplier=length==strlen("scrollback.multiplier") && !strcmp(key,"scrollback.multiplier");
        bool step=length==strlen("main.font-size-adjustment") && !strcmp(key,"main.font-size-adjustment");
        bool alpha=length==strlen("colors.alpha") && !strcmp(key,"colors.alpha");
        bool flash=length==strlen("colors.flash-alpha") && !strcmp(key,"colors.flash-alpha");
        JS_FreeCString(ctx,key);
        double value;
        if (JS_ToFloat64(ctx,&value,argv[1])<0 || (step ? !config_font_step(host->config,value,NULL) :
            ((!multiplier && !flash && !alpha) || !(value>=0 && value<=(multiplier ? 1000 : 1)))))
            return JS_ThrowTypeError(ctx,"invalid numeric configuration option");
        if (alpha) {
            host->config->effect.alpha=(float)value;
            host->config->effect.specified=true;
        } else if (flash) {
            host->config->flash.alpha=(float)value;
            host->config->flash.has_alpha=true;
        } else if (multiplier) host->config->scroll_multiplier=(float)value;
        host->dirty=true;
        return JS_UNDEFINED;
    }
    if (argc == 2 && JS_IsString(argv[0]) && JS_IsBool(argv[1])) {
        size_t length;
        const char *key = JS_ToCStringLen(ctx,&length,argv[0]);
        if (!key) return JS_EXCEPTION;
        bool grid=length==strlen("main.resize-keep-grid") && !strcmp(key,"main.resize-keep-grid");
        bool blink = length == strlen("cursor.blink") && !strcmp(key,"cursor.blink");
        bool value=JS_ToBool(ctx,argv[1]);
        bool assigned=length==strlen(key) && config_assign_bool(host->config,key,value);
        JS_FreeCString(ctx,key);
        if (grid) host->config->resize_keep_grid=value;
        if (!grid && !blink && !assigned) return JS_ThrowTypeError(ctx,"unsupported boolean configuration option");
        if (blink) host->config->style.blink=value;
        host->dirty=true;
        return JS_UNDEFINED;
    }
    if (argc != 2 || !JS_IsString(argv[0]) || !JS_IsString(argv[1]))
        return JS_ThrowTypeError(ctx, "termen.set expects a string key and value");
    size_t n, m;
    const char *key = JS_ToCStringLen(ctx, &n, argv[0]);
    if (!key) return JS_EXCEPTION;
    const char *value = JS_ToCStringLen(ctx, &m, argv[1]);
    if (!value) {
        JS_FreeCString(ctx, key);
        return JS_EXCEPTION;
    }
    startup_config *config = host->config;
    startup_config *next=malloc(sizeof *next);
    if (!next) {
        JS_FreeCString(ctx,key);
        JS_FreeCString(ctx,value);
        return JS_ThrowOutOfMemory(ctx);
    }
    *next=*config;
    const char *dot=!strncmp(key,"regex:",6) ? strchr(key,'.') : NULL;
    char *named=dot ? malloc((size_t)(dot-key)+1) : NULL;
    if (named) {
        memcpy(named,key,(size_t)(dot-key));
        named[dot-key]=0;
    }
    const char *section = named ? named :
                          !strncmp(key, "url.", 4) ? "url" :
                          !strncmp(key, "main.", 5) ? "main" :
                          !strncmp(key, "csd.", 4) ? "csd" :
                          !strncmp(key, "tweak.", 6) ? "tweak" :
                          !strncmp(key, "cursor.", 7) ? "cursor" :
                          !strncmp(key, "environment.", 12) ? "environment" :
                          !strncmp(key, "text-bindings.", 14) ? "text-bindings" :
                          !strncmp(key, "mouse-bindings.", 15) ? "mouse-bindings" :
                          !strncmp(key, "key-bindings.", 13) ? "key-bindings" :
                          !strncmp(key, "search-bindings.", 16) ? "search-bindings" :
                          !strncmp(key, "url-bindings.", 13) ? "url-bindings" :
                          !strncmp(key, "scrollback.", 11) ? "scrollback" :
                          !strncmp(key, "desktop-notifications.", 22) ? "desktop-notifications" :
                          !strncmp(key, "bell.", 5) ? "bell" :
                          !strncmp(key, "colors.", 7) ? "colors" : NULL;
    bool ok = section && strlen(key) == n && strlen(value) == m && valid_string(key,n) && valid_string(value,m) &&
              config_assign(next, section, key + strlen(section) + 1, value);
    free(named);
    JS_FreeCString(ctx, key);
    JS_FreeCString(ctx, value);
    if (ok) *config=*next;
    free(next);
    if (!ok) return JS_ThrowTypeError(ctx, "invalid or unsupported configuration option");
    host->dirty=true;
    return JS_UNDEFINED;
}

static bool evaluate(JSContext *ctx, const char *source, size_t length, const char *name)
{
    JSRuntime *rt = JS_GetRuntime(ctx);
    JSValue global = JS_GetGlobalObject(ctx);
    if (JS_SetPropertyStr(ctx,global,"setTimeout",JS_NewCFunctionMagic(ctx,schedule_timer,"setTimeout",2,JS_CFUNC_generic_magic,0))<0 ||
        JS_SetPropertyStr(ctx,global,"setInterval",JS_NewCFunctionMagic(ctx,schedule_timer,"setInterval",2,JS_CFUNC_generic_magic,1))<0 ||
        JS_SetPropertyStr(ctx,global,"clearTimeout",JS_NewCFunction(ctx,cancel_timer,"clearTimeout",1))<0 ||
        JS_SetPropertyStr(ctx,global,"clearInterval",JS_NewCFunction(ctx,cancel_timer,"clearInterval",1))<0) {
        JS_FreeValue(ctx,global);
        return false;
    }
    JSValue api = JS_NewObject(ctx);
    bool ok = !JS_IsException(api) && JS_SetPropertyStr(ctx, api, "set",
        JS_NewCFunction(ctx, set_option, "set", 2)) >= 0;
    if (ok) ok=JS_SetPropertyStr(ctx,api,"on",JS_NewCFunctionMagic(ctx,register_listener,"on",2,JS_CFUNC_generic_magic,LISTEN_EVENT))>=0 &&
        JS_SetPropertyStr(ctx,api,"bind",JS_NewCFunctionMagic(ctx,register_listener,"bind",2,JS_CFUNC_generic_magic,LISTEN_CHORD))>=0 &&
        JS_SetPropertyStr(ctx,api,"registerCommand",JS_NewCFunctionMagic(ctx,register_listener,"registerCommand",2,JS_CFUNC_generic_magic,LISTEN_COMMAND))>=0 &&
        JS_SetPropertyStr(ctx,api,"executeCommand",JS_NewCFunction(ctx,execute_command,"executeCommand",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"sharedGet",JS_NewCFunctionMagic(ctx,shared_value,"sharedGet",1,JS_CFUNC_generic_magic,0))>=0 &&
        JS_SetPropertyStr(ctx,api,"sharedSet",JS_NewCFunctionMagic(ctx,shared_value,"sharedSet",2,JS_CFUNC_generic_magic,1))>=0 &&
        JS_SetPropertyStr(ctx,api,"reload",JS_NewCFunction(ctx,request_reload,"reload",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"off",JS_NewCFunction(ctx,unlisten,"off",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"getenv",JS_NewCFunction(ctx,script_getenv,"getenv",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"writeFile",JS_NewCFunction(ctx,write_file,"writeFile",2))>=0 &&
        JS_SetPropertyStr(ctx,api,"readTextFile",JS_NewCFunctionMagic(ctx,read_file,"readTextFile",1,JS_CFUNC_generic_magic,1))>=0 &&
        JS_SetPropertyStr(ctx,api,"readFile",JS_NewCFunctionMagic(ctx,read_file,"readFile",1,JS_CFUNC_generic_magic,0))>=0 &&
        JS_SetPropertyStr(ctx,api,"openTerminal",JS_NewCFunction(ctx,open_session,"openTerminal",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"closeSession",JS_NewCFunction(ctx,close_session,"closeSession",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"sessions",JS_NewCFunction(ctx,list_sessions,"sessions",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"setWindowMode",JS_NewCFunction(ctx,set_window_mode,"setWindowMode",2))>=0 &&
        JS_SetPropertyStr(ctx,api,"clipboardRead",JS_NewCFunction(ctx,clipboard_read,"clipboardRead",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"clipboardWrite",JS_NewCFunction(ctx,clipboard_write,"clipboardWrite",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"sessionInfo",JS_NewCFunction(ctx,session_info,"sessionInfo",1))>=0 &&
        JS_SetPropertyStr(ctx,api,"text",JS_NewCFunction(ctx,read_text,"text",0))>=0 &&
        JS_SetPropertyStr(ctx,api,"select",JS_NewCFunctionMagic(ctx,select_text,"select",4,JS_CFUNC_generic_magic,0))>=0 &&
        JS_SetPropertyStr(ctx,api,"selectBlock",JS_NewCFunctionMagic(ctx,select_text,"selectBlock",4,JS_CFUNC_generic_magic,1))>=0 &&
        JS_SetPropertyStr(ctx,api,"writeTask",JS_NewCFunctionMagic(ctx,pipe_action,"writeTask",2,JS_CFUNC_generic_magic,TASK_WRITE))>=0 &&
        JS_SetPropertyStr(ctx,api,"endTask",JS_NewCFunctionMagic(ctx,pipe_action,"endTask",1,JS_CFUNC_generic_magic,TASK_END))>=0 &&
        JS_SetPropertyStr(ctx,api,"attachTask",JS_NewCFunctionMagic(ctx,pipe_action,"attachTask",2,JS_CFUNC_generic_magic,TASK_ATTACH))>=0 &&
        JS_SetPropertyStr(ctx,api,"pipeTasks",JS_NewCFunctionMagic(ctx,pipe_action,"pipeTasks",0,JS_CFUNC_generic_magic,TASK_LIST))>=0 &&
        JS_SetPropertyStr(ctx,api,"run",JS_NewCFunction(ctx,run_process,"run",2))>=0 &&
        JS_SetPropertyStr(ctx,api,"cancelProcess",JS_NewCFunctionMagic(ctx,cancel_task,"cancelProcess",1,JS_CFUNC_generic_magic,0))>=0 &&
        JS_SetPropertyStr(ctx,api,"httpGet",JS_NewCFunction(ctx,http_get,"httpGet",2))>=0 &&
        JS_SetPropertyStr(ctx,api,"cancelHttp",JS_NewCFunctionMagic(ctx,cancel_task,"cancelHttp",1,JS_CFUNC_generic_magic,1))>=0 &&
        JS_SetPropertyStr(ctx,api,"send",JS_NewCFunction(ctx,send_text,"send",1))>=0;
    if (ok) ok = JS_SetPropertyStr(ctx, global, "termole", JS_DupValue(ctx, api)) >= 0;
    if (ok) ok = JS_SetPropertyStr(ctx, global, "termen", api) >= 0;
    else JS_FreeValue(ctx, api);
    JS_FreeValue(ctx, global);
    if (!ok) return false;
    JSValue result = script_evaluate_module(ctx,source,length,name);
    int pending = 0;
    if (!JS_IsException(result)) {
        while ((pending = termole_context_job(ctx,0)) > 0) {
            if (interrupt_eval(rt, JS_GetRuntimeOpaque(rt))) {
                script_host *host=JS_GetContextOpaque(ctx);
                app_log(APP_ERROR,host->evaluating_reload ? "termen: reload failed (ScriptTimeout)\n" :
                                                           "termen: startup script timed out\n");
                JS_FreeValue(ctx, result);
                return false;
            }
        }
    }
    if (JS_IsException(result) || pending < 0 ||
        JS_PromiseState(ctx, result) == JS_PROMISE_REJECTED) {
        JSValue exception = pending < 0 ? JS_GetException(ctx) :
            JS_IsException(result) ? JS_GetException(ctx) : JS_PromiseResult(ctx, result);
        script_host *host=JS_GetContextOpaque(ctx);
        if (host->evaluating_reload && interrupt_eval(rt,JS_GetRuntimeOpaque(rt))) {
            JS_FreeValue(ctx,exception);
            app_log(APP_ERROR,"termen: reload failed (ScriptTimeout)\n");
        } else report_error(ctx,exception);
        ok = false;
    } else if (JS_PromiseState(ctx, result) == JS_PROMISE_PENDING) {
        app_log(APP_ERROR,"termen: unresolved startup promise\n");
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
    script_runtime *runtime=host->runtime;
    discard_jobs(ctx);
    check_rejections(host,false);
    JS_SetContextOpaque(ctx,NULL);
    free(host->pending);
    if (host->reading_clipboard) {
        JS_FreeValue(ctx,host->clipboard_callbacks[0]);
        JS_FreeValue(ctx,host->clipboard_callbacks[1]);
    }
    while (host->requests) {
        script_http *r=host->requests;
        host->requests=r->next;
        release_http(ctx,r);
    }
    while (host->processes) {
        script_process *task=host->processes;
        host->processes=task->next;
        release_process(ctx,task);
    }
    while (host->timers) {
        script_timer *timer=host->timers;
        host->timers=timer->next;
        JS_FreeValue(ctx,timer->callback);
        js_free(ctx,timer);
    }
    while (host->listeners) {
        listener *entry=host->listeners;
        host->listeners=entry->next;
        JS_FreeValue(ctx,entry->callback);
        js_free(ctx,entry->command);
        js_free(ctx,entry);
    }
    if (--runtime->hosts==0) {
        script_clear_shared(host);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
        free(runtime);
    } else {
        JS_FreeContext(ctx);
        JS_RunGC(rt);
    }
    free(host->entry);
    free(host);
}

static bool shell_properties(JSContext *ctx,JSValue arg,const script_timer *task)
{
    if (!task) return true;
    if (task->notification) {
        const termole_notification *notice=(const termole_notification *)(task+1);
        const char *keys[]={"title","body","appName","category","soundName"};
        const char *values[]={notice->title,notice->body,notice->app_name,notice->category,notice->sound_name};
        for (unsigned i=0;i<5;++i) {
            JSValue text=JS_NewString(ctx,values[i]);
            if (JS_IsException(text) || JS_DefinePropertyValueStr(ctx,arg,keys[i],text,JS_PROP_C_W_E)<0)
                return false;
        }
        JSValue buttons=JS_NewArray(ctx);
        if (JS_IsException(buttons)) return false;
        for (unsigned i=0;i<notice->button_count;++i) {
            JSValue label=JS_NewString(ctx,notice->labels+notice->label_offsets[i]);
            if (JS_IsException(label) || JS_DefinePropertyValueUint32(ctx,buttons,i,label,JS_PROP_C_W_E)<0) {
                JS_FreeValue(ctx,buttons);
                return false;
            }
        }
        bool muted=!notice->sound_name[0] || !strcmp(notice->sound_name,"silent");
        return JS_DefinePropertyValueStr(ctx,arg,"buttons",buttons,JS_PROP_C_W_E)>=0 &&
               JS_DefinePropertyValueStr(ctx,arg,"button",JS_NewInt32(ctx,notice->button),JS_PROP_C_W_E)>=0 &&
               JS_DefinePropertyValueStr(ctx,arg,"muted",JS_NewBool(ctx,muted),JS_PROP_C_W_E)>=0;
    }
    const termole_shell_event *item=&task->shell;
    if (item->kind!=TERMOLE_COMMAND_START && item->kind!=TERMOLE_COMMAND_END) return true;
    bool end=item->kind==TERMOLE_COMMAND_END;
    JSValue text=item->length ? JS_NewStringLen(ctx,(const char *)(task+1),item->length) : JS_NULL;
    if (JS_IsException(text) || JS_DefinePropertyValueStr(ctx,arg,end?"error":"command",text,JS_PROP_C_W_E)<0)
        return false;
    return !end || JS_DefinePropertyValueStr(ctx,arg,"exitCode",
        item->has_exit_code ? JS_NewInt32(ctx,item->exit_code) : JS_NULL,JS_PROP_C_W_E)>=0;
}

static void invoke(script_host *host,const script_io *io,JSValue callback,
                   const char *event,int cols,int rows,const script_timer *task,const process_result *process,const http_result *http,JSValueConst *clipboard)
{
    JSContext *ctx=host->ctx;
    host->io=io;
    JS_UpdateStackTop(host->runtime->rt);
    host->runtime->deadline=now_ms()+1000;
    host->dirty=host->requested=false;
    host->allow_reload=!event || strcmp(event,"reload");
    JSValue result=JS_EXCEPTION;
    if (clipboard) result=JS_Call(ctx,callback,JS_UNDEFINED,1,clipboard);
    else if (http) {
        JSValue arg=JS_NewObject(ctx);
        if (!JS_IsException(arg) &&
            JS_DefinePropertyValueStr(ctx,arg,"status",JS_NewUint32(ctx,http->status),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"error",http->error ? JS_NewString(ctx,http->error) : JS_NULL,JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"body",JS_NewArrayBufferCopy(ctx,http->size ? http->body : (const uint8_t *)"",http->size),JS_PROP_C_W_E)>=0)
            result=JS_Call(ctx,callback,JS_UNDEFINED,1,&arg);
        JS_FreeValue(ctx,arg);
    } else if (process) {
        JSValue arg=JS_NewObject(ctx);
        if (!JS_IsException(arg) &&
            JS_DefinePropertyValueStr(ctx,arg,"done",JS_NewBool(ctx,process->done),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"writeComplete",JS_NewBool(ctx,process->write_complete),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"code",process->done ? JS_NewUint32(ctx,process->code) : JS_NULL,JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"error",process->error ? JS_NewString(ctx,process->error) : JS_NULL,JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"stdout",JS_NewArrayBufferCopy(ctx,process->out.size ? process->out.bytes : (const uint8_t *)"",process->out.size),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"stderr",JS_NewArrayBufferCopy(ctx,process->err.size ? process->err.bytes : (const uint8_t *)"",process->err.size),JS_PROP_C_W_E)>=0)
            result=JS_Call(ctx,callback,JS_UNDEFINED,1,&arg);
        JS_FreeValue(ctx,arg);
    } else if (!event) result=JS_Call(ctx,callback,JS_UNDEFINED,0,NULL);
    else {
        JSValue arg=JS_NewObject(ctx);
        if (!JS_IsException(arg) &&
            JS_DefinePropertyValueStr(ctx,arg,"type",JS_NewString(ctx,event),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"cols",JS_NewInt32(ctx,cols),JS_PROP_C_W_E)>=0 &&
            JS_DefinePropertyValueStr(ctx,arg,"rows",JS_NewInt32(ctx,rows),JS_PROP_C_W_E)>=0 &&
            shell_properties(ctx,arg,task))
            result=JS_Call(ctx,callback,JS_UNDEFINED,1,&arg);
        JS_FreeValue(ctx,arg);
    }
    bool ok=!JS_IsException(result);
    if (!ok) {
        JSValue error=JS_GetException(ctx);
        if (now_ms()>=host->runtime->deadline) JS_FreeValue(ctx,error);
        else report_error(ctx,error);
    }
    JS_FreeValue(ctx,result);
    while (now_ms()<host->runtime->deadline) {
        int pending=termole_context_job(ctx,0);
        if (!pending) break;
        if (pending<0) {
            ok=false;
            report_error(ctx,JS_GetException(ctx));
        }
    }
    if (now_ms()>=host->runtime->deadline) {
        discard_jobs(ctx);
        app_log(APP_ERROR,"termen: script callback failed (ScriptTimeout)\n");
        ok=false;
    }
    if (!check_rejections(host,ok)) ok=false;
    host->allow_reload=false;
    host->io=NULL;
    if (ok && host->requested) {
        free(host->pending);
        host->pending=NULL;
        host->reload=true;
    } else if (ok && host->dirty && !host->reload && config_valid_settings(host->config) &&
               validate_script_keys(host,host->config) &&
               (!host->config->directory_pending || config_resolve_directory(host->config))) {
        free(host->pending);
        host->pending=host->config;
        host->config=NULL;
    }
    free(host->config);
    host->config=NULL;
}

static bool dispatch_task(script_host *host,const script_io *io)
{
    for (script_http **p=&host->requests;*p;p=&(*p)->next) {
        script_http *r=*p;
        const http_result *response=http_poll(r->request);
        if (!response) continue;
        *p=r->next;
        invoke(host,io,r->callback,NULL,0,0,NULL,NULL,response,NULL);
        release_http(host->ctx,r);
        return true;
    }
    // Preserve the order exposed by pipeTasks while rotating busy readers.
    script_process **slots[SCRIPT_PROCESS_LIMIT];
    unsigned count=0,start=0;
    for (script_process **p=&host->processes;*p;p=&(*p)->next) {
        slots[count++]=p;
        if ((*p)->id==host->last_process) start=count;
    }
    for (unsigned i=0;i<count;i++) {
        script_process **p=slots[(start+i)%count];
        script_process *task=*p;
        process_result result;
        if (JS_IsUndefined(task->callback) || !process_poll(task->job,&result)) continue;
        host->last_process=task->id;
        if (result.done) *p=task->next;
        // A chunk callback may cancel its own task or replace its handler.
        JSValue callback=JS_DupValue(host->ctx,task->callback);
        invoke(host,io,callback,NULL,0,0,NULL,&result,NULL,NULL);
        JS_FreeValue(host->ctx,callback);
        if (result.done) release_process(host->ctx,task);
        return true;
    }
    return false;
}

void script_tick(script_host *host,const script_io *io)
{
    if (io && io->window) {
        publish_window(io);
        service_request(io);
        clipboard_readback *r=&io->window->readback;
        if (!host || !host->reading_clipboard) {
            free(r->text);
            *r=(clipboard_readback){0};
        } else if (r->state==CLIP_DONE && !host->pending && !host->reload) {
            JSContext *ctx=host->ctx;
            bool ok=r->text && io->visible;
            JSValue arg=JS_NewString(ctx,ok ? r->text : "clipboard read denied or cancelled");
            free(r->text);
            *r=(clipboard_readback){0};
            JSValue cb=host->clipboard_callbacks[ok ? 0 : 1];
            JS_FreeValue(ctx,host->clipboard_callbacks[ok ? 1 : 0]);
            host->reading_clipboard=false;
            invoke(host,io,cb,NULL,0,0,NULL,NULL,NULL,&arg);
            JS_FreeValue(ctx,cb);
            JS_FreeValue(ctx,arg);
            return;
        }
    }
    if (!host || host->pending || host->reload) return;
    uint64_t now=now_ms();
    script_timer *timer=host->timers;
    bool due=timer && timer->due<=now;
    if ((!due || !host->last_process) && dispatch_task(host,io)) return;
    if (!due) return;
    host->last_process=0;
    host->timers=timer->next;
    JSValue callback=timer->callback;
    const char *event=NULL;
    int cols=timer->cols,rows=timer->rows;
    if (timer->owner) {
        --host->queued;
        event=timer->owner->event;
        if (timer->owner->resize==timer) timer->owner->resize=NULL;
    }
    if (timer->period) {
        callback=JS_DupValue(host->ctx,callback);
        timer->due=now+timer->period;
        insert_timer(host,timer);
        timer=NULL; /* The callback may clear this repeating timer. */
    }
    invoke(host,io,callback,event,cols,rows,timer,NULL,NULL,NULL);
    if (timer) js_free(host->ctx,timer);
    JS_FreeValue(host->ctx,callback);
}

static script_timer *queued_callback(script_host *host,listener *entry,uint64_t now,int cols,int rows,
                                     const termole_shell_event *item,const char *bytes,const termole_notification *notice)
{
    script_timer *task=js_malloc_rt(host->runtime->rt,sizeof *task+(notice ? sizeof *notice : item ? item->length : 0));
    if (!task) return NULL;
    *task=(script_timer){.due=now,.id=entry->id,.callback=JS_DupValue(host->ctx,entry->callback),
                         .owner=entry,.cols=cols,.rows=rows};
    if (notice) {
        task->notification=true;
        memcpy(task+1,notice,sizeof *notice);
    } else if (item) {
        task->shell=*item;
        if (item->length) memcpy(task+1,bytes+item->offset,item->length);
    }
    return task;
}

int script_shortcut(void *opaque,unsigned key,unsigned mods)
{
    script_host *host=opaque;
    if (!host || !key) return 0;
    for (listener *p=host->listeners;p;p=p->next) {
        if (p->key!=key || p->mods!=mods) continue;
        // Never leak a bound key to the child even if callbacks are saturated.
        if (host->queued<QUEUE_LIMIT) {
            script_timer *task=queued_callback(host,p,now_ms(),0,0,NULL,NULL,NULL);
            if (task) {
                insert_timer(host,task);
                ++host->queued;
            }
        }
        return 1;
    }
    return 0;
}

static bool queue_event(script_host *host,const char *event,int cols,int rows,
                        const termole_shell_event *item,const char *bytes,const termole_notification *notice)
{
    if (!host) return true;
    bool resize=!strcmp(event,"resize");
    int count=0;
    for (listener *p=host->listeners;p;p=p->next) {
        if (!p->event || strcmp(p->event,event)) continue;
        if (resize && p->resize) {
            p->resize->cols=cols;
            p->resize->rows=rows;
        } else ++count;
    }
    if (!count) return true;
    if (count>QUEUE_LIMIT-host->queued) return strcmp(event,"reload") && strcmp(event,"ready");
    // Reserve the entire listener group before publishing any member.
    uint64_t now=now_ms();
    script_timer *group=NULL,**tail=&group;
    for (listener *p=host->listeners;p;p=p->next) {
        if (!p->event || strcmp(p->event,event) || (resize && p->resize)) continue;
        script_timer *task=queued_callback(host,p,now,cols,rows,item,bytes,notice);
        if (!task) {
            while (group) {
                task=group;
                group=group->next;
                JS_FreeValue(host->ctx,task->callback);
                js_free(host->ctx,task);
            }
            return false;
        }
        *tail=task;
        tail=&task->next;
    }
    script_timer **slot=&host->timers;
    while (*slot && (*slot)->due<=now) slot=&(*slot)->next;
    if (resize) for (script_timer *t=group;t;t=t->next) t->owner->resize=t;
    *tail=*slot;
    *slot=group;
    host->queued+=count;
    return true;
}

bool script_queue(script_host *host,const char *event,int cols,int rows)
{
    return queue_event(host,event,cols,rows,NULL,NULL,NULL);
}

bool script_notification_click(script_host *host,const termole_notification *notice,int cols,int rows)
{
    if (!notice || notice->button>notice->button_count) return false;
    return queue_event(host,"notificationClick",cols,rows,NULL,NULL,notice);
}

void script_shell_events(script_host *host,const termole_shell_batch *batch,int cols,int rows)
{
    static const char *names[]={"promptStart","inputStart","commandStart","commandEnd"};
    if (!host) return;
    for (unsigned i=0;i<batch->count;++i) {
        const termole_shell_event *item=&batch->items[i];
        if (!queue_event(host,names[item->kind],cols,rows,item,batch->bytes,NULL))
            app_log(APP_WARNING,"termen: cannot queue shell event\n");
    }
    if (batch->script_ring) {
        uint64_t now=now_ms();
        if (now>=host->next_bell) {
            host->next_bell=now+200;
            script_queue(host,"bell",cols,rows);
        }
    }
    for (unsigned i=batch->script_start;i<batch->notification_count;++i) {
        if (!queue_event(host,"notification",cols,rows,NULL,NULL,&batch->notifications[i]))
            app_log(APP_WARNING,"termen: cannot queue notification\n");
    }
}

bool config_script(const config_char *path, startup_config *out)
{
    return script_load(path,out,NULL);
}

bool script_load(const config_char *path, startup_config *out,script_host **keep)
{
    return script_load_peer(NULL,path,out,keep);
}

bool script_load_peer(script_host *peer,const config_char *path,startup_config *out,script_host **keep)
{
    return script_load_candidate(peer,path,out,keep,false);
}

bool script_load_candidate(script_host *peer,const config_char *path,startup_config *out,script_host **keep,
                           bool reloading)
{
    char *name = script_path(path);
    size_t length;
    char *source = name ? script_source(name, &length) : NULL;
    if (!source) {
        app_log(APP_ERROR,"termen: unreadable, oversized or invalid script\n");
        free(name);
        return false;
    }
    script_runtime *runtime=peer ? peer->runtime : calloc(1,sizeof *runtime);
    if (!runtime) { free(source); free(name); return false; }
    if (!peer) {
        runtime->rt=JS_NewRuntime();
        if (!runtime->rt) { free(runtime); free(source); free(name); return false; }
        runtime->shared=JS_UNDEFINED;
        script_enable_imports(runtime->rt);
        JS_SetMemoryLimit(runtime->rt,16*1024*1024);
        JS_SetMaxStackSize(runtime->rt,256*1024);
        JS_SetRuntimeOpaque(runtime->rt,&runtime->deadline);
        JS_SetInterruptHandler(runtime->rt,interrupt_eval,&runtime->deadline);
        JS_SetHostPromiseRejectionTracker(runtime->rt,track_rejection,NULL);
    }
    // A reload reuses the runtime from a different native call depth.
    // Start the same 256 KiB JS budget at each top-level entry.
    JS_UpdateStackTop(runtime->rt);
    runtime->deadline=now_ms()+1000;
    startup_config *next=malloc(sizeof *next);
    JSContext *ctx=next ? JS_NewContext(runtime->rt) : NULL;
    script_host *host=ctx ? calloc(1,sizeof *host) : NULL;
    bool ok=false;
    if (host) {
        host->ctx=ctx;
        if (peer) {
            host->last_id=peer->last_id;
            for (script_process *p=peer->processes;p;p=p->next) host->reserved_streams+=p->stream;
        }
        host->entry=name;
        name=NULL;
        *next=*out;
        host->config=next;
        host->runtime=runtime;
        ++runtime->hosts;
        JS_SetContextOpaque(ctx,host);
        host->evaluating_reload=reloading;
        ok=evaluate(ctx,source,length,host->entry) && validate_script_keys(host,next);
        host->reserved_streams=0;
        if (!check_rejections(host,ok)) ok=false;
        host->evaluating_reload=false;
        host->config=NULL;
        if (ok && keep) *keep=host;
        else script_close(host);
    } else {
        if (ctx) JS_FreeContext(ctx);
        if (!peer) { JS_FreeRuntime(runtime->rt); free(runtime); }
    }
    free(name);
    free(source);
    if (ok) *out=*next;
    free(next);
    return ok;
}
