#pragma once
#include "gui/launch_command.h"
#include "gui/regex_rules.h"
#include <termole/cview.h>
#include <termole/grid.h>
#include "core/clipboard.h"
#include "gui/opacity.h"
termole_status cview_legacy_selection(termole_cview*,char**,size_t*);
/* Borrowed from the active standalone configuration until view destruction. */
void cview_osc52_programs(termole_cview *,const wchar_t *clipboard,const wchar_t *primary);
void cview_paste_program(termole_cview *,const wchar_t *path);
void cview_touch_delay(termole_cview *,uint32_t);
struct tagPOINTER_INFO;
void cview_touch_contact(termole_cview *,UINT,const struct tagPOINTER_INFO *);
void cview_background(termole_cview *,background_effect);
void cview_background_changed(termole_cview *);
void cview_osc52_policy(termole_cview *,osc52_policy);
char *cview_osc52_read(HWND,size_t *);
void cview_osc52_pump(termole_cview *);
void cview_script_read(termole_cview *,clipboard_readback *);
bool cview_script_copy(void *,const char *,size_t);
#include "gui/gdi_render.h"

/* If provided, *prepared becomes NULL when the view takes ownership. */
termole_status cview_create_layout(HWND parent, termole_session *session,
    const termole_cview_options *options, const grid_layout *layout, const termole_face_sizes *sizes,
    termole_gdi_renderer **prepared, termole_cview **out);
/* Borrowed until a style or DPI change. */
termole_gdi_renderer *cview_renderer(termole_cview *view);
termole_status cview_commit_layout(termole_cview *view, const termole_cview_options *options,
                                   const grid_layout *layout, const termole_face_sizes *sizes, termole_zoom zoom, int keep_grid,
                                   bool (*approve)(void *),void *context);
termole_status cview_scale_layout(termole_cview *view, const termole_cview_options *options,
    const grid_layout *layout, const termole_face_sizes *sizes, termole_zoom zoom, int keep_grid);
void cview_regex_rules(termole_cview *,const regex_rules *,const wchar_t *command);
void cview_url_programs(termole_cview *,const wchar_t *url,const wchar_t *launcher);
typedef bool (*cview_launch_fn)(void *,const launch_command *);
void cview_url_handler(termole_cview *,cview_launch_fn,void *,const char *);
typedef void (*cview_menu_fn)(void *,HWND,POINT,const char *,size_t);
void cview_selection_menu(termole_cview *view,cview_menu_fn fn,void *context);
bool cview_write_clipboard(HWND window,const char *text,size_t size);
void cview_monitor_changed(termole_cview *view);
void cview_sizing(termole_cview *view, bool active);
bool cview_snap_rect(termole_cview *view, HWND parent, WPARAM edge, RECT *rect);
