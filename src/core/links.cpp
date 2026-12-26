#include "core/links.h"
#include "core/terminal.h"
#include "core/utf8.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>

static uint32_t uppercase(uint32_t c) {
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

bool termole_parse_alphabet(const char *text, termole_alphabet *out) {
    if (!text || !out) return false;
    termole_alphabet a{};
    termole_utf8_decoder state{};
    size_t size = strlen(text);
    uint32_t c;
    while (termole_utf8_next(&state, &text, &size, &c)) {
        c = uppercase(c);
        if (a.count == 36 || c <= 32 || c >= 0xfffd || (c >= 127 && c <= 160) ||
            c == 0xad || c == 0x1680 || (c >= 0x2000 && c <= 0x200f) ||
            (c >= 0x2028 && c <= 0x202f) || (c >= 0x205f && c <= 0x206f) ||
            c == 0x3000 || c == 0xfeff || termole_codepoint_width(c) <= 0 ||
            (c > 127 && termole_emoji_base(c))) return false;
        for (unsigned i = 0; i < a.count; ++i)
            if (a.letters[i] == c) return false;
        a.letters[a.count++] = static_cast<uint16_t>(c);
    }
    if (state.remaining || a.count < 2) return false;
    *out = a;
    return true;
}

using Label = std::array<uint16_t, sizeof(size_t) * 8 + 1>;
using Targets = std::map<std::string, Label, std::less<>>;
struct Hint {
    size_t first, last;
    Targets::iterator target;
};

struct termole_links {
    Targets targets;
    std::vector<Hint> hints;
    std::vector<termole_cell> cells;
    Label prefix{};
    size_t used = 0;
    size_t bytes = 0;

    void add(size_t first, size_t last, std::string_view uri) {
        auto it = targets.find(uri);
        if (it == targets.end()) {
            if (uri.size() > 16 * 1024 * 1024 - bytes) throw std::bad_alloc();
            bytes += uri.size();
            it = targets.try_emplace(std::string(uri)).first;
        }
        hints.push_back({first, last, it});
    }

    void assign(const termole_alphabet& alphabet) {
        const size_t base = alphabet.count;
        // Assign the unexpanded leaves of a breadth-first prefix tree, bottom row first.
        size_t node = std::max<size_t>(1, (targets.size() - 1 + base - 2) / (base - 1));
        for (auto i = hints.rbegin(); i != hints.rend(); ++i) {
            auto& label = i->target->second;
            if (label[0]) continue;
            size_t n = node++, length = 0;
            while (n) {
                label[length++] = alphabet.letters[(n - 1) % base];
                n = (n - 1) / base;
            }
            std::reverse(label.begin(), label.begin() + length);
        }
    }
};

static bool starts(std::string_view uri, std::string_view scheme) {
    return uri.size() > scheme.size() &&
        std::equal(scheme.begin(), scheme.end(), uri.begin(),
                   [](unsigned char a, unsigned char b) { return uppercase(a) == uppercase(b); });
}

static bool web(std::string_view uri) {
    size_t n = starts(uri, "https://") ? 8 : starts(uri, "http://") ? 7 : 0;
    if (!n || strchr("/?#:", uri[n])) return false;
    for (unsigned char c : uri)
        if (c <= 32 || c == 127 || c == '\\' || c == '"') return false;
    return true;
}

termole_links *capture_links(const termole::Terminal& screen, int offset,
                             const termole_alphabet& alphabet, bool copy,
                             termole_cell (*convert)(const termole::Cell&, const termole::Terminal&)) {
    if (alphabet.count < 2 || alphabet.count > 36) return nullptr;
    auto result = std::make_unique<termole_links>();
    const int cols = screen.columns(), history = static_cast<int>(screen.scrollback_line_count());
    const int top = history - std::clamp(offset, 0, history);
    result->cells.reserve(size_t(cols) * screen.rows());
    std::string token;
    size_t begin = 0, end = 0;
    bool explicit_link = false;
    const termole::Hyperlink *previous = nullptr;
    auto flush = [&] {
        while (!token.empty() && strchr(".,;:!?)]}", token.back())) {
            token.pop_back();
            if (end > begin) --end;
        }
        if (!explicit_link && (web(token) || (copy && (starts(token, "mailto:") || starts(token, "www.")))))
            result->add(begin, end, token);
        explicit_link = false;
        token.clear();
    };
    for (int row = top; row < top + screen.rows(); ++row) {
        int wrap = screen.document_wrap(row);
        for (int x = 0; x < cols; ++x) {
            const auto& cell = screen.document_cell(row, x);
            const size_t pos = result->cells.size();
            result->cells.push_back(convert(cell, screen));
            if ((wrap && x >= wrap) || cell.continuation) continue;
            auto link = cell.link.get();
            auto ch = cell.character;
            if (ch <= 32 || (ch < 128 && strchr("<>\"'", int(ch)))) flush();
            else {
                if (token.empty()) begin = pos;
                termole::append_utf8(token, ch);
                for (auto cp : cell.combining) termole::append_utf8(token, cp);
                end = pos + cell.width - 1;
                explicit_link |= link != nullptr;
            }
            if (link && (previous == link || (previous && previous->id == link->id &&
                                              previous->uri == link->uri))) {
                if (!result->hints.empty() && result->hints.back().target->first == link->uri)
                    result->hints.back().last = pos + cell.width - 1;
            } else if (link && (copy || web(link->uri))) {
                result->add(pos, pos + cell.width - 1, link->uri);
            }
            previous = link;
        }
        if (!wrap) {
            flush();
            previous = nullptr;
        }
    }
    flush();
    if (result->hints.empty()) return nullptr;
    result->assign(alphabet);
    return result.release();
}

void termole_links_free(termole_links *l) { delete l; }
size_t termole_links_count(const termole_links *l) { return l ? l->hints.size() : 0; }
const termole_cell *termole_links_cells(const termole_links *l) { return l->cells.data(); }

const char *termole_links_target(const termole_links *l, size_t index, size_t *first, size_t *last) {
    if (index >= termole_links_count(l)) return nullptr;
    const auto& h = l->hints[index];
    if (first) *first = h.first;
    if (last) *last = h.last;
    return h.target->first.c_str();
}

const uint16_t *termole_links_suffix(const termole_links *l, size_t index) {
    if (index >= termole_links_count(l)) return nullptr;
    const auto& label = l->hints[index].target->second;
    return std::equal(label.begin(), label.begin() + l->used, l->prefix.begin())
        ? label.data() + l->used : nullptr;
}

const char *termole_links_input(termole_links *l, uint32_t c) {
    if (!l || !c) return nullptr;
    if (c == 8) {
        if (l->used) --l->used;
        return nullptr;
    }
    c = uppercase(c);
    for (size_t i = 0; i < l->hints.size(); ++i) {
        auto suffix = termole_links_suffix(l, i);
        if (!suffix || *suffix != c) continue;
        if (!suffix[1]) return l->hints[i].target->first.c_str();
        l->prefix[l->used++] = static_cast<uint16_t>(c);
        break;
    }
    return nullptr;
}
