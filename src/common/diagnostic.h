#pragma once
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif
typedef enum { APP_SILENT, APP_ERROR, APP_WARNING, APP_INFO } app_log_level;
typedef void (*app_log_sink)(void *,const char *,size_t);
#ifdef _WIN32
void app_log_begin_pipe(void);
bool app_log_pipe_record(const void *bytes,size_t size);
void app_log_finish_pipe(void);
#endif
void app_log_route(app_log_sink sink,void *context);
bool app_log_auto_color(void);
void app_log_color(bool enabled);
void app_log_threshold(app_log_level level);
// Write one UTF-8 record without filtering or coloring it.
void app_diagnostic(const char *line, size_t size);
void app_log(app_log_level level,const char *format,...);
#ifdef __cplusplus
}
#endif
