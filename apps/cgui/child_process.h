#pragma once
#include <stdbool.h>
#include <stddef.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#endif

// Borrowed for the duration of process creation. NULL inherits from the parent.
typedef struct {
#ifdef _WIN32
    const wchar_t *directory;
#else
    const char *directory;
#endif
    const char *env;
    size_t used, count;
} child_context;

#ifdef _WIN32
bool gui_spawn_streams(const char *,HANDLE,HANDLE,HANDLE,HANDLE,HANDLE *,const child_context *);
bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const child_context *cfg);
#else
bool gui_spawn_streams(pid_t *,const char *,char *const *,int,int,int,const child_context *);
bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,const child_context *cfg);
#endif
