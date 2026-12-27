#pragma once
#include "terminal.h"

namespace termole {
class Search {
    friend struct SearchCacheProbe;
    struct Range { int64_t first = -1, last = -1; };
    static constexpr size_t limit = 65536;
    std::vector<Range> cache;
    uint64_t cached_end = 0, total = 0, index = 0, revision = 0, generation = 0;
    uint64_t origin = 0;
    bool bottom = true, active = false, valid = false, exact = false;
    std::string typed;
    std::u32string pattern;
    std::vector<size_t> prefix;
    bool compile(std::string_view);
    void scan(const Terminal&, int64_t anchor, termole_search_action);
public:
    bool current(uint64_t serial, int64_t first, int64_t last) const {
        return valid && revision == serial && total && cache[index % limit].first == first &&
               cache[index % limit].last == last;
    }
    void preserve_case(std::string& expanded, std::string_view matched, bool back) const;
    bool owns_screen(const Terminal& s) const {
        return active && generation == s.screen_generation();
    }
    void resize(Terminal&, uint16_t cols, uint16_t rows);
    termole_core_status run(const Terminal&, uint64_t serial, int offset, int64_t selection,
        termole_search_action, std::string_view, int64_t preferred, termole_search_result&);
};
}
