#pragma once
#include "bell.h"

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity);
const config_char *receiver_directory(const startup_config *cfg,const char *uri,config_char path[4096]);
bool spawn_terminal(bell_state *children,const startup_config *cfg,const char *uri,
                    const config_char *config,const config_char *script,const config_char *grid,bool grid_pixels,initial_window_mode mode);
#ifdef _WIN32
#include <windows.h>
bool gui_spawn_hidden(const char *command,HANDLE input,HANDLE *child,const startup_config *cfg,const wchar_t *cwd);
#else
#include <sys/types.h>
bool gui_spawn_redirected(pid_t *pid,const char *program,char *const *args,int input,const startup_config *cfg,const char *cwd);
bool gui_spawn_process(bell_state *state,const char *program,char *const *args);
#endif
