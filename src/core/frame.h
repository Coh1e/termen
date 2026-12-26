#pragma once

#include <termole/core.h>
#include "core/frame_text.h"
#include "core/utf8_encode.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace termole {

struct SessionFrame {
    uint64_t revision;
    uint16_t columns;
    uint16_t rows;
    uint16_t cursor_column;
    uint16_t cursor_row;
    bool cursor_visible;
    std::vector<termole_cell> cells;
    uint32_t history_rows = 0, scroll_offset = 0;
    uint64_t output_serial = 0;
    uint8_t cursor_code = 0;
    termole_dynamic_colors colors{};
    termole_frame_text extended;

    static SessionFrame copy(uint64_t revision,const termole_frame& f) {
        const size_t count=size_t(f.columns)*f.rows;
        SessionFrame result{revision,f.columns,f.rows,f.cursor_column,f.cursor_row,
            f.cursor_visible!=0,{f.cells,f.cells+count},f.history_rows,f.scroll_offset,
            f.output_serial,f.cursor_code,f.colors};
        if (f.extended) result.extended=*f.extended;
        return result;
    }

    termole_frame view() {
        termole_frame frame{columns,rows,cells.data(),cursor_column,cursor_row,
            cursor_visible,2,revision,history_rows,scroll_offset,output_serial,cursor_code,0,colors};
        if (!extended.entries.empty()) frame.extended=&extended;
        return frame;
    }
};

struct FrameSelection {
    std::optional<size_t> anchor;
    size_t focus = 0;
    bool dragging = false;

    void begin(size_t cell)
    {
        anchor = focus = cell;
        dragging = true;
    }

    [[nodiscard]] std::optional<std::pair<size_t, size_t>> range(size_t count) const
    {
        if (!anchor || !count) return std::nullopt;
        const auto first = std::min(*anchor, count - 1);
        const auto last = std::min(focus, count - 1);
        return std::pair{ std::min(first, last), std::max(first, last) };
    }

    [[nodiscard]] std::string text(const SessionFrame& frame) const
    {
        const auto selected = range(frame.cells.size());
        if (!selected) return {};
        std::string text;
        for (size_t index = selected->first; index <= selected->second; ++index) {
            if (index != selected->first && index % frame.columns == 0) text.push_back('\n');
            const auto& cell = frame.cells[index];
            if (cell.continuation) continue;
            if (!cell.codepoint_count) {
                text.push_back(' ');
                continue;
            }
            if (cell.codepoint_count == TERMOLE_CELL_MAX_CODEPOINTS) {
                auto found=frame.extended.entries.find(index);
                if (found!=frame.extended.entries.end()) {
                    for (auto cp : found->second) {
                        char bytes[4];
                        size_t n=termole_utf8_encode(cp,bytes);
                        text.append(bytes,n);
                    }
                    continue;
                }
            }
            char utf8[4 * TERMOLE_CELL_MAX_CODEPOINTS + 1];
            size_t bytes = 0;
            if (termole_cell_text(&cell, utf8, sizeof(utf8), &bytes) == TERMOLE_CORE_OK)
                text.append(utf8, bytes);
        }
        return text;
    }
};

} // namespace termole
