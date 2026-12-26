#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <termole/shortcuts.h>

// Use the terminal wire button numbers and the keyboard modifier bits.
enum {
    MOUSE_BEGIN=ACTION_FULLSCREEN+1, MOUSE_BLOCK, MOUSE_WORD, MOUSE_TOKEN,
    MOUSE_QUOTE, MOUSE_ROW, MOUSE_EXTEND, MOUSE_EXTEND_CELL,
    MOUSE_UP, MOUSE_DOWN, MOUSE_MAXIMIZE, MOUSE_MINIMIZE
};

typedef struct {
    unsigned action;
    uint8_t button,mods,count;
} mouse_binding;

typedef struct {
    mouse_binding entries[TERMOLE_PIPE_TARGETS+64];
    unsigned count,reserved;
} mouse_bindings;

#define MOUSE_DEFAULTS { .reserved=1, .count=13, .entries={ \
    {MOUSE_BEGIN,0,0,1}, {MOUSE_BLOCK,0,4,1}, {MOUSE_WORD,0,0,2}, \
    {MOUSE_TOKEN,0,4,2}, {MOUSE_QUOTE,0,0,3}, {MOUSE_ROW,0,0,4}, \
    {MOUSE_EXTEND,2,0,1}, {MOUSE_EXTEND_CELL,2,4,1}, {TERMOLE_SHORTCUT_PRIMARY,1,0,1}, \
    {MOUSE_UP,64,0,1}, {MOUSE_DOWN,65,0,1}, \
    {ACTION_FONT_INCREASE,64,4,1}, {ACTION_FONT_DECREASE,65,4,1} } }

static inline bool mouse_bypass(const mouse_bindings *map,unsigned mods)
{
    return map->reserved && (mods&map->reserved)==map->reserved;
}

static inline unsigned mouse_lookup(const mouse_bindings *map,unsigned button,unsigned mods,unsigned clicks)
{
    unsigned action=0,best=0;
    mods&=~map->reserved;
    for (unsigned i=0;i<map->count;++i) {
        const mouse_binding *b=&map->entries[i];
        if (b->button==button && b->mods==mods && b->count<=clicks && b->count>best) {
            action=b->action;
            best=b->count;
        }
    }
    return action;
}

#ifdef _WIN32
struct termole_cview;
void cview_mouse_bindings(struct termole_cview *view,const mouse_bindings *map);
#endif
