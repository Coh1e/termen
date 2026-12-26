#pragma once
#include "gui/confirmation_kind.h"
#include "gui/gdi_render.h"
#include <termole/cview.h>

typedef struct win_confirmation win_confirmation;

/* NULL means the script did not start. The view keeps the paste snapshot. */
win_confirmation *win_confirmation_open(HWND canvas,const wchar_t *path,
    enum confirmation_kind kind,const char *text,size_t size,const termole_cview_options *options,
    const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi);
void win_confirmation_show(win_confirmation *dialog);
bool win_confirmation_poll(win_confirmation *dialog,bool *allow);
void win_confirmation_close(win_confirmation *dialog);
