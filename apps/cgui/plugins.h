#pragma once
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <termole/script.h>

typedef struct {
    termole_script **items;
    unsigned count;
    BOOL (WINAPI *track)(HMENU,UINT,int,int,int,HWND,const RECT *);
} selection_plugins;

bool plugin_path(const wchar_t *config,const char *name,wchar_t *out,size_t capacity);
void plugins_add(selection_plugins *plugins,const wchar_t *path);
void plugins_close(selection_plugins *plugins);
void plugins_menu(void *context,HWND owner,POINT point,const char *text,size_t length);
