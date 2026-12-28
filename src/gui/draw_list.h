#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* All rectangles are clipped client coordinates, top down. The platform
   owns the glyph until the next font call. Recording copies it immediately. */
enum draw_kind { DRAW_PAPER, DRAW_GRAY, DRAW_LCD, DRAW_COLOR };
typedef struct {
    int x,y,width,height;
    uint32_t ink,paper;
    enum draw_kind kind;
    const uint32_t *source;
    int pitch;
} draw_item;

typedef struct {
    uint32_t x,y,width,height,u,v,ink,paper,kind;
} draw_instance;
typedef struct {
    uint32_t u,v,width,height;
    uint64_t hash;
} draw_tile;
typedef struct {
    uint32_t *pixels;
    draw_tile *tiles;
    unsigned *slots;
    unsigned side,used,x,y,line,epoch;
    draw_instance *items;
    size_t count,capacity;
    unsigned hits,misses;
    int width,height;
    uint32_t canvas;
    bool valid,reset,argb;
} draw_list;

bool draw_list_init(draw_list *list,unsigned side);
void draw_list_destroy(draw_list *list);
void draw_list_begin(draw_list *list,int width,int height,uint32_t canvas);
void draw_list_append(draw_list *list,const draw_instance *items,size_t count);
void draw_list_repeat_row(draw_list *list,size_t first,int height);
void draw_list_add(draw_list *list,const draw_item *item,uint32_t style);
void draw_item_software(uint32_t *pixels,int stride,const draw_item *item);
void draw_list_software(const draw_list *list,uint32_t *pixels);
