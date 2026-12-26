#pragma once
#include "config.h"

// The old Windows launcher used 96-DPI outer window dimensions, independently of PTY size.
typedef struct {
    bool enabled, smoke, center, borderless;
    unsigned width, height, opacity;
    const wchar_t *program;
} legacy_window;

bool parse_legacy_window(int argc,wchar_t **argv,legacy_window *window,startup_config *cfg,int *first);
