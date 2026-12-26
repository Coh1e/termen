#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Keep these in shaping input, but do not require a standalone glyph. */
static inline bool font_control(uint32_t cp)
{
    return cp == 0x200c || cp == 0x200d || (cp >= 0xfe00 && cp <= 0xfe0f) ||
           (cp >= 0xe0020 && cp <= 0xe007f) || (cp >= 0xe0100 && cp <= 0xe01ef);
}
