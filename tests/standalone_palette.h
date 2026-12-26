#pragma once
#include "../src/core/palette.h"

/* Independent ANSI samples from the v0.2.9 window with no palette overrides. */
static const uint32_t standalone_ansi[16]={
    0x1d1f21,0xcc6666,0xb5bd68,0xf0c674,0x81a2be,0xb294bb,0x8abeb7,0xc5c8c6,
    0x666666,0xd54e53,0xb9ca4a,0xe7c547,0x7aa6da,0xc397d8,0x70c0b1,0xeaeaea
};

static inline uint32_t standalone_color(unsigned slot)
{
    return slot<16 ? standalone_ansi[slot] : palette_rgb((int)slot);
}
