#pragma once
#include <stdint.h>

enum wheel_target { WHEEL_PRIMARY, WHEEL_ALTERNATE, WHEEL_TRACKING, WHEEL_BINDING };

typedef struct wheel_state {
    enum wheel_target target;
    unsigned modifiers;
    double remainder;
} wheel_state;

/* One detent is 120 units. Apply the scale before discarding whole lines so
   a high-resolution device can scroll a line with a partial detent. */
static inline int wheel_accumulate(wheel_state *wheel, enum wheel_target target,
                                   unsigned modifiers, int16_t delta, float scale)
{
    if (wheel->target != target || wheel->modifiers != modifiers)
        *wheel = (wheel_state){target, modifiers, 0};
    wheel->remainder += (double)delta * scale;
    int lines = (int)(wheel->remainder / 120);
    wheel->remainder -= lines * 120.0;
    return lines;
}
