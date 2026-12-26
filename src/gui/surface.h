#pragma once
#include "gui/render_rows.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Byte strides. Unaligned RGBA half input, R10G10B10A2 output. */
bool pack_half10(const void *src,size_t pitch,void *dst,size_t stride,
                 size_t width,size_t height,uint32_t workers);
uint32_t xrgb_to_rgb30(uint32_t rgb);
void surface_convert(const uint32_t *src,void *dst,int width,int height,
                     unsigned depth,bool x11,uint32_t workers);

#ifdef __cplusplus
}
#endif
