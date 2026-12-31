#pragma once
#include <termole/termole.h>

#include <stdbool.h>
#include "config.h"
#include <shellapi.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct termole_cgui_options {
    termole_session_options session;
    BOOL (WINAPI *notify_icon)(DWORD,PNOTIFYICONDATAW);
    const wchar_t* title;
    const wchar_t* font;
    uint32_t font_size;
} termole_cgui_options;

int window_entry(int argc,wchar_t **argv);
struct window_settings;
int termole_cgui_run(HINSTANCE instance, struct window_settings *settings, const termole_cgui_options* options, int show);

#ifdef __cplusplus
}
#endif
