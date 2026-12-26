#pragma once

#include <windows.h>

#include <termole/termole.h>
#include <termole/shortcuts.h>
#include <termole/zoom.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct termole_cview termole_cview;
/* Application shortcuts are posted to the view for the host message loop. */
#define TERMOLE_CVIEW_ACTION (WM_APP + 0x341)

typedef struct termole_cview_options {
    size_t size;
    uint32_t abi_version;
    const wchar_t* font_family;
    int font_size;
    int theme;
    int tui;
    uint16_t columns, rows;
    uint32_t foreground, background;
    termole_style style;
    unsigned font_points;
} termole_cview_options;

#define TERMOLE_CVIEW_OPTIONS_INIT \
    { sizeof(termole_cview_options), 1u, NULL, 20, 0, 0, 0, 0, UINT32_MAX, UINT32_MAX }

/* Creates a child window under parent that renders a C session via the C GDI
   renderer. The view retains the session until destruction. */
termole_status termole_cview_create(HWND parent, termole_session* session,
                                    const termole_cview_options* options,
                                    termole_cview** out_view);
typedef int (*termole_key_handler)(void *data,unsigned key,unsigned modifiers);
void termole_cview_set_pointer(termole_cview *view,unsigned shape);
void termole_cview_set_flash(termole_cview *view,uint32_t argb);
void termole_cview_set_key_handler(termole_cview *view,termole_key_handler handler,void *data);
void termole_cview_set_shortcuts(termole_cview* view, const termole_shortcuts* shortcuts);
void termole_cview_set_selection_target(termole_cview* view, termole_selection_target target);
void termole_cview_hide_when_typing(termole_cview *view,int enabled);
void termole_cview_set_scroll_multiplier(termole_cview* view, float multiplier);
termole_status termole_cview_scale(termole_cview *view, const termole_cview_options *options,
                                   termole_zoom zoom, int keep_grid);
termole_status termole_cview_restyle(termole_cview *view, const termole_cview_options *options);
/* Paste takes a UTF-8 snapshot. Multiline text opens a confirmation overlay. */
int termole_cview_paste_pending(const termole_cview *view);
void termole_cview_paste_text(termole_cview *view, const char *text, size_t size);
/* Call before TranslateMessage. A nonzero result consumes the entire message. */
int termole_cview_filter_key(termole_cview *view, const MSG *msg);
void termole_cview_destroy(termole_cview* view);
HWND termole_cview_hwnd(const termole_cview* view);/* Selects a document range (0 = oldest scrollback row). */
void termole_cview_set_selection(termole_cview* view, int32_t start_row, int32_t start_column,
                                 int32_t end_row, int32_t end_column);
int termole_cview_select_visible(termole_cview* view, const int *coords, int block);
void termole_cview_clear_selection(termole_cview* view);

int termole_cview_scroll_offset(termole_cview* view);
/* Selected UTF-8 text; library allocated, free with termole_free(). */
termole_status termole_cview_get_selection_text(termole_cview* view, char** out_text,
                                                size_t* out_size);

uint64_t termole_cview_paint_count(const termole_cview* view);

#ifdef __cplusplus
}
#endif
