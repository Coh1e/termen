#pragma once
#include <termole/core.h>
#ifdef __cplusplus
#include <map>
#include "core/sixel_tile.h"
#include <vector>
#include <string_view>

struct FrameAnsi {
    uint32_t mask=0;
    uint32_t rgb[16]{};
};

struct termole_frame_text {
    FrameAnsi ansi;
    std::map<size_t,std::shared_ptr<const termole::SixelTile>> tiles;
    bool empty() const { return entries.empty() && tiles.empty() && !ansi.mask; }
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
const uint32_t *frame_tile(const termole_frame *frame,size_t index,unsigned *w,unsigned *h);
#ifdef __cplusplus
extern "C"
#endif
uint32_t frame_overlay_color(const termole_frame *frame,const termole_style *style,unsigned slot);

#ifdef __cplusplus
extern "C" {
#endif
struct tile_cache;
void tile_cache_free(struct tile_cache *cache);
int tile_cache_update(struct tile_cache **cache,const termole_frame *frame,int *first,int *end);
#ifdef __cplusplus
}
#endif
