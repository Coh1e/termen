#pragma once
#include "config.h"
#include "plugins.h"

// The old Windows launcher used 96-DPI outer window dimensions, independently of PTY size.
typedef struct {
    bool enabled, smoke, center, borderless;
    unsigned width, height, opacity;
    const wchar_t *program, *icon;
    bool has_x, has_y;
    int x, y;
} legacy_window;

typedef struct {
    bool active;
    selection_plugins plugins;
    legacy_window window;
    wchar_t program[4096], storage[32768];
    const wchar_t *args[256];
    unsigned count;
} legacy_profile;

bool load_legacy_profile(const wchar_t *path,const wchar_t *name,legacy_profile *profile,startup_config *cfg);
bool parse_legacy_window(int argc,wchar_t **argv,legacy_window *window,startup_config *cfg,int *first);
