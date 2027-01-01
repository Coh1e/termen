#include "script/runtime.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s at %d\n", #expr, __LINE__); return 1; } } while (0)
#define RUN(vm, code) script_vm_eval(vm, "@test.lua", code, sizeof(code)-1, 1, 50)

int main(void)
{
    script_vm *a = script_vm_open(), *b = script_vm_open();
    CHECK(a && b);
    lua_State *L = script_vm_state(a);
    CHECK(!RUN(a, "value = 41; return value + 1"));
    CHECK(lua_tointeger(L, 1) == 42);
    CHECK(!RUN(b, "assert(not (value or io or os or ffi or debug or jit or package or loadfile)); return true"));
    CHECK(!RUN(a, "assert(not pcall(error, 'caught')); return true"));
    CHECK(RUN(a, "while true do pcall(function() while true do end end) end") == LUA_ERRRUN);
    lua_pop(L,2);
    CHECK(RUN(a, "while true do end") == LUA_ERRRUN);
    CHECK(strstr(lua_tostring(L, -1), "timed out"));
    CHECK(RUN(a, "return string.rep('x', 20*1024*1024)") != 0);
    CHECK(RUN(a, "local function f() return 1 + f() end; return f()") != 0);
    CHECK(RUN(a, "error('failure')") == LUA_ERRRUN);
    CHECK(strstr(lua_tostring(L, -1), "test.lua:1"));
    CHECK(RUN(a, "\033LJ") != 0);
    CHECK(!RUN(a, "return value"));
    CHECK(lua_gettop(L) == 7 && lua_tointeger(L, -1) == 41);
    script_vm_close(b);
    script_vm_close(a);
    return 0;
}
