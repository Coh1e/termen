#pragma once
#include "bell.h"

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity);
bool spawn_terminal(bell_state *children,const startup_config *cfg,const char *uri,
                    const config_char *config,const config_char *script,const config_char *grid,bool grid_pixels,initial_window_mode mode);
#ifndef _WIN32
bool gui_spawn_process(bell_state *state,const char *program,char *const *args);
#endif
