#include "core/links.h"
#include "core/regex.h"
#include "core/frame_text.h"
#include "core/palette.h"
#include "core/terminal.h"
#include "core/utf8.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <set>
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
    // Repeated explicit IDs share one keyboard hint but remain clickable everywhere.
    std::vector<Hint> repeats;
    std::vector<termole_cell> cells, overlay;
    termole_frame_text extended;
    uint16_t columns = 0;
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
    if (!n || n>=uri.size() || strchr("/?#:", uri[n])) return false;
    for (unsigned char c : uri)
        if (c <= 32 || c == 127 || c == '\\' || c == '"') return false;
    return true;
}

// Byte offsets are mapped back to complete cell spans. DEL marks a cell that must never be
// incorporated into a detected URL, including an explicit OSC 8 target.
static size_t plain_length(std::string_view text, size_t& budget) {
    static constexpr std::string_view prefixes[] = {
        "https://", "http://", "www.", "mailto:", "ftp://", "file:", "ssh:", "git://",
        "tel:", "magnet:", "ipfs://", "ipns://", "gemini://", "gopher://", "news:"
    };
    size_t body = 0;
    for (auto prefix : prefixes) {
        if (!starts(text, prefix)) continue;
        body = prefix.size();
        if (prefix[0] == 'h' && strchr("/?#:", text[body])) return 0;
        break;
    }
    if (!body) return 0;
    std::array<char, 32> closing;
    size_t depth = 0, group = body, end = body;
    for (; end < text.size(); ++end) {
        // Bound repeated failed scans of nested prefixes on a hostile line.
        if (!budget) return 0;
        --budget;
        char ch = text[end];
        if (ch == 127 || ch == '\\') return 0;
        if (depth && closing[depth-1] == '"' && ch != '"') continue;
        if (ch == '(' || ch == '[' || (ch == '"' && (!depth || closing[depth-1] != '"'))) {
            if (depth == closing.size()) return 0;
            if (!depth) group = end;
            closing[depth++] = ch == '(' ? ')' : ch == '[' ? ']' : '"';
        } else if (ch == ')' || ch == ']' || ch == '"') {
            if (!depth || closing[depth-1] != ch || end == group + 1) break;
            --depth;
        }
    }
    if (depth) end = group;
    auto trim = [&] {
        while (end > body && strchr(".,;:!?", text[end-1])) --end;
    };
    trim();
    size_t before = end;
    while (end > body && text[end-1] == '\'') --end;
    if (before != end && std::count(text.begin()+body, text.begin()+end, '\'') % 2) ++end;
    else trim();
    return end > body ? end : 0;
}

struct TokenColumn { size_t first, last; };
static void scan_plain(termole_links& result, std::string_view token,
                       const std::vector<TokenColumn>& columns, bool copy) {
    size_t budget = token.size() * 4;
    for (size_t i = 0; i < token.size() && budget;) {
        if (i) {
            auto prev = uppercase(token[i-1]);
            if ((prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9')) {
                ++i;
                continue;
            }
        }
        size_t length = plain_length(token.substr(i), budget);
        if (!length) { ++i; continue; }
        auto uri = token.substr(i, length);
        if (copy || web(uri)) result.add(columns[i].first, columns[i+length-1].last, uri);
        i += length;
    }
}

// Map each UTF-16 unit to the glyph's occupied columns and the scalar's UTF-8
// bytes. A capture can cover part of a combining sequence or span soft wraps.
struct MatchLine {
    struct Unit { size_t first,last,byte; bool linked; };
    std::vector<Unit> units;
    std::vector<uint16_t> text;
    std::string bytes;
    int column=0;

    void append(char32_t cp,Unit unit) {
        unit.byte=bytes.size();
        termole::append_utf8(bytes,cp);
        if (cp>0xffff) {
            cp-=0x10000;
            text.push_back(uint16_t(0xd800+(cp>>10)));
            units.push_back(unit);
            cp=0xdc00+(cp&1023);
        }
        text.push_back(uint16_t(cp));
        units.push_back(unit);
    }
    void glyph(const termole::Cell &cell,size_t pos,int x) {
        if (!cell.character) return;
        Unit unit{pos,pos+cell.width-1,0,bool(cell.link)};
        while (column<x) { append(' ',unit); ++column; }
        append(cell.character,unit);
        for (auto cp:cell.combining) append(cp,unit);
        column=x+cell.width;
    }
    bool collect(termole_regex *re,termole_links &result,bool urls,bool copy) {
        size_t cursor=0;
        regex_capture hit;
        for (;;) {
            auto rc=regex_next(re,text.data(),text.size(),&cursor,&hit);
            if (rc==REGEX_END) break;
            if (rc!=REGEX_OK) return false;
            if (urls && std::any_of(units.begin()+hit.start,units.begin()+hit.end,
                                     [](const Unit &u){return u.linked;})) continue;
            size_t start=units[hit.start].byte,end=hit.end==units.size()?bytes.size():units[hit.end].byte;
            auto value=std::string_view(bytes).substr(start,end-start);
            if (!value.empty() && (!urls || copy || web(value)))
                result.add(units[hit.start].first,units[hit.end-1].last,value);
        }
        units.clear();
        text.clear();
        bytes.clear();
        return true;
    }
};

termole_links *capture_links(const termole::Terminal& screen, int offset,
                             const termole_alphabet& alphabet, bool copy,
                             termole_cell (*convert)(const termole::Cell&, const termole::Terminal&),
                             const char *pattern,bool urls) {
    if (alphabet.count < 2 || alphabet.count > 36) return nullptr;
    termole_regex *engine=nullptr;
    if (pattern && regex_open(pattern,&engine)!=REGEX_OK) return nullptr;
    std::unique_ptr<termole_regex,decltype(&regex_close)> matcher(engine,regex_close);
    MatchLine line;
    auto result = std::make_unique<termole_links>();
    const int cols = screen.columns(), history = static_cast<int>(screen.scrollback_line_count());
    const int top = history - std::clamp(offset, 0, history);
    result->columns = screen.columns();
    result->cells.reserve(size_t(cols) * screen.rows());
    std::string token;
    std::vector<TokenColumn> positions;
    // These views borrow immutable screen strings only while the session lock is held.
    std::set<std::pair<std::string_view, std::string_view>> seen_ids;
    const termole::Hyperlink *previous = nullptr;
    Hint *span = nullptr;
    auto flush = [&] {
        scan_plain(*result, token, positions, copy);
        positions.clear();
        token.clear();
    };
    for (int row = top; row < top + screen.rows(); ++row) {
        line.column=0;
        int wrap = screen.document_wrap(row);
        for (int x = 0; x < cols; ++x) {
            const auto& cell = screen.document_cell(row, x);
            const size_t pos = result->cells.size();
            result->cells.push_back(convert(cell, screen));
            result->extended.add(pos,cell.character,cell.combining);
            if (cell.tile) result->extended.tiles.emplace(pos,cell.tile);
            if (wrap && x >= wrap) continue;
            auto link = cell.link.get();
            if (cell.continuation) continue;
            if (matcher) {
                line.glyph(cell,pos,x);
                if (!urls) continue;
            }
            auto append = [&](char32_t ch) {
                if (ch >= 127) ch = 127;
                if (ch <= 32 || strchr("<>`{}", int(ch))) flush();
                else {
                    positions.push_back({pos,pos+cell.width-1});
                    token.push_back(static_cast<char>(ch));
                }
            };
            if (!matcher && (link || (!cell.sized && !cell.combining.empty()))) append(127);
            else if (!matcher) {
                append(cell.character);
                if (cell.sized) for (auto ch : cell.combining) append(ch);
            }
            if (link && (previous == link || (previous && previous->id == link->id &&
                                              previous->uri == link->uri))) {
                if (span) span->last = pos + cell.width - 1;
            } else if (link && (copy || web(link->uri))) {
                if (link->id.empty() || seen_ids.emplace(link->uri, link->id).second) {
                    result->add(pos, pos + cell.width - 1, link->uri);
                    span = &result->hints.back();
                } else {
                    result->repeats.push_back({pos, pos + cell.width - 1, result->targets.find(link->uri)});
                    span = &result->repeats.back();
                }
            } else {
                span = nullptr;
            }
            previous = link;
        }
        if (matcher && (!wrap || row+1==top+screen.rows()) &&
            !line.collect(matcher.get(),*result,urls,copy)) return nullptr;
        if (!wrap) {
            flush();
            previous = nullptr;
        }
    }
    flush();
    if (result->hints.empty()) return nullptr;
    // Explicit links are emitted immediately; plain matches arrive at token end.
    std::sort(result->hints.begin(), result->hints.end(),
              [](const Hint& a, const Hint& b) { return a.first < b.first; });
    result->assign(alphabet);
    return result.release();
}

bool termole_links_frame(termole_links *l, const termole_style *style,
                         termole_frame *frame, bool show_uri) {
    if (!l || !style || !frame || frame->columns != l->columns ||
        size_t(frame->columns) * frame->rows != l->cells.size()) return false;
    try { l->overlay = l->cells; } catch (...) { return false; }
    const auto fg = style->has_jump_colors ? style->jump_fg :
        frame_overlay_color(frame,style,0);
    const auto bg = style->has_jump_colors ? style->jump_bg :
        frame_overlay_color(frame,style,3);
    for (size_t i = 0; i < l->hints.size(); ++i) {
        if (!termole_links_suffix(l, i)) continue;
        auto& h = l->hints[i];
        for (size_t j = h.first; j <= h.last; ++j)
            l->overlay[j].attributes |= TERMOLE_CELL_URL_HINT;
    }
    for (size_t i = 0; i < l->hints.size(); ++i) {
        auto label = termole_links_suffix(l, i);
        if (!label) continue;
        const auto& h = l->hints[i];
        size_t pos = h.first;
        const auto limit = pos - pos % l->columns + l->columns;
        auto draw = [&](uint32_t cp) {
            int width = termole_codepoint_width(cp);
            if (width <= 0) return true;
            if (pos + width > limit) return false;
            termole_cell cell{};
            cell.foreground = fg;
            cell.background = bg;
            cell.codepoints[0] = cp;
            cell.codepoint_count = 1;
            cell.width = static_cast<uint8_t>(width);
            l->overlay[pos++] = cell;
            if (width == 2) {
                cell.continuation = 1;
                cell.codepoint_count = 0;
                l->overlay[pos++] = cell;
            }
            if (pos < limit && l->overlay[pos].continuation) {
                auto& tail = l->overlay[pos];
                tail.continuation = 0;
                tail.width = 1;
                tail.codepoint_count = 0;
            }
            return true;
        };
        while (*label && draw(*label)) ++label;
        if (show_uri && !*label && draw(' ')) {
            auto data = h.target->first.data();
            auto size = h.target->first.size();
            termole_utf8_decoder decoder{};
            uint32_t cp;
            while (termole_utf8_next(&decoder, &data, &size, &cp) && draw(cp)) {}
        }
    }
    frame->cells = l->overlay.data();
    l->extended.ansi=frame->extended ? frame->extended->ansi : FrameAnsi{};
    frame->extended = l->extended.empty() ? nullptr : &l->extended;
    frame->cursor_visible = 0;
    frame->dirty = 2;
    return true;
}

void termole_links_free(termole_links *l) { delete l; }
size_t termole_links_count(const termole_links *l) { return l ? l->hints.size() : 0; }
const termole_cell *termole_links_cells(const termole_links *l) { return l->cells.data(); }

const char *termole_links_hit(const termole_links *l, int column, int row) {
    if (!l || column < 0 || column >= l->columns || row < 0 ||
        size_t(row) >= l->cells.size() / l->columns) return nullptr;
    const size_t pos = size_t(row) * l->columns + column;
    for (const auto *ranges : {&l->hints, &l->repeats}) {
        auto next = std::upper_bound(ranges->begin(), ranges->end(), pos,
            [](size_t p, const Hint& h) { return p < h.first; });
        if (next != ranges->begin() && pos <= (--next)->last)
            return next->target->first.c_str();
    }
    return nullptr;
}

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

void termole_links_reset(termole_links *l) { if (l) l->used = 0; }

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
