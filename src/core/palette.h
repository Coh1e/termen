#pragma once
#include <stdint.h>

static const uint32_t kSystemPalette[16] = {
    0x000C0C0C, 0x00C50F1F, 0x0013A10E, 0x00C19C00, 0x000037DA, 0x00881798, 0x003A96DD, 0x00CCCCCC,
    0x00767676, 0x00E74856, 0x0016C60C, 0x00F9F1A5, 0x003B78FF, 0x00B4009E, 0x0061D6D6, 0x00F2F2F2,
};

static inline uint32_t palette_rgb(int index)
{
    if (index < 16) return kSystemPalette[index];
    if (index < 232) {
        const int value = index - 16;
        const int red = value / 36;
        const int green = (value / 6) % 6;
        const int blue = value % 6;

        return ((uint32_t)(red ? 55 + red * 40 : 0) << 16) |
            ((uint32_t)(green ? 55 + green * 40 : 0) << 8) | (uint32_t)(blue ? 55 + blue * 40 : 0);
    }
    if (index < 256) {
        const int level = 8 + (index - 232) * 10;
        return ((uint32_t)level << 16) | ((uint32_t)level << 8) |
            (uint32_t)level;
    }
    return 0x00FFFFFF;
}
