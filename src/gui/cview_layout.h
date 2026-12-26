#pragma once
#include <termole/cview.h>
#include <termole/grid.h>
#include "gui/gdi_render.h"

/* If provided, *prepared becomes NULL when the view takes ownership. */
termole_status cview_create_layout(HWND parent, termole_session *session,
    const termole_cview_options *options, const grid_layout *layout, const termole_face_sizes *sizes,
    termole_gdi_renderer **prepared, termole_cview **out);
termole_status cview_scale_layout(termole_cview *view, const termole_cview_options *options,
    const grid_layout *layout, const termole_face_sizes *sizes, termole_zoom zoom, int keep_grid);
void cview_monitor_changed(termole_cview *view);
void cview_sizing(termole_cview *view, bool active);
bool cview_snap_rect(termole_cview *view, HWND parent, WPARAM edge, RECT *rect);
