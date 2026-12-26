#pragma once
#include "config.h"
#include "notice_command.h"
#include "notice_file.h"
#include "platform/posix_view.h"
#include <X11/Xlib.h>

typedef struct {
    const startup_config *config;
    const char *title;
    bell_state *children;
    notice_helper helper;
    notice_file file;
    uint32_t replace;
    posix_view *view;
    Display *display;
    Window window;
    script_host *host;
    int cols,rows;
    uint64_t now,deadline;
    struct sd_bus *bus;
    uint32_t id;
    char owner[256];
    bool pending,cancelled,queued,scripted;
    termole_notification notice;
} desktop_state;

void desktop_update(void *data,const termole_shell_batch *batch,int selected);
void desktop_poll(desktop_state *state,const startup_config *cfg,bool focused,bool visible);
void desktop_clear(desktop_state *state,bool report);
void desktop_close(desktop_state *state);
