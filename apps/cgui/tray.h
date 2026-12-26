#pragma once
#include "main.h"
#include "notice_command.h"
#include "notice_file.h"

#define TERMOLE_TRAY_EVENT (WM_APP+0x360)
#define TERMOLE_TRAY_DISPATCH (WM_APP+0x361)

typedef struct {
    const startup_config *config;
    notice_helper helper;
    notice_file file;
    HICON custom;
    script_host *host;
    HWND window;
    termole_session *session;
    BOOL (WINAPI *notify)(DWORD,PNOTIFYICONDATAW);
    UINT id;
    uint64_t deadline;
    bool shown, scripted;
    termole_notification message;
} tray_state;

HICON tray_icon(const notice_icon *image);
UINT tray_cue(const char *name);
void tray_reconfigure(tray_state *tray,const startup_config *next);
void tray_clear(tray_state *tray,bool report);
void tray_update(tray_state *tray,const termole_shell_batch *batch,int selected);
void tray_event(tray_state *tray,script_host *host,WPARAM id,LPARAM event);
HMENU tray_menu(const termole_notification *message);
