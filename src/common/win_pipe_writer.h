#pragma once
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
enum { LOG_PIPE_CAPACITY=256*1024, INPUT_PIPE_CAPACITY=16*1024*1024 };
typedef struct pipe_writer pipe_writer;

/* The caller owns the synchronous handle until stop or finish returns.
   Stop may race enqueue, but finish requires exclusive ownership. */
pipe_writer *pipe_writer_start(HANDLE handle,bool diagnostics);
bool pipe_writer_enqueue(pipe_writer *pipe,const void *bytes,size_t size);
void pipe_writer_stop(pipe_writer *pipe);
void pipe_writer_finish(pipe_writer *pipe);
#ifdef __cplusplus
}
#endif
