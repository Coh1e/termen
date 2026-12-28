#pragma once
#include <windows.h>

/* The test executable links an isolated provider instead of the desktop
   clipboard. Both use actual moveable HGLOBAL blocks. */
typedef struct {
    BOOL (WINAPI *open)(HWND);
    HANDLE (WINAPI *get)(UINT);
    BOOL (WINAPI *empty)(void);
    HANDLE (WINAPI *set)(UINT, HANDLE);
    BOOL (WINAPI *close)(void);
    BOOL (WINAPI *available)(UINT);
    DWORD (WINAPI *sequence)(void);
} win_clipboard_api;

extern const win_clipboard_api win_clipboard;
