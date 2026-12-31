#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "common/native_text.h"
typedef native_char share_char;

typedef struct {
    uint32_t pid;
    uint64_t instance;
    bool pipe_io;
} share_identity;

#ifdef __cplusplus
extern "C" {
#endif
bool share_prepare(bool enabled, bool pipe_io);
bool share_listen(void);
void share_stop(void);
typedef struct {
    void *context;
    int (*read)(void *,char *,size_t);
    bool (*write)(void *,bool,const char *,size_t);
    bool (*alive)(void *);
    void (*detach_ready)(void *);
#ifdef _WIN32
    void *const *streams;
#else
    const int *streams;
#endif
    void (*inherited)(void *);
    const share_char *client_directory;
    const struct cli_request *request; /* borrowed for the callback */
} hosted_io;
typedef int (*hosted_entry)(int,share_char **,const hosted_io *);
int server_run(const share_char *pid_target, hosted_entry entry);
int server_client(int argc,share_char **argv,const struct cli_request *request);
bool server_spawn(int argc,const share_char **argv);
bool server_list(uint32_t pid);
typedef struct reload_window {
    struct reload_window *next;
    bool source, requested, preparing, applying;
} reload_window;
void reload_attach(reload_window *window,bool source);
void reload_detach(reload_window *window);
// Each successful take must vote before mutating live state, then finish
// after committing or releasing its rejected candidate on the UI thread.
bool reload_take(reload_window *window);
bool reload_vote(reload_window *window,bool valid);
void reload_clear_once(void (*clear)(uint32_t));
bool reload_grid_ready(bool valid);
void reload_done(reload_window *window,bool applied);
int reload_client(uint32_t pid);
int share_query(bool list,uint32_t server,const share_char *session_id,bool use_current);

bool metadata_start(share_identity identity);
bool metadata_query(uint32_t pid, share_identity *identity);
void metadata_stop(void);
#ifdef __cplusplus
}
#endif
