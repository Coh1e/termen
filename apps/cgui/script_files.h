#pragma once
#include <stddef.h>
#ifdef _WIN32
#include <wchar.h>
wchar_t *script_extended_path(const wchar_t *path);
#endif
// Return NULL on success or a stable diagnostic. The path is absolute UTF-8.
const char *script_replace_file(const char *path,const char *bytes,size_t size);
