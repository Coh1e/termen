#pragma once
#include <lua.h>
#include <stddef.h>
#include <stdint.h>

typedef struct script_vm script_vm;

script_vm *script_vm_open(void);
script_vm *script_vm_application(int allow_ffi);
void script_vm_close(script_vm *vm);
lua_State *script_vm_state(script_vm *vm);
/* A failed call leaves one error above the original stack. */
int script_vm_eval(script_vm *vm, const char *name, const char *text, size_t length,
                   int results, unsigned timeout_ms);
int script_vm_call(script_vm *vm, int args, int results, unsigned timeout_ms);
const char *script_vm_error(lua_State *L, const char *fallback);
