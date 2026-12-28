#include "gui/draw_list.h"
#include "gui/pixel_ops.h"
#include <stdlib.h>
#include <string.h>

enum { max_tiles=8192, slots=16384, max_items=262144 };

bool draw_list_init(draw_list *list,unsigned side)
{
    if (!list || !side || side>4096) return false;
    *list=(draw_list){.side=side,.reset=true};
    list->pixels=calloc((size_t)side*side,sizeof(uint32_t));
    list->tiles=calloc(max_tiles,sizeof(draw_tile));
    list->slots=calloc(slots,sizeof(unsigned));
    if (list->pixels && list->tiles && list->slots) return true;
    draw_list_destroy(list);
    return false;
}

void draw_list_destroy(draw_list *list)
{
    free(list->items);
    free(list->slots);
    free(list->tiles);
    free(list->pixels);
    *list=(draw_list){0};
}

void draw_list_begin(draw_list *list,int width,int height,uint32_t canvas)
{
    if (list->reset) {
        // Evict only between frames. Earlier instances still refer to the
        // old rectangles until presentation or full software fallback.
        list->used=list->x=list->y=list->line=0;
        memset(list->slots,0,slots*sizeof(unsigned));
        ++list->epoch;
        list->reset=false;
    }
    list->width=width;
    list->height=height;
    list->canvas=canvas;
    list->argb=false;
    list->count=list->hits=list->misses=0;
    list->valid=list->pixels && width>0 && height>0;
}

static const draw_tile *intern(draw_list *l,const draw_item *item,uint32_t style)
{
    unsigned w=item->width,h=item->height;
    if (w>l->side || h>l->side || !item->source || item->pitch<item->width) return NULL;
    // Content verification covers fallback fonts, DPI changes and glyph
    // variants even when a provider reuses a scratch address or glyph ID.
    uint64_t hash=((uint64_t)style<<8)|item->kind;
    for (unsigned y=0;y<h;y++) {
        const uint32_t *row=item->source+(size_t)y*item->pitch;
        for (unsigned x=0;x<w;x++) hash=(hash^row[x])*UINT64_C(1099511628211);
    }
    unsigned slot=(hash^(hash>>32))&(slots-1);
    for (;l->slots[slot];slot=(slot+1)&(slots-1)) {
        const draw_tile *t=l->tiles+l->slots[slot]-1;
        if (hash!=t->hash || w!=t->width || h!=t->height) continue;
        unsigned y=0;
        while (y<h && !memcmp(item->source+(size_t)y*item->pitch,
               l->pixels+(t->v+y)*l->side+t->u,w*sizeof(uint32_t))) ++y;
        if (y==h) { ++l->hits; return t; }
    }
    if (l->x+w>l->side) { l->x=0; l->y+=l->line; l->line=0; }
    if (l->used==max_tiles || l->y+h>l->side) {
        l->reset=true;
        return NULL;
    }
    draw_tile *t=l->tiles+l->used;
    *t=(draw_tile){l->x,l->y,w,h,hash};
    l->slots[slot]=++l->used;
    ++l->misses;
    for (unsigned y=0;y<h;y++)
        memcpy(l->pixels+(t->v+y)*l->side+t->u,item->source+(size_t)y*item->pitch,w*sizeof(uint32_t));
    l->x+=w;
    if (h>l->line) l->line=h;
    return t;
}

// Append saved instances from the same atlas epoch, excluding overlays.
void draw_list_append(draw_list *l,const draw_instance *items,size_t count)
{
    if (!l->valid || !count) return;
    if (count>max_items-l->count) { l->valid=false; return; }
    size_t n=l->count+count;
    if (n>l->capacity) {
        draw_instance *p=realloc(l->items,n*sizeof *p);
        if (!p) { l->valid=false; return; }
        l->items=p;
        l->capacity=n;
    }
    memcpy(l->items+l->count,items,count*sizeof *items);
    l->count=n;
}

// Reuse atlas coordinates from the preceding full row in this same frame.
// The caller has checked cell equality, cursor exclusion and extended data.
void draw_list_repeat_row(draw_list *l,size_t first,int height)
{
    if (!l->valid || first>=l->count) return;
    size_t count=l->count-first;
    if (count>max_items-l->count) { l->valid=false; return; }
    if (l->count+count>l->capacity) {
        size_t n=l->capacity*2;
        draw_instance *items=realloc(l->items,n*sizeof *items);
        if (!items) { l->valid=false; return; }
        l->items=items;
        l->capacity=n;
    }
    for (size_t i=0;i<count;i++) {
        draw_instance item=l->items[first+i];
        item.y+=height;
        if (item.kind!=DRAW_PAPER) ++l->hits;
        l->items[l->count++]=item;
    }
}

void draw_list_add(draw_list *l,const draw_item *item,uint32_t style)
{
    if (!l->valid) return;
    if (item->x<0 || item->y<0 || item->width<=0 || item->height<=0 ||
        item->width>l->width-item->x || item->height>l->height-item->y ||
        l->count>=max_items) { l->valid=false; return; }
    if (l->count==l->capacity) {
        size_t n=l->capacity ? l->capacity*2 : 256;
        draw_instance *items=realloc(l->items,n*sizeof *items);
        if (!items) { l->valid=false; return; }
        l->items=items;
        l->capacity=n;
    }
    const draw_tile *tile=NULL;
    if (item->kind!=DRAW_PAPER && !(tile=intern(l,item,style))) {
        l->valid=false;
        return;
    }
    l->items[l->count++]=(draw_instance){item->x,item->y,item->width,item->height,
        tile ? tile->u : 0,tile ? tile->v : 0,item->ink,item->paper,item->kind};
}

void draw_item_software(uint32_t *pixels,int stride,const draw_item *item)
{
    const pixel_ops *ops=pixel_ops_native();
    for (int y=0;y<item->height;y++) {
        uint32_t *dst=pixels+(size_t)(item->y+y)*stride+item->x;
        if (item->kind==DRAW_PAPER) ops->fill(dst,item->width,item->paper);
        else {
            const uint32_t *src=item->source+(size_t)y*item->pitch;
            if (item->kind==DRAW_COLOR) memcpy(dst,src,item->width*sizeof *dst);
            else ops->ink(dst,src,item->width,item->paper,item->ink,item->kind==DRAW_LCD);
        }
    }
}

void draw_list_software(const draw_list *l,uint32_t *pixels)
{
    if (!l->valid) return;
    pixel_ops_native()->fill(pixels,(size_t)l->width*l->height,l->canvas);
    for (size_t i=0;i<l->count;i++) {
        const draw_instance *p=l->items+i;
        draw_item item={p->x,p->y,p->width,p->height,p->ink,p->paper,p->kind,
                        l->pixels+p->v*l->side+p->u,l->side};
        draw_item_software(pixels,l->width,&item);
    }
    if (l->argb) for (size_t i=0;i<(size_t)l->width*l->height;i++) pixels[i]^=0xff000000u;
}
