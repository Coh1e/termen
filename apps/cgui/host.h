#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <termole/core.h>
#include "core/clipboard.h"

typedef struct script_host script_host;
/* A notification retained across reload may still be displayed, but its
   eventual click belongs to the script that received the original event. */
static inline bool script_owns_notification(const termole_shell_batch *batch,int index)
{
    return index>=batch->script_start && index<batch->notification_count;
}
enum script_text { SCRIPT_VISIBLE, SCRIPT_SCROLLBACK, SCRIPT_SELECTED, SCRIPT_OUTPUT };
typedef struct {
    uint16_t cols,rows;
    bool alternate,visible;
    int scroll_offset;
    char title[2049],directory[TERMOLE_DIRECTORY_URI_CAPACITY];
} script_info;
typedef enum { START_WINDOWED, START_MAXIMIZED, START_FULLSCREEN } initial_window_mode;
enum { SCRIPT_MODE_LIMIT=16 };
typedef struct script_window {
    struct script_window *next;
    uint32_t id;
    bool hosted,pipe,valid,closing;
    struct script_request *request;
#ifdef _WIN32
    void *wake_window;
    void *session;
    char *(*visible_text)(void *,int,size_t *);
    unsigned readers;
#endif
    char *launch;
    script_info snapshot;
    clipboard_readback readback;
    void *clipboard_context;
    bool (*clipboard_write)(void *,const char *,size_t);
    initial_window_mode modes[SCRIPT_MODE_LIMIT];
    unsigned count;
} script_window;
void script_window_close(script_window *window);
bool script_window_closing(script_window *window);
char *script_window_launch(script_window *window);
bool script_window_take(script_window *window,initial_window_mode *mode);

typedef struct script_io {
    void *view;
    char *(*read)(void *view, enum script_text source, size_t *length);
    void (*release)(void *data);
    bool (*send)(void *view, const char *bytes, size_t length);
    bool (*select)(void *view, const int *coords, bool block);
    bool hosted;
    bool (*info)(void *view,script_info *out);
    int cols,rows;
    bool visible;
    script_window *window;
} script_io;

enum { SCRIPT_HTTP_LIMIT=16, SCRIPT_PROCESS_LIMIT=16 };
bool script_can_transfer(const script_host *old,const script_host *next);
void script_transfer_streams(script_host *old,script_host *next);
#ifdef _WIN32
unsigned script_stream_handles(script_host *host,void **handles);
unsigned script_http_handles(script_host *host,void **handles);
#endif
int script_wait(script_host *host,int maximum);
void script_tick(script_host *host,const script_io *io);
void script_clear_server(uint32_t owner);
void script_clear_shared(script_host *host);
void script_close(script_host *host);
bool script_notification_click(script_host *host,const termole_notification *notice,int cols,int rows);
void script_shell_events(script_host *host,const termole_shell_batch *batch,int cols,int rows);
bool script_queue(script_host *host,const char *event,int cols,int rows);
int script_shortcut(void *host,unsigned key,unsigned mods);
