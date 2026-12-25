#include <termole/core.h>
#include "common/limits.h"
#include "core/terminal.h"
#include "core/decoration.h"
#include "core/utf8.h"
#include "gui/mouse.h"
#include <algorithm>
#include <memory>

struct termole_vt {
    termole::Terminal screen;
    termole::Utf8Decoder decoder;
    termole_vt_callbacks hooks{};
    termole_frame frame{};
    std::vector<termole_cell> cells;
    mouse_position mouse{};
    uint64_t output_serial = 0;
    int offset = 0;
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
        vt->decoder.feed(static_cast<const char*>(data), size,
                         [&](char32_t cp) { vt->screen.input(cp); });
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
    if (!vt || !valid_size(cols, rows)) return TERMOLE_CORE_INVALID_ARGUMENT;
    return checked([&] {
        vt->screen.resize(cols, rows);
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

void termole_vt_set_colors(termole_vt* vt,termole_color_defaults colors) {
    if (vt) vt->screen.set_colors(colors);
}

void termole_vt_set_cursor_default(termole_vt* vt, uint8_t code) {
    if (vt && code >= 1 && code <= 8) vt->screen.set_cursor_default(code);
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
    cell.continuation = c.continuation;
    cell.attributes = c.attributes;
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

termole_core_status termole_vt_frame(termole_vt* vt, const termole_frame** out) {
    if (!vt || !out) return TERMOLE_CORE_INVALID_ARGUMENT;
    *out = nullptr;
    return checked([&] {
        auto s = vt->screen.snapshot(vt->offset);
        const int64_t base = int64_t(vt->viewport_row()) * s.columns;
        vt->cells.resize(s.cells.size());
        for (int i = 0; i < static_cast<int>(s.cells.size()); ++i) {
            vt->cells[i] = convert(s.cells[i],vt->screen);
            if (vt->block && vt->first >= 0) {
                const auto& cell = s.cells[i];
                const int col = i % s.columns;
                vt->cells[i].selected = (base+i)/s.columns >= vt->first/s.columns &&
                    (base+i)/s.columns <= vt->last/s.columns &&
                    col + (cell.width == 2) >= vt->first%s.columns &&
                    col - int(cell.continuation) <= vt->last%s.columns;
            } else vt->cells[i].selected = base + i >= vt->first && base + i <= vt->last;
        }
        vt->frame = {s.columns, s.rows, vt->cells.data(), s.cursor_column,
                     s.cursor_row, s.cursor_visible, 2, vt->frame.serial + 1,
                     static_cast<uint32_t>(vt->screen.scrollback_line_count()), static_cast<uint32_t>(vt->offset),
                     vt->output_serial, vt->screen.cursor_code(), 0, vt->screen.dynamic_colors()};
        *out = &vt->frame;
    });
}

termole_core_status termole_vt_scroll(termole_vt* vt, int32_t lines) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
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

static void select_range(termole_vt* vt,int64_t first,int64_t last)
{
    const int cols = vt->screen.columns();
    if (vt->block) {
        vt->first = std::min(first/cols,last/cols)*cols + std::min(first%cols,last%cols);
        vt->last = std::max(first/cols,last/cols)*cols + std::max(first%cols,last%cols);
        return;
    }
    vt->first = std::min(first,last);
    vt->last = std::max(first,last);
    if (vt->first % cols && vt->screen.document_cell(vt->first / cols, vt->first % cols).continuation)
        --vt->first;
    if (vt->last % cols + 1 < cols && vt->screen.document_cell(vt->last / cols, vt->last % cols).width == 2)
        ++vt->last;
}

termole_core_status termole_vt_drag(termole_vt* vt,int32_t row,int32_t col,int begin)
{
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    int cols=vt->screen.columns(),rows=vt->screen.rows();
    int64_t point=(int64_t(vt->viewport_row())+std::clamp(row,0,rows-1))*cols+std::clamp(col,0,cols-1);
    if (begin==TERMOLE_DRAG_END) {
        vt->anchor=-1;
    } else if (begin==TERMOLE_DRAG_EXTEND || begin==TERMOLE_DRAG_EXTEND_CELL) {
        vt->anchor=-1;
        if (vt->first<0 || (vt->block && begin==TERMOLE_DRAG_EXTEND_CELL))
            return TERMOLE_CORE_INVALID_STATE;
        vt->anchor=selection_pivot(vt->first,vt->last,point,cols,vt->block);
        select_range(vt,vt->anchor,point);
    } else if (begin) {
        if (begin==TERMOLE_DRAG_BLOCK && (row<0 || row>=rows || col<0 || col>=cols))
            return TERMOLE_CORE_INVALID_ARGUMENT;
        vt->block=begin==TERMOLE_DRAG_BLOCK;
        vt->anchor=point;
        vt->first=vt->last=-1;
    } else {
        if (vt->anchor<0) return TERMOLE_CORE_INVALID_STATE;
        if (point!=vt->anchor || vt->first>=0) select_range(vt,vt->anchor,point);
    }
    return TERMOLE_CORE_OK;
}

termole_core_status termole_vt_select(termole_vt* vt, int32_t r, int32_t c,
                                      int32_t end_r, int32_t end_c) {
    if (!vt) return TERMOLE_CORE_INVALID_ARGUMENT;
    int cols = vt->screen.columns(), rows = vt->screen.rows();
    if (r < 0 || r >= rows || end_r < 0 || end_r >= rows ||
        c < 0 || c >= cols || end_c < 0 || end_c >= cols)
        return TERMOLE_CORE_INVALID_ARGUMENT;
    const int64_t top = vt->viewport_row();
    vt->block=false;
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

termole_core_status termole_vt_selection_text(termole_vt* vt, int32_t r, int32_t c,
    int32_t end_r, int32_t end_c, char* buffer, size_t capacity, size_t* length) {
    return copy_text(vt, buffer, capacity, length, [&](auto& screen) {
        return screen.selection_text(r, c, end_r, end_c);
    });
}

termole_core_status termole_vt_history_text(termole_vt* vt, char* buffer, size_t capacity, size_t* length) {
    return copy_text(vt, buffer, capacity, length, [](auto& screen) { return screen.scrollback_text(); });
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
