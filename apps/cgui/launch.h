#pragma once
#include "bell.h"

/* The input value remains borrowed until launch_free. */
typedef struct {
    char **argv;
    char *storage;
    char *line;
} launch_command;

bool launch_split(launch_command *cmd,const char *pattern);
bool launch_finish(launch_command *cmd);
bool launch_expand(launch_command *result,const char *pattern,const char *token,const char *value);
void launch_free(launch_command *cmd);
bool launch_url(bell_state *children,const char *pattern,const char *url);
