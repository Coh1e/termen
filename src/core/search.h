#pragma once
#include "terminal.h"

namespace termole {
class Search {
    struct Range { int64_t first = -1, last = -1; };
    static constexpr size_t limit = 65536;
    std::vector<Range> cache;
    uint64_t cached_end = 0, total = 0, index = 0, revision = 0, generation = 0;
    uint64_t origin = 0;
    bool bottom = true, active = false, valid = false, exact = false;
    std::u32string pattern;
    std::vector<size_t> prefix;
    bool compile(std::string_view);
    void scan(const Terminal&, int64_t anchor, termole_search_action);
public:
    void invalidate() { valid = false; }
    termole_core_status run(const Terminal&, uint64_t serial, int offset, int64_t selection,
        termole_search_action, std::string_view, int64_t preferred, termole_search_result&);
};
}
