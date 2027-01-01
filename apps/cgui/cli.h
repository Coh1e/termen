#pragma once
#include <stdbool.h>
#include "config.h"
#include "common/diagnostic.h"
#include "ipc/share.h"
typedef native_char cli_char;
#include <termole/tui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#include <errno.h>
#include "plugins.h"
#include <windows.h>
#endif
#include "cli/parser.h"

typedef struct window_settings {
    startup_config config;
#ifdef _WIN32
    selection_plugins plugins;
    const wchar_t *icon;
    bool has_x, has_y;
    int x, y;
#endif
    script_host *host;
    const cli_char *path, *directory, *grid;
    bool grid_pixels;
    initial_window_mode mode_override;
    tui_options tui;
    cli_char app_path[4096];
    bool borderless;
    exit_policy retention;
} window_settings;

typedef struct {
    window_settings *window;
    // A forwarded process may return any 32-bit status, including -1.
    enum { CLI_FINISHED, CLI_START_WINDOW } disposition;
    const cli_char *const *environment;
    int environment_count;
    const cli_request *request; /* Borrowed in hosted mode. */
    const cli_char **owned_environment;
} cli_options;

// One hosted request per worker thread, cleared before the worker returns.
extern _Thread_local const hosted_io *hosted_mode;
#ifndef __APPLE__
int hosted_window(int argc,cli_char **argv,const hosted_io *io);
void tui_set_host(const hosted_io *io);
#endif
int parse_cli(int argc,cli_char **argv,cli_options *options);
