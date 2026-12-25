#pragma once
#include <termole/core.h>
#include <string.h>

enum { SELECTION_SCROLL_MS = 50 };

/* Negative lines go toward older history. The last grid pixel is inside. */
static inline int selection_scroll_lines(int y, int height, int rows)
{
    if (height<=0 || rows<=0) return 0;
    int outside=y<0 ? -1-y : y-height*rows;
    if (outside<0) return 0;
    int lines=outside/height+1;
    if (lines>8) lines=8;
    return y<0 ? -lines : lines;
}

typedef struct mouse_clicks {
    uint32_t time;
    int x,y;
    unsigned count;
} mouse_clicks;

static inline unsigned mouse_press_count(mouse_clicks *clicks, uint32_t time, int x, int y,
                                         uint32_t timeout, int dx, int dy, int system_double)
{
    int nearby=time-clicks->time<=timeout && x-clicks->x<=dx && clicks->x-x<=dx &&
               y-clicks->y<=dy && clicks->y-y<=dy;
    if (nearby && clicks->count>=(system_double<0 ? 1u : 2u)) {
        if (clicks->count<255) ++clicks->count;
    } else clicks->count=system_double>0 ? 2 : 1;
    clicks->time=time;
    clicks->x=x;
    clicks->y=y;
    return clicks->count;
}

static inline int mouse_selection_unit(unsigned count, int control)
{
    if (count>=4 && !control) return TERMOLE_DRAG_ROW;
    if (count==3 && !control) return TERMOLE_DRAG_QUOTE;
    if (count>=2) return control ? TERMOLE_DRAG_TOKEN : TERMOLE_DRAG_WORD;
    return 0;
}

/* Keep the farther endpoint fixed. A tie keeps the earlier cell. */
static inline int64_t selection_far(int64_t a, int64_t b, int64_t target)
{
    int64_t lo = a < b ? a : b, hi = a < b ? b : a;
    return target - lo < hi - target ? hi : lo;
}

static inline int64_t selection_pivot(int64_t a, int64_t b, int64_t target, int columns, int block)
{
    if (!block) return selection_far(a,b,target);
    return selection_far(a/columns,b/columns,target/columns)*columns +
           selection_far(a%columns,b%columns,target%columns);
}

typedef struct mouse_capture {
    unsigned char buttons[5];
    unsigned count;
} mouse_capture;

static inline void mouse_hold(mouse_capture *held, unsigned button)
{
    if (button > 2 && button != 128 && button != 129) return;
    if (held->count < 5 && !memchr(held->buttons, button, held->count))
        held->buttons[held->count++] = (unsigned char)button;
}

static inline int mouse_release(mouse_capture *held, unsigned button)
{
    for (unsigned i = 0; i < held->count; ++i) {
        if (held->buttons[i] != button) continue;
        --held->count;
        memmove(held->buttons + i, held->buttons + i + 1, held->count - i);
        return 1;
    }
    return 0;
}

static inline unsigned mouse_first(const mouse_capture *held)
{
    return held->count ? held->buttons[0] : 3;
}

typedef struct mouse_position {
    int x, y, code, format, tracking;
} mouse_position;

#ifdef __cplusplus
extern "C"
#endif
size_t mouse_encode(mouse_position *previous, int tracking, int format,
                    const termole_mouse_event *event, char out[64]);
