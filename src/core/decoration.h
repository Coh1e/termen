#pragma once
#include "core/terminal.h"
#include <termole/core.h>

namespace termole {
inline void encode_underline(termole_cell& cell, uint32_t color)
{
    if (color==kColorDefault) return;
    if (auto slot=color_slot(color)) {
        cell.attributes |= TERMOLE_CELL_UNDERLINE_INDEX;
        cell.underline_red=static_cast<uint8_t>(slot-1);
    } else {
        cell.attributes |= TERMOLE_CELL_UNDERLINE_RGB;
        cell.underline_red=static_cast<uint8_t>(color>>16);
        cell.underline_green=static_cast<uint8_t>(color>>8);
        cell.underline_blue=static_cast<uint8_t>(color);
    }
}
}
