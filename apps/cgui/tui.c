#define _POSIX_C_SOURCE 200809L
#include "common/diagnostic.h"
#include <termole/tui.h>
#include "script_files.h"
#include "tui_ipc.h"
#include "lua_modules.h"
#include "host.h"
#include <lauxlib.h>
#include "confirmation.h"
#include "gui/paste.h"
#include "core/unicode.h"
#include "core/utf8_encode.h"
#include "ipc/share.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <poll.h>
#include <unistd.h>
#include <time.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#else
extern char **environ;
#endif
#endif

enum { DISPLAY, OUTPUT, DIAGNOSTIC };

static bool isolate,worker;
static _Thread_local const hosted_io *channel;
void tui_set_host(const hosted_io *io) { channel=io; }

struct tui_program {
    script_host *tasks;
    tui_link *link;
    script_vm *vm;
    int dispatch, invoke;
    const hosted_io *host;
    termole_vt *vt;
    uint64_t revision;
    int cols, rows, code;
    bool done, pipe_io, pipe_error, eof, confirmation;

    char input[16384 + 4];
    size_t tail;
};

static uint64_t milliseconds(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static bool write_stream(tui_program *app,int stream,const char *bytes,size_t size)
{
    if (worker) return tui_emit(stream,0,bytes,size);
    if ((stream==OUTPUT && app->pipe_io) || (stream==DIAGNOSTIC && app->pipe_error)) {
        if (app->host) return app->host->write(app->host->context,stream==DIAGNOSTIC,bytes,size);
        FILE *file=stream==OUTPUT ? stdout : stderr;
        return fwrite(bytes,1,size,file)==size && !fflush(file);
    }
    ++app->revision;
    return termole_vt_feed(app->vt,bytes,size)==TERMOLE_CORE_OK;
}

void tui_close(tui_program *app)
{
    if (!app) return;
    tui_disconnect(app->link);
    if (app->tasks) script_close(app->tasks);
    else script_vm_close(app->vm);
    free(app);
}

static const char *const titles[]={
        "Paste text that may run commands?", "Open this URL?", "Open URL with this command?",
        "Run this command?", "Read clipboard?", "Read primary selection?"
};

static char *confirmation_preview(const confirmation_request *r,size_t *length,size_t *count)
{
    /* A read request must never disclose the contents it is asking for. */
    size_t left=r->kind>=CONFIRM_CLIPBOARD ? 0 : r->size;
    if (left>(16*1024*1024-1)/3 || (left && !r->detail)) return NULL;
    char *preview=malloc(left*3+1);
    if (!preview) return NULL;
    const char *s=r->detail;
    size_t n=0,lines=left ? 1 : 0;
    termole_utf8_decoder decoder={0};
    uint32_t cp;
    while (termole_utf8_next(&decoder,&s,&left,&cp)) {
        if (decoder.malformed) break;
        if (cp=='\r' || cp=='\n') {
            if (cp=='\r' && left && *s=='\n') { ++s; --left; }
            preview[n++]='\n';
            ++lines;
        } else n+=termole_utf8_encode(paste_preview_character(cp),preview+n);
    }
    if (decoder.malformed || decoder.remaining) {
        free(preview);
        return NULL;
    }
    *length=n;
    *count=lines;
    return preview;
}

enum { APP_WIDTH=3, APP_EXIT, APP_SIZE, APP_NOW, APP_SLICE, APP_WRAP };

static int text_range(lua_State *L,const char *text,size_t n,bool wrap)
{
    double offset=wrap ? 0 : luaL_checknumber(L,2);
    double width=luaL_checknumber(L,wrap ? 2 : 3);
    if (!(offset>=0 && offset<=INT32_MAX && (int)offset==offset &&
          width>=(wrap ? 1 : 0) && width<=INT32_MAX && (int)width==width))
        return luaL_error(L,"invalid cell range");
    termole_grapheme state={0};
    termole_utf8_decoder decoder={0};
    const char *p=text,*cluster=text,*first=wrap ? text : NULL,*last=NULL;
    uint32_t cp;
    size_t used=0;
    int rows=0;
    if (wrap) lua_newtable(L);
    while (true) {
        const char *end=p;
        bool more=termole_utf8_next(&decoder,&p,&n,&cp);
        if (decoder.malformed || decoder.remaining) return luaL_error(L,"invalid UTF-8");
        if (more && !termole_grapheme_break(&state,cp)) continue;
        if (end>cluster) {
            int cells=termole_text_width(cluster,(size_t)(end-cluster));
            bool newline=*cluster=='\n' || *cluster=='\r';
            if (wrap && (newline || (used && used+cells>width))) {
                lua_pushlstring(L,first,(size_t)(cluster-first));
                lua_rawseti(L,-2,++rows);
                first=newline ? end : cluster;
                used=0;
            }
            if (!wrap && used>=offset && used+cells<=offset+width) {
                if (!first) first=cluster;
                last=end;
            }
            used+=cells;
        }
        cluster=end;
        if (!more) break;
    }
    if (wrap) {
        lua_pushlstring(L,first,(size_t)(p-first));
        lua_rawseti(L,-2,++rows);
    } else lua_pushlstring(L,first ? first : "",first ? (size_t)(last-first) : 0);
    return 1;
}

static int push_size(lua_State *L,const tui_program *app)
{
    lua_newtable(L);
    lua_pushinteger(L,app->cols); lua_setfield(L,-2,"cols");
    lua_pushinteger(L,app->rows); lua_setfield(L,-2,"rows");
    return 1;
}

static int app_api(lua_State *L)
{
    tui_program *app=lua_touserdata(L,lua_upvalueindex(1));
    int op=lua_tointeger(L,lua_upvalueindex(2));
    if (op==APP_SIZE) return push_size(L,app);
    if (op==APP_NOW) { lua_pushnumber(L,milliseconds()); return 1; }
    if (op==APP_EXIT) {
        double code=luaL_optnumber(L,1,0);
        if (!(code>=INT32_MIN && code<=INT32_MAX && code==(int)code))
            return luaL_error(L,"invalid exit code");
        if (app->confirmation && (app->done || lua_gettop(L)!=1 || lua_type(L,1)!=LUA_TNUMBER))
            app->code=1;
        else if (!app->done) app->code=(int)code;
        app->done=true;
        return 0;
    }
    size_t n;
    const char *text=luaL_checklstring(L,1,&n);
    if (op==APP_WRAP || op==APP_SLICE) return text_range(L,text,n,op==APP_WRAP);
    if (op==APP_WIDTH) {
        lua_pushinteger(L,termole_text_width(text,n));
        return 1;
    }
    if (!write_stream(app,op,text,n)) return luaL_error(L,"TUI write failed");
    return 0;
}

static void push_native(lua_State *L,const tui_char *text,size_t length)
{
#ifdef _WIN32
    if (!length) { lua_pushliteral(L,""); return; }
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,(int)length,NULL,0,NULL,NULL);
    if (!n) luaL_error(L,"invalid UTF-16");
    char *bytes=lua_newuserdata(L,n);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,(int)length,bytes,n,NULL,NULL);
    lua_pushlstring(L,bytes,n);
    lua_remove(L,-2);
#else
    lua_pushlstring(L,text,length);
#endif
}

static void push_environment(lua_State *L,const tui_char *s)
{
    size_t n=0;
    while (s[n] && s[n]!='=') ++n;
    if (!n || !s[n]) return;
    size_t end=n+1;
    while (s[end]) ++end;
    push_native(L,s,n);
    push_native(L,s+n+1,end-n-1);
    lua_rawset(L,-3);
}

typedef struct {
    const tui_options *opts;
    tui_program *app;
    const confirmation_request *request;
    char *preview;
    size_t length,lines;
#ifdef _WIN32
    wchar_t *environment;
#endif
} app_setup;

static int install_app(lua_State *L)
{
    app_setup *setup=lua_touserdata(L,1);
    const tui_options *opts=setup->opts;
    static const char *const names[]={"write","stdout","stderr","width","exit","size","now","slice","wrap"};
    lua_newtable(L);
    lua_pushboolean(L,1); lua_setfield(L,-2,"tty");
    lua_getfield(L,LUA_REGISTRYINDEX,"termen.coroutine"); lua_setfield(L,-2,"coroutine");
    if (!setup->request) {
        setup->app->tasks=script_app_tasks(setup->app->vm);
        if (!setup->app->tasks) return luaL_error(L,"cannot create application tasks");
    }
    lua_pushboolean(L,worker); lua_setfield(L,-2,"isolated");
    lua_pushboolean(L,worker && !setup->request); lua_setfield(L,-2,"jit");
    lua_getfield(L,LUA_REGISTRYINDEX,"termen.ffi"); lua_setfield(L,-2,"ffi");
    for (unsigned i=0;i<sizeof names/sizeof *names;++i) {
        lua_pushlightuserdata(L,setup->app);
        lua_pushinteger(L,i);
        lua_pushcclosure(L,app_api,2);
        lua_setfield(L,-2,names[i]);
    }
    lua_newtable(L);
    for (int i=0;i<opts->count;++i) {
        size_t n=0;
        while (opts->args[i][n]) ++n;
        push_native(L,opts->args[i],n);
        lua_rawseti(L,-2,i+1);
    }
    lua_setfield(L,-2,"args");
    if (setup->request) {
        enum confirmation_kind kind=setup->request->kind;
        lua_newtable(L);
        lua_pushstring(L,confirmation_name(kind)); lua_setfield(L,-2,"type");
        lua_pushstring(L,titles[kind]); lua_setfield(L,-2,"title");
        lua_pushlstring(L,setup->preview,setup->length); lua_setfield(L,-2,"preview");
        lua_pushinteger(L,setup->length); lua_setfield(L,-2,"bytes");
        lua_pushinteger(L,setup->lines); lua_setfield(L,-2,"lines");
        lua_setfield(L,-2,"request");
    }
    lua_newtable(L);
#ifdef _WIN32
    for (wchar_t *s=setup->environment;s && *s;s+=wcslen(s)+1) push_environment(L,s);
#else
    for (char **s=environ;*s;++s) push_environment(L,*s);
#endif
    lua_setfield(L,-2,"env");
    return 1;
}

typedef struct {
    tui_program *app;
    const char *method,*event,*text;
    size_t size;
    int x,y;
} app_event;

static int call_app(lua_State *L)
{
    const app_event *e=lua_touserdata(L,1);
    lua_rawgeti(L,LUA_REGISTRYINDEX,e->app->dispatch);
    lua_getfield(L,-1,e->method);
    if (e->event) {
        lua_pushstring(L,e->event);
        if (!strcmp(e->event,"resize")) push_size(L,e->app);
        else if (!strcmp(e->event,"mouse")) {
            lua_newtable(L);
            lua_pushstring(L,e->text); lua_setfield(L,-2,"type");
            lua_pushinteger(L,e->x); lua_setfield(L,-2,"x");
            lua_pushinteger(L,e->y); lua_setfield(L,-2,"y");
        } else if (e->text) lua_pushlstring(L,e->text,e->size);
        else lua_pushnil(L);
    }
    lua_call(L,e->event ? 2 : 0,1);
    return 1;
}

static void app_error(tui_program *app)
{
    lua_State *L=script_vm_state(app->vm);
    const char *message=!app->confirmation && lua_isstring(L,-1) ? lua_tostring(L,-1) : "script error";
    app_log(APP_ERROR,"termen: TUI: %s\n",message);
    app->done=true;
    app->code=1;
}

static bool app_invoke(tui_program *app,app_event event)
{
    if (app->done) return false;
    if (app->link) {
        unsigned op=!strcmp(event.event,"data") ? TUI_DATA :
            !strcmp(event.event,"eof") ? TUI_EOF : !strcmp(event.event,"key") ? TUI_KEY :
            !strcmp(event.event,"mouse") ? TUI_MOUSE : TUI_RESIZE;
        if (!tui_enqueue(app->link,op,op==TUI_RESIZE ? app->cols : event.x,
                op==TUI_RESIZE ? app->rows : event.y,event.text,
                op==TUI_MOUSE ? strlen(event.text) : event.size)) {
            app->done=true;
            app->code=1;
        }
        return !app->done;
    }
    event.app=app;
    if (!event.method) event.method="input";
    lua_State *L=script_vm_state(app->vm);
    lua_rawgeti(L,LUA_REGISTRYINDEX,app->invoke);
    lua_pushlightuserdata(L,&event);
    if (script_vm_call(app->vm,1,1,1000)) app_error(app);
    bool result=lua_toboolean(L,-1);
    lua_pop(L,1);
    return result;
}

static bool start_lua(tui_program *app,const tui_options *opts,const char *name,
                      const char *text,size_t length,const confirmation_request *request)
{
    app->vm=worker && !request ? script_vm_application(opts->allow_ffi) : script_vm_open();
    if (!app->vm) return false;
    lua_State *L=script_vm_state(app->vm);
    app_setup setup={.opts=opts,.app=app,.request=request};
    if (request) {
        app->eof=true;
        setup.preview=confirmation_preview(request,&setup.length,&setup.lines);
        if (!setup.preview) { app->done=true; app->code=1; return true; }
    }
#ifdef _WIN32
    setup.environment=GetEnvironmentStringsW();
#endif
    lua_pushcfunction(L,install_app);
    lua_pushlightuserdata(L,&setup);
    int status=script_vm_call(app->vm,1,1,1000);
    free(setup.preview);
#ifdef _WIN32
    if (setup.environment) FreeEnvironmentStringsW(setup.environment);
#endif
    if (status || lua_modules_open(app->vm,name)) { app_error(app); return false; }
    app->dispatch=luaL_ref(L,LUA_REGISTRYINDEX);
    if (app->tasks) script_app_bind(app->tasks,app->dispatch);
    lua_pushcfunction(L,call_app);
    app->invoke=luaL_ref(L,LUA_REGISTRYINDEX);
    const char *label=lua_pushfstring(L,"@%s",name);
    if (luaL_loadbufferx(L,text,length,label,"t")) { app_error(app); return !app->confirmation; }
    lua_remove(L,-2);
    if (script_vm_call(app->vm,0,0,1000)) app_error(app);
    return true;
}

static tui_program *open_program(const tui_options *opts, termole_vt *vt, int columns, int rows,
                                 const confirmation_request *request)
{
    char *name = script_path(opts->path);
    size_t length;
    char *source = name ? script_source(name, &length) : NULL;
    tui_program *app = source ? calloc(1, sizeof(*app)) : NULL;
    if (!app) goto fail;
    app->cols = columns;
    app->rows = rows;
    app->vt = vt;
    app->confirmation=request!=NULL;
    app->host=request ? NULL : channel;
    app->pipe_io = opts->pipe_io;
    app->pipe_error = opts->pipe_error;
    app->revision = 1;
#ifdef _WIN32
    if (!app->host && app->pipe_io) _setmode(_fileno(stdout), _O_BINARY);
    if (!app->host && app->pipe_error) _setmode(_fileno(stderr), _O_BINARY);
#endif
    if (isolate) {
        app->link=tui_connect();
        if (!app->link || !tui_enqueue(app->link,TUI_OPEN,columns,rows,name,strlen(name))) goto fail;
        for (int i=0;i<opts->count;++i) {
            size_t n=0;
            while (opts->args[i][n]) ++n;
            if (!tui_enqueue(app->link,TUI_ARG,0,0,(const char *)opts->args[i],n*sizeof(tui_char))) goto fail;
        }
        if (request) {
            app->eof=true;
            size_t n=request->kind>=CONFIRM_CLIPBOARD ? 0 : request->size;
            if ((n && !request->detail) ||
                !tui_enqueue(app->link,TUI_DIALOG,request->kind,0,request->detail,n)) goto fail;
        }
        if (!tui_enqueue(app->link,TUI_SOURCE,opts->allow_ffi,0,source,length)) goto fail;
    } else if (!start_lua(app,opts,name,source,length,request)) goto fail;
    free(name);
    free(source);
    return app;
fail:
    free(name);
    free(source);
    tui_close(app);
    return NULL;
}

tui_program *tui_open(const tui_options *opts,termole_vt *vt,int columns,int rows)
{
    return open_program(opts,vt,columns,rows,NULL);
}

tui_program *confirmation_open(const tui_char *path,termole_vt *vt,int columns,int rows,
                               const confirmation_request *request)
{
    if (!path || !vt || !request || (unsigned)request->kind>=CONFIRM_COUNT) return NULL;
    tui_options opts={.path=path};
    return open_program(&opts,vt,columns,rows,request);
}

static bool read_input(tui_program *app)
{
    if (app->link && !tui_writable(app->link)) return false;
    int count = 0;
    char *dst = app->input + app->tail;
    if (app->host && app->pipe_io) {
        count=app->host->read(app->host->context,dst,16384);
        if (count<0) return false;
    } else if (app->pipe_io) {
#ifdef _WIN32
        HANDLE file = GetStdHandle(STD_INPUT_HANDLE);
        DWORD type = GetFileType(file), available = 16384, n = 0;
        if (type == FILE_TYPE_PIPE) {
            if (!PeekNamedPipe(file, NULL, 0, NULL, &available, NULL)) available = 0;
            else if (!available) return false;
        }
        if (type != FILE_TYPE_CHAR && available &&
            ReadFile(file, dst, available > 16384 ? 16384 : available, &n, NULL)) count = (int)n;
#else
        if (!isatty(STDIN_FILENO)) {
            struct pollfd fd = { STDIN_FILENO, POLLIN, 0 };
            int ready = poll(&fd, 1, 0);
            if (!ready || (ready < 0 && errno == EINTR)) return false;
            count = (int)read(STDIN_FILENO, dst, 16384);
            if (count < 0 && (errno == EAGAIN || errno == EINTR)) return false;
        }
#endif
    }
    size_t size = app->tail + (count > 0 ? (size_t)count : 0);
    size_t complete = size;
    if (count > 0) {
        size_t lead = size - 1;
        while (lead && size - lead < 4 && ((unsigned char)app->input[lead] & 0xc0) == 0x80)
            --lead;
        unsigned char ch = app->input[lead];
        size_t need = ch >= 0xf0 ? 4 : ch >= 0xe0 ? 3 : ch >= 0xc0 ? 2 : 1;
        if (size - lead < need) complete = lead;
    }
    if (complete) app_invoke(app,(app_event){.event="data",.text=app->input,.size=complete});
    app->tail = size - complete;
    memmove(app->input, app->input + complete, app->tail);
    if (count <= 0) {
        app->eof = true;
        app_invoke(app,(app_event){.event="eof"});
    }
    return count > 0;
}

/* Deliver queued data and EOF before dispatching keys to a freshly opened
   selector. Bound each turn so a continuous writer cannot starve the UI. */
static void drain_input(tui_program *app)
{
    for (unsigned i = 0; i < 16 && !app->done && !app->eof; ++i)
        if (!read_input(app)) break;
}

static bool receive_output(void *context,const tui_header *header,const char *bytes)
{
    tui_program *app=context;
    if (app->done) return false;
    if (header->type==TUI_EXIT) {
        if (header->size) return false;
        app->done=true;
        app->code=header->x;
        return true;
    }
    if (header->type==TUI_ALIVE) return header->size==0;
    return write_stream(app,header->type,bytes,header->size);
}

bool tui_poll(tui_program *app, int *code)
{
    if (app->host && !app->host->alive(app->host->context)) {
        *code=1;
        return false;
    }
    drain_input(app);
    if (app->link) {
        if (!app->done && !tui_service(app->link,app,receive_output,milliseconds()) && !app->done) {
            app->done=true;
            app->code=1;
            app_log(APP_ERROR,"termen: Lua worker stopped or timed out\n");
        }
        *code=app->code;
        return !app->done;
    }
    if (app->tasks && !app->done && !script_app_poll(app->tasks)) {
        app->code=1;
        app->done=true;
    }
    app_invoke(app,(app_event){.method="tick"});
    if (app->confirmation && !app->done && !app_invoke(app,(app_event){.method="interactive"})) {
        app->done=true;
        app->code=1;
    }
    *code=app->code;
    return !app->done;
}

void tui_key(tui_program *app, const char *bytes, size_t size)
{
    drain_input(app);
    if (app->done) return;
    static const struct { const char *seq, *key; } names[] = {
        {"\r","Enter"}, {"\n","Enter"}, {"\t","Tab"}, {"\033","Escape"},
        {"\177","Backspace"}, {"\b","Backspace"}, {"\033[A","Up"}, {"\033[B","Down"},
        {"\033[C","Right"}, {"\033[D","Left"}, {"\033[H","Home"}, {"\033[F","End"},
        {"\033[2~","Insert"}, {"\033[3~","Delete"}, {"\033[5~","PageUp"}, {"\033[6~","PageDown"}
    };
    for (size_t i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
        if (size == strlen(names[i].seq) && !memcmp(bytes, names[i].seq, size)) {
            app_invoke(app,(app_event){.event="key",.text=names[i].key,.size=strlen(names[i].key)});
            return;
        }
    }
    if (size) app_invoke(app,(app_event){.event="key",.text=bytes,.size=size});
}

void tui_resize(tui_program *app, int columns, int rows)
{
    if (app->cols == columns && app->rows == rows) return;
    app->cols = columns;
    app->rows = rows;
    ++app->revision;
    app_invoke(app,(app_event){.event="resize"});
}

void tui_mouse(tui_program *app, const char *type, int x, int y)
{
    if (app) app_invoke(app,(app_event){.event="mouse",.text=type,.x=x,.y=y});
}

uint64_t tui_revision(const tui_program *app) { return app->revision; }

static int worker_loop(tui_program *app,int *status)
{
    uint64_t last=milliseconds();
    int wait=0,code=1;
    while (tui_poll(app,&code)) {
        uint64_t now=milliseconds();
        if (now-last>=250) {
            if (!tui_emit(TUI_ALIVE,0,NULL,0)) return 1;
            last=now;
        }
        tui_header h;
        char *p=NULL;
        int ready=tui_receive_input(&h,&p,wait);
        if (ready<0) return 1;
        wait=ready ? 0 : 8;
        if (!ready) continue;
        app_event e={.text=p,.size=h.size,.x=h.x,.y=h.y};
        switch (h.type) {
        case TUI_KEY: e.event="key"; break;
        case TUI_MOUSE: e.event="mouse"; break;
        case TUI_RESIZE:
            if (h.x<=0 || h.y<=0) { free(p); return 1; }
            app->cols=h.x;
            app->rows=h.y;
            e.event="resize";
            break;
        case TUI_DATA: e.event="data"; break;
        case TUI_EOF: e.event="eof"; e.text=NULL; break;
        default: free(p); return 1;
        }
        app_invoke(app,e);
        free(p);
    }
    *status=code;
    return 0;
}

static int run_worker(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    setvbuf(stdin,NULL,_IONBF,0);
    tui_program app={.eof=true};
    tui_options opts={0};
    confirmation_request request={0};
    char *name=NULL,*data=NULL;
    const tui_char **args=NULL;
    size_t total=0;
    int result=1,status=1;
    while (true) {
        tui_header h;
        int ready=tui_receive_input(&h,&data,8);
        if (ready<0) break;
        if (!ready) continue;
        total+=sizeof h+h.size;
        if (total>4*1024*1024) break;
        if (!name) {
            if (h.type!=TUI_OPEN || !h.size || h.x<=0 || h.y<=0 || memchr(data,0,h.size)) break;
            name=data;
            app.cols=h.x;
            app.rows=h.y;
        } else if (h.type==TUI_ARG && !app.confirmation) {
            if (opts.count>=65535 || h.size%sizeof(tui_char)) break;
            void *next=realloc(args,(opts.count+1)*sizeof *args);
            if (!next) break;
            args=next;
            args[opts.count++]=(const tui_char *)data;
        } else if (h.type==TUI_DIALOG && !app.confirmation && !opts.count) {
            if ((unsigned)h.x>=CONFIRM_COUNT) break;
            app.confirmation=true;
            request=(confirmation_request){h.x,data,h.size};
        } else if (h.type==TUI_SOURCE) {
            opts.args=args;
            opts.allow_ffi=h.x && !app.confirmation;
            if (start_lua(&app,&opts,name,data,h.size,app.confirmation ? &request : NULL))
                result=worker_loop(&app,&status);
            else result=0;
            break;
        } else break;
        data=NULL;
    }
    free(data);
    free((void *)request.detail);
    free(name);
    for (int i=0;i<opts.count;++i) free((void *)args[i]);
    free(args);
    if (app.tasks) script_close(app.tasks);
    else script_vm_close(app.vm);
    /* Finish task cleanup before the parent can release the worker. */
    if (!result && !tui_emit(TUI_EXIT,status,NULL,0)) return 1;
    return result;
}

bool tui_entry(int argc,tui_char **argv,int *status)
{
#ifdef _WIN32
    worker=argc==2 && !wcscmp(argv[1],L"--termen-lua-worker");
#else
    worker=argc==2 && !strcmp(argv[1],"--termen-lua-worker");
#endif
    isolate=!worker;
    if (worker) *status=run_worker();
    return worker;
}

#ifndef _WIN32
int tui_poll_fd(tui_program *app,bool input)
{
    if (!app || app->done || !app->link) return -1;
    if (!input) return tui_link_fd(app->link);
    return !app->host && app->pipe_io && !app->eof && tui_writable(app->link) ? STDIN_FILENO : -1;
}
#endif
