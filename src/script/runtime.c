#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#else
#include <windows.h>
#endif
#include "runtime.h"
#include "core/unicode.h"
#include <string.h>
#include <lauxlib.h>
#include <lualib.h>
#include <luajit.h>
#include <stdlib.h>

struct script_vm {
    lua_State *state;
    size_t used;
    uint64_t deadline;
    unsigned depth;
    int application, ffi;
};

static uint64_t millis(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return UINT64_MAX;
    return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

static void *allocate(void *data, void *ptr, size_t before, size_t after)
{
    script_vm *vm = data;
    size_t retained = vm->used - (ptr ? before : 0);
    if (!after) {
        free(ptr);
        vm->used = retained;
        return NULL;
    }
    if (after > (vm->application ? 128u : 16u) * 1024 * 1024 - retained) return NULL;
    void *result = realloc(ptr, after);
    if (result) vm->used = retained + after;
    return result;
}

static void interrupt(lua_State *L, lua_Debug *event)
{
    (void)event;
    void *data;
    lua_getallocf(L, &data);
    if (millis() >= ((script_vm *)data)->deadline)
        luaL_error(L, "Lua execution timed out");
}

/* A script can recover from a Lua error, but cannot catch its time limit. */
static int protected_call(lua_State *L)
{
    int args=lua_gettop(L)-1;
    if (args<0) return luaL_error(L,"expected a function");
    int status=lua_pcall(L,args,LUA_MULTRET,0);
    interrupt(L,NULL);
    lua_pushboolean(L,status==0);
    lua_insert(L,1);
    return lua_gettop(L);
}

static int initialize(lua_State *L)
{
    /* Compiled loops can skip instruction hooks in the window process. */
    script_vm *vm=lua_touserdata(L,1);
    if (!luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | (vm->application ? LUAJIT_MODE_ON : LUAJIT_MODE_OFF)))
        return luaL_error(L, "Cannot set JIT mode");
    const luaL_Reg libs[] = {
        {"", luaopen_base}, {"string", luaopen_string}, {"table", luaopen_table},
        {"math", luaopen_math}, {"bit", luaopen_bit}, {NULL, NULL}
    };
    for (const luaL_Reg *lib = libs; lib->name; ++lib) {
        lua_pushcfunction(L, lib->func);
        lua_pushstring(L, lib->name);
        lua_call(L, 1, 0);
    }
    if (vm->ffi) {
        lua_pushcfunction(L,luaopen_ffi);
        lua_pushliteral(L,"ffi");
        lua_call(L,1,1);
        lua_setfield(L,LUA_REGISTRYINDEX,"termen.ffi");
    }
    lua_pushcfunction(L,protected_call);
    lua_setglobal(L,"pcall");
    lua_getglobal(L,"coroutine");
    lua_setfield(L,LUA_REGISTRYINDEX,"termen.coroutine");
    const char *omit[] = {"dofile", "loadfile", "loadstring", "load", "newproxy",
        "getfenv", "setfenv", "print", "coroutine", "xpcall", NULL};
    for (const char **key = omit; *key; ++key) {
        lua_pushnil(L);
        lua_setglobal(L, *key);
    }
    return 0;
}

static script_vm *open_vm(int application,int allow_ffi)
{
    script_vm *vm = calloc(1, sizeof(*vm));
    if (!vm) return NULL;
    vm->application=application;
    vm->ffi=allow_ffi;
    vm->state = lua_newstate(allocate, vm);
    if (!vm->state || lua_cpcall(vm->state, initialize, vm)) {
        script_vm_close(vm);
        return NULL;
    }
    return vm;
}

script_vm *script_vm_open(void) { return open_vm(0,0); }
script_vm *script_vm_application(int allow_ffi) { return open_vm(1,allow_ffi); }

void script_vm_close(script_vm *vm)
{
    if (!vm) return;
    if (vm->state) lua_close(vm->state);
    free(vm);
}

lua_State *script_vm_state(script_vm *vm)
{
    return vm->state;
}

static int traceback(lua_State *L)
{
    const char *message = script_vm_error(L, "Lua error");
    luaL_traceback(L, L, message ? message : "Lua error", 1);
    return 1;
}

int script_vm_call(script_vm *vm, int args, int results, unsigned timeout_ms)
{
    lua_State *L = vm->state;
    int index = lua_gettop(L) - args;
    lua_pushcfunction(L, traceback);
    lua_insert(L, index);
    uint64_t previous = vm->deadline, now = millis();
    uint64_t end = now > UINT64_MAX - timeout_ms ? UINT64_MAX : now + timeout_ms;
    if (!vm->depth || end < previous) vm->deadline = end;
    if (!vm->depth++ && !vm->application) lua_sethook(L, interrupt, LUA_MASKCOUNT, 4096);
    int status = lua_pcall(L, args, results, index);
    if (!--vm->depth) lua_sethook(L, NULL, 0, 0);
    vm->deadline = previous;
    lua_remove(L, index);
    return status;
}

int script_vm_eval(script_vm *vm, const char *name, const char *text, size_t length,
                   int results, unsigned timeout_ms)
{
    int status = luaL_loadbufferx(vm->state, text, length, name, "t");
    return status ? status : script_vm_call(vm, 0, results, timeout_ms);
}

const char *script_vm_error(lua_State *L, const char *fallback)
{
    static _Thread_local char line[192];
    if (!L || !lua_gettop(L) || lua_type(L,-1)!=LUA_TSTRING) return fallback;
    size_t remaining=0, used=0;
    const char *text=lua_tolstring(L,-1,&remaining);
    termole_utf8_decoder decoder={0};
    while (remaining && used+4<sizeof line) {
        const char *begin=text;
        uint32_t cp;
        if (!termole_utf8_next(&decoder,&text,&remaining,&cp) || decoder.malformed) return fallback;
        if (cp=='\n' && remaining>=16 && !memcmp(text,"stack traceback:",16)) break;
        if (cp<32 || (cp>=127 && cp<=159) || cp==0x2028 || cp==0x2029) line[used++]=' ';
        else {
            memcpy(line+used,begin,(size_t)(text-begin));
            used+=(size_t)(text-begin);
        }
    }
    line[used]=0;
    return used ? line : fallback;
}
