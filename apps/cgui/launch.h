#pragma once
#include "bell.h"
#include "gui/launch_command.h"

bool launch_prepared(bell_state *children,const launch_command *cmd);
bool launch_url(bell_state *children,const char *pattern,const char *url);
