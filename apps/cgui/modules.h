#pragma once
#include "config.h"
#include <quickjs.h>

char *script_path(const config_char *path);
JSValue script_write_file(JSContext *ctx,const char *entry,const char *path,const char *bytes,size_t length);
JSValue script_read_file(JSContext *ctx,const char *entry,const char *path,bool text);
char *script_source(const char *name, size_t *length);
JSContext *script_context(script_host *host);
JSValue script_evaluate_module(JSContext *ctx,const char *source,size_t length,const char *name);
void script_enable_imports(JSRuntime *rt);
