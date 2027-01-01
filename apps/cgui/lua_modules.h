#pragma once
#include "script/runtime.h"

/* Replace the native function table with the private event dispatcher. */
int lua_modules_open(script_vm *vm, const char *entry);
struct script_host;
struct script_host *script_lua_open(script_vm *vm, const char *entry, int checking);
struct script_host *script_app_tasks(script_vm *vm);
void script_app_bind(struct script_host *tasks,int dispatch);
int script_app_poll(struct script_host *tasks);
int script_lua_prepare(struct script_host *host);
