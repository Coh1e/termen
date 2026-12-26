#pragma once
#include <stdint.h>

typedef struct {
    uint32_t id, start;
    int x, y;
    enum { TOUCH_HELD, TOUCH_SCROLL, TOUCH_DRAG } mode;
} touch_state;

static inline void touch_move(touch_state *t,uint32_t now,uint32_t delay,
                              int x,int y,int width,int height,int *cols,int *rows)
{
    *cols=*rows=0;
    if (t->mode==TOUCH_HELD && now-t->start>delay) t->mode=TOUCH_DRAG;
    if (t->mode==TOUCH_DRAG || width<=0 || height<=0) return;
    int64_t dx=((int64_t)x-t->x)/width,dy=((int64_t)y-t->y)/height;
    if (!dx && !dy) return;
    t->mode=TOUCH_SCROLL;
    t->x=(int)(t->x+dx*width);
    t->y=(int)(t->y+dy*height);
    /* Limit each update to 120 wheel ticks per axis. */
    *cols=dx>120 ? 120 : dx< -120 ? -120 : (int)dx;
    *rows=dy>120 ? 120 : dy< -120 ? -120 : (int)dy;
}
