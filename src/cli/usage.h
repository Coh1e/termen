#pragma once
#include "common/native_text.h"

typedef struct { const char *key; unsigned low,high; } cli_range;

typedef struct {
    const char *reason;
    const native_char *argument;
    const cli_range *range;
} cli_error;

#ifdef __cplusplus
extern "C" {
#endif
// A null topic denotes an operational error (1, no usage hint). An empty
// topic selects top-level help. All strings are borrowed for this call.
int report_cli_error(const char *topic, cli_error error);
int usage_error(const char *topic, const char *reason, const native_char *arg);
#ifdef __cplusplus
}
#endif
