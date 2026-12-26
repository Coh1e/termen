#include "search.h"
#include "unicode.h"
#include <algorithm>
extern "C" {
#include <cutils.h>
#include <libunicode.h>
}

namespace termole {
static char32_t fold(char32_t cp) {
    if (cp < 128) return cp >= 'A' && cp <= 'Z' ? cp + 32 : cp;
    uint32_t result[LRE_CC_RES_LEN_MAX];
    if (lre_case_conv(result, cp, 2) == 1) return result[0];
    // Simple folding never expands one scalar into several.
    return lre_case_conv(result, cp, 1) == 1 ? result[0] : cp;
}

bool Search::compile(std::string_view query) {
    std::u32string decoded;
    termole_utf8_decoder state{};
    auto data = query.data();
    auto size = query.size();
    uint32_t cp, lower[LRE_CC_RES_LEN_MAX];
    bool sensitive = false;
    while (termole_utf8_next(&state, &data, &size, &cp)) {
        if (state.malformed) return false;
        decoded.push_back(cp);
        if (lre_case_conv(lower, cp, 1) != 1 || lower[0] != cp) sensitive = true;
    }
    if (state.remaining) return false;
    if (!sensitive) for (auto& c : decoded) c = fold(c);
    typed.assign(query);
    prefix.assign(decoded.size(), 0);
    for (size_t i = 1, j = 0; i < decoded.size(); ++i) {
        while (j && decoded[i] != decoded[j]) j = prefix[j - 1];
        if (decoded[i] == decoded[j]) ++j;
        prefix[i] = j;
    }
    exact = sensitive;
    pattern.swap(decoded);
    valid = false;
    return true;
}

void Search::preserve_case(std::string& expanded, std::string_view matched, bool back) const {
    // A partial grapheme or OSC 66 hit must retain the rest of the cell.
    if (exact || !(back ? expanded.ends_with(matched) : expanded.starts_with(matched))) return;
    termole_utf8_decoder state{};
    auto data = matched.data();
    auto size = matched.size();
    size_t i = 0;
    uint32_t cp;
    while (termole_utf8_next(&state, &data, &size, &cp)) {
        if (i == pattern.size() || fold(cp) != pattern[i++]) return;
    }
    if (i == pattern.size())
        expanded.replace(back ? expanded.size() - matched.size() : 0, matched.size(), typed);
}

void Search::scan(const Terminal& screen, int64_t anchor, termole_search_action action) {
    valid = false;
    total = cached_end = index = 0;
    cache.clear();
    if (pattern.empty()) return;
    const bool newer = action == TERMOLE_SEARCH_NEWER;
    const bool older = action == TERMOLE_SEARCH_OLDER;
    bool found = false;
    // KMP runs on scalars. Keep only the last pattern-length source coordinates.
    std::vector<int64_t> starts(pattern.size());
    size_t next = 0, matched = 0;
    auto feed = [&](char32_t c, int64_t start, int64_t end) {
        starts[next] = start;
        next = (next + 1) % starts.size();
        if (!exact) c = fold(c);
        while (matched && pattern[matched] != c) matched = prefix[matched - 1];
        if (pattern[matched] != c || ++matched < pattern.size()) return;
        matched = prefix[matched - 1];
        Range hit{starts[next], end};
        if (newer ? (!found && hit.first > anchor) :
            (anchor < 0 || hit.first < anchor || (!older && hit.first == anchor))) {
            index = total;
            found = true;
        }
        // Keep a sliding window until the selected hit is near its middle.
        if (cache.size() < limit) cache.push_back(hit);
        else if (!found || total - index <= limit / 2) cache[total % limit] = hit;
        else { ++total; return; }
        cached_end = ++total;
    };
    const int rows = static_cast<int>(screen.scrollback_line_count()) + screen.rows();
    const int cols = screen.columns();
    for (int y = 0; y < rows; ++y) {
        const int64_t base = int64_t(y) * cols;
        const int wrap = screen.document_wrap(y);
        int end = wrap ? wrap : cols;
        while (end && !wrap) {
            const auto& tail = screen.document_cell(y, end - 1);
            if (tail.character || tail.continuation) break;
            --end;
        }
        for (int x = 0; x < end; ++x) {
            const auto& cell = screen.document_cell(y, x);
            if (cell.continuation) continue;
            const auto last = base + x + std::max<int>(1, cell.width) - 1;
            feed(cell.character ? cell.character : U' ', base + x, last);
            for (auto c : cell.combining) feed(c, base + x, last);
        }
        if (!wrap && y + 1 < rows) feed(U'\n', base + cols - 1, base + cols - 1);
    }
    if (!found && total && !newer) index = total - 1;
    if (total && index < cached_end - cache.size()) {
        // Forward wrap needs the oldest window.
        scan(screen, -1, TERMOLE_SEARCH_NEWER);
    }
}

void Search::resize(Terminal& screen, uint16_t cols, uint16_t rows) {
    const bool track = owns_screen(screen);
    const auto removed = screen.evicted_lines();
    int row = origin > removed ? static_cast<int>(origin - removed) : 0;
    screen.resize(cols, rows, track && !bottom ? &row : nullptr);
    if (track) {
        generation = screen.screen_generation();
        origin = screen.evicted_lines() + row;
    }
    valid = false;
}

termole_core_status Search::run(const Terminal& screen, uint64_t serial, int offset,
    int64_t selection, termole_search_action action, std::string_view query,
    int64_t preferred, termole_search_result& out) {
    if (action == TERMOLE_SEARCH_UPDATE) {
        if (!compile(query)) return TERMOLE_CORE_INVALID_ARGUMENT;
    } else if (!active) return TERMOLE_CORE_INVALID_STATE;
    const int history = static_cast<int>(screen.scrollback_line_count());
    const auto removed = screen.evicted_lines();
    if (!active || generation != screen.screen_generation()) {
        active = true;
        generation = screen.screen_generation();
        bottom = offset == 0;
        origin = removed + history - offset;
        valid = false;
    }
    out = {0, 0, -1, -1, static_cast<uint32_t>(offset), 0};
    if (action == TERMOLE_SEARCH_CANCEL || action == TERMOLE_SEARCH_RESTORE ||
        action == TERMOLE_SEARCH_ACCEPT) {
        if (action == TERMOLE_SEARCH_ACCEPT) {
            if (valid && revision == serial && total) {
                const auto hit = cache[index % limit];
                out.first = hit.first;
                out.last = hit.last;
            }
            *this = {};
            return TERMOLE_CORE_OK;
        }
        valid = false;
    } else {
        const bool moving = action == TERMOLE_SEARCH_OLDER || action == TERMOLE_SEARCH_NEWER;
        if (valid && revision == serial && total && moving) {
            auto target = (index + (action == TERMOLE_SEARCH_OLDER ? total - 1 : 1)) % total;
            if (target >= cached_end - cache.size() && target < cached_end) index = target;
            else valid = false;
        }
        if (!valid || revision != serial) {
            scan(screen, action == TERMOLE_SEARCH_UPDATE ? preferred : selection, action);
            revision = serial;
            valid = true;
        }
        if (total) {
            const auto hit = cache[index % limit];
            const int first = static_cast<int>(hit.first / screen.columns());
            const int last = static_cast<int>(hit.last / screen.columns());
            const int top = std::min(first, std::max(history - offset, last - screen.rows() + 1));
            out = {total, total - index, hit.first, hit.last,
                   static_cast<uint32_t>(history - top), static_cast<uint32_t>(cache.size())};
            return TERMOLE_CORE_OK;
        }
    }
    const auto row = origin > removed ? std::min<uint64_t>(history, origin - removed) : 0;
    out.scroll_offset = bottom ? 0 : static_cast<uint32_t>(history - row);
    if (action == TERMOLE_SEARCH_CANCEL) *this = {};
    return TERMOLE_CORE_OK;
}
}
