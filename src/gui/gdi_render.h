#pragma once

#include <windows.h>
#include "opacity.h"

#include <termole/core.h>
#include <termole/zoom.h>
#include <termole/grid.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct termole_gdi_renderer termole_gdi_renderer;

/* A redirected child DC can include the parent's nonclient offset twice.
   Only compensate when both axes agree with a translated full client clip. */
static inline POINT gdi_capture_origin(RECT clip,POINT client,POINT dc,int width,int height)
{
    POINT origin={0,0};
    if (clip.left<=0 && clip.top<=0 && clip.right==width+clip.left &&
        clip.bottom==height+clip.top && (int64_t)dc.x+clip.left==client.x &&
        (int64_t)dc.y+clip.top==client.y) {
        origin.x=clip.left;
        origin.y=clip.top;
    }
    return origin;
}

/* Theme 0 = dark, 1 = light. Returns NULL on allocation or GDI failure. */
termole_gdi_renderer* termole_gdi_create(const wchar_t* font_family, double em, int theme);
termole_gdi_renderer* termole_gdi_create_sized(const wchar_t *family,double em,int theme,
    const termole_face_sizes *sizes,termole_zoom zoom,unsigned dpi);
void termole_gdi_precision(termole_gdi_renderer *,unsigned depth,bool gamma);
void termole_gdi_colors(termole_gdi_renderer *renderer, uint32_t fg, uint32_t bg);
void termole_gdi_border(termole_gdi_renderer *renderer,grid_border border);
void termole_gdi_style(termole_gdi_renderer *renderer, const termole_style *style);
void termole_gdi_destroy(termole_gdi_renderer* renderer);

const wchar_t *termole_gdi_cluster_family(termole_gdi_renderer *r, const termole_cell *cell, unsigned style);
const wchar_t *termole_gdi_family(termole_gdi_renderer *renderer, uint32_t codepoint, unsigned style);
float termole_gdi_cell_width(const termole_gdi_renderer* renderer);
float termole_gdi_cell_height(const termole_gdi_renderer* renderer);
unsigned termole_gdi_font_dpi(HWND window,unsigned system,const termole_face_sizes *sizes);
HFONT termole_gdi_face(const termole_gdi_renderer *renderer,unsigned style,unsigned index,
                       double *em,termole_face *request);
int termole_gdi_baseline(const termole_gdi_renderer *renderer);
/* Padding is already scaled. Pixel requests specify the whole client at 96 DPI. */
bool termole_gdi_client_rect(const termole_gdi_renderer *renderer,grid_layout padding,
                             unsigned dpi,bool pixels,unsigned width,unsigned height,RECT *out);

void termole_gdi_effect(termole_gdi_renderer *,const background_effect *);
void termole_gdi_present(termole_gdi_renderer *renderer, HWND window, HDC dc, const termole_frame *frame,
                         int focused, int width, int height);
/* Only for output notifications on an already painted client with no exposure. */
void termole_gdi_update(termole_gdi_renderer *,HWND,HDC,const termole_frame *,int,int,int);
bool termole_gdi_search_anchor(const termole_gdi_renderer *renderer,POINT *point);
int termole_gdi_replay(const termole_gdi_renderer *renderer, HDC dc, int width, int height);
void termole_gdi_paint_client(termole_gdi_renderer *renderer, HDC dc, const termole_frame *frame,
                              int focused, int width, int height);

/* Paints a full frame into an HDC. Coordinates start at (0,0). */
void termole_gdi_paint(termole_gdi_renderer* renderer, HDC hdc, const termole_frame* frame,
                       int focused);

#ifdef __cplusplus
}
#endif
