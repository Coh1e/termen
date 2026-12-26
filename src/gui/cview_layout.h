#pragma once
#include <termole/cview.h>
#include <termole/grid.h>

termole_status cview_create_layout(HWND parent, termole_session *session,
    const termole_cview_options *options, const grid_layout *layout, termole_cview **out);
termole_status cview_scale_layout(termole_cview *view, const termole_cview_options *options,
    const grid_layout *layout, termole_zoom zoom, int keep_grid);
void cview_sizing(termole_cview *view, bool active);
bool cview_snap_rect(termole_cview *view, HWND parent, WPARAM edge, RECT *rect);
