#pragma once
#include <stdbool.h>
#include <quickjs.h>

struct script_host;

JSValue script_write_file(JSContext *ctx,const char *entry,const char *path,const char *bytes,size_t length);
JSValue script_read_file(JSContext *ctx,const char *entry,const char *path,bool text);
JSContext *script_context(struct script_host *host);
JSValue script_evaluate_module(JSContext *ctx,const char *source,size_t length,const char *name);
void script_enable_imports(JSRuntime *rt);
