#pragma once
#include <termole/core.h>
#include <stdbool.h>

static inline int cursor_pixels(float size, bool points, uint32_t dpi)
{
    double px = points ? (double)size * (dpi ? dpi : 96) / 72 : size;
    if (!(px >= 1)) return 1;
    return px >= 65535 ? 65535 : (int)(px + 0.5);
}

typedef struct text_timer {
    uint64_t start;
    bool active, dim;
} text_timer;

static inline bool viewport_blinks(const termole_frame *frame)
{
    if (!frame->cells) return false;
    for (int y=0; y<frame->rows; ++y) {
        for (int x=0; x<frame->columns; ++x) {
            const termole_cell *cell = frame->cells + (size_t)y*frame->columns+x;
            unsigned a = cell->attributes;
            if (!(a & TERMOLE_CELL_BLINK) || ((a & TERMOLE_CELL_INVISIBLE) && !cell->selected) || cell->continuation) continue;
            if ((a & (TERMOLE_CELL_UNDERLINE | TERMOLE_CELL_STRIKETHROUGH | TERMOLE_CELL_OVERLINE)) ||
                cell->codepoint_count > 1 || (cell->codepoint_count && cell->codepoints[0]!=' ')) return true;
        }
    }
    return false;
}

static inline bool text_update(text_timer *timer, const termole_frame *frame, float amount,
                               bool refresh, uint64_t now)
{
    if (refresh) {
        bool active = amount > 1 && viewport_blinks(frame);
        if (active && !timer->active) timer->start = now;
        timer->active = active;
    }
    bool dim = timer->active && (((now - timer->start) / 500) & 1);
    bool changed = dim != timer->dim;
    timer->dim = dim;
    return changed;
}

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
