#pragma once
#include "child_process.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct pipe_job pipe_job;
typedef struct {
    unsigned char *bytes;
    size_t size,capacity;
} process_buffer;
typedef struct {
    process_buffer out,err;
    const char *error;
    uint32_t code;
    bool done,write_complete;
} process_result;

pipe_job *process_start(const char *command,const void *input,size_t size,const child_context *cfg);
pipe_job *stream_start(const char *command,const child_context *cfg);
/* 1 accepted, 0 busy, -1 closed, -2 too large, -3 writer unavailable. */
int stream_write(pipe_job *job,const void *data,size_t size,bool notify);
void stream_end(pipe_job *job);
bool process_exited(pipe_job *job);
#ifdef _WIN32
void *stream_event(pipe_job *job);
#else
int stream_output_fd(pipe_job *job);
#endif
/* Stream results borrow the buffers until the next poll or close. */
bool process_poll(pipe_job *job,process_result *result);
void process_close(pipe_job *job);
void pipe_jobs_send(pipe_job **jobs,const char *command,const char *data,size_t size,
                    const child_context *cfg);
void pipe_jobs_reap(pipe_job **jobs,bool closing);
/* Copies the snapshot. The caller retains its data even when launch fails. */
pipe_job *pipe_job_start(const char *command,const void *data,size_t size,const char **error);
/* Stop the writer without waiting for the receiver to exit. */
void pipe_job_cancel(pipe_job *job);
/* A true result releases the job. Poll on the GUI thread. */
bool pipe_job_poll(pipe_job *job,uint32_t *status,bool *written);
