#define _POSIX_C_SOURCE 200809L
#include "common/diagnostic.h"
#include "host.h"
#include "module_url.h"
#include "script_files.h"
#include "pipe_job.h"
#include "terminal_spawn.h"
#include "gui/launch_command.h"
#include "http_task.h"
#include "lua_modules.h"
#include <lauxlib.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#include <pthread.h>
#endif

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

typedef struct script_process {
    struct script_process *next;
    pipe_job *job;
    int id;
    bool stream;
} script_process;

typedef struct script_http {
    struct script_http *next;
    http_task *request;
    int id;
} script_http;

struct script_host {
    script_vm *vm;
    int dispatch,trampoline;
    char *snapshot;
    void (*release_snapshot)(void *);
    char *shared_copy;
    char *copy;
    size_t copy_length;
    script_http *requests;
    script_process *processes;
    int last_process;
    startup_config *config,*candidate,*draft;
    const startup_config *current;
    startup_config *pending;
    bool application, failed;
    bool dirty, requested, reload, checking, reading_clipboard;
    const script_io *io;
    int last_id;
    uint64_t next_bell;
};

static script_host *window_host(lua_State *L)
{
    script_host *host=lua_touserdata(L,lua_upvalueindex(1));
    if (!host->io && !host->application) luaL_error(L,"window access requires an active callback");
    return host;
}

static int lua_now(lua_State *L)
{
    lua_pushnumber(L,(lua_Number)now_ms());
    return 1;
}

static bool taken(const startup_config *cfg,unsigned key,unsigned mods);

static int lua_key_available(lua_State *L)
{
    script_host *host=lua_touserdata(L,lua_upvalueindex(1));
    unsigned code=(unsigned)luaL_checkinteger(L,1);
    lua_pushboolean(L,!taken(host->current,code%65536,code/65536));
    return 1;
}

static int lua_chord(lua_State *L)
{
    size_t length;
    unsigned key,mods;
    const char *name=luaL_checklstring(L,1,&length);
    if (!config_chord(name,length,&key,&mods)) return luaL_error(L,"invalid shortcut");
    lua_pushnumber(L,(double)mods*65536+key);
    return 1;
}

static int lua_reload_window(lua_State *L)
{
    window_host(L)->requested=true;
    return 0;
}

static int lua_current_id(lua_State *L)
{
    const script_io *io=window_host(L)->io;
    lua_pushnumber(L,io->window ? io->window->id : 1);
    return 1;
}

void script_lua_candidate(script_host *host,startup_config *config)
{
    host->candidate=config;
}

static int lua_update_settings(lua_State *L)
{
    script_host *host=lua_touserdata(L,lua_upvalueindex(1));
    startup_config *target=host->candidate;
    if (!target) {
        if (!host->io || !host->current) return luaL_error(L,"no active settings");
        if (!host->config) {
            host->config=malloc(sizeof *host->config);
            if (!host->config) return luaL_error(L,"out of memory");
            *host->config=*host->current;
        }
        target=host->config;
    }
    if (!host->draft) host->draft=malloc(sizeof *host->draft);
    if (!host->draft) return luaL_error(L,"out of memory");
    *host->draft=*target;
    if (!config_lua_update(L,host->draft)) return luaL_error(L,"invalid setting");
    *target=*host->draft;
    host->dirty=!host->candidate;
    return 0;
}

static int lua_log_message(lua_State *L)
{
    app_log(APP_INFO,"termen: %s\n",luaL_checkstring(L,1));
    return 0;
}

static int lua_window_info(lua_State *L);
static int lua_sessions(lua_State *L);
static int lua_session_request(lua_State *L);
static int lua_window_action(lua_State *L);

static int lua_clipboard_read(lua_State *L)
{
    script_host *host=window_host(L);
    const script_io *io=host->io;
    script_window *w=io->window;
    if (lua_gettop(L) || !io->visible || !w || !w->clipboard_write ||
        host->reading_clipboard || w->readback.state!=CLIP_IDLE) {
        lua_pushnil(L);
        lua_pushliteral(L,"clipboard read unavailable");
        return 2;
    }
    host->reading_clipboard=true;
    w->readback.state=CLIP_REQUEST;
    lua_pushinteger(L,-1);
    return 1;
}

static int lua_clipboard_copy(lua_State *L)
{
    script_host *host=window_host(L);
    const script_io *io=host->io;
    script_window *w=io->window;
    size_t n;
    luaL_checktype(L,1,LUA_TSTRING);
    const char *s=luaL_checklstring(L,1,&n);
    if (lua_gettop(L)!=1 || n>65536 || !io->visible || !w || !w->clipboard_write || memchr(s,0,n))
        return luaL_error(L,"clipboard write denied");
    char *copy=malloc(n+1);
    if (!copy) return luaL_error(L,"cannot allocate clipboard text");
    memcpy(copy,s,n+1);
    free(host->copy);
    host->copy=copy;
    host->copy_length=n;
    return 0;
}

static int dispatch_lua(lua_State *L);
static int lua_shared_value(lua_State *L);

static int lua_command_line(lua_State *L)
{
    luaL_checktype(L,1,LUA_TTABLE);
    size_t argc=lua_objlen(L,1);
    if (!argc || argc>1024) return luaL_error(L,"invalid argument count");
    char **args=lua_newuserdata(L,(argc+1)*sizeof *args);
    for (size_t i=0;i<argc;++i) {
        lua_rawgeti(L,1,(int)i+1);
        luaL_checktype(L,-1,LUA_TSTRING);
        size_t n;
        args[i]=(char *)lua_tolstring(L,-1,&n);
        if (memchr(args[i],0,n) || strpbrk(args[i],"\r\n")) return luaL_error(L,"invalid argument");
        lua_pop(L,1);
    }
    launch_command command={.argv=calloc(argc+1,sizeof *args)};
    if (!command.argv) return luaL_error(L,"cannot allocate arguments");
    memcpy(command.argv,args,argc*sizeof *args);
    if (!launch_finish(&command)) return luaL_error(L,"invalid process command");
    lua_pushstring(L,command.line);
    launch_free(&command);
    return 1;
}


static int lua_environment(lua_State *L)
{
    luaL_checktype(L,1,LUA_TSTRING);
    size_t n;
    const char *s=lua_tolstring(L,1,&n);
    if (lua_gettop(L)!=1 || !n || strlen(s)!=n || strchr(s,'=') || !module_utf8(s,n))
        return luaL_error(L,"invalid environment variable name");
#ifdef _WIN32
    int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0);
    if (!length || length>32767) return luaL_error(L,"invalid environment variable name");
    wchar_t *key=lua_newuserdata(L,(length+32768)*sizeof(wchar_t));
    wchar_t *value=key+length;
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,key,length);
    SetLastError(ERROR_SUCCESS);
    DWORD count=GetEnvironmentVariableW(key,value,32768);
    DWORD error=GetLastError();
    if (!count && error==ERROR_ENVVAR_NOT_FOUND) lua_pushnil(L);
    else if (!count && !error) lua_pushliteral(L,"");
    else if (!count || count>=32768) return luaL_error(L,"environment lookup failed");
    else {
        char *bytes=lua_newuserdata(L,count*3);
        int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,count,bytes,count*3,NULL,NULL);
        if (!size) return luaL_error(L,"invalid environment value");
        lua_pushlstring(L,bytes,size);
    }
#else
    lua_pushstring(L,getenv(s));
#endif
    return 1;
}

static int lua_task_start(lua_State *L)
{
    script_host *host=window_host(L);
    if (host->checking || host->last_id==INT32_MAX) return luaL_error(L,"task unavailable");
    unsigned count=0;
    if (lua_toboolean(L,1)) {
        for (script_http *p=host->requests;p;p=p->next) ++count;
        if (count>=SCRIPT_HTTP_LIMIT) return luaL_error(L,"HTTP task limit");
        size_t n;
        const char *url=luaL_checklstring(L,2,&n);
        if (memchr(url,0,n) || !module_utf8(url,n)) return luaL_error(L,"invalid URL");
        script_http *task=calloc(1,sizeof *task);
        if (!task || !(task->request=http_start(url,n))) {
            free(task);
            return luaL_error(L,"cannot start HTTP request");
        }
        task->id=++host->last_id;
        task->next=host->requests;
        host->requests=task;
    } else {
        for (script_process *p=host->processes;p;p=p->next) ++count;
        if (count>=SCRIPT_PROCESS_LIMIT) return luaL_error(L,"process limit");
        size_t size=0;
        if (!lua_isnoneornil(L,3)) luaL_checktype(L,3,LUA_TSTRING);
        const char *input=luaL_optlstring(L,3,"",&size);
        if (size>4*1024*1024) return luaL_error(L,"process input too large");
        lua_pushcfunction(L,lua_command_line);
        lua_pushvalue(L,2);
        lua_call(L,1,1);
        if (host->config && host->config->directory_pending && !config_resolve_directory(host->config))
            return luaL_error(L,"invalid working directory");
        child_context child=child_settings(host->config ? host->config : host->current);
        bool stream=lua_type(L,4)==LUA_TBOOLEAN;
        const char *command=lua_tostring(L,-1);
        script_process *task=calloc(1,sizeof *task);
        if (task && stream && host->application) task->job=stream_start(command,NULL);
        else if (task && stream) {
            char *line=stream_command(command,lua_toboolean(L,4),host->io->hosted);
            if (line) task->job=stream_start(line,&child);
            free(line);
        } else if (task) task->job=process_start(command,input,size,&child);
        if (!task || !task->job) {
            free(task);
            return luaL_error(L,"cannot start process");
        }
        task->stream=stream;
        task->id=++host->last_id;
        script_process **tail=&host->processes;
        while (*tail) tail=&(*tail)->next;
        *tail=task;
    }
    lua_pushinteger(L,host->last_id);
    return 1;
}

static int lua_pipe(lua_State *L)
{
    script_host *host=window_host(L);
    if (!lua_gettop(L)) {
        int i=0;
        lua_newtable(L);
        for (script_process *p=host->processes;p;p=p->next) if (p->stream) {
            lua_pushinteger(L,p->id);
            lua_rawseti(L,-2,++i);
        }
        return 1;
    }
    double id=luaL_checknumber(L,1);
    for (script_process *p=host->processes;p;p=p->next) {
        if (!p->stream || p->id!=id) continue;
        if (lua_gettop(L)==1) {
            stream_end(p->job);
            return 0;
        }
        luaL_checktype(L,2,LUA_TSTRING);
        if (!lua_isnoneornil(L,3)) luaL_checktype(L,3,LUA_TBOOLEAN);
        size_t length;
        const char *data=lua_tolstring(L,2,&length);
        int rc=stream_write(p->job,data,length,lua_toboolean(L,3));
        if (rc<0) return luaL_error(L,"%s",rc==-1 ? "InputClosed" : rc==-2 ? "InputTooLarge" : "WriteFailed");
        lua_pushboolean(L,rc);
        return 1;
    }
    return luaL_error(L,"unknown pipe");
}

static bool lua_cancel_id(script_host *host,int id)
{
    if (id==-1 && host->reading_clipboard) {
        host->reading_clipboard=false;
        return true;
    }
    for (script_http **slot=&host->requests;*slot;slot=&(*slot)->next) {
        script_http *p=*slot;
        if (p->id!=id) continue;
        *slot=p->next;
        http_cancel(p->request);
        free(p);
        return true;
    }
    for (script_process **slot=&host->processes;*slot;slot=&(*slot)->next) {
        script_process *p=*slot;
        if (p->id!=id) continue;
        *slot=p->next;
        process_close(p->job);
        free(p);
        return true;
    }
    return false;
}

static int lua_task_cancel(lua_State *L)
{
    script_host *host=lua_touserdata(L,lua_upvalueindex(1));
    lua_pushboolean(L,lua_cancel_id(host,luaL_checkint(L,1)));
    return 1;
}

/* A worker receives process and HTTP bindings, but no window handles. */
script_host *script_app_tasks(script_vm *vm)
{
    static const luaL_Reg bindings[]={
        {"pipe",lua_pipe},{"start",lua_task_start},{"cancel",lua_task_cancel},{NULL,NULL}
    };
    lua_State *L=script_vm_state(vm);
    script_host *host=calloc(1,sizeof *host);
    if (!host) return NULL;
    host->vm=vm;
    host->application=true;
    host->dispatch=LUA_NOREF;
    for (const luaL_Reg *p=bindings;p->name;++p) {
        lua_pushlightuserdata(L,host);
        lua_pushcclosure(L,p->func,1);
        lua_setfield(L,-2,p->name);
    }
    lua_pushcfunction(L,dispatch_lua);
    host->trampoline=luaL_ref(L,LUA_REGISTRYINDEX);
    return host;
}

void script_app_bind(script_host *tasks,int dispatch)
{
    tasks->dispatch=dispatch;
}

script_host *script_lua_open(script_vm *vm,const char *entry,int checking)
{
    static const luaL_Reg bindings[]={
        {"now",lua_now},{"chord",lua_chord},{"reload",lua_reload_window},{"log",lua_log_message},
        {"getenv",lua_environment},{"current",lua_current_id},{"set",lua_update_settings},
        {"info",lua_window_info},{"sessions",lua_sessions},{"request",lua_session_request},{"action",lua_window_action},
        {"copy",lua_clipboard_copy},{"paste",lua_clipboard_read},{"pipe",lua_pipe},{"start",lua_task_start},{"cancel",lua_task_cancel},
        {"command_line",lua_command_line},{"available",lua_key_available},
        {"shared",lua_shared_value},{NULL,NULL}
    };
    script_host *host=calloc(1,sizeof *host);
    if (!host) return NULL;
    host->vm=vm;
    host->checking=checking!=0;
    lua_State *L=script_vm_state(vm);
    lua_newtable(L);
    lua_pushboolean(L,checking);
    lua_setfield(L,-2,"checking");
    lua_getfield(L,LUA_REGISTRYINDEX,"termen.coroutine");
    lua_setfield(L,-2,"coroutine");
    for (const luaL_Reg *p=bindings; p->name; ++p) {
        lua_pushlightuserdata(L,host);
        lua_pushcclosure(L,p->func,1);
        lua_setfield(L,-2,p->name);
    }
    if (lua_modules_open(vm,entry)) { free(host); return NULL; }
    host->dispatch=luaL_ref(L,LUA_REGISTRYINDEX);
    lua_pushcfunction(L,dispatch_lua);
    host->trampoline=luaL_ref(L,LUA_REGISTRYINDEX);
    return host;
}

int script_lua_prepare(script_host *host)
{
    lua_State *L=script_vm_state(host->vm);
    lua_rawgeti(L,LUA_REGISTRYINDEX,host->dispatch);
    lua_getfield(L,-1,"prepare");
    lua_remove(L,-2);
    lua_insert(L,-2);
    return script_vm_call(host->vm,1,1,1000);
}

typedef struct {
    const char *method,*name;
    int cols,rows;
    double value;
    const termole_shell_event *shell;
    const char *bytes;
    const termole_notification *notice;
    const process_result *process;
    const http_result *http;
} lua_request;

static int dispatch_lua(lua_State *L)
{
    script_host *host=lua_touserdata(L,1);
    const lua_request *r=lua_touserdata(L,2);
    lua_rawgeti(L,LUA_REGISTRYINDEX,host->dispatch);
    lua_getfield(L,-1,r->method);
    if (r->value==-1 && !strcmp(r->method,"complete")) {
        lua_pushinteger(L,-1);
        lua_pushstring(L,r->bytes);
        lua_call(L,2,1);
    } else if (r->process || r->http) {
        lua_pushnumber(L,r->value);
        lua_newtable(L);
        const char *error=r->http ? r->http->error : r->process->error;
        if (error) { lua_pushstring(L,error); lua_setfield(L,-2,"error"); }
        if (r->http) {
            lua_pushinteger(L,r->http->status); lua_setfield(L,-2,"status");
            lua_pushlstring(L,(const char *)r->http->body,r->http->size); lua_setfield(L,-2,"body");
        } else {
            const process_result *p=r->process;
            lua_pushboolean(L,p->write_complete); lua_setfield(L,-2,"write_complete");
            lua_pushboolean(L,p->done); lua_setfield(L,-2,"done");
            lua_pushnumber(L,p->code); lua_setfield(L,-2,"code");
            lua_pushlstring(L,(const char *)p->out.bytes,p->out.size); lua_setfield(L,-2,"stdout");
            lua_pushlstring(L,(const char *)p->err.bytes,p->err.size); lua_setfield(L,-2,"stderr");
        }
        lua_call(L,2,1);
    } else if (r->name) {
        lua_pushstring(L,r->name);
        lua_newtable(L);
        lua_pushstring(L,r->name); lua_setfield(L,-2,"type");
        lua_pushinteger(L,r->cols); lua_setfield(L,-2,"cols");
        lua_pushinteger(L,r->rows); lua_setfield(L,-2,"rows");
        if (r->shell) {
            if (r->shell->has_exit_code) {
                lua_pushinteger(L,r->shell->exit_code); lua_setfield(L,-2,"exit_code");
            }
            if (r->shell->length) {
                lua_pushlstring(L,r->bytes+r->shell->offset,r->shell->length);
                lua_setfield(L,-2,r->shell->kind==TERMOLE_COMMAND_END ? "error" : "command");
            }
            lua_pushlstring(L,r->bytes+r->shell->offset,r->shell->length);
            lua_setfield(L,-2,"text");
        }
        if (r->notice) {
            lua_pushstring(L,r->notice->title); lua_setfield(L,-2,"title");
            lua_pushstring(L,r->notice->body); lua_setfield(L,-2,"body");
            lua_pushstring(L,r->notice->id); lua_setfield(L,-2,"id");
            const termole_notification *notice=r->notice;
            lua_pushinteger(L,notice->button); lua_setfield(L,-2,"button");
            lua_pushstring(L,notice->app_name); lua_setfield(L,-2,"app_name");
            lua_pushstring(L,notice->category); lua_setfield(L,-2,"category");
            lua_pushstring(L,notice->sound_name); lua_setfield(L,-2,"sound_name");
            lua_pushboolean(L,!notice->sound_name[0] || !strcmp(notice->sound_name,"silent"));
            lua_setfield(L,-2,"muted");
            lua_createtable(L,notice->button_count,0);
            for (unsigned i=0;i<notice->button_count;++i) {
                lua_pushstring(L,notice->labels+notice->label_offsets[i]);
                lua_rawseti(L,-2,(int)i+1);
            }
            lua_setfield(L,-2,"buttons");
        }
        lua_call(L,2,1);
    } else {
        lua_pushnumber(L,r->value);
        lua_call(L,1,1);
    }
    return 1;
}

static int lua_dispatch(script_host *host,lua_request request,int fallback)
{
    lua_State *L=script_vm_state(host->vm);
    lua_rawgeti(L,LUA_REGISTRYINDEX,host->trampoline);
    lua_pushlightuserdata(L,host);
    lua_pushlightuserdata(L,&request);
    int result=fallback;
    int status=script_vm_call(host->vm,2,1,1000);
    if (host->snapshot) {
        host->release_snapshot(host->snapshot);
        host->snapshot=NULL;
    }
    free(host->shared_copy);
    host->shared_copy=NULL;
    if (status) {
        if (host->application) host->failed=true;
        app_log(APP_ERROR,"termen: %s\n",script_vm_error(L,"Lua callback failed"));
    } else if (lua_isboolean(L,-1)) result=lua_toboolean(L,-1);
    else if (lua_type(L,-1)==LUA_TNUMBER) {
        double value=lua_tonumber(L,-1);
        if (value>=0 && value<=INT32_MAX) result=(int)value;
    }
    lua_pop(L,1);
    if (host->copy) {
        script_window *window=host->io ? host->io->window : NULL;
        if (!status && window && !window->clipboard_write(window->clipboard_context,host->copy,host->copy_length))
            app_log(APP_ERROR,"termen: clipboard write failed\n");
        free(host->copy);
        host->copy=NULL;
    }
    if (host->io && strcmp(request.method,"check_keys")) {
        startup_config *next=host->config;
        host->config=NULL;
        if (!status && host->requested) {
            host->reload=true;
        } else if (!status && next && host->dirty && config_valid_settings(next) &&
                   script_check_keys(host,next) && (!next->directory_pending || config_resolve_directory(next))) {
            free(host->pending);
            host->pending=next;
            next=NULL;
        }
        free(next);
        host->dirty=host->requested=false;
    }
    return result;
}

void script_clear_shared(script_host *host)
{
    if (host) lua_dispatch(host,(lua_request){.method="clear_shared"},0);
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
        if (p->stream) handles[count++]=stream_event(p->job);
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
    maximum=lua_dispatch(host,(lua_request){.method="wait",.value=maximum},maximum);
    if (host->reading_clipboard && maximum>16) maximum=16;
    for (script_http *r=host->requests;r;r=r->next)
        if (http_poll(r->request)) return 0;
#ifndef _WIN32
    if (host->requests && maximum>16) maximum=16;
#endif
    for (script_process *p=host->processes;p;p=p->next) {
#ifdef _WIN32
        if (p->stream) {
            if (WaitForSingleObject(stream_event(p->job),0)==WAIT_OBJECT_0) return 0;
            continue;
        }
#endif
        if (maximum>5) maximum=5;
    }
    return maximum;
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

static bool taken(const startup_config *cfg,unsigned key,unsigned mods)
{
    if (!cfg) return false;
    const termole_shortcuts *keys=&cfg->shortcuts;
    if (termole_bound_action(keys,key,mods)) return true;
    for (unsigned i=0;i<keys->count;++i)
        if (keys->text[i].key==key && keys->text[i].mods==mods) return true;
    return false;
}

bool script_check_keys(script_host *host,const startup_config *cfg)
{
    if (!host) return true;
    const startup_config *saved=host->current;
    host->current=cfg;
    bool ok=lua_dispatch(host,(lua_request){.method="check_keys"},0)!=0;
    host->current=saved;
    return ok;
}

static script_window *windows;
static uint32_t next_window=1;

// One server per process. Only hosted windows join the shared list.
// Never expose a view or Lua value to a different window thread.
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
   other without either entering another Lua callback. */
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

// Only byte snapshots cross runtime boundaries. Convert JSON outside the lock.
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

static bool shared_bytes(uint32_t owner,const char *key,size_t n,const char *value,
                         size_t *size_out,char **snapshot)
{
    bool write=value!=NULL;
    size_t len=*size_out;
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
    *snapshot=copy;
    *size_out=len;
    return !failed;
}

static int lua_shared_value(lua_State *L)
{
    script_host *host=window_host(L);
    const script_io *io=host->io;
    if (!io->hosted || !io->window || !io->window->id) {
        lua_pushboolean(L,0);
        return 1;
    }
    size_t n,len=0;
    const char *key=luaL_checklstring(L,1,&n);
    const char *value=luaL_optlstring(L,2,NULL,&len);
    if (!shared_bytes(io->window->id,key,n,value,&len,&host->shared_copy))
        return luaL_error(L,"shared value limit");
    lua_pushboolean(L,1);
    if (!host->shared_copy) return 1;
    lua_pushlstring(L,host->shared_copy,len);
    free(host->shared_copy);
    host->shared_copy=NULL;
    return 2;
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

static uint32_t lua_session_id(lua_State *L,const script_io *io,int index)
{
    if (lua_isnone(L,index)) return io->window ? io->window->id : 1;
    double n=luaL_checknumber(L,index);
    if (lua_type(L,index)!=LUA_TNUMBER || !(n>=1 && n<=UINT32_MAX) || (uint32_t)n!=n)
        luaL_error(L,"invalid session id");
    return (uint32_t)n;
}

static int lua_window_info(lua_State *L)
{
    const script_io *io=window_host(L)->io;
    uint32_t id=lua_session_id(L,io,1);
    script_info info={.cols=io->cols,.rows=io->rows,.visible=io->visible};
    bool pipe=false;
    if (id==(io->window ? io->window->id : 1)) {
        if (io->window) pipe=io->window->pipe;
        if (io->info && !io->info(io->view,&info)) return luaL_error(L,"session closed");
    } else {
        lock_windows();
        script_window *target=io->window ? lookup_window(io->window,id) : NULL;
        bool valid=target && target->valid && !target->closing;
        if (valid) { info=target->snapshot; pipe=target->pipe; }
        unlock_windows();
        if (!valid) return luaL_error(L,"session closed");
    }
    lua_newtable(L);
    lua_pushnumber(L,id); lua_setfield(L,-2,"id");
    lua_pushboolean(L,pipe); lua_setfield(L,-2,"pipe");
    lua_pushinteger(L,info.cols); lua_setfield(L,-2,"cols");
    lua_pushinteger(L,info.rows); lua_setfield(L,-2,"rows");
    lua_pushboolean(L,info.visible); lua_setfield(L,-2,"visible");
    lua_pushboolean(L,info.alternate); lua_setfield(L,-2,"alternate");
    lua_pushinteger(L,info.scroll_offset); lua_setfield(L,-2,"scroll_offset");
    lua_pushstring(L,info.directory); lua_setfield(L,-2,"directory");
    lua_pushstring(L,info.title); lua_setfield(L,-2,"title");
    return 1;
}


static int lua_sessions(lua_State *L)
{
    script_window *w=window_host(L)->io->window;
    if (!w || !w->id) return luaL_error(L,"session not active");
    size_t count=1;
    if (w->hosted) {
        lock_windows();
        for (script_window *p=windows;p;p=p->next) ++count;
        unlock_windows();
    }
    uint32_t *ids=lua_newuserdata(L,count*sizeof(*ids));
    ids[0]=w->id;
    size_t n=1;
    if (w->hosted) {
        lock_windows();
        for (script_window *p=windows;p && n<count;p=p->next)
            if (p!=w && !p->closing) ids[n++]=p->id;
        unlock_windows();
    }
    lua_createtable(L,(int)n,0);
    for (size_t i=0;i<n;++i) {
        lua_pushnumber(L,ids[i]);
        lua_rawseti(L,-2,(int)i+1);
    }
    return 1;
}

static int lua_session_request(lua_State *L)
{
    static const char *const operations[]={"read","send","select",NULL};
    static const char *const sources[]={"visible","scrollback","selection","output",NULL};
    script_host *host=window_host(L);
    const script_io *io=host->io;
    uint32_t id=lua_session_id(L,io,1);
    bool peer=id!=(io->window ? io->window->id : 1);
    script_request r={.action=luaL_checkoption(L,2,NULL,operations)};
    int coords[4];
    switch (r.action) {
    case PEER_SEND:
        luaL_checktype(L,3,LUA_TSTRING);
        r.input=luaL_checklstring(L,3,&r.size);
        if (peer && r.size>1048576) return luaL_error(L,"peer input too large");
        if (peer ? !request_peer(io,id,&r) : !io->send || !io->send(io->view,r.input,r.size))
            return luaL_error(L,"cannot send input");
        return 0;
    case PEER_SELECT:
        r.block=lua_toboolean(L,3);
        if (lua_gettop(L)!=3) {
            if (lua_gettop(L)!=7) return luaL_error(L,"expected four cell coordinates");
            for (int i=0;i<4;++i) {
                double n=luaL_checknumber(L,4+i);
                if (!(n>=0 && n<=65535) || (int)n!=n) return luaL_error(L,"invalid cell coordinate");
                coords[i]=(int)n;
            }
            r.coords=coords;
        }
        if (peer ? !request_peer(io,id,&r) : !io->select || !io->select(io->view,r.coords,r.block))
            return luaL_error(L,"cannot select cells");
        return 0;
    case PEER_READ:
        r.source=luaL_checkoption(L,3,"visible",sources);
        if (lua_objlen(L,3)!=strlen(sources[r.source])) return luaL_error(L,"invalid text source");
        if (!io->release) return luaL_error(L,"text is unavailable");
        if (peer) {
            if (!request_peer(io,id,&r)) return luaL_error(L,"cannot read session text");
        } else {
            if (!io->read) return luaL_error(L,"text is unavailable");
            r.output=io->read(io->view,r.source,&r.size);
            r.release=io->release;
        }
        if (!r.output) {
            if (r.source!=SCRIPT_SELECTED && r.source!=SCRIPT_OUTPUT)
                return luaL_error(L,"cannot read session text");
            lua_pushnil(L);
            return 1;
        }
        host->snapshot=r.output;
        host->release_snapshot=r.release;
        lua_pushlstring(L,r.output,r.size);
        r.release(r.output);
        host->snapshot=NULL;
        return 1;
    }
    return 0;
}

static int lua_window_action(lua_State *L)
{
    static const char *const ops[]={"mode","launch","close",NULL};
    static const char *const modes[]={"windowed","maximized","fullscreen",NULL};
    const script_io *io=window_host(L)->io;
    if (!io->window) return luaL_error(L,"session not active");
    uint32_t id=lua_session_id(L,io,1);
    int op=luaL_checkoption(L,2,NULL,ops);
    int mode=op==0 ? luaL_checkoption(L,3,NULL,modes) : 0;
    if (!op && lua_objlen(L,3)!=strlen(modes[mode])) return luaL_error(L,"invalid window mode");
    char *line=NULL;
    if (op==1) {
        size_t n;
        const char *s=luaL_optlstring(L,3,"",&n);
        if (n>=sizeof(((startup_config *)0)->shell) || strlen(s)!=n ||
            (!lua_isnoneornil(L,3) && !s[strspn(s," \r\n\t")]) || !module_utf8(s,n))
            return luaL_error(L,"invalid command line");
        line=malloc(n+1);
        if (!line) return luaL_error(L,"out of memory");
        memcpy(line,s,n+1);
    }
    lock_windows();
    script_window *target=lookup_window(io->window,id);
    bool ok=target && !target->closing && (op!=0 || target->count<SCRIPT_MODE_LIMIT) &&
            (op!=1 || !target->launch);
    if (ok) {
        if (op==0) target->modes[target->count++]=(initial_window_mode)mode;
        else if (op==1) target->launch=line;
        else target->closing=true;
        wake_owner(target);
    }
    unlock_windows();
    if (!ok) {
        free(line);
        return luaL_error(L,"unknown, closing or busy session");
    }
    return 0;
}

char *script_window_launch(script_window *window)
{
    lock_windows();
    char *line=window->launch;
    window->launch=NULL;
    unlock_windows();
    return line;
}

bool script_window_closing(script_window *window)
{
    lock_windows();
    bool closing=window->closing;
    unlock_windows();
    return closing;
}

bool script_has_streams(const script_host *host)
{
    for (script_process *p=host ? host->processes : NULL;p;p=p->next)
        if (p->stream) return true;
    return false;
}

void script_close(script_host *host)
{
    if (!host) return;
    if (!host->checking && host->dispatch!=LUA_NOREF) lua_dispatch(host,(lua_request){.method="dispose"},0);
    while (host->requests) lua_cancel_id(host,host->requests->id);
    while (host->processes) lua_cancel_id(host,host->processes->id);
    free(host->draft);
    script_vm_close(host->vm);
    free(host->pending);
    free(host);
}

static bool dispatch_task(script_host *host)
{
    for (script_http **p=&host->requests;*p;p=&(*p)->next) {
        script_http *r=*p;
        const http_result *response=http_poll(r->request);
        if (!response) continue;
        *p=r->next;
        lua_dispatch(host,(lua_request){.method="complete",.value=r->id,.http=response},0);
        http_cancel(r->request);
        free(r);
        return true;
    }
    // Preserve the order exposed by process.pipes while rotating busy readers.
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
        if (!process_poll(task->job,&result)) continue;
        host->last_process=task->id;
        if (result.done) *p=task->next;
        lua_dispatch(host,(lua_request){.method="complete",.value=task->id,.process=&result},0);
        if (result.done) {
            process_close(task->job);
            free(task);
        }
        return true;
    }
    return false;
}

int script_app_poll(script_host *tasks)
{
    for (int i=0;i<8 && !tasks->failed && dispatch_task(tasks);++i) {}
    return !tasks->failed;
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
            char *text=r->text;
            *r=(clipboard_readback){0};
            host->reading_clipboard=false;
            host->io=io;
            lua_dispatch(host,(lua_request){.method="complete",.value=-1,.bytes=io->visible ? text : NULL},0);
            host->io=NULL;
            free(text);
            return;
        }
    }
    if (!host || host->pending || host->reload) return;
    host->io=io;
    bool due=lua_dispatch(host,(lua_request){.method="wait",.value=1},1)==0;
    if ((due && host->last_process) || !dispatch_task(host)) {
        host->last_process=0;
        lua_dispatch(host,(lua_request){.method="tick"},0);
    }
    host->io=NULL;
}

int script_shortcut(void *opaque,unsigned key,unsigned mods)
{
    script_host *host=opaque;
    if (!host || !key) return 0;
    return lua_dispatch(host,(lua_request){.method="key",.value=(double)mods*65536+key},0);
}

static bool queue_event(script_host *host,const char *event,int cols,int rows,
                        const termole_shell_event *item,const char *bytes,const termole_notification *notice)
{
    if (!host) return true;
    return lua_dispatch(host,(lua_request){.method="event",.name=event,
        .cols=cols,.rows=rows,.shell=item,.bytes=bytes,.notice=notice},0)!=0;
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
