#pragma once
#include "gui/draw_list.h"
#include <X11/Xlib.h>

typedef struct gl_glyph gl_glyph;
/* Payload sent to GL in the last render or present call. Null storage
   allocations carry no payload. A retained frame reports zero throughout. */
typedef struct {
    uint64_t atlas_bytes,instance_bytes;
    unsigned buffer_allocations;
    size_t drawn_instances;
    bool partial;
} gl_upload_stats;
gl_upload_stats gl_glyph_uploads(const gl_glyph *g);
gl_glyph *gl_glyph_open(Display *d, Window window);
gl_glyph *gl_glyph_prepare(Window window);
bool gl_glyph_activate(gl_glyph *g);
#ifdef TERMOLE_GL_PROBE
void gl_glyph_signal(gl_glyph *g);
#endif
bool gl_glyph_render(gl_glyph *g,const draw_list *list,uint64_t *bytes);
bool gl_glyph_swap(gl_glyph *g);
bool gl_glyph_present(gl_glyph *g,const draw_list *list,bool exposed);
void gl_glyph_close(gl_glyph *g);
