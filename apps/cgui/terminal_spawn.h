#pragma once
#include "bell.h"
#include "child_process.h"

static inline child_context child_settings(const startup_config *cfg)
{
    if (!cfg) return (child_context){0};
    return (child_context){
        cfg->has_directory && !cfg->directory_pending ? cfg->directory : NULL,
        cfg->child_env,cfg->child_env_used,cfg->child_env_count
    };
}

bool local_directory(const char *uri,const char *host,config_char *path,size_t capacity);
const config_char *receiver_directory(const startup_config *cfg,const char *uri,config_char path[4096]);
void send_snapshot(struct pipe_job **jobs,const char *command,const char *data,size_t size,
                   const startup_config *cfg,const char *uri);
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
#else
#include <sys/types.h>
bool gui_spawn_process(bell_state *state,const char *program,char *const *args);
bool gui_spawn_launcher(bell_state *state,const char *program,char *const *args);
#endif
