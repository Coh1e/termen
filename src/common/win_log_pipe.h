#pragma once
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>

enum { LOG_PIPE_CAPACITY=256*1024 };
typedef struct log_pipe log_pipe;

/* The caller owns the synchronous handle through log_pipe_finish. */
log_pipe *log_pipe_start(HANDLE handle);
bool log_pipe_enqueue(log_pipe *pipe,const void *bytes,size_t size);
void log_pipe_finish(log_pipe *pipe);
