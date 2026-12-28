#pragma once
#include <stdbool.h>
#include <termole/core.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SIXEL_REGISTERS=1024, SIXEL_LIMIT=10000 };
extern const uint32_t sixel_defaults[16];

typedef struct {
    uint32_t rgb[16];
    uint16_t mask;
} sixel_palette;

typedef struct {
    sixel_palette palette;
    bool disabled;
} sixel_config;

typedef struct {
    sixel_config sixel;
    float alpha;
    bool has_alpha;
    uint16_t initial_cell_width, initial_cell_height;
} vt_graphics_config;

void vt_configure_graphics(termole_vt *vt,vt_graphics_config config,uint32_t background);

void vt_configure_sixel(termole_vt *vt,sixel_config config,uint32_t background);

typedef struct {
    unsigned width,height,drawn;
    uint32_t *pixels; /* Owned ARGB, row major. Release with free(). */
} sixel_image;

typedef struct {
    unsigned width,height,registers;
    bool shared_valid;
    uint32_t shared[SIXEL_REGISTERS];
} sixel_state;

typedef enum {
    SIXEL_OK, SIXEL_NOT_IMAGE, SIXEL_OVERFLOW, SIXEL_EXTRA_PARAMS, SIXEL_BAD_REPEAT,
    SIXEL_BAD_RASTER, SIXEL_TOO_LARGE, SIXEL_EMPTY, SIXEL_NO_MEMORY
} sixel_result;

void sixel_init(sixel_state *state);
/* Payload excludes DCS and ST. A null background selects register zero.
   On failure the output is empty and shared colors are unchanged. */
sixel_result sixel_decode(sixel_state *state,bool shared,const uint32_t colors[16],
                          const uint32_t *background,const char *data,size_t length,sixel_image *out);

#ifdef __cplusplus
}
#endif
