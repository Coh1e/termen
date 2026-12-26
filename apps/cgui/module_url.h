#pragma once
#include <stdbool.h>
#include <stddef.h>

bool module_utf8(const char *text,size_t length);
// Internal paths use /, including Windows drive and UNC paths.
// Callers free the result. Decode before touching the filesystem.
char *module_url(const char *path);
char *module_path(const char *url);
