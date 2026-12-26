#pragma once
#include <termole/core.h>
#ifdef __cplusplus
#include <map>
#include <vector>
#include <string_view>

struct FrameAnsi {
    uint32_t mask=0;
    uint32_t rgb[16]{};
};

struct termole_frame_text {
    FrameAnsi ansi;
    bool empty() const { return entries.empty() && !ansi.mask; }
    std::map<size_t,std::vector<uint32_t>> entries;

    void add(size_t index,char32_t first,std::u32string_view rest) {
        if (rest.size()<TERMOLE_CELL_MAX_CODEPOINTS) return;
        auto& points=entries[index];
        points.reserve(rest.size()+1);
        points.push_back(first);
        points.insert(points.end(),rest.begin(),rest.end());
    }
};

termole_core_status frame_at(termole_vt *vt,int offset,const termole_frame **out);
extern "C"
#endif
uint32_t frame_overlay_color(const termole_frame *frame,const termole_style *style,unsigned slot);
