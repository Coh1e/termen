#pragma once
#include <termole/core.h>
#include <stdbool.h>

typedef struct cursor_timer {
    uint64_t serial, start;
    bool focused, hidden;
} cursor_timer;

/* Repaint, scrolling and keyboard input alone must not restart the phase. */
static inline bool cursor_update(cursor_timer *timer, const termole_frame *frame,
                                 const termole_style *style, bool focused, uint64_t now)
{
    if (timer->serial != frame->output_serial || focused != timer->focused) {
        timer->start = now;
        timer->serial = frame->output_serial;
        timer->focused = focused;
    }
    bool blink = frame->cursor_code ? frame->cursor_code & 1 : style->blink;
    uint32_t period = style->blink_ms ? style->blink_ms : 500;
    bool hidden = focused && frame->cursor_visible && blink && (((now - timer->start) / period) & 1);
    bool changed = hidden != timer->hidden;
    timer->hidden = hidden;
    return changed;
}
