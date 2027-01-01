#pragma once
#include <termole/tui.h>

typedef struct tui_link tui_link;
enum tui_packet {
    TUI_DISPLAY, TUI_OUTPUT, TUI_DIAGNOSTIC, TUI_ALIVE, TUI_EXIT,
    TUI_OPEN, TUI_ARG, TUI_DIALOG, TUI_SOURCE, TUI_KEY, TUI_MOUSE, TUI_RESIZE, TUI_DATA, TUI_EOF
};
typedef struct { uint32_t size, type; int32_t x, y; } tui_header;
typedef bool (*tui_receive)(void *,const tui_header *,const char *);

tui_link *tui_connect(void);
void tui_disconnect(tui_link *link);
bool tui_enqueue(tui_link *link,unsigned type,int x,int y,const char *data,size_t size);
bool tui_service(tui_link *link,void *context,tui_receive receive,uint64_t now);
bool tui_writable(const tui_link *link);
bool tui_emit(unsigned type,int x,const void *data,size_t size);
int tui_receive_input(tui_header *header,char **bytes,int timeout);
bool tui_entry(int argc,tui_char **argv,int *status);
#ifndef _WIN32
int tui_link_fd(tui_link *link);
#endif
