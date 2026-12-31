#pragma once
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <termole/script.h>

typedef struct selection_plugins {
    wchar_t **paths;  // Null-terminated. Owned until activation or close.
    termole_script **items;
    unsigned count;
    BOOL (WINAPI *track)(HMENU,UINT,int,int,int,HWND,const RECT *);
} selection_plugins;

void plugins_activate(selection_plugins *plugins);
void plugins_close(selection_plugins *plugins);
void plugins_menu(void *context,HWND owner,POINT point,const char *text,size_t length);
