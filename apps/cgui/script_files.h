#pragma once
#include <stddef.h>
#include <stdio.h>
#ifdef _WIN32
#include <wchar.h>
wchar_t *script_extended_path(const wchar_t *path);
wchar_t *script_wide_path(const char *name);
char *script_path(const wchar_t *path);
#else
char *script_path(const char *path);
#endif
FILE *script_open_source(const char *name);
char *script_source(const char *name, size_t *length);
// Return NULL on success or a stable diagnostic. The path is absolute UTF-8.
const char *script_replace_file(const char *path,const char *bytes,size_t size);
