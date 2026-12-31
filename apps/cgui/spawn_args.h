#pragma once
#include "common/native_text.h"
#include <stdbool.h>

typedef struct {
    const native_char *config,*script,*directory,*grid,*shell;
    const native_char *const *overrides;
    size_t count;
    bool pixels,maximized,fullscreen;
} spawn_settings;

#ifdef __cplusplus
extern "C" {
#endif
// All fields and callback arguments are borrowed for this synchronous call.
bool launch_terminal(const spawn_settings *settings, bool (*hosted)(int,const native_char **),
                     void *children);
#ifndef _WIN32
bool launch_local_terminal(void *children,char **args);
#endif
#ifdef __cplusplus
}
#endif
