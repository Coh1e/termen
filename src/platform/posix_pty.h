#pragma once
#include <stdbool.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char *const *argv;
    const char *working_directory;
    unsigned short columns, rows;
    bool pipe_io, pipe_error;
    char **environment; /* complete child environment, or NULL to inherit */
    bool confirm_exec;
    const int *streams; /* Borrowed CLOEXEC descriptors above stderr, or NULL. */
    const char *image; /* Optional executable distinct from argv[0]. */
    bool guard_group; /* Linux hosted pipes: caller reaps a sibling in the PTY group. */
} PosixPtyOptions;

typedef struct {
    int master;
    pid_t child;
} PosixPty;

/* On success the caller owns master and must reap child. Errors set errno. */
bool spawn_posix_pty(const PosixPtyOptions *options, PosixPty *pty);
bool resize_posix_pty(int master, unsigned short columns, unsigned short rows);

#ifdef __cplusplus
}
#endif
