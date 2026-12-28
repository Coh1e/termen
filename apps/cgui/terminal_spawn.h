#pragma once
#include "bell.h"

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity);
const config_char *receiver_directory(const startup_config *cfg,const char *uri,config_char path[4096]);
char *stream_command(const char *command,bool diagnostic,bool hosted);
bool spawn_terminal(bell_state *children,const startup_config *cfg,const char *uri,
                    const config_char *config,const config_char *script,const config_char *grid,bool grid_pixels,initial_window_mode mode,
                    bool (*hosted)(int,const config_char **),const char *command);
#ifdef _WIN32
#include <windows.h>
struct bell_child {
    HANDLE process;
    struct bell_child *next;
};
bool gui_spawn_streams(const char *,HANDLE,HANDLE,HANDLE,HANDLE,HANDLE *,const startup_config *,const wchar_t *);
bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const startup_config *cfg,const wchar_t *cwd);
#else
#include <sys/types.h>
bool gui_spawn_streams(pid_t *,const char *,char *const *,int,int,int,const startup_config *,const char *);
bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,const startup_config *cfg,const char *cwd);
bool gui_spawn_process(bell_state *state,const char *program,char *const *args);
bool gui_spawn_launcher(bell_state *state,const char *program,char *const *args);
#endif
