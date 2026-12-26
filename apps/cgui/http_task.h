#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct http_task http_task;
typedef struct {
    const char *error;
    unsigned status;
    uint8_t *body;
    size_t size;
} http_result;

http_task *http_start(const char *url,size_t length);
const http_result *http_poll(http_task *task);
void http_cancel(http_task *task);
#ifdef _WIN32
void *http_event(http_task *task);
#endif
