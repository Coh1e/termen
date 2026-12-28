#pragma once
// Included only in the staged T22 client. Share real movable HGLOBALs
// between its host calls and the statically linked view without User32 I/O.
extern "C" {
#include "win_clipboard.h"
}
namespace isolated {
static HGLOBAL block;
static bool opened;
static BOOL WINAPI open(HWND) {
    if (opened) return FALSE;
    opened=true;
    return TRUE;
}
static BOOL WINAPI close() { if (!opened) return FALSE; opened=false; return TRUE; }
static BOOL WINAPI empty() {
    if (!opened) return FALSE;
    if (block) GlobalFree(block);
    block=nullptr;
    return TRUE;
}
static BOOL WINAPI available(UINT format) { return format==CF_UNICODETEXT && block; }
static HANDLE WINAPI get(UINT format) { return opened && available(format) ? block : nullptr; }
static HANDLE WINAPI set(UINT format,HANDLE value) {
    if (!opened || block || format!=CF_UNICODETEXT) return nullptr;
    block=value;
    return block;
}
}
extern "C" const win_clipboard_api win_clipboard = {
    isolated::open, isolated::get, isolated::empty, isolated::set, isolated::close, isolated::available, nullptr
};
