#include <termole/core.h>
#include "common/limits.h"
#include "core/terminal.h"
#include "core/clipboard.h"
#include "core/app_id.h"
#include "core/notification_policy.h"
#include "core/terminfo.h"
#include "core/links.h"
#include "core/legacy_selection.h"
#include "core/search.h"
#include "core/frame_text.h"
#include "core/palette.h"
#include "core/decoration.h"
#include "core/utf8.h"
#include "gui/mouse.h"
#include <algorithm>
#include <memory>

static constexpr char32_t default_delimiters[]=U",│`|:\"'()[]{}<>";

struct termole_vt {
    std::u32string delimiters=default_delimiters;
    termole::Terminal screen;
    termole::Search search;
    termole::Utf8Decoder decoder;
    termole_vt_callbacks hooks{};
    termole_frame frame{};
    std::vector<termole_cell> cells;
    termole_frame_text extended;
    mouse_position mouse{};
    uint64_t output_serial = 0;
    int offset = 0;
    int unit = 0;
    bool block = false;
    int64_t first = -1, last = -1, anchor = -1;

    int viewport_row() const {
        return static_cast<int>(screen.scrollback_line_count()) - offset;
    }

    termole_vt(uint16_t cols, uint16_t rows, uint32_t limit) : screen(cols, rows, limit) {
        screen.set_response_handler([this](std::string_view s) {
            if (hooks.write_pty) hooks.write_pty(hooks.userdata, s.data(), s.size());
        });
        screen.set_title_handler([this](std::wstring_view) {
            if (hooks.title_changed) hooks.title_changed(hooks.userdata);
        });
        screen.set_bell_handler([this] {
            if (hooks.bell) hooks.bell(hooks.userdata);
        });
    }
};

template<class F> static termole_core_status checked(F fn) noexcept {
    try { fn(); return TERMOLE_CORE_OK; }
    catch (const std::bad_alloc&) { return TERMOLE_CORE_OUT_OF_MEMORY; }
    catch (...) { return TERMOLE_CORE_INVALID_STATE; }
}

static bool valid_size(uint16_t cols, uint16_t rows) {
    return cols && rows && cols <= termole::kMaxColumns && rows <= termole::kMaxRows;
}

termole_core_status termole_vt_create(uint16_t cols, uint16_t rows, termole_vt** out) {
    return termole_vt_create_with_history(cols, rows, termole::kScrollbackLines, out);
}

termole_core_status termole_vt_create_with_history(uint16_t cols, uint16_t rows, uint32_t limit, termole_vt** out) {
    if (!out) return TERMOLE_CORE_INVALID_ARGUMENT;
    *out = nullptr;
    if (!valid_size(cols, rows)) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] { *out = new termole_vt(cols, rows, limit); });
}

void termole_vt_free(termole_vt* vt) { delete vt; }

bool termole_vt_set_terminfo(termole_vt *vt,const char *name)
try {
    return vt && name && vt->screen.set_terminfo_name(name);
} catch (...) { return false; }

void termole_vt_set_width(termole_vt *vt, termole_width_policy policy)
{
    if (!vt || policy.method > 2) return;
    vt->screen.width_method(static_cast<termole::Terminal::WidthMethod>(policy.method));
    vt->screen.grapheme_default(!policy.disable_shaping);
}

termole_core_status termole_vt_feed(termole_vt* vt, const void* data, size_t size) {
    if (!vt || (!data && size)) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] {
        if (size) ++vt->output_serial;
        const auto generation = vt->screen.screen_generation();
        const auto evicted = vt->screen.evicted_lines();
        const int top = vt->viewport_row();
        const char *bytes=static_cast<const char*>(data);
        const char *printable_end=bytes;
        while (size) {
            if (size>=2 && *bytes>=0x20 && static_cast<unsigned char>(*bytes)<0x7f &&
                !vt->decoder.pending()) {
                size_t n=vt->screen.input_ascii({bytes,size},printable_end);
                bytes+=n;
                size-=n;
                if (!size) break;
            }
            uint32_t cp;
            if (vt->decoder.next(bytes,size,cp)) vt->screen.input(cp,vt->decoder.malformed());
        }
        if (generation != vt->screen.screen_generation()) {
            vt->mouse = {};
            vt->offset = 0;
            vt->first = vt->last = vt->anchor = -1;
            return;
        }
        const auto removed = vt->screen.evicted_lines() - evicted;
        if (vt->offset) {
            int row = removed >= static_cast<uint64_t>(top) ? 0 : top - static_cast<int>(removed);
            vt->offset = std::max(0, static_cast<int>(vt->screen.scrollback_line_count()) - row);
        }
        if (removed && vt->anchor >= 0) {
            if (removed > static_cast<uint64_t>(vt->anchor / vt->screen.columns()))
                vt->anchor = -1;
            else vt->anchor -= static_cast<int64_t>(removed) * vt->screen.columns();
        }
        if (removed && vt->first >= 0) {
            if (removed > static_cast<uint64_t>(vt->first / vt->screen.columns())) {
                vt->first = vt->last = vt->anchor = -1;
            } else {
                int64_t delta = static_cast<int64_t>(removed) * vt->screen.columns();
                vt->first -= delta;
                vt->last -= delta;
            }
        }
    });
}

termole_core_status termole_vt_resize(termole_vt* vt, uint16_t cols, uint16_t rows) {
    return termole_vt_resize_grid(vt,cols,rows,0,0);
}

termole_core_status termole_vt_resize_grid(termole_vt* vt, uint16_t cols, uint16_t rows,
                                          uint16_t width, uint16_t height) {
    if (!vt || !valid_size(cols, rows) || (!width != !height)) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] {
        bool changed = cols != vt->screen.columns() || rows != vt->screen.rows();
        if (changed) vt->search.resize(vt->screen, cols, rows);
        vt->screen.commit_size(width,height,changed);
        if (!changed) return;
        vt->offset = 0;
        vt->first = vt->last = vt->anchor = -1;
    });
}

termole_core_status termole_vt_set_callbacks(termole_vt* vt, const termole_vt_callbacks* cb) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    vt->hooks = cb ? *cb : termole_vt_callbacks{};
    return TERMOLE_CORE_OK;
}

int termole_vt_report_mouse(termole_vt* vt, const termole_mouse_event* event) {
    if (!vt || !event || !vt->screen.mouse_mode()) return 0;
    char bytes[64];
    auto e = *event;
    e.columns = vt->screen.columns();
    e.rows = vt->screen.rows();
    size_t n = mouse_encode(&vt->mouse, vt->screen.mouse_mode(), vt->screen.mouse_format(), &e, bytes);
    if (n && vt->hooks.write_pty)
        checked([&] { vt->hooks.write_pty(vt->hooks.userdata, bytes, n); });
    return 1;
}

void vt_configure_sixel(termole_vt *vt,sixel_config config,uint32_t background)
{
    uint32_t palette[16];
    for (unsigned i=0;i<16;i++)
        palette[i]=(config.palette.mask&(1u<<i)) ? config.palette.rgb[i] : sixel_defaults[i];
    if (vt) vt->screen.configure_sixel(!config.disabled,palette,background);
}

void vt_configure_graphics(termole_vt *vt,vt_graphics_config config,uint32_t background)
{
    if (!vt) return;
    vt->screen.set_default_alpha(config.has_alpha ? config.alpha : 1.0f);
    vt_configure_sixel(vt,config.sixel,background);
}

void termole_vt_set_colors(termole_vt* vt,termole_color_defaults colors) {
    if (vt) vt->screen.set_colors(colors);
}

void termole_vt_set_cursor_default(termole_vt* vt, uint8_t code) {
    if (vt && code >= 1 && code <= 8) vt->screen.set_cursor_default(code);
}

void vt_allow_focused_notifications(termole_vt *vt, bool allow) {
    if (vt) vt->screen.allow_focused_notifications(allow);
}

void termole_vt_set_light_theme(termole_vt* vt, int light) {
    if (vt) checked([&] { vt->screen.set_light_theme(light != 0); });
}

void termole_vt_set_alternate_scroll(termole_vt* vt, int enabled) {
    if (vt) vt->screen.alternate_scroll_default(enabled != 0);
}

int termole_vt_alternate_scroll(termole_vt* vt, int lines) {
    if (!vt) return 0;
    bool consumed = true;
    checked([&] { consumed = vt->screen.alternate_scroll(lines); });
    return consumed;
}

uint32_t termole_vt_render_delay(const termole_vt* vt) {
    return vt ? vt->screen.render_delay() : 0;
}

void termole_vt_window_pixels(termole_vt* vt, termole_window_pixels pixels) {
    if (vt) vt->screen.set_window_pixels(pixels);
}

termole_core_status termole_vt_visibility(termole_vt* vt, int visible) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] { vt->screen.visibility(visible != 0); });
}

termole_core_status termole_vt_focus(termole_vt* vt, int gained) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] { vt->screen.focus(gained != 0); });
}

termole_core_status termole_vt_modes(termole_vt* vt, termole_modes* out) {
    if (!vt || !out) return TERMOLE_CORE_INVALID_ARGUMENT;
    auto& s = vt->screen;
    *out = {s.mouse_mode(), s.sgr_mouse(), s.bracketed_paste(), s.application_cursor(),
            s.alternate_screen(), !s.ime_enabled(), s.application_keypad(),
            s.num_lock_override(), s.backspace_bs(), s.modify_other_keys(), s.meta_mode(), s.kitty_flags()};
    return TERMOLE_CORE_OK;
}

static termole_cell convert(const termole::Cell& c, const termole::Terminal& screen) {
    termole_cell cell{};
    cell.width = c.width;
    cell.sized = c.sized;
    cell.continuation = c.continuation;
    cell.attributes = c.attributes | (c.link ? TERMOLE_CELL_HYPERLINK : 0);
    const auto fg=screen.resolve_palette(c.foreground), bg=screen.resolve_palette(c.background);
    termole::encode_underline(cell,screen.resolve_palette(c.underline_color));
    cell.foreground_is_default = c.foreground == termole::kColorDefault;
    cell.background_is_default = c.background == termole::kColorDefault;
    cell.foreground = cell.foreground_is_default ? termole::kDefaultForeground : termole::color_rgb(fg);
    cell.foreground_slot = termole::color_slot(fg);
    cell.background = cell.background_is_default ? termole::kDefaultBackground : termole::color_rgb(bg);
    cell.background_slot = termole::color_slot(bg);
    if (!c.continuation && c.character) {
        cell.codepoints[cell.codepoint_count++] = c.character;
        for (auto cp : c.combining) {
            if (cell.codepoint_count == TERMOLE_CELL_MAX_CODEPOINTS) break;
            cell.codepoints[cell.codepoint_count++] = cp;
        }
    }
    return cell;
}

termole_links *termole_links_capture(const termole_vt *vt, int offset,
                                     const termole_alphabet *alphabet, bool copy) {
    return termole_links_match(vt,offset,alphabet,copy,nullptr,false);
}

termole_links *termole_links_match(const termole_vt *vt,int offset,const termole_alphabet *alphabet,
                                   bool copy,const char *pattern,bool urls) {
    if (!vt || !alphabet) return nullptr;
    try {
        return capture_links(vt->screen, offset < 0 ? vt->offset : offset, *alphabet, copy, convert,pattern,urls);
    } catch (...) {
        return nullptr;
    }
}

/* Tiles are immutable once published. Weak references distinguish recycled
   addresses without charging old pixel buffers to the terminal's budget. */
struct tile_cache {
    std::vector<std::pair<size_t,std::weak_ptr<const termole::SixelTile>>> cells;
};

void tile_cache_free(tile_cache *cache) { delete cache; }

int tile_cache_update(tile_cache **cache,const termole_frame *frame,int *first,int *end)
{
    const auto *text=frame->extended;
    if (text && (!text->entries.empty() || text->ansi.mask)) return 0;
    auto damage=[&](size_t index) {
        int row=int(index/frame->columns);
        *first=std::min(*first,row);
        *end=std::max(*end,row+1);
    };
    if (!text || text->tiles.empty()) {
        if (*cache) {
            for (const auto& old:(*cache)->cells) damage(old.first);
            delete *cache;
            *cache=nullptr;
        }
        return 1;
    }
    try {
        if (!*cache) *cache=new tile_cache;
        auto& cells=(*cache)->cells;
        cells.reserve(text->tiles.size());
        auto old=cells.begin();
        for (const auto& [index,tile]:text->tiles) {
            if (index>=size_t(frame->columns)*frame->rows) return 0;
            while (old!=cells.end() && old->first<index) damage((old++)->first);
            if (old==cells.end() || old->first!=index) damage(index);
            else if ((old++)->second.lock()!=tile) damage(index);
        }
        while (old!=cells.end()) damage((old++)->first);
        if (*end) {
            cells.clear();
            for (const auto& [index,tile]:text->tiles) cells.emplace_back(index,tile);
        }
        return 1;
    } catch (...) { return 0; }
}

const uint32_t *frame_tile(const termole_frame *frame,size_t index,unsigned *w,unsigned *h)
{
    if (!frame->extended) return nullptr;
    const auto& tiles=frame->extended->tiles;
    auto it=tiles.find(index);
    if (it==tiles.end()) return nullptr;
    *w=it->second->width;
    *h=it->second->height;
    return it->second->pixels.data();
}

uint32_t frame_overlay_color(const termole_frame *frame,const termole_style *style,unsigned slot)
{
    if (slot>=16) return 0;
    if (frame->extended && (frame->extended->ansi.mask & (1u<<slot)))
        return frame->extended->ansi.rgb[slot];
    return style->palette_mask[0] & (1u<<slot) ? style->palette[slot] : palette_rgb(slot);
}

const uint32_t *termole_frame_codepoints(const termole_frame *frame,size_t index,size_t *count) {
    if (!count) return nullptr;
    *count = 0;
    if (!frame || !frame->cells || index >= size_t(frame->columns)*frame->rows) return nullptr;
    const auto& cell = frame->cells[index];
    if (cell.codepoint_count == TERMOLE_CELL_MAX_CODEPOINTS && frame->extended) {
        const auto& entries = frame->extended->entries;
        auto it=entries.find(index);
        if (it!=entries.end()) {
            *count=it->second.size();
            return it->second.data();
        }
    }
    if (cell.codepoint_count>TERMOLE_CELL_MAX_CODEPOINTS) return nullptr;
    *count=cell.codepoint_count;
    return cell.codepoints;
}

termole_core_status termole_vt_frame(termole_vt* vt, const termole_frame** out) {
    return frame_at(vt,vt ? vt->offset : 0,out);
}

termole_core_status frame_at(termole_vt *vt,int offset,const termole_frame **out) {
    if (!vt || !out) return TERMOLE_CORE_INVALID_ARGUMENT;
    *out = nullptr;
    return checked([&] {
        const int history = static_cast<int>(vt->screen.scrollback_line_count());
        offset = std::clamp(offset,0,history);
        auto s = vt->screen.snapshot(offset);
        const int64_t base = int64_t(history-offset) * s.columns;
        vt->extended.entries.clear();
        vt->extended.tiles.clear();
        auto& ansi=vt->extended.ansi;
        ansi.mask=0;
        for (auto [slot,rgb]:vt->screen.palette_overrides()) {
            if (slot>=16) break;
            ansi.rgb[slot]=rgb;
            ansi.mask|=1u<<slot;
        }
        vt->cells.resize(s.cells.size());
        for (int i = 0; i < static_cast<int>(s.cells.size()); ++i) {
            vt->cells[i] = convert(s.cells[i],vt->screen);
            vt->extended.add(i,s.cells[i].character,s.cells[i].combining);
            if (s.cells[i].tile) vt->extended.tiles.emplace(i,s.cells[i].tile);
            if (vt->block && vt->first >= 0) {
                int col = i % s.columns;
                int head = i;
                while (col && s.cells[head].continuation) { --head; --col; }
                const auto& cell = s.cells[head];
                vt->cells[i].selected = (base+i)/s.columns >= vt->first/s.columns &&
                    (base+i)/s.columns <= vt->last/s.columns &&
                    col + cell.width - 1 >= vt->first%s.columns &&
                    col <= vt->last%s.columns;
            } else vt->cells[i].selected = base + i >= vt->first && base + i <= vt->last;
        }
        vt->frame = {s.columns, s.rows, vt->cells.data(), s.cursor_column,
                     s.cursor_row, s.cursor_visible, 2, vt->frame.serial + 1,
                     static_cast<uint32_t>(history), static_cast<uint32_t>(offset),
                     vt->output_serial, vt->screen.cursor_code(), 0, vt->screen.dynamic_colors()};
        if (!vt->extended.empty()) vt->frame.extended=&vt->extended;
        *out = &vt->frame;
    });
}

int termole_vt_prompt_offset(termole_vt* vt, int offset, int direction) {
    return vt ? vt->screen.prompt_offset(offset,direction) : 0;
}

termole_core_status termole_vt_scroll_prompt(termole_vt* vt, int direction) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    vt->offset = vt->screen.prompt_offset(vt->offset,direction);
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_search(termole_vt* vt, termole_search_action action,
    const char* query, size_t length, int64_t preferred, termole_search_result* out) {
    if (!vt || !out || (!query && length) || length > 4096 || preferred < -1 ||
        action < TERMOLE_SEARCH_UPDATE || action > TERMOLE_SEARCH_ACCEPT)
        return TERMOLE_CORE_INVALID_ARGUMENT;
    termole_core_status result = TERMOLE_CORE_OK;
    auto status = checked([&] {
        const bool unrelated = (action == TERMOLE_SEARCH_CANCEL || action == TERMOLE_SEARCH_RESTORE) &&
                               !vt->search.owns_screen(vt->screen);
        result = vt->search.run(vt->screen, vt->output_serial, vt->offset, vt->first,
            action, {query ? query : "", length}, preferred, *out);
        if (result != TERMOLE_CORE_OK) return;
        if (unrelated) {
            out->first = vt->first;
            out->last = vt->last;
            out->scroll_offset = static_cast<uint32_t>(vt->offset);
            return;
        }
        vt->offset = static_cast<int>(out->scroll_offset);
        vt->first = out->first;
        vt->last = out->last;
        vt->anchor = -1;
        vt->block = false;
        vt->unit = 0;
    });
    return status == TERMOLE_CORE_OK ? result : status;
}

termole_core_status termole_vt_scroll(termole_vt* vt, int32_t lines) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    if (!lines || (!vt->offset && lines > 0)) return TERMOLE_CORE_OK;
    vt->offset = static_cast<int>(std::clamp<int64_t>(
        int64_t(vt->offset) - lines, 0, vt->screen.scrollback_line_count()));
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_document_state(termole_vt* vt, termole_document_state* out) {
    if (!vt || !out) return TERMOLE_CORE_INVALID_ARGUMENT;
    const auto& s = vt->screen;
    *out = {s.screen_generation(), s.evicted_lines(), static_cast<uint32_t>(s.scrollback_line_count()),
            vt->output_serial, s.cursor_code(), s.columns(), s.rows(), s.dynamic_colors()};
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_history_rows(termole_vt* vt, uint32_t* out) {
    if (!vt || !out) return TERMOLE_CORE_INVALID_ARGUMENT;
    *out = static_cast<uint32_t>(vt->screen.scrollback_line_count());
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_set_word_delimiters(termole_vt* vt,const char* text)
{
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] {
        std::u32string next;
        if (!text) next=default_delimiters;
        else {
            termole::Utf8Decoder decoder;
            decoder.feed(text,strlen(text),[&](char32_t cp) { next.push_back(cp); });
        }
        vt->delimiters.swap(next);
    });
}

static int word_class(char32_t c, bool token, std::u32string_view delimiters)
{
    if (!c) return 0;
    if (c==32 || (c>=9 && c<=13) || c==0x85 || c==0xa0 || c==0x1680 ||
        (c>=0x2000 && c<=0x200a) || c==0x2028 || c==0x2029 || c==0x202f ||
        c==0x205f || c==0x3000) return 1;
    if (!token && delimiters.find(c)!=std::u32string_view::npos)
        return 2;
    return 3;
}

termole_core_status termole_vt_search_extend(termole_vt* vt, int direction,
    termole_search_extent extent, char* buffer, size_t capacity, size_t* length,
    termole_search_result* out)
{
    if (!vt || !length || !out || (!buffer && capacity) ||
        (direction != -1 && direction != 1) ||
        extent < TERMOLE_EXTEND_CHARACTER || extent > TERMOLE_EXTEND_LINE)
        return TERMOLE_CORE_INVALID_ARGUMENT;
    *length = 0;
    if (!capacity || vt->block || !vt->search.current(vt->output_serial, vt->first, vt->last))
        return TERMOLE_CORE_OK;
    termole_core_status result = TERMOLE_CORE_OK;
    auto status = checked([&] {
        const auto& s = vt->screen;
        const int cols = s.columns();
        const int64_t end = int64_t(s.scrollback_line_count() + s.rows()) * cols;
        const bool back = direction < 0;
        const auto budget = std::min<size_t>(capacity, 4096);
        auto left = vt->first, right = vt->last;
        auto& edge = back ? left : right;
        const bool line = extent == TERMOLE_EXTEND_LINE;
        auto pos = edge + direction * (line ? cols : 1);
        int kind = 0;
        size_t used = 0;
        while (pos >= 0 && pos < end) {
            const int row = int(pos / cols), col = int(pos % cols);
            const auto& cell = s.document_cell(row, col);
            if (line) {
                while (pos % cols && s.document_cell(row, int(pos % cols)).continuation) --pos;
                edge = pos + (back ? 0 : s.document_cell(row, int(pos % cols)).width - 1);
                break;
            }
            if (col == (back ? cols - 1 : 0) && !s.document_wrap(back ? row : row - 1)) {
                if (kind) break;
                if (++used > budget) return;
            }
            const int wrap = s.document_wrap(row);
            if (!cell.continuation && (!wrap || col < wrap)) {
                if (extent == TERMOLE_EXTEND_CHARACTER) {
                    if (cell.character) {
                        edge = pos + (back ? 0 : cell.width - 1);
                        break;
                    }
                } else {
                    const int next = word_class(cell.character, extent == TERMOLE_EXTEND_TOKEN,
                                                vt->delimiters);
                    if (!next || (kind && kind != next && (back || next != 3))) break;
                    if (++used > budget) return;
                    kind = next;
                    edge = pos + (back ? 0 : cell.width - 1);
                }
            }
            pos += direction;
        }
        if (left == vt->first && right == vt->last) return;
        auto text = [&](int64_t a, int64_t b) {
            return s.selection_text(int(a / cols), int(a % cols), int(b / cols), int(b % cols));
        };
        auto expanded = text(left, right);
        vt->search.preserve_case(expanded, text(vt->first, vt->last), back);
        if (expanded.empty() || expanded.size() > budget) return;
        result = termole_vt_search(vt, TERMOLE_SEARCH_UPDATE, expanded.data(), expanded.size(),
                                   left, out);
        if (result == TERMOLE_CORE_OK) {
            std::copy(expanded.begin(), expanded.end(), buffer);
            *length = expanded.size();
        }
    });
    return status == TERMOLE_CORE_OK ? result : status;
}

termole_core_status termole_vt_unit_range(termole_vt* vt, int64_t anchor, int64_t tip,
    int unit, int64_t* first, int64_t* last)
{
    if (!vt || !first || !last) return TERMOLE_CORE_INVALID_ARGUMENT;
    auto& s=vt->screen;
    const int cols=s.columns();
    const int64_t limit=int64_t(s.scrollback_line_count()+s.rows())*cols;
    if (std::min(anchor,tip)<0 || std::max(anchor,tip)>=limit) return TERMOLE_CORE_INVALID_ARGUMENT;
    auto at=[&](int64_t p) -> const auto& { return s.document_cell(int(p/cols),int(p%cols)); };
    auto edge=[&](int64_t p, int64_t other, int dir) {
        while (p!=other && !at(p).character && !at(p).continuation) p-=dir;
        while (at(p).continuation && p%cols) --p;
        const int kind=word_class(at(p).character,unit==TERMOLE_DRAG_TOKEN,vt->delimiters);
        if (!kind) return int64_t(-1);
        for (;;) {
            int64_t next=p+dir;
            if (dir>0) next += at(p).width-1;
            if (next<0 || next>=limit) break;
            if (next/cols!=p/cols) {
                const int row=int(std::min(next,p)/cols);
                const int wrap=s.document_wrap(row);
                if (!wrap) break;
                if (dir<0) next=int64_t(row)*cols+wrap-1;
            } else if (dir>0 && !at(next).character && !at(next).continuation &&
                       s.document_wrap(int(p/cols))==next%cols) {
                next=(p/cols+1)*cols;
                if (next>=limit) break;
            }
            while (at(next).continuation && next%cols) --next;
            if (next==p || word_class(at(next).character,unit==TERMOLE_DRAG_TOKEN,vt->delimiters)!=kind) break;
            p=next;
        }
        return p+(dir>0 ? at(p).width-1 : 0);
    };
    if (unit==TERMOLE_DRAG_ROW || unit==TERMOLE_DRAG_QUOTE || unit==TERMOLE_RANGE_INNER) {
        // A click anywhere on a multi-column glyph addresses its head.
        while (anchor%cols && at(anchor).continuation) --anchor;
        while (tip%cols && at(tip).continuation) --tip;
        auto row_start=[&](int64_t p) {
            int r=int(p/cols);
            while (r && s.document_wrap(r-1)) --r;
            return int64_t(r)*cols;
        };
        auto row_end=[&](int64_t p) {
            int r=int(p/cols);
            while (int64_t(r+1)*cols<limit && s.document_wrap(r)) ++r;
            return int64_t(r+1)*cols-1;
        };
        *first=row_start(anchor);
        *last=row_end(anchor);
        if (unit!=TERMOLE_DRAG_ROW) {
            int64_t opening[2]={-1,-1},left=-1,right=-1;
            for (int64_t i=*first;i<=*last;++i) {
                if (i>anchor && opening[0]<0 && opening[1]<0) break;
                const auto& glyph=at(i);
                if (glyph.sized && !glyph.combining.empty()) continue;
                const auto c=glyph.character;
                if (c!=U'\'' && c!=U'"') continue;
                auto& start=opening[c==U'"'];
                if (start<0) {
                    if (i<anchor) start=i;
                } else {
                    const int64_t tail=start+at(start).width-1;
                    if (tail<anchor && i>anchor && tail>left) { left=tail; right=i; }
                    start=-1;
                }
            }
            if (left>=0) {
                *first=left+1;
                *last=right-1;
                if (tip<*first || tip>*last) {
                    const int64_t end=edge(tip,anchor,tip<*first ? -1 : 1);
                    if (end>=0) {
                        *first=std::min(*first,end);
                        *last=std::max(*last,end);
                    }
                }
                return TERMOLE_CORE_OK;
            }
        }
        if (unit==TERMOLE_RANGE_INNER) return TERMOLE_CORE_INVALID_STATE;
        if (tip<*first) *first=row_start(tip);
        if (tip>*last) *last=row_end(tip);
        return TERMOLE_CORE_OK;
    }
    if (unit!=TERMOLE_DRAG_WORD && unit!=TERMOLE_DRAG_TOKEN) return TERMOLE_CORE_INVALID_ARGUMENT;
    const auto lo=std::min(anchor,tip),hi=std::max(anchor,tip);
    *first=edge(lo,hi,-1);
    *last=edge(hi,lo,1);
    return *first<0 || *last<0 ? TERMOLE_CORE_INVALID_STATE : TERMOLE_CORE_OK;
}

static void select_range(termole_vt* vt,int64_t first,int64_t last)
{
    const int cols = vt->screen.columns();
    if (vt->unit) {
        if (termole_vt_unit_range(vt,first,last,vt->unit,
                                  &vt->first,&vt->last)!=TERMOLE_CORE_OK)
            vt->first=vt->last=-1;
        return;
    }
    if (vt->block) {
        vt->first = std::min(first/cols,last/cols)*cols + std::min(first%cols,last%cols);
        vt->last = std::max(first/cols,last/cols)*cols + std::max(first%cols,last%cols);
        return;
    }
    vt->first = std::min(first,last);
    vt->last = std::max(first,last);
    while (vt->first % cols && vt->screen.document_cell(vt->first / cols, vt->first % cols).continuation)
        --vt->first;
    while (vt->last % cols + 1 < cols && vt->screen.document_cell(vt->last / cols, vt->last % cols+1).continuation)
        ++vt->last;
}

termole_core_status termole_vt_drag(termole_vt* vt,int32_t row,int32_t col,int begin)
{
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    int cols=vt->screen.columns(),rows=vt->screen.rows();
    if (begin==TERMOLE_DRAG_SCROLL) {
        if (vt->anchor<0 || !row) return TERMOLE_CORE_INVALID_STATE;
        const int previous=vt->offset;
        termole_vt_scroll(vt,row);
        if (previous==vt->offset) return TERMOLE_CORE_INVALID_STATE;
        row=row<0 ? 0 : rows-1;
        begin=TERMOLE_DRAG_UPDATE;
    }
    int64_t point=(int64_t(vt->viewport_row())+std::clamp(row,0,rows-1))*cols+std::clamp(col,0,cols-1);
    if (begin==TERMOLE_DRAG_END) {
        vt->anchor=-1;
    } else if (begin==TERMOLE_DRAG_EXTEND || begin==TERMOLE_DRAG_EXTEND_CELL) {
        vt->anchor=-1;
        if (vt->first<0 || (vt->block && begin==TERMOLE_DRAG_EXTEND_CELL))
            return TERMOLE_CORE_INVALID_STATE;
        if (begin==TERMOLE_DRAG_EXTEND_CELL) vt->unit=0;
        else if (vt->unit==TERMOLE_DRAG_QUOTE) vt->unit=TERMOLE_DRAG_WORD;
        vt->anchor=selection_pivot(vt->first,vt->last,point,cols,vt->block);
        select_range(vt,vt->anchor,point);
    } else if (begin) {
        if (begin==TERMOLE_DRAG_BLOCK && (row<0 || row>=rows || col<0 || col>=cols))
            return TERMOLE_CORE_INVALID_ARGUMENT;
        vt->unit=(begin>=TERMOLE_DRAG_WORD && begin<=TERMOLE_DRAG_ROW) ? begin : 0;
        vt->block=begin==TERMOLE_DRAG_BLOCK;
        vt->anchor=point;
        vt->first=vt->last=-1;
        if (vt->unit==TERMOLE_DRAG_QUOTE) {
            if (termole_vt_unit_range(vt,point,point,TERMOLE_RANGE_INNER,&vt->first,&vt->last)
                !=TERMOLE_CORE_OK) vt->unit=TERMOLE_DRAG_ROW;
        } else if (vt->unit) select_range(vt,point,point);
    } else {
        if (vt->anchor<0) return TERMOLE_CORE_INVALID_STATE;
        if (point!=vt->anchor || vt->first>=0) select_range(vt,vt->anchor,point);
    }
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_select(termole_vt* vt, int32_t r, int32_t c,
                                      int32_t end_r, int32_t end_c) {
    return termole_vt_select_range(vt,r,c,end_r,end_c,0);
}

termole_core_status termole_vt_select_range(termole_vt* vt, int32_t r, int32_t c,
                                           int32_t end_r, int32_t end_c, int block) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    int cols = vt->screen.columns(), rows = vt->screen.rows();
    if (r < 0 || r >= rows || end_r < 0 || end_r >= rows ||
        c < 0 || c >= cols || end_c < 0 || end_c >= cols)
        return TERMOLE_CORE_INVALID_ARGUMENT;
    const int64_t top = vt->viewport_row();
    vt->unit=0;
    vt->block=block!=0;
    vt->anchor=-1;
    select_range(vt,(top+r)*cols+c,(top+end_r)*cols+end_c);
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_cell(termole_vt* vt, int32_t row, int32_t col, termole_cell* out) {
    if (!vt || !out || row < 0 || col < 0 || col >= vt->screen.columns())
        return TERMOLE_CORE_INVALID_ARGUMENT;
    int history = static_cast<int>(vt->screen.scrollback_line_count());
    if (row >= history + vt->screen.rows()) return TERMOLE_CORE_INVALID_ARGUMENT;
    *out = convert(vt->screen.document_cell(row, col),vt->screen);
    return TERMOLE_CORE_OK;
}

template<class F>
static termole_core_status copy_text(termole_vt* vt, char* buf, size_t cap, size_t* len, F format) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    std::string text;
    auto status = checked([&] { text = format(vt->screen); });
    if (status != TERMOLE_CORE_OK) return status;
    if (len) *len = text.size();
    if (!buf || cap <= text.size()) return TERMOLE_CORE_OUT_OF_SPACE;
    std::copy_n(text.c_str(), text.size() + 1, buf);
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_cell_text(termole_vt* vt, int32_t row, int32_t col,
                                         char* buf, size_t cap, size_t* len) {
    if (!vt || row < 0 || col < 0 || col >= vt->screen.columns() ||
        size_t(row) >= vt->screen.scrollback_line_count() + vt->screen.rows())
        return TERMOLE_CORE_INVALID_ARGUMENT;
    return copy_text(vt,buf,cap,len,[&](const auto& screen) {
        while (col && screen.document_cell(row,col).continuation) --col;
        const auto& cell = screen.document_cell(row,col);
        std::string text;
        if (cell.character) termole::append_utf8(text,cell.character);
        for (auto cp : cell.combining) termole::append_utf8(text,cp);
        return text;
    });
}

void termole_vt_clear_selection(termole_vt* vt) {
    if (vt) vt->first = vt->last = vt->anchor = -1;
}

termole_core_status termole_vt_selected_text(termole_vt* vt, char* buffer, size_t capacity, size_t* length) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    if (vt->first < 0) return TERMOLE_CORE_INVALID_STATE;
    const int cols = vt->screen.columns();
    return (vt->block ? termole_vt_block_text : termole_vt_selection_text)(vt, vt->first / cols, vt->first % cols,
                                     vt->last / cols, vt->last % cols, buffer, capacity, length);
}

termole_core_status termole_vt_block_text(termole_vt* vt, int32_t r, int32_t c,
    int32_t end_r, int32_t end_c, char* buffer, size_t capacity, size_t* length) {
    return copy_text(vt, buffer, capacity, length, [&](auto& screen) {
        return screen.selection_text(r, c, end_r, end_c, true);
    });
}

std::string legacy_selection(termole_vt *vt, int row, int col, int end_row, int end_col)
{
    return vt->screen.selection_text(row, col, end_row, end_col, false, true);
}

termole_core_status termole_vt_selection_text(termole_vt* vt, int32_t r, int32_t c,
    int32_t end_r, int32_t end_c, char* buffer, size_t capacity, size_t* length) {
    return copy_text(vt, buffer, capacity, length, [&](auto& screen) {
        return screen.selection_text(r, c, end_r, end_c);
    });
}

void termole_vt_use_tray(termole_vt* vt, termole::TrayQueue* queue) {
    vt->screen.use_tray(queue);
}

void vt_osc52_policy(termole_vt *vt, osc52_policy policy)
{
    if (!vt) return;
    using Policy = termole::Terminal::ClipboardPolicy;
    vt->screen.clipboard_policy(policy == OSC52_COPY ? Policy::Copy :
        policy == OSC52_PASTE ? Policy::Paste :
        policy == OSC52_ENABLED ? Policy::Enabled : Policy::Disabled);
}

using ClipboardStorage = std::vector<termole::Terminal::ClipboardRequest>;

uint64_t vt_osc52_epoch(termole_vt *vt)
{
    return vt ? vt->screen.clipboard_epoch() : 0;
}

void vt_osc52_take(termole_vt *vt, osc52_batch *batch)
{
    *batch = {};
    if (!vt) return;
    batch->epoch = vt_osc52_epoch(vt);
    auto requests = vt->screen.take_clipboard();
    if (requests.empty() || requests.size() > std::size(batch->items)) return;
    auto storage = new (std::nothrow) ClipboardStorage(std::move(requests));
    if (!storage) return;
    batch->storage = storage;
    for (const auto &r : *storage)
        batch->items[batch->count++] = {r.target, r.alternate, r.bell, r.query,
            r.query ? nullptr : r.text.c_str(), r.text.size()};
}

void osc52_release(osc52_batch *batch)
{
    delete static_cast<ClipboardStorage *>(batch->storage);
    *batch = {};
}

void termole_vt_active_notification(termole_vt* vt, const termole_notification* message) {
    if (vt) vt->screen.active_notification(message);
}

void termole_vt_reset_shell_events(termole_vt* vt, int enable) {
    if (vt) vt->screen.reset_shell_events(enable != 0);
}

bool termole_vt_take_app_id(termole_vt *vt,char *id) {
    return vt && id && vt->screen.take_app_id(id);
}

notice_icon *vt_notice_icon(termole_vt *vt,unsigned index) {
    return vt ? vt->screen.get_icon(index) : nullptr;
}

void termole_vt_take_shell_events(termole_vt* vt, termole_shell_batch* batch) {
    if (vt && batch) vt->screen.take_shell_events(*batch);
}

termole_core_status termole_vt_directory_uri(termole_vt *vt,char *buffer,size_t capacity)
{
    if (!vt || !buffer || !capacity) return TERMOLE_CORE_INVALID_ARGUMENT;
    const auto& uri=vt->screen.directory_uri();
    *buffer=0;
    if (uri.empty()) return TERMOLE_CORE_INVALID_STATE;
    if (capacity<=uri.size()) return TERMOLE_CORE_OUT_OF_SPACE;
    std::copy_n(uri.c_str(),uri.size()+1,buffer);
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_command_output(termole_vt* vt, char* buffer, size_t capacity, size_t* length) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    const auto& output = vt->screen.command_output();
    if (length) *length = output.size();
    if (output.empty()) return TERMOLE_CORE_INVALID_STATE;
    if (!buffer || capacity <= output.size()) return TERMOLE_CORE_OUT_OF_SPACE;
    std::copy_n(output.c_str(), output.size()+1, buffer);
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_history_text(termole_vt* vt, char* buffer, size_t capacity, size_t* length) {
    return copy_text(vt, buffer, capacity, length, [](auto& screen) { return screen.scrollback_text(); });
}

termole_core_status termole_vt_text_at(termole_vt* vt, int offset, char* buf, size_t cap, size_t* len) {
    if (offset < -1) return TERMOLE_CORE_INVALID_ARGUMENT;
    return copy_text(vt, buf, cap, len, [&](auto& screen) { return screen.text(offset); });
}

termole_core_status termole_vt_text(termole_vt* vt, char* buf, size_t cap, size_t* len) {
    return copy_text(vt, buf, cap, len, [&](auto& screen) { return screen.text(vt->offset); });
}

termole_core_status termole_vt_title(termole_vt* vt, char* buf, size_t cap, size_t* len) {
    return copy_text(vt, buf, cap, len, [](auto& screen) {
        std::string text;
        const auto& title = screen.title();
        for (size_t i = 0; i < title.size(); ++i) {
            char32_t cp = title[i];
            if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < title.size() &&
                title[i+1] >= 0xdc00 && title[i+1] <= 0xdfff)
                cp = 0x10000 + ((cp - 0xd800) << 10) + (title[++i] - 0xdc00);
            termole::append_utf8(text, cp);
        }
        return text;
    });
}
