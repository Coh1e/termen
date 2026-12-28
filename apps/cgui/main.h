#pragma once
#include <termole/termole.h>

#include <stdbool.h>
#include "config.h"
#include "legacy_window.h"
#include <shellapi.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct termole_cgui_options {
    termole_session_options session;
    BOOL (WINAPI *notify_icon)(DWORD,PNOTIFYICONDATAW);
    bool borderless, keep_failed, hold;
    legacy_window legacy;
    bool profile_active;
    selection_plugins *plugins;
    int width;
    int height;
    const wchar_t* title;
    const wchar_t* font;
    uint32_t font_size;
    uint32_t theme;
    startup_config config;
    script_host **host;
    const wchar_t *path, *script, *directory, *grid;
    int grid_pixels;
    initial_window_mode mode_override;
} termole_cgui_options;

int termole_cgui_run(HINSTANCE instance, const termole_cgui_options* options, int show);

#ifdef __cplusplus
}
#endif
