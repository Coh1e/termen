#pragma once
#include "config.h"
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
} process_result;

pipe_job *process_start(const char *command,const void *input,size_t size,const startup_config *cfg);
bool process_poll(pipe_job *job,process_result *result);
void process_close(pipe_job *job);
void pipe_jobs_send(pipe_job **jobs,const char *command,const char *data,size_t size,
                    const startup_config *cfg,const char *uri);
void pipe_jobs_reap(pipe_job **jobs,bool closing);
/* Copies the snapshot. The caller retains its data even when launch fails. */
pipe_job *pipe_job_start(const char *command,const void *data,size_t size,const char **error);
/* Stop the writer without waiting for the receiver to exit. */
void pipe_job_cancel(pipe_job *job);
/* A true result releases the job. Poll on the GUI thread. */
bool pipe_job_poll(pipe_job *job,uint32_t *status,bool *written);
