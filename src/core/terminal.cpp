#include "core/unicode.h"
#include "core/app_id.h"
#include "core/capabilities.h"
#include "core/terminal.h"
#include "core/ascii.h"

#include "common/limits.h"
#include "core/utf8.h"

#include <algorithm>
#include "core/palette.h"
#include <cstdio>
#include <cstdlib>
#include <charconv>
#include <iterator>

namespace termole {
namespace {

uint32_t palette_color(int index)
{
    return kIndexedColor | static_cast<uint32_t>(std::clamp(index, 0, 255));
}

uint32_t rgb_color(int red, int green, int blue)
{
    return (static_cast<uint32_t>(std::clamp(red, 0, 255)) << 16) |
        (static_cast<uint32_t>(std::clamp(green, 0, 255)) << 8) |
        static_cast<uint32_t>(std::clamp(blue, 0, 255));
}

template<class Row>
std::string line_text(const Row& cells, size_t count, bool trim = true)
{
    std::string line;
    line.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        const Cell& cell = cells[index];
        if (cell.continuation) continue;
        append_utf8(line, cell.character == 0 ? U' ' : cell.character);
        for (const char32_t combining : cell.combining) append_utf8(line, combining);
    }
    if (trim) while (!line.empty() && line.back() == ' ') line.pop_back();
    return line;
}

} // namespace

uint32_t color_rgb(uint32_t color)
{
    const uint16_t slot = color_slot(color);
    return slot ? palette_rgb(slot - 1) : color;
}

Terminal::Terminal(uint16_t columns, uint16_t rows, uint32_t history_limit)
    : columns_(columns == 0 ? 80 : columns), rows_(rows == 0 ? 24 : rows),
      cells_(static_cast<size_t>(columns_) * rows_, Cell{}), prompts_(rows_), wraps_(rows_), scroll_bottom_(rows_ - 1), right_(columns_ - 1)
{
    sixel_init(&graphics_);
    configure_sixel(true);
    reset_tabs();
    set_colors({nullptr,kDefaultForeground,kDefaultBackground});
    // Document rows use signed 32-bit coordinates, including the live grid.
    history_limit_ = std::min<uint32_t>(history_limit, INT32_MAX - kMaxRows);
}

Cell Terminal::blank() const
{
    Cell cell;
    cell.background = background_;
    return cell;
}

Cell& Terminal::at(uint16_t column, uint16_t row)
{
    return cells_[row_offset(row) + column];
}

const Cell& Terminal::at(uint16_t column, uint16_t row) const
{
    return cells_[row_offset(row) + column];
}

void Terminal::linearize_rows()
{
    if (!first_row_) return;
    std::rotate(cells_.begin(), cells_.begin() + row_offset(0), cells_.end());
    first_row_ = 0;
}

void Terminal::reset_tabs()
{
    tabs_.assign(columns_,0);
    for (size_t i=0;i<tabs_.size();i+=8) tabs_[i]=1;
}

void Terminal::move_tabs(int direction,int count,bool fallback)
{
    int target=cursor_column_;
    const int first=target>=left_ ? left_ : 0;
    const int end=line_limit();
    for (int i=target+direction;i>=first && i<end;i+=direction) {
        if (!tabs_[i]) continue;
        target=i;
        if (!--count) break;
    }
    // HT falls back to the right margin. CHT and CBT only visit real stops.
    if (target==cursor_column_ && !fallback) return;
    cursor_column_=static_cast<uint16_t>(fallback && count ? end-1 : target);
    wrap_pending_=false;
}

void Terminal::reset_modes()
{
    reset_graphics();
    clipboard_policy(clipboard_policy_);
    // DECSTR keeps the primary cursor, pending wrap, colors and tab stops.
    leave_alternate_screen();
    scroll_top_ = 0;
    scroll_bottom_ = static_cast<uint16_t>(rows_ - 1);
    left_ = 0;
    right_ = columns_ - 1;
    origin_mode_ = horizontal_margins_ = false;
    reverse_video_ = false;
    mouse_mode_ = 0;
    mouse_format_ = 0;
    alternate_scroll_ = scroll_default_;
    report_theme_ = false;
    report_focus_ = false;
    report_visibility_ = false;
    bell_enabled_ = true;
    if (!app_id_.empty()) {
        app_id_.clear();
        app_id_pending_=true;
    }
    pointer_shape_ = TERMOLE_POINTER_TEXT;
    reset_notifications();
    bracketed_paste_ = false;
    application_cursor_ = false;
    application_keypad_ = false;
    num_lock_override_ = true;
    backspace_bs_ = false;
    for (auto& keyboard : keyboard_) keyboard = {};
    modify_other_keys_ = 1;
    meta_high_bit_ = meta_escape_ = true;
    render_deadline_ = {};
    report_size_ = false;
    ime_enabled_ = true;
    insert_mode_ = false;
    saved_modes_.clear();
    grapheme_ = grapheme_default_;
    join_next_ = false;
    cursor_visible_=auto_wrap_=reverse_wrap_=true;
    charsets_={};
    link_.reset();
    protected_=false;
    title_stack_.clear();
    change_title({});
}

void Terminal::reset()
{
    compositions_.clear();
    first_row_ = 0;
    cells_.assign(static_cast<size_t>(columns_) * rows_, Cell{});
    ++generation_;
    scrollback_.clear();
    prompts_.assign(rows_, 0);
    wraps_.assign(rows_, 0);
    commands_[0] = commands_[1] = {};
    primary_prompts_.clear();
    primary_wraps_.clear();
    primary_pending_ = false;
    primary_cells_.clear();
    alternate_ = false;
    directory_uri_.clear();
    shell_ = {};
    reset_modes();
    reset_tabs();
    cursor_column_ = 0;
    cursor_row_ = 0;
    cursor_override_ = 0;
    blink_mode_ = false;
    wrap_pending_ = false;
    foreground_ = kColorDefault;
    underline_color_ = kColorDefault;
    background_ = kColorDefault;
    attributes_ = 0;
    palette_overrides_.clear();
    dynamic_ = {};
    palette_stack_.clear();
    palette_position_ = 0;
    primary_link_.reset();
    primary_protected_ = false;
    saved_[0] = saved_[1] = {};
    state_ = State::Ground;
    params_.clear();
    current_param_ = 0;
    have_current_param_ = false;
    private_marker_ = 0;
    cursor_param_ = false;
    palette_param_ = false;
    protection_param_ = false;
    mode_query_ = false;
    colon_params_ = false;
    colon_after_ = 0;
    params_overflow_ = false;
    reset_osc();
    last_printed_ = U' ';
}

static bool pack_ascii(const Cell *cells, size_t count, char *out);

void Terminal::resize(uint16_t columns, uint16_t rows, int* tracked_row)
{
    if (columns == 0 || rows == 0 || (columns == columns_ && rows == rows_)) return;
    tabs_.reserve(columns);

    // Repack the primary screen and its history as one stream of logical
    // lines. The alternate screen stays a fixed grid for full-screen apps.
    const auto& source = alternate_ ? primary_cells_ : cells_;
    // Only the active grid rotates. Leave it untouched until all allocations succeed.
    auto primary_offset = [&](int row) {
        return alternate_ ? static_cast<size_t>(row) * columns_ : row_offset(row);
    };
    const auto& marks = alternate_ ? primary_prompts_ : prompts_;
    const auto& breaks = alternate_ ? primary_wraps_ : wraps_;
    auto& cx = alternate_ ? primary_cursor_column_ : cursor_column_;
    auto& cy = alternate_ ? primary_cursor_row_ : cursor_row_;
    auto& pending = alternate_ ? primary_pending_ : wrap_pending_;
    auto occupied = [](const Cell& c) {
        return c.character || c.continuation || c.background != kColorDefault ||
               c.attributes || c.protected_cell || c.link || c.tile;
    };
    int last = rows_ - 1;
    while (last > cy && !breaks[last-1] && !marks[last]) {
        auto start = source.begin() + primary_offset(last);
        if (std::any_of(start, start + columns_, occupied)) break;
        --last;
    }

    std::deque<HistoryRow> output;
    HistoryRow current;
    int cursor_line = 0, cursor_x = 0;
    bool cursor_pending = false;
    // Map the command boundary with the cells as logical lines are repacked.
    auto& command = commands_[0];
    int input_row = 0, mapped_row = -1, mapped_column = 0, tracked = -1;
    int history_end = 0;
    auto finish = [&](bool soft) {
        // Keep only one expanded ASCII row during reflow. Reuse the scratch
        // vector for the next row, including when its glyphs need full cells.
        char packed[kMaxColumns];
        const size_t count = current.cells.size();
        current.wrapped = soft ? static_cast<uint16_t>(count) : 0;
        if (count && count <= sizeof packed && pack_ascii(current.cells.data(), count, packed)) {
            output.push_back({{}, current.wrapped, current.prompt, std::string(packed, count)});
            current.cells.clear();
            current.prompt = false;
        } else {
            output.push_back(std::move(current));
            current = {};
        }
        if (output.size() > history_limit_ + rows) {
            output.pop_front();
            if (history_end) --history_end;
            --cursor_line;
            if (mapped_row >= 0) --mapped_row;
            if (tracked > 0) --tracked;
        }
    };
    auto append = [&](const auto& src, int length, int wrap, bool cursor, bool prompt) {
        const bool track = tracked_row && input_row == *tracked_row;
        const int boundary = input_row++ == command.row ? command.column : -1;
        if (wrap) length = wrap;
        else while (length && !occupied(src[length-1])) --length;
        int anchor = cursor ? cx + (pending ? 1 : 0) : -1;
        if (anchor > length) length = anchor;
        if (track && !length) tracked = static_cast<int>(output.size());
        if (prompt && !length) current.prompt = true;
        for (int i = 0; i < length; ++i) {
            const Cell& c = src[i];
            if (c.continuation) continue;
            const int span = std::min<int>(c.width,columns);
            if (current.cells.size() + span > columns) finish(true);
            if (track && !i) tracked = static_cast<int>(output.size());
            if (boundary >= i && boundary < i+span) {
                mapped_row = static_cast<int>(output.size());
                mapped_column = static_cast<int>(current.cells.size());
            }
            if (prompt && !i) current.prompt = true;
            if (anchor >= i && anchor < i+c.width) {
                cursor_line = static_cast<int>(output.size());
                cursor_x = static_cast<int>(current.cells.size()) + std::min(anchor-i,span-1);
            }
            current.cells.push_back(c);
            current.cells.back().width = static_cast<uint8_t>(span);
            for (int j=1;j<span;++j) {
                Cell tail = c;
                // Image fragments belong to physical cells, including the
                // tail of a wide glyph. Never duplicate the head's fragment.
                tail.tile=i+j<length ? src[i+j].tile : nullptr;
                tail.character = 0;
                tail.combining.clear();
                tail.width = 1;
                tail.continuation = true;
                current.cells.push_back(std::move(tail));
            }
        }
        if (boundary >= length) {
            mapped_row = static_cast<int>(output.size());
            mapped_column = std::min<int>(columns,static_cast<int>(current.cells.size()) + boundary-length);
        }
        if (anchor == length) {
            cursor_line = static_cast<int>(output.size());
            cursor_x = static_cast<int>(current.cells.size());
            cursor_pending = cursor_x == columns;
            if (cursor_pending) --cursor_x;
        }
        if (!wrap) finish(false);
    };
    for (const auto& line : scrollback_)
    {
        append(line, static_cast<int>(line.size()), line.wrapped, false, line.prompt);
        // Keep complete history lines above the live grid on growth. A soft
        // line spanning the boundary still reflows with the first live row.
        if (!line.wrapped) history_end = static_cast<int>(output.size());
    }
    for (int row = 0; row <= last; ++row)
        append(source.data() + primary_offset(row), columns_, breaks[row], row == cy, marks[row]);
    if (!current.cells.empty()) finish(false);

    std::vector<Cell> replacement(static_cast<size_t>(columns) * rows);
    std::vector<uint8_t> new_marks(rows);
    std::vector<uint16_t> new_wraps(rows);
    const int floor = rows > rows_ ? std::min<int>(history_end, history_limit_) : 0;
    const int first = std::max(floor, static_cast<int>(output.size()) - rows);
    for (size_t i = first; i < output.size(); ++i) {
        auto& line = output[i];
        new_marks[i-first] = line.prompt;
        new_wraps[i-first] = line.wrapped;
        auto dest = replacement.begin() + (i-first)*columns;
        if (line.ascii.empty()) std::move(line.cells.begin(), line.cells.end(), dest);
        else for (unsigned char ch : line.ascii) (dest++)->character = ch;
    }
    output.resize(first);
    if (alternate_) {
        std::vector<Cell> grid(static_cast<size_t>(columns)*rows);
        std::vector<uint16_t> alt_wraps(rows);
        std::vector<uint8_t> alt_marks(rows);
        std::copy_n(prompts_.begin(), std::min(rows, rows_), alt_marks.begin());
        for (int row = 0; row < std::min(rows, rows_); ++row) {
            auto dest = grid.begin() + static_cast<size_t>(row)*columns;
            std::copy_n(cells_.begin() + row_offset(row), std::min(columns,columns_), dest);
            int edge=columns-1;
            while (edge && dest[edge].continuation) --edge;
            if (edge+dest[edge].width>columns) std::fill(dest+edge,dest+columns,Cell{});
            if (columns_ == columns && row+1 < rows) alt_wraps[row] = wraps_[row];
        }
        cells_ = std::move(grid);
        prompts_ = std::move(alt_marks);
        wraps_ = std::move(alt_wraps);
        primary_cells_ = std::move(replacement);
        primary_prompts_ = std::move(new_marks);
        primary_wraps_ = std::move(new_wraps);
        wrap_pending_ = false;
    } else {
        cells_ = std::move(replacement);
        prompts_ = std::move(new_marks);
        wraps_ = std::move(new_wraps);
    }
    first_row_ = 0;
    render_deadline_ = {};
    if (tracked_row) *tracked_row = std::clamp(tracked, 0, first);
    command.row = mapped_row;
    command.column = mapped_column;
    if (commands_[1].row >= rows || commands_[1].column > columns) commands_[1].row = -1;
    scrollback_.swap(output);
    ++generation_;
    cx = static_cast<uint16_t>(cursor_x);
    cy = static_cast<uint16_t>(std::max(0, cursor_line - first));
    pending = cursor_pending;
    columns_ = columns;
    rows_ = rows;
    // String payloads cannot move by tabs. Coalesce resizes until ST or
    // cancellation, with an empty table marking a pending reset.
    if (state_ == State::IgnoreString || state_ == State::IgnoreStringEscape)
        tabs_.clear();
    else
        reset_tabs();
    cursor_column_ = std::min(cursor_column_, static_cast<uint16_t>(columns_ - 1));
    cursor_row_ = std::min(cursor_row_, static_cast<uint16_t>(rows_ - 1));
    scroll_top_ = 0;
    scroll_bottom_ = static_cast<uint16_t>(rows_ - 1);
    left_ = 0;
    right_ = columns_ - 1;
}

void Terminal::input(char32_t codepoint, bool malformed)
{
    if (malformed && (state_ == State::OscString || state_ == State::OscEscape) &&
        (osc_payload_.starts_with(U"66;") || osc_payload_.starts_with(U"176;"))) osc_overflow_ = true;
    if (codepoint < 0x20) join_next_ = false;
    if (codepoint == 0x18 || codepoint == 0x1a) {
        if ((state_ == State::OscString || state_ == State::OscEscape) &&
            osc_payload_.starts_with(U"99;")) notice_ = {};
        state_ = State::Ground;
        dcs_=false;
        if (tabs_.empty()) reset_tabs();
        if (request_.capacity()>65536) std::string{}.swap(request_);
        reset_osc();
        return;
    }
    if (codepoint == 0x7f) {
        clipboard_started_ = false;
        return;
    }
    switch (state_) {
    case State::Ground:
        if (codepoint == 0x1B) {
            state_ = State::Escape;
            return;
        }
        if (codepoint == 0x9B) {
            start_csi();
            return;
        }
        if (codepoint == 0x9D) {
            state_ = State::OscString;
            reset_osc();
            return;
        }
        if (codepoint == 0x90 || codepoint == 0x98 || codepoint == 0x9E || codepoint == 0x9F) {
            dcs_ = codepoint == 0x90;
            request_.clear();
            state_ = State::IgnoreString;
            return;
        }
        if (codepoint == 0x9C) return;
        if (codepoint < 0x20 || codepoint == 0x7F) {
            execute_control(codepoint);
            return;
        }
        if (codepoint >= 0x80 && codepoint <= 0x9F) {
            execute_control(codepoint);
            return;
        }
        if (codepoint>=0x21 && codepoint<=0x7e) {
            const auto set=charsets_.sets[charsets_.single ? charsets_.single : charsets_.active];
            charsets_.single=0;
            if (set==U'0' && codepoint>=0x5f) {
                static constexpr std::u32string_view graphics=U" ◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·";
                static_assert(graphics.size()==32);
                codepoint=graphics[codepoint-0x5f];
            } else if (set==U'A' && codepoint==U'#') codepoint=U'£';
        }
        print(codepoint);
        return;

    case State::Escape:
        handle_escape(codepoint);
        return;

    case State::EscapeIntermediate:
        if (intermediate_>=U'(' && intermediate_<=U'+' &&
            (codepoint==U'0' || codepoint==U'A' || codepoint==U'B'))
            charsets_.sets[intermediate_-U'(']=codepoint;
        state_ = codepoint == 0x1B ? State::Escape : State::Ground;
        return;

    case State::CsiParam:
        handle_csi(codepoint);
        return;

    case State::CsiIgnore:
        if (codepoint == 0x1B) {
            state_ = State::Escape;
        } else if (codepoint >= 0x40 && codepoint <= 0x7E) {
            state_ = State::Ground;
        }
        return;

    case State::OscString:
        if (codepoint == 0x07 || codepoint == 0x9C) {
            dispatch_osc(codepoint == 7);
            state_ = State::Ground;
        } else if (codepoint == 0x1B) {
            state_ = State::OscEscape;
        } else {
            append_osc(codepoint);
        }
        return;

    case State::OscEscape:
        if (codepoint == U'\\' || codepoint == 0x9C) {
            dispatch_osc(codepoint == 7);
            state_ = State::Ground;
        } else {
            state_ = State::OscString;
            clipboard_started_ = false;
            append_osc(codepoint);
        }
        return;

    case State::IgnoreString:
        if (codepoint == 0x1B) state_ = State::IgnoreStringEscape;
        else if (codepoint == 0x9C) finish_string();
        else if (dcs_) {
            // Keep the short query limit for every non-graphics DCS.
            if ((!sixel_enabled_ && request_.empty() &&
                 (codepoint==U'q' || codepoint==U';' || (codepoint>=U'0' && codepoint<=U'9'))) ||
                request_.size() >= 4u*1024*1024 ||
                (request_.size()==4096 && (request_.find('q')==std::string::npos ||
                 request_.find_first_not_of("0123456789;")!=request_.find('q')))) {
                dcs_=false;
                std::string{}.swap(request_);
            }
            else request_.push_back(codepoint < 128 ? static_cast<char>(codepoint) : '?');
        }
        return;

    case State::IgnoreStringEscape:
        if (codepoint == U'\\' || codepoint == 0x9C) finish_string();
        else {
            dcs_ = false;
            if (request_.capacity()>65536) std::string{}.swap(request_);
            state_ = State::IgnoreString;
        }
        return;
    }
}

void Terminal::query_capabilities(std::string_view names)
{
    constexpr size_t key_buffer_size = 16;
    constexpr char hex[]="0123456789ABCDEF";
    auto digit=[](char c) {
        if (c>='0' && c<='9') return c-'0';
        if (c>='a' && c<='f') return c-'a'+10;
        if (c>='A' && c<='F') return c-'A'+10;
        return -1;
    };
    std::string output;
    while (!names.empty()) {
        auto end=names.find(';');
        auto raw=names.substr(0,end);
        names.remove_prefix(end==names.npos ? names.size() : end+1);
        if (raw.empty() || raw.size()%2) continue;
        std::string key;
        for (size_t i=0;i<raw.size();i+=2) {
            int hi=digit(raw[i]),lo=digit(raw[i+1]);
            if (hi<0 || lo<0) break;
            key.push_back(static_cast<char>(hi*16+lo));
        }
        if (key.size()*2!=raw.size()) continue;
        bool known=key=="TN" || key=="name";
        std::string_view value;
        char scratch[key_buffer_size];
        if (known) value=terminfo_name_;
        else if (key.find('\0')==key.npos) {
            if (const char *cap=termole_capability(key.c_str(),scratch)) {
                known=true;
                value=cap;
            }
        }
        output+=known ? "\033P1+r" : "\033P0+r";
        output+=raw;
        if (!value.empty()) {
            output+='=';
            for (unsigned char c:value) {
                output+=hex[c>>4];
                output+=hex[c&15];
            }
        }
        output+="\033\\";
    }
    if (!output.empty()) respond(output);
}

void Terminal::reset_graphics()
{
    sixel_init(&graphics_);
    display_image_=right_image_=false;
    private_colors_=true;
    if (!tile_bytes_ || !tile_bytes_->load()) return;
    for (auto& c:cells_) c.tile.reset();
    for (auto& c:primary_cells_) c.tile.reset();
    for (auto& row:scrollback_) for (auto& c:row.cells) c.tile.reset();
}

void Terminal::configure_sixel(bool enabled,const uint32_t *colors,uint32_t background)
{
    if (!colors) colors=sixel_defaults;
    if (!std::equal(colors,colors+16,sixel_colors_)) graphics_.shared_valid=false;
    std::copy_n(colors,16,sixel_colors_);
    sixel_bg_=background;
    sixel_enabled_=enabled;
    if (!enabled) {
        reset_graphics();
        if (dcs_ && request_.find_first_of("0123456789;q")==0) {
            dcs_=false;
            std::string{}.swap(request_);
        }
    }
}

void Terminal::graphics_query()
{
    if (!sixel_enabled_ || params_.size()>4) return;
    int item=param(0,0),action=param(1,0);
    if (action<1 || action>4) return;
    if (item==1) {
        if (action==2 || action==3) {
            graphics_.registers=action==2 ? SIXEL_REGISTERS : std::clamp(param(2,0),2,int(SIXEL_REGISTERS));
            graphics_.shared_valid=false;
        }
        respond("\033[?1;0;"+std::to_string(action==4 ? unsigned(SIXEL_REGISTERS) : graphics_.registers)+"S");
    } else if (item==2) {
        if (action==2 || action==3) {
            graphics_.width=action==2 ? SIXEL_LIMIT : std::clamp(param(2,0),0,int(SIXEL_LIMIT));
            graphics_.height=action==2 ? SIXEL_LIMIT : std::clamp(param(3,0),0,int(SIXEL_LIMIT));
        }
        unsigned w=graphics_.width,h=graphics_.height;
        if (action!=4) {
            w=std::min(w,unsigned(columns_)*cell_width_);
            h=std::min(h,unsigned(rows_)*cell_height_);
        }
        respond("\033[?2;0;"+std::to_string(w)+";"+std::to_string(h)+"S");
    }
}

void Terminal::place_sixel()
{
    sixel_image image{};
    if (!sixel_enabled_) return;
    const uint32_t *bg=sixel_bg_==kColorDefault ? nullptr : &sixel_bg_;
    if (sixel_decode(&graphics_,!private_colors_,sixel_colors_,bg,
                     request_.data(),request_.size(),&image)!=SIXEL_OK) return;
    std::unique_ptr<uint32_t,decltype(&std::free)> owner(image.pixels,std::free);
    if (!tile_bytes_) tile_bytes_=std::make_shared<SixelTile::Budget>(0);
    const unsigned cw=cell_width_ ? cell_width_ : 8,ch=cell_height_ ? cell_height_ : 16;
    const unsigned start=display_image_ ? 0 : cursor_column_;
    const unsigned across=std::min<unsigned>((image.width-1)/cw+1,columns_-start);
    const unsigned down=(image.height-1)/ch;
    const bool advance=!display_image_ && cell_width_ && cell_height_;
    /* Bound tile metadata as well as pixel storage for tiny cell sizes. */
    constexpr size_t limit=96u*1024*1024;
    const size_t estimate=size_t(across)*(down+1)*SixelTile::cost(0,0)+
                          size_t(image.width)*image.height*sizeof(uint32_t);
    if (estimate>limit || tile_bytes_->load()>limit-estimate) return;
    const unsigned top=display_image_ ? 0 : cursor_row_;
    for (unsigned band=0;band<=down;band++) {
        if (band && advance) linefeed();
        unsigned row=advance ? cursor_row_ : top+band;
        if (row>=rows_) break;
        unsigned h=std::min(ch,image.height-band*ch);
        for (unsigned col=0;col<across;col++) {
            auto& previous=cells_[row_offset(row)+start+col].tile;
            unsigned w=std::min(cw,image.width-col*cw);
            unsigned tw=previous ? std::max(w,std::min(cw,previous->width)) : w;
            unsigned th=previous ? std::max(h,std::min(ch,previous->height)) : h;
            size_t cost=SixelTile::cost(tw,th);
            if (cost>limit || tile_bytes_->load()>limit-cost) return;
            auto tile=std::make_shared<SixelTile>(tile_bytes_,tw,th);
            if (previous) for (unsigned y=0;y<std::min(th,previous->height);y++)
                std::copy_n(previous->pixels.data()+size_t(y)*previous->width,
                            std::min(tw,previous->width),tile->pixels.data()+size_t(y)*tw);
            for (unsigned y=0;y<h;y++) {
                const auto *src=image.pixels+size_t(band*ch+y)*image.width+col*cw;
                auto *dst=tile->pixels.data()+size_t(y)*tw;
                for (unsigned x=0;x<w;x++) if (src[x]>>24) dst[x]=src[x];
            }
            previous=std::move(tile);
        }
    }
    if (!advance) return;
    unsigned up=down-(image.drawn ? (image.drawn-1)/ch : 0);
    cursor_row_=std::max<int>(origin_mode_ ? scroll_top_ : 0,int(cursor_row_)-int(up));
    if (right_image_) {
        cursor_column_=std::min<unsigned>(columns_-1,start+across);
        wrap_pending_=false;
    }
}

void Terminal::finish_string()
{
    state_ = State::Ground;
    if (tabs_.empty()) reset_tabs();
    if (!dcs_) return;
    dcs_=false;
    if (request_ == "=1s" || request_ == "=2s") {
        set_private_mode(2026,request_[1]=='1');
        return;
    }
    if (request_.starts_with("+q")) {
        query_capabilities(std::string_view(request_).substr(2));
        return;
    }
    if (!request_.starts_with("$q")) {
        place_sixel();
        if (request_.capacity()>65536) std::string{}.swap(request_);
        return;
    }
    std::string setting;
    if (request_ == "$q q") {
        int code = cursor_override_ ? cursor_override_ : cursor_default_;
        setting = std::to_string(code > 6 ? code-6 : code) + " q";
    } else if (request_ == "$qr") {
        setting = std::to_string(scroll_top_+1) + ";" + std::to_string(scroll_bottom_+1) + "r";
    } else if (request_ == "$qm") {
        setting = "0";
        if (attributes_ & kAttrBold) setting += ";1";
        if (attributes_ & kAttrDim) setting += ";2";
        if (attributes_ & kAttrItalic) setting += ";3";
        if (attributes_ & kAttrUnderline) {
            setting += ";4";
            if (attributes_ & kUnderlineKind) setting += ":" + std::to_string(1+((attributes_ & kUnderlineKind)>>9));
        }
        if (attributes_ & kAttrBlink) setting += ";5";
        if (attributes_ & kAttrInverse) setting += ";7";
        if (attributes_ & kAttrHidden) setting += ";8";
        if (attributes_ & kAttrStrike) setting += ";9";
        auto color = [&](uint32_t value, int base) {
            if (value == kColorDefault) return;
            int index = color_slot(value)-1;
            if (base!=50 && index >= 0 && index < 16)
                setting += ";" + std::to_string(base + index%8 + (index >= 8 ? 60 : 0));
            else if (index >= 0)
                setting += ";" + std::to_string(base+8) + ";5;" + std::to_string(index);
            else
                setting += ";" + std::to_string(base+8) + ";2;" + std::to_string(value>>16) +
                           ";" + std::to_string((value>>8)&255) + ";" + std::to_string(value&255);
        };
        color(foreground_,30);
        color(background_,40);
        if (attributes_ & kAttrOverline) setting += ";53";
        color(underline_color_,50);
        setting += "m";
    }
    respond(setting.empty() ? "\033P0$r\033\\" : "\033P1$r" + setting + "\033\\");
}

void Terminal::start_csi()
{
    state_ = State::CsiParam;
    params_.clear();
    current_param_ = 0;
    have_current_param_ = false;
    private_marker_ = 0;
    cursor_param_ = false;
    palette_param_ = false;
    protection_param_ = false;
    mode_query_ = false;
    colon_params_ = false;
    colon_after_ = 0;
    params_overflow_ = false;
}

void Terminal::push_param()
{
    if (params_.size() < 32) {
        params_.push_back(have_current_param_ ? current_param_ : -1);
    } else {
        params_overflow_ = true;
    }
    current_param_ = 0;
    have_current_param_ = false;
}

void Terminal::handle_escape(char32_t codepoint)
{
    if (codepoint == 0x1B) {
        state_ = State::Escape;
        return;
    }
    if (codepoint == U'[') {
        start_csi();
        return;
    }
    if (codepoint == U']') {
        state_ = State::OscString;
        reset_osc();
        return;
    }
    if (codepoint == U'P' || codepoint == U'X' || codepoint == U'^' || codepoint == U'_') {
        dcs_ = codepoint == U'P';
        request_.clear();
        state_ = State::IgnoreString;
        return;
    }
    if (codepoint == U'(' || codepoint == U')' || codepoint == U'*' || codepoint == U'+' ||
        codepoint == U'#' || codepoint == U'%' || codepoint == U' ') {
        intermediate_=codepoint;
        state_ = State::EscapeIntermediate;
        return;
    }

    state_ = State::Ground;
    switch (codepoint) {
    case U'N': charsets_.single=2; break;
    case U'O': charsets_.single=3; break;
    case U'n': charsets_.active=2; break;
    case U'o': charsets_.active=3; break;
    case U'=': application_keypad_ = true; break;
    case U'>': application_keypad_ = false; break;
    case U'7':
        save_cursor();
        break;
    case U'8':
        restore_cursor();
        break;
    case U'H':
        tabs_[cursor_column_]=1;
        break;
    case U'D':
        linefeed();
        break;
    case U'E':
        cursor_column_ = left_;
        linefeed();
        break;
    case U'M':
        reverse_index();
        break;
    case U'c':
        reset();
        break;
    case U'\\':
        break;
    default:
        break;
    }
}

void Terminal::handle_csi(char32_t codepoint)
{
    // Only REP accepts a five-digit ordinary first parameter.
    if (!private_marker_ && codepoint!=U'b' && (codepoint<U'0' || codepoint>U'9'))
        current_param_=std::min(current_param_,9999);
    if (codepoint == 0x1B) {
        state_ = State::Escape;
        return;
    }
    if (private_marker_ == U'!') {
        if (codepoint == U'p') reset_modes();
        state_ = codepoint >= 0x40 && codepoint <= 0x7e ? State::Ground : State::CsiIgnore;
        return;
    }
    if (palette_param_) {
        if (params_.empty()) palette_stack(codepoint);
        state_ = codepoint >= 0x40 && codepoint <= 0x7e ? State::Ground : State::CsiIgnore;
        return;
    }
    if (codepoint == U'#' && !private_marker_ && !cursor_param_ && !protection_param_ && !mode_query_) {
        palette_param_ = true;
        return;
    }
    if (cursor_param_) {
        if (codepoint == U'q' && params_.empty() && current_param_ <= 6)
            cursor_override_ = static_cast<uint8_t>(current_param_);
        state_ = codepoint >= 0x40 && codepoint <= 0x7e ? State::Ground : State::CsiIgnore;
        return;
    }
    if (!private_marker_ && !mode_query_ && !protection_param_ && codepoint == U' ') {
        cursor_param_ = true;
        return;
    }
    if (protection_param_) {
        if (codepoint == U'q' && params_.empty() && current_param_ <= 2) protected_ = current_param_ == 1;
        state_ = codepoint >= 0x40 && codepoint <= 0x7e ? State::Ground : State::CsiIgnore;
        return;
    }
    if (!private_marker_ && !mode_query_ && codepoint == U'"') {
        protection_param_ = true;
        return;
    }
    if (mode_query_) {
        if (codepoint == U'p' && params_.empty() && have_current_param_) {
            const bool dec = private_marker_ == U'?';
            int status = dec ? private_status(current_param_) :
                         current_param_ == 4 ? (insert_mode_ ? 1 : 2) : 0;
            if (dec && current_param_ == 2027 && width_method_ != WidthMethod::DoubleWidth) status = 4;
            char buffer[32];
            std::snprintf(buffer, sizeof buffer, "\x1b[%s%d;%d$y", dec ? "?" : "", current_param_, status);
            respond(buffer);
        } else if (!private_marker_ && !colon_params_) {
            if (have_current_param_ || !params_.empty()) push_param();
            if (!params_overflow_) edit_rectangle(codepoint);
        }
        state_ = codepoint >= 0x40 && codepoint <= 0x7e ? State::Ground : State::CsiIgnore;
        return;
    }
    if (!private_marker_ && !have_current_param_ && params_.empty() && codepoint == U'!') {
        private_marker_ = U'!';
        return;
    }
    if ((!private_marker_ || private_marker_ == U'?') && codepoint == U'$') {
        mode_query_ = true;
        return;
    }
    if (private_marker_ == U'?' && codepoint == U':') {
        state_ = State::CsiIgnore;
        return;
    }
    if (codepoint >= U'0' && codepoint <= U'9') {
        const int limit = private_marker_ == U'?' ? 1000000 : !private_marker_ && params_.empty() ? 65535 : 9999;
        current_param_ = std::min(limit, current_param_ * 10 + static_cast<int>(codepoint - U'0'));
        have_current_param_ = true;
        return;
    }
    if (codepoint == U';' || codepoint == U':') {
        if (codepoint == U':') {
            colon_params_ = true;
            if (params_.size()<32) colon_after_ |= 1u << params_.size();
        }
        push_param();
        return;
    }
    if (codepoint == U'?' || codepoint == U'>' || codepoint == U'<' || codepoint == U'=') {
        if (params_.empty() && !have_current_param_) {
            private_marker_ = codepoint;
            return;
        }
        state_ = State::CsiIgnore;
        return;
    }
    if (codepoint >= 0x40 && codepoint <= 0x7E) {
        if (have_current_param_ || (codepoint==U'm' && !params_.empty())) push_param();
        if (!params_overflow_) dispatch_csi(codepoint);
        state_ = State::Ground;
        return;
    }
    if (codepoint >= 0x20 && codepoint <= 0x2F) {
        if (have_current_param_) push_param();
        state_ = State::CsiIgnore;
        return;
    }
    // Other C0 controls inside a CSI sequence are ignored for this slice.
}

int Terminal::param(size_t index, int fallback) const
{
    if (index >= params_.size()) return fallback;
    const int value = params_[index];
    return value < 0 ? fallback : value;
}

void Terminal::enter_alternate_screen()
{
    if (alternate_) return;
    ++generation_;
    linearize_rows();
    primary_cells_ = cells_;
    primary_prompts_ = prompts_;
    primary_wraps_ = wraps_;
    primary_pending_ = wrap_pending_;
    prompts_.assign(rows_, 0);
    wraps_.assign(rows_, 0);
    primary_cursor_column_ = cursor_column_;
    primary_cursor_row_ = cursor_row_;
    primary_cursor_visible_ = cursor_visible_;
    primary_charsets_=charsets_;
    primary_link_ = std::move(link_);
    primary_protected_ = protected_;
    protected_ = false;
    primary_underline_color_ = underline_color_;
    primary_foreground_ = foreground_;
    primary_background_ = background_;
    primary_attributes_ = attributes_;
    alternate_ = true;
    first_row_ = 0;
    cells_.assign(static_cast<size_t>(columns_) * rows_, Cell{});
    cursor_column_ = 0;
    cursor_row_ = 0;
    wrap_pending_ = false;
    scroll_top_ = 0;
    scroll_bottom_ = static_cast<uint16_t>(rows_ - 1);
    left_ = 0;
    right_ = columns_ - 1;
}

void Terminal::leave_alternate_screen()
{
    if (!alternate_) return;
    ++generation_;
    commands_[1] = {};
    first_row_ = 0;
    cells_ = std::move(primary_cells_);
    prompts_ = std::move(primary_prompts_);
    wraps_ = std::move(primary_wraps_);
    primary_cells_.clear();
    alternate_ = false;
    cursor_column_ = std::min(primary_cursor_column_, static_cast<uint16_t>(columns_ - 1));
    cursor_row_ = std::min(primary_cursor_row_, static_cast<uint16_t>(rows_ - 1));
    cursor_visible_ = primary_cursor_visible_;
    charsets_=primary_charsets_;
    link_ = std::move(primary_link_);
    protected_ = primary_protected_;
    underline_color_ = primary_underline_color_;
    foreground_ = primary_foreground_;
    background_ = primary_background_;
    attributes_ = primary_attributes_;
    wrap_pending_ = primary_pending_;
    scroll_top_ = 0;
    scroll_bottom_ = static_cast<uint16_t>(rows_ - 1);
    left_ = 0;
    right_ = columns_ - 1;
}

int Terminal::absolute_column(int column) const
{
    if (origin_mode_) return std::clamp<int>(left_ + column, left_, right_);
    return std::clamp(column, 0, columns_ - 1);
}

void Terminal::set_scroll_region(int top, int bottom)
{
    top = std::clamp(top, 0, static_cast<int>(rows_) - 1);
    bottom = std::clamp(bottom, 0, static_cast<int>(rows_) - 1);
    if (top >= bottom) {
        top = 0;
        bottom = static_cast<int>(rows_) - 1;
    }
    scroll_top_ = static_cast<uint16_t>(top);
    scroll_bottom_ = static_cast<uint16_t>(bottom);
    cursor_column_ = absolute_column(0);
    cursor_row_ = origin_mode_ ? scroll_top_ : 0;
    wrap_pending_ = false;
}

bool Terminal::alternate_scroll(int lines)
{
    if (!alternate_) return false;
    if (!alternate_scroll_ || !lines) return true;
    char bytes[3 * 64];
    const int count = std::clamp(lines, -1000, 1000);
    for (int left = count < 0 ? -count : count; left > 0; left -= 64) {
        const int n = std::min(left, 64);
        for (int i = 0; i < n; ++i) {
            bytes[i * 3] = '\033';
            bytes[i * 3 + 1] = application_cursor() ? 'O' : '[';
            bytes[i * 3 + 2] = count < 0 ? 'A' : 'B';
        }
        respond({bytes, static_cast<size_t>(n * 3)});
    }
    return true;
}

void Terminal::set_light_theme(bool light)
{
    if (light_theme_ == light) return;
    light_theme_ = light;
    if (report_theme_) respond(light ? "\033[?997;2n" : "\033[?997;1n");
}

void Terminal::report_visibility()
{
    respond(visible_ ? "\033[?999;1n" : "\033[?999;2n");
}

void Terminal::visibility(bool visible)
{
    if (visible_==visible) return;
    visible_=visible;
    if (report_visibility_) report_visibility();
}

void Terminal::focus(bool gained)
{
    focused_ = gained;
    if (report_focus_) respond(gained ? "\033[I" : "\033[O");
}

void Terminal::dispatch_csi(char32_t final)
{
    if (private_marker_ && final == U'u') {
        auto& keyboard = keyboard_[alternate_];
        auto& saved = keyboard.saved;
        const auto flags = static_cast<uint8_t>(param(0, 0) & 31);
        if (private_marker_ == U'?' && params_.empty()) {
            respond("\033[?" + std::to_string(keyboard.flags) + "u");
        } else if (private_marker_ == U'>' && params_.size() <= 1) {
            if (saved.size() == 16) saved.erase(saved.begin());
            saved.push_back(keyboard.flags);
            keyboard.flags = flags;
        } else if (private_marker_ == U'<' && params_.size() <= 1) {
            const size_t count = std::max(1, param(0, 1));
            keyboard.flags = count > saved.size() ? 0 : saved[saved.size() - count];
            saved.resize(count > saved.size() ? 0 : saved.size() - count);
        } else if (private_marker_ == U'=' && params_.size() <= 2) {
            switch (param(1, 1)) {
            case 1: keyboard.flags = flags; break;
            case 2: keyboard.flags |= flags; break;
            case 3: keyboard.flags &= ~flags; break;
            }
        }
        return;
    }
    if (private_marker_ == U'>' && final == U'q' && param(0, 0) == 0) {
        char identity[64];
        std::snprintf(identity, sizeof identity, "\033P>|Termole(%d.%d.%d)\033\\",
                      TERMOLE_MAJOR, TERMOLE_MINOR, TERMOLE_PATCH);
        respond(identity);
        return;
    }
    if (private_marker_ == U'>' && (final == U'm' || final == U'n')) {
        if (params_.empty() || param(0, -1) == 4) {
            const int value = final == U'm' ? param(1, 1) : 1;
            if (value >= 0 && value <= 2) modify_other_keys_ = static_cast<uint8_t>(value);
        }
        return;
    }
    if (private_marker_==U'?' && final==U'S') return graphics_query();
    if (private_marker_ == U'?' && final == U'm') {
        if (params_.size() == 1 && param(0, -1) >= 0 && param(0, -1) <= 2) {
            const int resource = param(0, 0);
            respond("\033[>" + std::to_string(resource) + (resource ? ";1m" : ";0m"));
        } else if (params_.size() == 1 && param(0, 0) == 4) {
            char reply[16];
            std::snprintf(reply, sizeof reply, "\033[>4;%um", static_cast<unsigned>(modify_other_keys_));
            respond(reply);
        }
        return;
    }
    if (private_marker_ == U'?' && (final == U's' || final == U'r')) {
        for (int mode : params_) {
            if (mode == 1048) {
                save_cursor();
                continue;
            }
            const int key = mode == 1047 || mode == 1049 ? 47 : mode;
            if (final == U's') {
                int status = private_status(mode);
                if (status == 1 || status == 2) saved_modes_[key] = status == 1;
            } else if (auto it = saved_modes_.find(key); it != saved_modes_.end()) {
                set_private_mode(mode, it->second);
            }
        }
        return;
    }
    if (private_marker_ == U'?' && final != U'h' && final != U'l') {
        for (int mode : params_) if (mode > 9999) return;
    }
    switch (final) {
    case U'@':
        insert_chars(std::max(1, param(0, 1)));
        break;
    case U'A': {
        const int low = origin_mode_ ? static_cast<int>(scroll_top_) : 0;
        cursor_row_ = static_cast<uint16_t>(std::clamp(
            static_cast<int>(cursor_row_) - std::max(1, param(0, 1)), low, rows_ - 1));
        wrap_pending_ = false;
        break;
    }
    case U'B': {
        const int high = origin_mode_ ? static_cast<int>(scroll_bottom_) : static_cast<int>(rows_) - 1;
        cursor_row_ = static_cast<uint16_t>(std::clamp(
            static_cast<int>(cursor_row_) + std::max(1, param(0, 1)), 0, high));
        wrap_pending_ = false;
        break;
    }
    case U'C':
        cursor_column_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_column_) + std::max(1, param(0, 1)), 0, line_limit() - 1));
        wrap_pending_ = false;
        break;
    case U'D':
        cursor_column_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_column_) - std::max(1, param(0, 1)),
                       cursor_column_ >= left_ ? left_ : 0, columns_ - 1));
        wrap_pending_ = false;
        break;
    case U'E':
        cursor_row_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_row_) + std::max(1, param(0, 1)), 0, rows_ - 1));
        cursor_column_ = left_;
        wrap_pending_ = false;
        break;
    case U'F':
        cursor_row_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_row_) - std::max(1, param(0, 1)), 0, rows_ - 1));
        cursor_column_ = left_;
        wrap_pending_ = false;
        break;
    case U'G': case U'`':
        cursor_column_ = static_cast<uint16_t>(absolute_column(param(0, 1) - 1));
        wrap_pending_ = false;
        break;
    case U'H':
    case U'f': {
        int row = param(0, 1) - 1;
        if (origin_mode_) row = std::clamp(row + scroll_top_, static_cast<int>(scroll_top_),
                                           static_cast<int>(scroll_bottom_));
        else row = std::clamp(row, 0, static_cast<int>(rows_) - 1);
        cursor_row_ = static_cast<uint16_t>(row);
        cursor_column_ = static_cast<uint16_t>(absolute_column(param(1, 1) - 1));
        wrap_pending_ = false;
        break;
    }
    case U'J':
        if (private_marker_ == U'?') selective_erase(false, param(0, 0));
        else erase_in_display(param(0, 0));
        break;
    case U'K':
        if (private_marker_ == U'?') selective_erase(true, param(0, 0));
        else erase_in_line(param(0, 0));
        break;
    case U'L':
        insert_lines(std::max(1, param(0, 1)));
        break;
    case U'M':
        delete_lines(std::max(1, param(0, 1)));
        break;
    case U'P':
        delete_chars(std::max(1, param(0, 1)));
        break;
    case U'S':
        scroll_up(std::max(1, param(0, 1)));
        break;
    case U'T':
        scroll_down(std::max(1, param(0, 1)));
        break;
    case U'X':
        erase_chars(std::max(1, param(0, 1)));
        break;
    case U'a':
        cursor_column_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_column_) + std::max(1, param(0, 1)), 0, line_limit() - 1));
        wrap_pending_ = false;
        break;
    case U'b':
        repeat_character(param(0,1));
        break;
    case U'c':
        if (param(0, 0) != 0) break;
        if (private_marker_ == 0) {
            bool copy=clipboard_policy_==ClipboardPolicy::Copy || clipboard_policy_==ClipboardPolicy::Enabled;
            if (sixel_enabled_) respond(copy ? "\033[?62;4;22;28;52c" : "\033[?62;4;22;28c");
            else respond(copy ? "\033[?62;22;28;52c" : "\033[?62;22;28c");
        }
        else if (private_marker_ == U'>') {
            char buffer[40];
            std::snprintf(buffer, sizeof buffer, "\x1b[>1;%02d%02d%02d;0c",
                          TERMOLE_MAJOR, TERMOLE_MINOR, TERMOLE_PATCH);
            respond(buffer);
        } else if (private_marker_ == U'=') respond("\x1bP!|5445524d\x1b\\");
        break;
    case U'd':
        cursor_row_ = static_cast<uint16_t>(std::clamp(
            origin_mode_ ? param(0, 1) - 1 + scroll_top_ : param(0, 1) - 1, 0, rows_ - 1));
        wrap_pending_ = false;
        break;
    case U'e':
        cursor_row_ = static_cast<uint16_t>(
            std::clamp(static_cast<int>(cursor_row_) + std::max(1, param(0, 1)), 0, rows_ - 1));
        wrap_pending_ = false;
        break;
    case U'h':
    case U'l':
        for (int mode : params_) {
            if (private_marker_ == U'?') set_private_mode(mode, final == U'h');
            else if (!private_marker_ && mode == 4) insert_mode_ = final == U'h';
        }
        break;
    case U'I': case U'Z':
        if (!private_marker_) move_tabs(final==U'I' ? 1 : -1,std::max(1,param(0,1)),false);
        break;
    case U'g':
        if (!private_marker_ && param(0,0)==0) tabs_[cursor_column_]=0;
        else if (!private_marker_ && param(0,0)==3) std::fill(tabs_.begin(),tabs_.end(),0);
        break;
    case U'W':
        if (private_marker_==U'?' && param(0,0)==5) reset_tabs();
        else if (!private_marker_) {
            switch (param(0,0)) {
            case 0: tabs_[cursor_column_]=1; break;
            case 2: tabs_[cursor_column_]=0; break;
            case 5: std::fill(tabs_.begin(),tabs_.end(),0); break;
            }
        }
        break;
    case U'm':
        apply_sgr();
        break;
    case U'n':
        if (private_marker_ == U'?' && params_.size()==1 && param(0,0)==998) {
            report_visibility();
        } else if (private_marker_ == U'?' && params_.size() == 1 && param(0,0) == 996) {
            respond(light_theme_ ? "\033[?997;2n" : "\033[?997;1n");
        } else if (param(0, 0) == 5) {
            respond("\x1b[0n");
        } else if (param(0, 0) == 6) {
            char buffer[32]{};
            int row = cursor_row_ + 1 - (origin_mode_ ? scroll_top_ : 0);
            std::snprintf(buffer, sizeof(buffer), "\x1b[%s%d;%dR",
                          private_marker_ == U'?' ? "?" : "", std::max(1, row),
                          std::max(1, cursor_column_ + 1 - (origin_mode_ ? left_ : 0)));
            respond(buffer);
        }
        break;
    case U't':
        if (!private_marker_ && !colon_after_ && params_.size()<=2 && param(0,0)>=11 && param(0,0)<=19) {
            size_reply(param(0,0),param(1,0));
            break;
        }
        if (private_marker_ || params_.size() > 2 || (param(1, 0) != 0 && param(1, 0) != 2)) break;
        if (param(0, 0) == 22 && title_stack_.size() < 128) {
            title_stack_.push_back(title_);
        } else if (param(0, 0) == 23 && !title_stack_.empty()) {
            auto title = std::move(title_stack_.back());
            title_stack_.pop_back();
            change_title(std::move(title));
        }
        break;
    case U's':
        if (!horizontal_margins_) save_cursor();
        else if (params_.size() <= 2 && !private_marker_) {
            const int left = std::max(1, param(0,1)) - 1;
            const int end = param(1,0);
            const int right = std::min<int>(columns_, end ? end : columns_) - 1;
            if (left >= right) break;
            left_ = left;
            right_ = right;
            cursor_column_ = absolute_column(0);
            cursor_row_ = origin_mode_ ? scroll_top_ : 0;
            wrap_pending_ = false;
        }
        break;
    case U'u':
        restore_cursor();
        break;
    case U'r':
        set_scroll_region(param(0, 1) - 1, param(1, rows_) - 1);
        break;
    default:
        break;
    }
}

void Terminal::change_title(std::wstring title)
{
    if (title_ == title) return;
    title_ = std::move(title);
    if (on_title_) on_title_(title_);
}

void Terminal::reset_osc()
{
    osc_kind_ = OscKind::Other;
    clipboard_started_ = clipboard_policy_ != ClipboardPolicy::Disabled;
    osc_overflow_ = false;
    // Drop extended hyperlink storage at BEL, ST or cancellation.
    const bool long_link = osc_payload_.size() > 2048 && osc_payload_.starts_with(U"8;");
    if (long_link || osc_payload_.capacity() > 4096) std::u32string{}.swap(osc_payload_);
    else osc_payload_.clear();
}

size_t Terminal::osc_limit() const
{
    switch (osc_kind_) {
    case OscKind::Sized: return 4096;
    case OscKind::Directory: return 4098;
    case OscKind::Link: return 1024u * 1024;
    case OscKind::Notice: return 8192u + 11;
    case OscKind::Shell: return 16384;
    case OscKind::Clipboard: return clipboard_started_ ? 1398104u + 512 : 512;
    default: return 512;
    }
}

void Terminal::append_osc(char32_t cp)
{
    if ((cp < 32 || (cp >= 127 && cp < 160)) &&
        !(osc_kind_ == OscKind::Notice && (cp == U'\n' || cp == U'\r' || cp == U'\t'))) {
        clipboard_started_ = false;
        if (osc_kind_ == OscKind::Sized || osc_kind_ == OscKind::Link ||
            osc_kind_ == OscKind::Notice || osc_kind_ == OscKind::Directory ||
            osc_kind_ == OscKind::AppId) osc_overflow_ = true;
        return;
    }
    if (osc_payload_.size() >= osc_limit()) {
        osc_overflow_ = true;
        return;
    }
    osc_payload_.push_back(cp);
    if (cp != U';' || osc_payload_.size() > 11) return;
    if (osc_payload_ == U"66;") osc_kind_ = OscKind::Sized;
    else if (osc_payload_ == U"7;") osc_kind_ = OscKind::Directory;
    else if (osc_payload_ == U"8;") osc_kind_ = OscKind::Link;
    else if (osc_payload_ == U"9;" || osc_payload_ == U"99;" || osc_payload_ == U"777;notify;")
        osc_kind_ = OscKind::Notice;
    else if (osc_payload_ == U"133;") osc_kind_ = OscKind::Shell;
    else if (osc_payload_ == U"52;") osc_kind_ = OscKind::Clipboard;
    else if (osc_payload_ == U"176;") osc_kind_ = OscKind::AppId;
}

void Terminal::set_colors(termole_color_defaults colors)
{
    const auto* s=colors.style;
    for (unsigned i=0;i<theme_palette_.size();++i)
        theme_palette_[i]=s && (s->palette_mask[i/32] & (1u<<(i%32))) ? s->palette[i] : palette_rgb(i);
    auto& rgb=theme_colors_.rgb;
    rgb[TERMOLE_FG]=colors.foreground;
    rgb[TERMOLE_BG]=colors.background;
    rgb[TERMOLE_CURSOR]=s && s->has_cursor ? s->cursor_color : kColorDefault;
    rgb[TERMOLE_SELECTION_BG]=s && s->has_selection_bg ? s->selection_bg : 0x265b98;
    rgb[TERMOLE_SELECTION_FG]=s && s->has_selection_fg ? s->selection_fg : 0xffffff;
}

termole_dynamic_colors Terminal::dynamic_colors() const
{
    auto colors=dynamic_;
    // DECSCNM changes presentation only. Keep the OSC colors and palette
    // stack intact so a reset reveals the current, possibly reloaded theme.
    if (reverse_video_) {
        colors.rgb[TERMOLE_FG]=active_color(TERMOLE_BG);
        colors.rgb[TERMOLE_BG]=active_color(TERMOLE_FG);
        colors.mask|=(1u<<TERMOLE_FG) | (1u<<TERMOLE_BG);
    }
    return colors;
}

uint32_t Terminal::active_color(unsigned role) const
{
    if (dynamic_.mask & (1u<<role)) return dynamic_.rgb[role];
    auto rgb=theme_colors_.rgb[role];
    return role==TERMOLE_CURSOR && rgb==kColorDefault ? active_color(TERMOLE_FG) : rgb;
}

uint32_t Terminal::palette_entry(unsigned slot) const
{
    auto it=palette_overrides_.find(slot);
    return it==palette_overrides_.end() ? theme_palette_[slot] : it->second;
}

void Terminal::palette_stack(char32_t op)
{
    if (op==U'R') {
        respond("\033[?"+std::to_string(palette_position_)+";"+std::to_string(palette_stack_.size())+"#Q");
        return;
    }
    size_t slot=static_cast<size_t>(current_param_);
    if (op==U'P') {
        slot=std::min<size_t>(128,slot ? slot : palette_position_+1);
        PaletteSnapshot snapshot{};
        for (unsigned i=0;i<256;++i) snapshot.palette[i]=palette_entry(i);
        for (unsigned i=0;i<TERMOLE_COLOR_ROLES;++i) snapshot.colors.rgb[i]=active_color(i);
        snapshot.colors.mask=(1u<<TERMOLE_COLOR_ROLES)-1;
        // Save the effective opacity. A theme reload may change the default before pop.
        snapshot.colors.background_alpha=dynamic_.has_alpha ? dynamic_.background_alpha : default_alpha_;
        if (slot>palette_stack_.size()) palette_stack_.resize(slot,snapshot);
        else palette_stack_[slot-1]=snapshot;
        palette_position_=slot;
    } else if (op==U'Q') {
        if (!slot) slot=palette_position_;
        if (!slot || slot>palette_stack_.size()) return;
        const auto& snapshot=palette_stack_[slot-1];
        std::map<unsigned,uint32_t> restored;
        for (unsigned i=0;i<256;++i) restored.emplace(i,snapshot.palette[i]);
        palette_overrides_.swap(restored);
        dynamic_=snapshot.colors;
        dynamic_.has_alpha=dynamic_.background_alpha!=default_alpha_;
        palette_position_=slot-1;
    }
}

uint32_t Terminal::resolve_palette(uint32_t color) const
{
    if (palette_overrides_.empty() || !color_slot(color)) return color;
    auto it=palette_overrides_.find(color_slot(color)-1);
    return it==palette_overrides_.end() ? color : it->second;
}

static bool parse_rgb(std::u32string_view text,uint32_t& result,float *alpha=nullptr)
{
    if (alpha && text.starts_with(U"[")) {
        auto end=text.find(U']');
        if (end==text.npos || end<2 || !text.substr(end+1).starts_with(U"#")) return false;
        uint64_t percent=0;
        for (auto c:text.substr(1,end-1)) {
            if (c<U'0' || c>U'9' || percent>(UINT64_MAX-(c-U'0'))/10) return false;
            percent=percent*10+(c-U'0');
        }
        *alpha=static_cast<float>(std::min<uint64_t>(percent,100))/100;
        text.remove_prefix(end+1);
    }
    const bool rgba=alpha && text.starts_with(U"rgba:");
    bool hash=text.starts_with(U"#");
    if (!hash && !rgba && !text.starts_with(U"rgb:")) return false;
    text.remove_prefix(hash ? 1 : rgba ? 5 : 4);
    if (hash && text.size()%3) return false;
    size_t width=text.size()/3;
    result=0;
    const int last=rgba ? 3 : 2;
    for (int i=0;i<=last;++i) {
        size_t n=hash ? width : i==last ? text.size() : text.find(U'/');
        if (!n || n>4 || n>text.size()) return false;
        unsigned value=0;
        for (char32_t c:text.substr(0,n)) {
            if (c>=U'0' && c<=U'9') value=value*16+c-U'0';
            else if (c>=U'a' && c<=U'f') value=value*16+c-U'a'+10;
            else if (c>=U'A' && c<=U'F') value=value*16+c-U'A'+10;
            else return false;
        }
        if (i==3) {
            *alpha=static_cast<float>(value<<(4*(4-n)))/65535;
            return true;
        }
        unsigned max=(1u<<(4*n))-1;
        unsigned channel=(hash || alpha) ? (n==1 ? value<<4 : value>>(4*(n-2))) : (value*255+max/2)/max;
        result=(result<<8) | channel;
        text.remove_prefix(n+(!hash && i!=last));
    }
    return true;
}

bool Terminal::dynamic_command(std::u32string_view payload,bool bell)
{
    auto split=payload.find(U';');
    auto id=payload.substr(0,split);
    if (id.size()<2 || id.size()>3 || id.front()!=U'1') return false;
    unsigned code=0;
    for (auto c:id) {
        if (c<U'0' || c>U'9') return false;
        code=code*10+c-U'0';
    }
    bool reset=code>=100;
    if (reset) code-=100;
    unsigned role;
    switch (code) {
    case 10: role=TERMOLE_FG; break;
    case 11: role=TERMOLE_BG; break;
    case 12: role=TERMOLE_CURSOR; break;
    case 17: role=TERMOLE_SELECTION_BG; break;
    case 19: role=TERMOLE_SELECTION_FG; break;
    default: return false;
    }
    if (reset) {
        if (split==payload.npos || split+1==payload.size()) {
            dynamic_.mask &= ~(1u<<role);
            if (role==TERMOLE_BG) dynamic_.has_alpha=0;
        }
        return true;
    }
    if (split==payload.npos) return true;
    auto spec=payload.substr(split+1);
    float alpha=-1;
    uint32_t rgb;
    if (spec==U"?") {
        rgb=active_color(role);
        char buf[64];
        std::snprintf(buf,sizeof buf,"\033]%u;rgb:%04x/%04x/%04x%s",code,
                      (rgb>>16)*257,((rgb>>8)&255)*257,(rgb&255)*257,bell ? "\a" : "\033\\");
        respond(buf);
    } else if (parse_rgb(spec,rgb,&alpha)) {
        if (role==TERMOLE_BG) {
            dynamic_.has_alpha=alpha>=0;
            dynamic_.background_alpha=alpha;
        }
        dynamic_.mask |= 1u<<role;
        dynamic_.rgb[role]=rgb;
    }
    return true;
}

void Terminal::palette_command(std::u32string_view payload,bool reset,bool bell)
{
    if (reset) {
        if (payload.empty() || payload==U";") { palette_overrides_.clear(); return; }
        payload.remove_prefix(1);
    }
    auto take=[&] {
        auto field=payload.substr(0,payload.find(U';'));
        payload.remove_prefix(field.size()+(field.size()<payload.size()));
        return field;
    };
    while (!payload.empty()) {
        auto index=take();
        auto spec=reset ? std::u32string_view{} : take();
        if (index.empty() || index.size()>3) continue;
        unsigned slot=0;
        for (auto c:index) {
            if (c<U'0' || c>U'9') { slot=256; break; }
            slot=10*slot+c-U'0';
        }
        if (slot>255) continue;
        uint32_t rgb;
        if (reset) palette_overrides_.erase(slot);
        else if (spec==U"?") {
            rgb=palette_entry(slot);
            char buf[64];
            std::snprintf(buf,sizeof buf,"\033]4;%u;rgb:%04x/%04x/%04x%s",slot,
                          (rgb>>16)*257,((rgb>>8)&255)*257,(rgb&255)*257,bell ? "\a" : "\033\\");
            respond(buf);
        } else if (parse_rgb(spec,rgb)) palette_overrides_[slot]=rgb;
    }
}

void Terminal::finish_command(bool explicit_end)
{
    auto& command = commands_[alternate_];
    if (command.row < 0) return;
    const int start = command.row;
    command.row = -1;
    command.last.clear();
    const int end = static_cast<int>(scrollback_line_count()) + cursor_row_;
    const int limit = cursor_column_ + (wrap_pending_ ? 1 : 0);
    if (end < start || (end == start && limit <= command.column)) return;
    std::string result;
    for (int row = start; row <= end; ++row) {
        const int begin = row == start ? command.column : 0;
        const int stop = row == end ? limit : columns_;
        if (stop > begin) result += selection_text(row,begin,row,stop-1);
        if (row < end && !document_wrap(row)) result.push_back('\n');
    }
    // A prompt can introduce a synthetic line advance when D is missing.
    if (!explicit_end && !limit && !result.empty() && result.back()=='\n') result.pop_back();
    command.last = std::move(result);
}

void Terminal::shell_marker(termole_shell_kind kind, std::u32string_view fields)
{
    if (!shell_enabled_ || shell_.count == std::size(shell_.items)) return;
    auto& item = shell_.items[shell_.count++];
    item = {};
    item.kind = kind;
    if (kind != TERMOLE_COMMAND_START && kind != TERMOLE_COMMAND_END) return;
    const size_t available = sizeof shell_.bytes - shell_.used;
    bool first = true;
    while (fields.find(U';') != fields.npos) {
        fields.remove_prefix(fields.find(U';') + 1);
        auto field = fields.substr(0, fields.find(U';'));
        if (kind == TERMOLE_COMMAND_END && first && !field.empty() && field.size() <= 12) {
            std::string status;
            for (auto cp : field) append_utf8(status, cp);
            const char* end = status.data() + status.size();
            auto result = std::from_chars(status.data(), end, item.exit_code);
            item.has_exit_code = result.ec == std::errc{} && result.ptr == end;
        }
        first = false;
        bool encoded = field.starts_with(kind == TERMOLE_COMMAND_START ? U"cmdline_url=" : U"err_url=");
        if (!encoded && !field.starts_with(kind == TERMOLE_COMMAND_START ? U"cmdline=" : U"err=")) continue;
        field.remove_prefix(field.find(U'=') + 1);
        std::string detail;
        while (!field.empty()) {
            if (encoded && field.front() == U'%') {
                if (field.size() < 3 || field[1] > 127 || field[2] > 127) return;
                char pair[] = {static_cast<char>(field[1]), static_cast<char>(field[2])};
                unsigned byte;
                if (std::from_chars(pair, pair + 2, byte, 16).ptr != pair + 2) return;
                detail.push_back(static_cast<char>(byte));
                field.remove_prefix(3);
            } else {
                append_utf8(detail, field.front());
                field.remove_prefix(1);
            }
            if (detail.size() > available) return;
        }
        if (encoded) {
            Utf8Decoder decoder;
            std::string validated;
            decoder.feed(detail.data(), detail.size(), [&](char32_t cp) { append_utf8(validated, cp); });
            if (validated != detail) return;
        }
        item.offset = shell_.used;
        item.length = static_cast<uint16_t>(detail.size());
        std::copy(detail.begin(), detail.end(), shell_.bytes + item.offset);
        shell_.used += item.length;
        return;
    }
}

void Terminal::simple_notification(std::u32string_view payload, bool growl)
{
    if (shell_.notification_count == std::size(shell_.notifications)) return;
    const auto split = payload.find(U';');
    const auto heading = payload.substr(0, split);
    if (heading.empty() || (growl && split != payload.npos &&
        heading.find_first_not_of(U"0123456789") == heading.npos)) return;
    size_t bytes = 0;
    for (char32_t cp : payload) {
        bytes += cp < 128 ? 1 : cp < 2048 ? 2 : cp < 65536 ? 3 : 4;
        if (bytes > 8192) return;
    }
    auto copy = [](auto& dest, std::u32string_view text) {
        std::string utf8;
        size_t units = 0;
        for (char32_t cp : text) {
            units += cp > 0xffff ? 2 : 1;
            if (units >= std::size(dest) / 3) break;
            append_utf8(utf8, cp);
        }
        std::copy(utf8.begin(), utf8.end(), dest);
        dest[utf8.size()] = 0;
    };
    termole_notification entry{};
    entry.urgency = entry.focus = 1;
    entry.timeout_ms = -1;
    copy(entry.title, heading);
    if (split != payload.npos) copy(entry.body, payload.substr(split + 1));
    push_notification(entry);
}

static uint8_t pointer_shape(std::u32string_view name)
{
    if (name.empty() || name==U"text" || name==U"vertical-text") return TERMOLE_POINTER_TEXT;
    if (name==U"pointer" || name==U"grab" || name==U"grabbing") return TERMOLE_POINTER_HAND;
    if (name==U"help") return TERMOLE_POINTER_HELP;
    if (name==U"progress") return TERMOLE_POINTER_PROGRESS;
    if (name==U"wait") return TERMOLE_POINTER_WAIT;
    if (name==U"cell" || name==U"crosshair") return TERMOLE_POINTER_CROSS;
    if (name==U"move" || name==U"all-scroll") return TERMOLE_POINTER_MOVE;
    if (name==U"no-drop" || name==U"not-allowed") return TERMOLE_POINTER_FORBIDDEN;
    if (name==U"col-resize" || name==U"ew-resize" || name==U"e-resize" || name==U"w-resize")
        return TERMOLE_POINTER_HORIZONTAL;
    if (name==U"row-resize" || name==U"ns-resize" || name==U"n-resize" || name==U"s-resize")
        return TERMOLE_POINTER_VERTICAL;
    if (name==U"nwse-resize" || name==U"nw-resize" || name==U"se-resize") return TERMOLE_POINTER_NWSE;
    if (name==U"nesw-resize" || name==U"ne-resize" || name==U"sw-resize") return TERMOLE_POINTER_NESW;
    return TERMOLE_POINTER_ARROW;
}

void Terminal::dispatch_osc(bool bell)
{
    if (osc_payload_.starts_with(U"52;")) {
        if (clipboard_started_ && !osc_overflow_) queue_clipboard(bell);
        reset_osc();
        return;
    }
    if (!osc_overflow_ && dynamic_command(osc_payload_,bell)) {
        reset_osc();
        return;
    }
    if (osc_payload_.starts_with(U"66;")) {
        if (!osc_overflow_) sized_text();
    } else if (osc_payload_==U"555" || osc_payload_.starts_with(U"555;")) {
        shell_.flash=1;
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"176;")) {
        const auto value=std::u32string_view(osc_payload_).substr(4);
        if (value!=U"?" && value.size()<=128) {
            std::string id;
            for (auto cp : value) append_utf8(id,cp);
            if (id.empty() || termole_valid_app_id(id.data(),id.size())) {
                app_id_=std::move(id);
                app_id_pending_=true;
            }
        }
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"22;")) {
        pointer_shape_=pointer_shape(std::u32string_view(osc_payload_).substr(3));
    } else if (osc_payload_.starts_with(U"99;")) {
        if (osc_overflow_ || !notification_packet(std::u32string_view(osc_payload_).substr(3), bell)) notice_ = {};
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"9;")) {
        simple_notification(std::u32string_view(osc_payload_).substr(2), true);
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"777;notify;")) {
        simple_notification(std::u32string_view(osc_payload_).substr(11), false);
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"133;")) {
        const auto fields = std::u32string_view(osc_payload_).substr(4);
        const auto kind = fields.substr(0,fields.find(U';'));
        if (kind == U"A" || kind == U"P") shell_marker(TERMOLE_PROMPT_START, fields);
        else if (kind == U"B") shell_marker(TERMOLE_INPUT_START, fields);
        else if (kind == U"C") shell_marker(TERMOLE_COMMAND_START, fields);
        else if (kind == U"D") shell_marker(TERMOLE_COMMAND_END, fields);
        if (kind == U"C") {
            auto& command = commands_[alternate_];
            command.row = static_cast<int>(scrollback_line_count()) + cursor_row_;
            command.column = cursor_column_ + (wrap_pending_ ? 1 : 0);
        } else if (kind == U"D") {
            finish_command(true);
        } else if (kind == U"A") {
            finish_command(false);
            if (!alternate_) prompts_[cursor_row_] = 1;
        }
    } else if (!osc_overflow_ && osc_payload_.starts_with(U"4;")) {
        palette_command(std::u32string_view(osc_payload_).substr(2),false,bell);
    } else if (!osc_overflow_ && (osc_payload_ == U"104" || osc_payload_.starts_with(U"104;"))) {
        palette_command(std::u32string_view(osc_payload_).substr(3),true,bell);
    } else if (osc_payload_.starts_with(U"7;")) {
        directory_uri_.clear();
        if (!osc_overflow_) {
            for (auto cp : std::u32string_view(osc_payload_).substr(2)) append_utf8(directory_uri_,cp);
        }
    } else if (osc_payload_.starts_with(U"8;")) {
        auto split = osc_payload_.find(U';', 2);
        if (!osc_overflow_ && split != std::u32string::npos) {
            auto next = std::make_shared<Hyperlink>();
            std::u32string_view fields(osc_payload_.data() + 2, split - 2);
            while (!fields.empty()) {
                const auto end = fields.find(U':');
                auto field = fields.substr(0, end);
                if (field.starts_with(U"id=")) {
                    for (auto cp : field.substr(3)) append_utf8(next->id, cp);
                    break;
                }
                if (end == fields.npos) break;
                fields.remove_prefix(end + 1);
            }
            for (size_t i = split + 1; i < osc_payload_.size(); ++i) append_utf8(next->uri, osc_payload_[i]);
            link_ = next->uri.empty() ? nullptr : std::move(next);
        } else link_.reset();
    } else if (!osc_payload_.empty()) {
        size_t separator = 0;
        while (separator < osc_payload_.size() && osc_payload_[separator] >= U'0' && osc_payload_[separator] <= U'9')
            ++separator;
        if (separator > 0 && separator < osc_payload_.size() && osc_payload_[separator] == U';') {
            int code = 0;
            for (size_t index = 0; index < separator && code <= 2; ++index)
                code = code * 10 + static_cast<int>(osc_payload_[index] - U'0');
            if (code == 0 || code == 2) {
                std::wstring title;
                title.reserve(osc_payload_.size() - separator - 1);
                for (size_t index = separator + 1; index < osc_payload_.size(); ++index) {
                    const char32_t codepoint = osc_payload_[index];
                    if (codepoint <= 0xFFFF) {
                        title.push_back(static_cast<wchar_t>(codepoint));
                    } else if (codepoint <= 0x10FFFF) {
                        const char32_t value = codepoint - 0x10000;
                        title.push_back(static_cast<wchar_t>(0xD800 + (value >> 10)));
                        title.push_back(static_cast<wchar_t>(0xDC00 + (value & 0x3FF)));
                    }
                }
                change_title(std::move(title));
            }
        }
    }
    reset_osc();
}

void Terminal::execute_control(char32_t codepoint)
{
    switch (codepoint) {
    case 0x07: // BEL
        if (bell_enabled_) {
            shell_.ring = 1;
            shell_.script_ring = shell_enabled_;
            if (on_bell_) on_bell_();
        }
        break;
    case 0x08: // BS
        wrap_pending_ = false;
        if (cursor_column_ > 0) --cursor_column_;
        else if (reverse_wrap_ && auto_wrap_ && cursor_row_>scroll_top_ && wraps_[cursor_row_-1]) {
            --cursor_row_;
            cursor_column_=columns_-1;
        }
        break;
    case 0x09: // HT
        move_tabs(1,1,true);
        break;
    case 0x88: // HTS
        tabs_[cursor_column_]=1;
        break;
    case 0x0A: // LF
    case 0x0B: // VT
    case 0x0C: // FF
        linefeed();
        break;
    case 0x0E: charsets_.active=1; break;
    case 0x0F: charsets_.active=0; break;
    case 0x8E: charsets_.single=2; break;
    case 0x8F: charsets_.single=3; break;
    case 0x0D: // CR
        cursor_column_ = origin_mode_ || cursor_column_ >= left_ ? left_ : 0;
        wrap_pending_ = false;
        break;
    case 0x84: // IND (C1)
        linefeed();
        break;
    case 0x85: // NEL (C1)
        cursor_column_ = left_;
        linefeed();
        break;
    case 0x8D: // RI (C1)
        reverse_index();
        break;
    default:
        break;
    }
}

void Terminal::edit_rectangle(char32_t op)
{
    const bool fill = op == U'x', copy = op == U'v', style = op == U'r' || op == U't';
    const size_t count = params_.size();
    if (fill) {
        const int cp = param(0, 0);
        if (count > 5 || !((cp >= 32 && cp < 126) || (cp >= 160 && cp <= 255))) return;
    } else if (copy) {
        if (count > 8 || param(4, 0) > 1 || param(7, 0) > 1) return;
    } else if (style) {
        if (count <= 4) return;
    } else if (op != U'z' || count > 4) return;

    // Convert one-based, inclusive parameters to a clipped half-open box.
    const int origin = origin_mode_ ? scroll_top_ : 0;
    const int rows = origin_mode_ ? scroll_bottom_ - origin + 1 : rows_;
    const int top = std::max(0, param(fill, 1) - 1);
    const int start_column = origin_mode_ ? left_ : 0;
    const int columns = origin_mode_ ? right_ + 1 - left_ : columns_;
    const int left = std::max(0, param(fill + 1, 1) - 1) + start_column;
    const int bottom = param(fill + 2, 0), right = param(fill + 3, 0);
    const int y = copy ? std::max(0, param(5, 1) - 1) : top;
    const int x = copy ? std::max(0, param(6, 1) - 1) + start_column : left;
    const int height = std::min(rows - y, std::min(rows, bottom ? bottom : rows) - top);
    const int width = std::min(columns + start_column - x,
        std::min(columns, right ? right : columns) + start_column - left);
    if (height <= 0 || width <= 0 || (copy && y == top && x == left)) return;

    uint16_t set = 0, clear = 0;
    if (style) {
        for (size_t i = 4; i < count; ++i) {
            int code = param(i, 0);
            uint16_t bits = 0;
            switch (code) {
            case 0: bits = kAttrBold | kAttrUnderline | kAttrBlink | kAttrInverse; break;
            case 1: case 22: bits = kAttrBold; break;
            case 4: case 24: bits = kAttrUnderline; break;
            case 5: case 25: bits = kAttrBlink; break;
            case 7: case 27: bits = kAttrInverse; break;
            default: continue;
            }
            if (op == U't') {
                if (code < 20) set ^= bits;
            } else {
                clear |= bits;
                if (!code || code >= 20) set &= ~bits;
                else set |= bits;
            }
        }
    }

    // Snapshot one row before clearing its destination. Traverse downward
    // copies in reverse so vertical overlap cannot corrupt later reads.
    std::vector<Cell> line(copy ? width : 0);
    for (int i = 0; i < height; ++i) {
        int delta = y > top ? height - i - 1 : i;
        int row = origin + y + delta;
        if (copy) {
            for (int j = 0; j < width; ++j) line[j] = at(left + j, origin + top + delta);
            for (int j=0;j<width && line[j].continuation;++j) line[j]=blank();
            int edge=width-1;
            while (edge && line[edge].continuation) --edge;
            if (edge+line[edge].width>width) std::fill(line.begin()+edge,line.end(),blank());
        }
        if (!style) {
            for (int j = 0; j < width; ++j) clear_cell(x + j, row);
        }
        for (int j = 0; j < width; ++j) {
            auto& cell = at(x + j, row);
            if (copy) cell = std::move(line[j]);
            else if (fill) {
                cell = Cell{{static_cast<char32_t>(param(0, 0)), foreground_, background_, attributes_}};
                cell.underline_color = underline_color_;
                cell.link = link_;
                cell.protected_cell = protected_;
            } else if (style) {
                int head=j;
                while (head && at(x+head,row).continuation) --head;
                if (at(x+head,row).continuation || head+at(x+head,row).width>width) continue;
                const auto old = cell.attributes;
                cell.attributes = op == U't' ? old ^ set : (old & ~clear) | set;
                if (!(cell.attributes & kAttrUnderline)) cell.attributes &= ~kUnderlineKind;
                if (!cell.character && !cell.continuation && old != cell.attributes)
                    cell.character = U' ';
            }
        }
    }
}

// A printable glyph changes the text layer. Erase commands clear both layers.
static void replace_text(Cell& cell, Cell next)
{
    next.tile=std::move(cell.tile);
    cell=std::move(next);
}

void Terminal::clear_cell(uint16_t column, uint16_t row, bool keep_image)
{
    auto head=column;
    while (head && at(head,row).continuation) --head;
    int end=std::min<int>(columns_,head+at(head,row).width);
    if (column>=end) { head=column; end=column+1; }
    for (int i=head;i<end;++i) {
        if (keep_image) replace_text(at(i,row),blank());
        else at(i,row)=blank();
    }
}

void Terminal::append_combining(char32_t codepoint)
{
    int column = static_cast<int>(cursor_column_);
    int row = static_cast<int>(cursor_row_);
    if (wrap_pending_) {
        // The insertion point is still on the last printed cell.
    } else if (column > 0) {
        --column;
    } else if (row > 0) {
        --row;
        column = static_cast<int>(columns_) - 1;
    } else {
        return;
    }
    while (column > 0 && at(column,row).continuation) --column;
    Cell& cell = at(static_cast<uint16_t>(column), static_cast<uint16_t>(row));
    if ((codepoint == 0xfe0e || codepoint == 0xfe0f) && !termole_emoji_base(cell.character)) return;
    if (cell.combining.size() >= 16) return;
    cell.combining.push_back(codepoint);
    if (!cell.sized && grapheme_ && width_method_ == WidthMethod::DoubleWidth && codepoint == 0xfe0f &&
        termole_emoji_base(cell.character) && cell.width == 1 && row == cursor_row_ && column + 1 < line_limit()) {
        clear_cell(static_cast<uint16_t>(column + 1), cursor_row_, true);
        cell.width = 2;
        Cell& tail = at(static_cast<uint16_t>(column + 1), cursor_row_);
        replace_text(tail,Cell{});
        tail.continuation = true;
        tail.foreground = cell.foreground;
        tail.background = cell.background;
        tail.attributes = cell.attributes;
        tail.link = cell.link;
        tail.protected_cell = cell.protected_cell;
        tail.underline_color = cell.underline_color;
        cursor_column_ = static_cast<uint16_t>(std::min(column + 2, line_limit() - 1));
        wrap_pending_ = column + 2 >= line_limit();
    }
}

void Terminal::sized_text()
{
    const std::u32string_view packet(osc_payload_);
    auto split = packet.find(U';',3);
    if (split == packet.npos || split+1 == packet.size()) return;
    size_t bytes = 0;
    for (auto cp : packet) {
        bytes += cp < 128 ? 1 : cp < 2048 ? 2 : cp < 65536 ? 3 : 4;
        if (bytes > 4096) return;
    }
    int width = 0;
    auto fields = packet.substr(3,split-3);
    while (!fields.empty()) {
        auto sep = fields.find(U':');
        auto field = fields.substr(0,sep);
        if (field.starts_with(U"w=") && field.size()>2) {
            int value = 0;
            for (auto c : field.substr(2)) {
                if (c<U'0' || c>U'9') { value=8; break; }
                value=value*10+int(c-U'0');
                if (value>7) break;
            }
            if (value<=7) width=value;
        }
        if (sep==fields.npos) break;
        fields.remove_prefix(sep+1);
    }
    auto text = packet.substr(split+1);
    if (width) {
        join_next_ = false;
        place(text.front(),std::min<int>(columns_,width),text.substr(1),true);
    } else for (auto cp : text) print(cp);
}

void Terminal::print(char32_t codepoint)
{
    if (codepoint == 0) return;

    if (codepoint == 0x200D) {
        append_combining(codepoint);
        join_next_ = grapheme_;
        return;
    }
    if (join_next_) {
        join_next_ = false;
        if (termole_emoji_base(codepoint) && termole_emoji_base(last_printed_)) {
            if (width_method_ != WidthMethod::Wcswidth) {
                append_combining(codepoint);
                return;
            }
            // A ZWJ sequence occupies the sum of its component widths but
            // remains a single selection, wrap and repeat unit. Re-place
            // the prefix when the next component crosses a feed boundary.
            int head=int(cursor_column_)-(wrap_pending_ ? 0 : 1);
            while (head>0 && at(head,cursor_row_).continuation) --head;
            if (head>=0) {
                auto& prefix=at(head,cursor_row_);
                const int span=prefix.width+termole_codepoint_width(codepoint);
                if (!prefix.sized && prefix.character==last_printed_ &&
                    !prefix.combining.empty() && prefix.combining.back()==0x200d &&
                    prefix.combining.size()<16 && span<=right_-left_+1) {
                    auto suffix=prefix.combining;
                    suffix.push_back(codepoint);
                    const auto base=prefix.character;
                    cursor_column_=static_cast<uint16_t>(head);
                    wrap_pending_=false;
                    if (insert_mode_) delete_chars(prefix.width);
                    else clear_cell(cursor_column_,cursor_row_,true);
                    place(base,span,suffix);
                    return;
                }
            }
        }
    }

    int width = codepoint >= 0x20 && codepoint < 0x7f ? 1 : termole_codepoint_width(codepoint);
    if (width == 0) {
        append_combining(codepoint);
        return;
    }

    // Overwriting plain columns away from the margin needs no reflow or
    // composition storage. Leave overlapping wide glyphs to place().
    if (!wrap_pending_ && !insert_mode_ && cursor_column_ + width < line_limit()) {
        Cell *dst = &at(cursor_column_, cursor_row_);
        if (dst->width == 1 && !dst->continuation &&
            (width == 1 || (width == 2 && dst[1].width == 1 && !dst[1].continuation))) {
            write_head(*dst, codepoint, static_cast<uint8_t>(width), false);
            if (width == 2) {
                write_head(dst[1], 0, 1, false);
                dst[1].continuation = true;
            }
            cursor_column_ += width;
            last_printed_ = codepoint;
            return;
        }
    }
    place(codepoint,width);
}

void Terminal::repeat_character(int requested)
{
    const int count=std::clamp(requested,1,std::min(65535,int(columns_)*rows_));
    if (wrap_pending_ || cursor_column_) {
        int x=cursor_column_-(wrap_pending_ ? 0 : 1);
        while (x && at(x,cursor_row_).continuation) --x;
        const Cell& previous=at(x,cursor_row_);
        if (previous.character && (previous.sized || !previous.combining.empty())) {
            // Copy before place() overwrites the source or scrolls its row away.
            const auto head=previous.character;
            const auto suffix=previous.combining;
            const auto width=previous.width;
            const bool sized=previous.sized;
            for (int i=0;i<count;++i) place(head,width,suffix,sized);
            return;
        }
    }
    int remaining = count;
    while (remaining) {
        if (last_printed_ >= 32 && last_printed_ < 127 && !wrap_pending_ &&
            !insert_mode_ && !join_next_) {
            const int run = std::min(remaining, line_limit() - cursor_column_ - 1);
            Cell *dst = &at(cursor_column_, cursor_row_);
            int n = 0;
            while (n < run && dst[n].width == 1 && !dst[n].continuation) {
                write_head(dst[n], last_printed_, 1, false);
                ++n;
            }
            cursor_column_ += n;
            remaining -= n;
            if (!remaining) break;
        }
        print(last_printed_);
        --remaining;
    }
}

// Keep reference-count updates off the common path through a plain row.
static void replace_extras(Cell& cell,const std::shared_ptr<const Hyperlink>& link)
{
    cell.link=link;
    cell.combining.clear();
}

inline void Terminal::write_head(Cell& cell, char32_t cp, uint8_t width, bool sized)
{
    // Replace only the text layer. Leave the Sixel tile in place.
    cell.character=cp;
    cell.foreground=foreground_;
    cell.background=background_;
    cell.attributes=attributes_;
    cell.continuation=false;
    cell.underline_color=underline_color_;
    cell.protected_cell=protected_;
    cell.width=width;
    cell.sized=sized;
    if (cell.link!=link_ || !cell.combining.empty()) replace_extras(cell,link_);
}

size_t Terminal::input_ascii(std::string_view bytes,const char *&printable_end)
{
    if (state_ == State::CsiParam ||
        (state_ == State::Escape && !bytes.empty() && bytes.front() == '[')) {
        size_t n = 0;
        if (state_ == State::Escape) {
            start_csi();
            ++n;
        }
        // Keep control bytes, cancellation and non-ASCII input on the decoder path.
        while (n < bytes.size() && state_ == State::CsiParam) {
            const unsigned char ch = bytes[n];
            if (ch < 32 || ch >= 127) break;
            handle_csi(ch);
            ++n;
        }
        return n;
    }
    if (state_ == State::OscString || state_ == State::IgnoreString) {
        // Keep command recognition and DCS validation at their scalar boundaries.
        if (state_ == State::OscString && osc_payload_.size() < 11) return 0;
        if (state_ == State::IgnoreString && dcs_ &&
            (request_.empty() || request_.size() == 4096 || request_.size() == 4u*1024*1024)) return 0;
        static const ascii_scan scan = ascii_scanner(SIMD_AUTO);
        const size_t n = scan(bytes.data(), bytes.size());
        if (state_ == State::IgnoreString) {
            if (!dcs_) return n;
            const size_t end = request_.size() < 4096 ? 4096 : 4u*1024*1024;
            const size_t count = std::min(n, end - request_.size());
            request_.append(bytes.data(), count);
            return count;
        }
        const size_t limit = osc_limit();
        const size_t room = limit - std::min(limit, osc_payload_.size());
        const size_t count = std::min(n, room);
        if (count) osc_payload_.append(bytes.data(), bytes.data() + count);
        if (count < n) osc_overflow_ = true;
        return n;
    }
    // Leave margin handling, shift sequences and overlapping glyphs to input().
    if (state_!=State::Ground || wrap_pending_ || insert_mode_ || join_next_ ||
        charsets_.single || charsets_.sets[charsets_.active]!=U'B') return 0;
    int available=line_limit()-cursor_column_-1;
    if (available<=0) return 0;
    size_t limit=std::min(bytes.size(),static_cast<size_t>(available));
    Cell *row=&at(cursor_column_,cursor_row_);
    size_t n=0;
    if (bytes.data()>=printable_end) {
        // Short text interspersed with SGR should not pay for a second
        // pass or a scanner call. Only dispatch for a sustained run.
        while (n<limit && n<8) {
            unsigned char ch=bytes[n];
            if (ch<32 || ch>=127 || row[n].continuation || row[n].width!=1) break;
            write_head(row[n],ch,1,false);
            ++n;
        }
        if (n==8 && n<limit) {
            static const ascii_scan scan=ascii_scanner(SIMD_AUTO);
            printable_end=bytes.data()+n+scan(bytes.data()+n,bytes.size()-n);
        }
    }
    if (bytes.data()<printable_end) {
        limit=std::min(limit,static_cast<size_t>(printable_end-bytes.data()));
        // A scanned run has a single rendition. Reuse its text layer while
        // retaining per-cell Sixel tiles and replacing any stale links.
        CellText head{};
        head.foreground=foreground_;
        head.background=background_;
        head.attributes=attributes_;
        head.underline_color=underline_color_;
        head.protected_cell=protected_;
        while (n<limit) {
            if (row[n].continuation || row[n].width!=1) break;
            head.character=bytes[n];
            static_cast<CellText&>(row[n])=head;
            if (row[n].link!=link_ || !row[n].combining.empty()) replace_extras(row[n],link_);
            ++n;
        }
    }
    if (n) {
        last_printed_=bytes[n-1];
        cursor_column_+=static_cast<uint16_t>(n);
    }
    return n;
}

void CellSuffix::assign(std::u32string_view s,std::weak_ptr<const std::u32string> *slot)
{
    if (s.size()<=std::size(marks_)) {
        std::copy(s.begin(),s.end(),marks_);
        count_=static_cast<uint8_t>(s.size());
        text_.reset();
        return;
    }
    auto shared=slot ? slot->lock() : nullptr;
    if (!shared || *shared!=s) {
        shared=std::make_shared<const std::u32string>(s);
        if (slot) *slot=shared;
    }
    text_=std::move(shared);
    count_=0;
}

void Terminal::place(char32_t codepoint, int width, std::u32string_view suffix, bool sized)
{
    // Secure composition storage before wrapping or overwriting any cells.
    CellSuffix composition;
    if (!suffix.empty()) {
        try {
            // Bound the lookup table even when every OSC 66 payload differs.
            // A collision can only evict a lookup, never a cell's text.
            std::weak_ptr<const std::u32string> *slot=nullptr;
            if (sized && suffix.size()>composition.capacity()) {
                if (compositions_.empty()) compositions_.resize(256);
                slot=&compositions_[std::hash<std::u32string_view>{}(suffix)%compositions_.size()];
            }
            composition.assign(suffix,slot);
        } catch (const std::bad_alloc&) {
            if (!sized) throw;
            print(codepoint);
            for (auto cp : suffix) print(cp);
            return;
        }
    }
    if (wrap_pending_) {
        if (auto_wrap_) {
            const bool partial = left_ || right_ + 1 != columns_;
            cursor_column_ = left_;
            linefeed(partial ? 0 : columns_);
        }
        wrap_pending_ = false;
    }

    if (cursor_column_ >= columns_) cursor_column_ = static_cast<uint16_t>(columns_ - 1);
    int limit = line_limit();
    if (cursor_column_ + width > limit) {
        if (auto_wrap_ && right_ - left_ + 1 >= width) {
            auto used = left_ || right_ + 1 != columns_ ? 0 : cursor_column_;
            cursor_column_ = left_;
            linefeed(used);
            limit = line_limit();
        } else width = limit - cursor_column_;
    }

    if (insert_mode_) insert_chars(width);
    // The assignment below replaces a complete single-cell glyph. Only
    // multi-cell glyphs need their other columns cleared before overwriting.
    for (int i=0;i<width;++i) {
        const auto& old = at(cursor_column_+i,cursor_row_);
        if (old.continuation || old.width > 1) clear_cell(cursor_column_+i,cursor_row_,true);
    }
    Cell& cell = at(cursor_column_, cursor_row_);
    write_head(cell,codepoint,static_cast<uint8_t>(width),sized);
    if (!suffix.empty()) cell.combining=std::move(composition);
    for (int i=1;i<width;++i) {
        Cell& continuation = at(static_cast<uint16_t>(cursor_column_ + i), cursor_row_);
        replace_text(continuation,Cell{});
        continuation.continuation = true;
        continuation.background = background_;
        continuation.foreground = foreground_;
        continuation.link = link_;
        continuation.protected_cell = protected_;
        continuation.attributes = attributes_;
        continuation.underline_color = underline_color_;
    }
    last_printed_ = codepoint;

    const int next = static_cast<int>(cursor_column_) + width;
    if (next >= limit) {
        wrap_pending_ = true;
        cursor_column_ = static_cast<uint16_t>(limit - 1);
    } else {
        cursor_column_ = static_cast<uint16_t>(next);
    }
}

void Terminal::linefeed(uint16_t wrapped)
{
    wrap_pending_ = false;
    wraps_[cursor_row_] = wrapped;
    if (cursor_row_ == scroll_bottom_) {
        if (in_columns()) scroll_up(1);
    } else if (cursor_row_ + 1 < rows_) {
        ++cursor_row_;
    }
}

void Terminal::reverse_index()
{
    wrap_pending_ = false;
    if (cursor_row_ == scroll_top_) {
        if (in_columns()) scroll_down(1);
    } else if (cursor_row_ > 0) {
        --cursor_row_;
    }
}

void Terminal::shift_wraps(int first, int count, bool down)
{
    auto& mark = commands_[alternate_].row;
    const int history = static_cast<int>(scrollback_line_count());
    if (mark >= history+first && mark <= history+scroll_bottom_) {
        mark += down ? count : -count;
        if (mark < history+first || mark > history+scroll_bottom_) mark = -1;
    }
    auto p = prompts_.begin() + first, limit = prompts_.begin() + scroll_bottom_ + 1;
    if (down) {
        std::move_backward(p, limit-count, limit);
        std::fill_n(p, count, 0);
    } else {
        std::move(p+count, limit, p);
        std::fill(limit-count, limit, 0);
    }
    auto start = wraps_.begin() + first, end = wraps_.begin() + scroll_bottom_ + 1;
    if (first) wraps_[first - 1] = 0;
    if (down) {
        std::move_backward(start, end - count, end);
        std::fill_n(start, count, 0);
        wraps_[scroll_bottom_] = 0;
    } else {
        std::move(start + count, end, start);
        std::fill(end - count, end, 0);
    }
}

// A partial-width scroll leaves the surrounding columns in place. It cannot
// transfer a whole row into history or retain a full-width soft wrap.
void Terminal::scroll_columns(int first, int lines, bool down)
{
    for (int y = first; y <= scroll_bottom_; ++y) {
        if (at(left_,y).continuation) clear_cell(left_,y);
        if (right_+1 < columns_ && at(right_+1,y).continuation) clear_cell(right_+1,y);
        wraps_[y] = 0;
    }
    for (int i = first; i <= scroll_bottom_; ++i) {
        const int y = down ? scroll_bottom_ - (i-first) : i;
        const int source = down ? y-lines : y+lines;
        for (int x = left_; x <= right_; ++x)
            at(x,y) = source < first || source > scroll_bottom_ ? blank() : std::move(at(x,source));
    }
}

static void blank_cells(Cell *dst, size_t count, const Cell& empty)
{
    for (size_t i = 0; i < count; ++i) {
        if (dst[i].has_extras()) dst[i] = empty;
        else static_cast<CellText&>(dst[i]) = empty;
    }
}

const Cell& Terminal::HistoryRow::operator[](size_t index) const
{
    if (ascii.empty()) return cells[index];
    // Stable references for selection, search and reflow, without expanding a row.
    static const auto plain = [] {
        std::array<Cell,128> table{};
        for (size_t i=0; i<table.size(); ++i) table[i].character = i;
        return table;
    }();
    return plain[static_cast<unsigned char>(ascii[index])];
}

static bool pack_ascii(const Cell *cells, size_t count, char *out)
{
    for (size_t i=0; i<count; ++i) {
        const Cell& c = cells[i];
        if (c.character > 127 || c.width != 1 || c.continuation || c.sized ||
            c.foreground != kColorDefault || c.background != kColorDefault ||
            c.underline_color != kColorDefault || c.attributes || c.protected_cell ||
            c.has_extras()) return false;
        out[i] = static_cast<char>(c.character);
    }
    return true;
}

void Terminal::scroll_up(int lines)
{
    if (lines <= 0) return;
    if (left_ || right_+1 != columns_) return scroll_columns(scroll_top_, std::min<int>(lines,rows_), false);
    const int region_rows = static_cast<int>(scroll_bottom_) - static_cast<int>(scroll_top_) + 1;
    lines = std::min(lines, region_rows);
    const size_t stride = columns_;
    const size_t region_begin = static_cast<size_t>(scroll_top_) * stride;
    const size_t region_end = (static_cast<size_t>(scroll_bottom_) + 1) * stride;
    const bool full_region = scroll_top_ == 0 && scroll_bottom_ == rows_ - 1;

    if (!full_region) linearize_rows();
    const int previous_start = commands_[0].row;
    const auto previous_evicted = evicted_;
    bool packed_single_row = false;
    if (full_region && !alternate_) {
        if (!history_limit_) evicted_ += lines;
        for (int row = 0; history_limit_ && row < lines; ++row) {
            const auto first =
                cells_.begin() + static_cast<std::ptrdiff_t>(row_offset(row));
            auto end = first + stride;
            // Keep wrapped widths and styled blanks, but avoid allocating a
            // full grid row for every short line in a large history.
            while (!wraps_[row] && end != first) {
                const auto& c = *(end - 1);
                if (c.character || c.continuation || c.background != kColorDefault ||
                    c.foreground != kColorDefault || c.attributes || c.protected_cell ||
                    c.link || c.tile || !c.combining.empty() || c.underline_color != kColorDefault) break;
                --end;
            }
            // Only reuse equal lengths: short lines should not keep wide buffers.
            // Grow the deque before transferring any live cell contents.
            const size_t count = static_cast<size_t>(end - first);
            char packed[kMaxColumns];
            if (count && count <= sizeof packed && pack_ascii(&*first, count, packed)) {
                packed_single_row = lines == 1;
                if (scrollback_.size() == history_limit_ && scrollback_.front().ascii.size() == count) {
                    auto& line = scrollback_.emplace_back();
                    line.ascii.swap(scrollback_.front().ascii);
                    std::copy_n(packed, count, line.ascii.begin());
                } else {
                    scrollback_.push_back({{}, 0, false, std::string(packed, count)});
                }
                scrollback_.back().wrapped = wraps_[row];
                scrollback_.back().prompt = prompts_[row] != 0;
            } else if (scrollback_.size() == history_limit_ &&
                scrollback_.front().cells.size() == count) {
                auto& line = scrollback_.emplace_back();
                line.cells.swap(scrollback_.front().cells);
                // Moving a suffix now releases the old shared contents.
                auto dst = line.cells.begin();
                for (auto src = first; src != end; ++src, ++dst) {
                    if (src->has_extras() || dst->has_extras()) *dst = std::move(*src);
                    else static_cast<CellText&>(*dst) = *src;
                }
                line.wrapped = wraps_[row];
                line.prompt = prompts_[row] != 0;
            } else {
                scrollback_.push_back({std::vector<Cell>(first, end), wraps_[row], prompts_[row]!=0});
            }
            if (scrollback_.size() > history_limit_) {
                ++evicted_;
                scrollback_.pop_front();
            }
        }
    }

    shift_wraps(scroll_top_, lines, false);
    if (full_region && !alternate_ && previous_start >= 0) {
        const int dropped = static_cast<int>(evicted_-previous_evicted);
        commands_[0].row = std::max(-1,previous_start-dropped);
    }
    if (full_region) {
        // Reuse only the outgoing rows, without moving every surviving Cell.
        const auto empty = blank();
        for (int row = 0; row < lines; ++row) {
            const size_t begin = row_offset(row);
            // Both the packed prefix and the trimmed suffix have already
            // been checked for links, tiles and combining marks.
            if (packed_single_row) {
                Cell *dst = cells_.data() + begin;
                for (size_t i=0; i<stride; ++i) static_cast<CellText&>(dst[i]) = empty;
            } else {
                blank_cells(cells_.data() + begin, stride, empty);
            }
        }
        first_row_ = static_cast<uint16_t>((first_row_ + lines) % rows_);
        return;
    }
    if (lines >= region_rows) {
        for (size_t index = region_begin; index < region_end; ++index) cells_[index] = blank();
    } else {
        std::move(cells_.begin() + static_cast<std::ptrdiff_t>(region_begin + lines * stride),
                  cells_.begin() + static_cast<std::ptrdiff_t>(region_end),
                  cells_.begin() + static_cast<std::ptrdiff_t>(region_begin));
        for (size_t index = region_end - static_cast<size_t>(lines) * stride; index < region_end;
             ++index)
            cells_[index] = blank();
    }
}

void Terminal::scroll_down(int lines)
{
    linearize_rows();
    if (lines <= 0) return;
    if (left_ || right_+1 != columns_) return scroll_columns(scroll_top_, std::min<int>(lines,rows_), true);
    const int region_rows = static_cast<int>(scroll_bottom_) - static_cast<int>(scroll_top_) + 1;
    lines = std::min(lines, region_rows);
    const size_t stride = columns_;
    const size_t region_begin = static_cast<size_t>(scroll_top_) * stride;
    const size_t region_end = (static_cast<size_t>(scroll_bottom_) + 1) * stride;

    shift_wraps(scroll_top_, lines, true);
    if (lines >= region_rows) {
        for (size_t index = region_begin; index < region_end; ++index) cells_[index] = blank();
    } else {
        std::move_backward(cells_.begin() + static_cast<std::ptrdiff_t>(region_begin),
                           cells_.begin() + static_cast<std::ptrdiff_t>(region_end - lines * stride),
                           cells_.begin() + static_cast<std::ptrdiff_t>(region_end));
        for (size_t index = region_begin; index < region_begin + static_cast<size_t>(lines) * stride;
             ++index)
            cells_[index] = blank();
    }
}

void Terminal::selective_erase(bool line, int mode)
{
    if (mode < 0 || mode > 2) return;
    const size_t cursor = static_cast<size_t>(cursor_row_) * columns_ + cursor_column_;
    const size_t start = line ? cursor - cursor_column_ : 0;
    const size_t end = line ? start + columns_ : cells_.size();
    for (size_t i = mode == 0 ? cursor : start; i < (mode == 1 ? cursor + 1 : end); ++i) {
        if (!at(i % columns_, i / columns_).protected_cell) clear_cell(i % columns_, i / columns_);
    }
}

void Terminal::erase_in_display(int mode)
{
    if (mode == 3) {
        if (!alternate_) {
            commands_[0].row = std::max(-1,commands_[0].row-static_cast<int>(scrollback_.size()));
            evicted_ += scrollback_.size();
            scrollback_.clear();
        }
        return;
    }
    if (mode < 0 || mode > 2) return;
    if (mode == 0) std::fill(prompts_.begin()+cursor_row_+(cursor_column_!=0), prompts_.end(), 0);
    else if (mode == 1) std::fill_n(prompts_.begin(), cursor_row_+(cursor_column_+1==columns_), 0);
    else std::fill(prompts_.begin(), prompts_.end(), 0);
    if (mode == 0) std::fill(wraps_.begin() + cursor_row_, wraps_.end(), 0);
    else if (mode == 1) std::fill_n(wraps_.begin(), cursor_row_ + (cursor_column_ + 1 == columns_), 0);
    else std::fill(wraps_.begin(), wraps_.end(), 0);
    if (mode == 0) {
        for (uint16_t column = cursor_column_; column < columns_; ++column) at(column, cursor_row_) = blank();
        for (uint16_t row = static_cast<uint16_t>(cursor_row_ + 1); row < rows_; ++row)
            for (uint16_t column = 0; column < columns_; ++column) at(column, row) = blank();
    } else if (mode == 1) {
        for (uint16_t row = 0; row < cursor_row_; ++row)
            for (uint16_t column = 0; column < columns_; ++column) at(column, row) = blank();
        for (uint16_t column = 0; column <= cursor_column_ && column < columns_; ++column)
            at(column, cursor_row_) = blank();
    } else {
        for (auto& cell : cells_) cell = blank();
    }
    wrap_pending_ = false;
}

void Terminal::erase_in_line(int mode)
{
    if (mode==2 || (mode==0 && !cursor_column_) || (mode==1 && cursor_column_+1==columns_))
        prompts_[cursor_row_] = 0;
    if (mode != 1 || cursor_column_ + 1 == columns_) wraps_[cursor_row_] = 0;
    if (mode == 0) {
        for (uint16_t column = cursor_column_; column < columns_; ++column) at(column, cursor_row_) = blank();
    } else if (mode == 1) {
        for (uint16_t column = 0; column <= cursor_column_ && column < columns_; ++column)
            at(column, cursor_row_) = blank();
    } else {
        for (uint16_t column = 0; column < columns_; ++column) at(column, cursor_row_) = blank();
    }
    wrap_pending_ = false;
}

void Terminal::insert_lines(int count)
{
    linearize_rows();
    if (count<=0 || cursor_row_<scroll_top_ || cursor_row_>scroll_bottom_ || !in_columns()) return;
    cursor_column_=left_;
    wrap_pending_=false;
    if (left_ || right_+1 != columns_) return scroll_columns(cursor_row_,std::min<int>(count,rows_),true);
    count = std::min<int>(count, static_cast<int>(scroll_bottom_) - cursor_row_ + 1);
    const size_t stride = columns_;
    const size_t first = static_cast<size_t>(cursor_row_) * stride;
    const size_t region_end = (static_cast<size_t>(scroll_bottom_) + 1) * stride;
    shift_wraps(cursor_row_, count, true);
    std::move_backward(cells_.begin() + static_cast<std::ptrdiff_t>(first),
                       cells_.begin() + static_cast<std::ptrdiff_t>(region_end - count * stride),
                       cells_.begin() + static_cast<std::ptrdiff_t>(region_end));
    for (size_t index = first; index < first + static_cast<size_t>(count) * stride; ++index)
        cells_[index] = blank();
}

void Terminal::delete_lines(int count)
{
    linearize_rows();
    if (count<=0 || cursor_row_<scroll_top_ || cursor_row_>scroll_bottom_ || !in_columns()) return;
    cursor_column_=left_;
    wrap_pending_=false;
    if (left_ || right_+1 != columns_) return scroll_columns(cursor_row_,std::min<int>(count,rows_),false);
    count = std::min<int>(count, static_cast<int>(scroll_bottom_) - cursor_row_ + 1);
    const size_t stride = columns_;
    const size_t first = static_cast<size_t>(cursor_row_) * stride;
    const size_t region_end = (static_cast<size_t>(scroll_bottom_) + 1) * stride;
    shift_wraps(cursor_row_, count, false);
    std::move(cells_.begin() + static_cast<std::ptrdiff_t>(first + count * stride),
              cells_.begin() + static_cast<std::ptrdiff_t>(region_end),
              cells_.begin() + static_cast<std::ptrdiff_t>(first));
    for (size_t index = region_end - static_cast<size_t>(count) * stride; index < region_end;
         ++index)
        cells_[index] = blank();
}

void Terminal::insert_chars(int count)
{
    if (count <= 0) return;
    if (!in_columns()) return;
    const int end = right_ + 1;
    count = std::min<int>(count, end - cursor_column_);
    if (end < columns_ && at(end,cursor_row_).continuation) clear_cell(end,cursor_row_);
    if (at(cursor_column_,cursor_row_).continuation) clear_cell(cursor_column_,cursor_row_);
    if (at(end-count,cursor_row_).continuation) clear_cell(end-count,cursor_row_);
    for (uint16_t column = right_; column >= cursor_column_ + count;
         --column)
        at(column, cursor_row_) = at(static_cast<uint16_t>(column - count), cursor_row_);
    for (uint16_t column = cursor_column_; column < cursor_column_ + count; ++column)
        at(column, cursor_row_) = blank();
}

void Terminal::delete_chars(int count)
{
    if (count <= 0) return;
    if (!in_columns()) return;
    const int end = right_ + 1;
    count = std::min<int>(count, end - cursor_column_);
    if (end < columns_ && at(end,cursor_row_).continuation) clear_cell(end,cursor_row_);
    if (at(cursor_column_,cursor_row_).continuation) clear_cell(cursor_column_,cursor_row_);
    if (cursor_column_+count<end && at(cursor_column_+count,cursor_row_).continuation)
        clear_cell(cursor_column_+count,cursor_row_);
    for (uint16_t column = cursor_column_; column + count < end; ++column)
        at(column, cursor_row_) = at(static_cast<uint16_t>(column + count), cursor_row_);
    for (uint16_t column = static_cast<uint16_t>(end - count); column < end; ++column)
        at(column, cursor_row_) = blank();
}

void Terminal::erase_chars(int count)
{
    if (count <= 0) return;
    const int end = std::min<int>(columns_, cursor_column_ + count);
    for (int column = cursor_column_; column < end; ++column)
        clear_cell(static_cast<uint16_t>(column), cursor_row_);
}

void Terminal::apply_sgr()
{
    if (params_.empty()) {
        foreground_ = kColorDefault;
        underline_color_ = kColorDefault;
        background_ = kColorDefault;
        attributes_ = 0;
        return;
    }

    for (size_t index = 0; index < params_.size(); ++index) {
        const int value = params_[index] < 0 ? 0 : params_[index];
        size_t end=index;
        while (end+1<params_.size() && (colon_after_ & (1u<<end))) ++end;
        if (end!=index) {
            const size_t first=index;
            index=end;
            if (value==4 && end==first+1) {
                int kind=params_[end];
                if (kind>=0 && kind<=5) {
                    attributes_ &= ~(kAttrUnderline | kUnderlineKind);
                    if (kind) attributes_ |= kAttrUnderline | ((kind-1)<<9);
                }
            } else if (value==38 || value==48 || value==58) {
                auto& color=value==38 ? foreground_ : value==48 ? background_ : underline_color_;
                auto byte=[](int n) { return n>=0 && n<=255; };
                if (params_[first+1]==5 && end==first+2 && byte(params_[end]))
                    color=palette_color(params_[end]);
                if (params_[first+1]==2 && (end==first+4 || (end==first+5 && params_[first+2]<=0)) &&
                    byte(params_[end-2]) && byte(params_[end-1]) && byte(params_[end]))
                    color=rgb_color(params_[end-2],params_[end-1],params_[end]);
            }
            continue;
        }
        if (value == 0) {
            foreground_ = kColorDefault;
            underline_color_ = kColorDefault;
            background_ = kColorDefault;
            attributes_ = 0;
        } else if (value == 1) {
            attributes_ |= kAttrBold;
        } else if (value == 2) {
            attributes_ |= kAttrDim;
        } else if (value == 3) {
            attributes_ |= kAttrItalic;
        } else if (value == 4 || value == 21) {
            attributes_ = (attributes_ & ~kUnderlineKind) | kAttrUnderline | (value==21 ? 1u<<9 : 0);
        } else if (value==53) {
            attributes_ |= kAttrOverline;
        } else if (value==55) {
            attributes_ &= ~kAttrOverline;
        } else if (value == 5 || value == 6) {
            attributes_ |= kAttrBlink;
        } else if (value == 25) {
            attributes_ &= static_cast<uint16_t>(~kAttrBlink);
        } else if (value == 7) {
            attributes_ |= kAttrInverse;
        } else if (value == 8) {
            attributes_ |= kAttrHidden;
        } else if (value == 9) {
            attributes_ |= kAttrStrike;
        } else if (value == 29) {
            attributes_ &= static_cast<uint16_t>(~kAttrStrike);
        } else if (value == 22) {
            attributes_ &= static_cast<uint16_t>(~(kAttrBold | kAttrDim));
        } else if (value == 23) {
            attributes_ &= static_cast<uint16_t>(~kAttrItalic);
        } else if (value == 24) {
            attributes_ &= static_cast<uint16_t>(~(kAttrUnderline | kUnderlineKind));
        } else if (value == 27) {
            attributes_ &= static_cast<uint16_t>(~kAttrInverse);
        } else if (value == 28) {
            attributes_ &= static_cast<uint16_t>(~kAttrHidden);
        } else if (value >= 30 && value <= 37) {
            foreground_ = palette_color(value - 30);
        } else if (value == 39) {
            foreground_ = kColorDefault;
        } else if (value >= 40 && value <= 47) {
            background_ = palette_color(value - 40);
        } else if (value == 49) {
            background_ = kColorDefault;
        } else if (value >= 90 && value <= 97) {
            foreground_ = palette_color(8 + value - 90);
        } else if (value >= 100 && value <= 107) {
            background_ = palette_color(8 + value - 100);
        } else if (value == 59) {
            underline_color_ = kColorDefault;
        } else if (value == 38 || value == 48 || value == 58) {
            auto& color = value == 38 ? foreground_ : value == 48 ? background_ : underline_color_;
            if (index + 1 < params_.size()) {
                const int mode = params_[index + 1];
                if (mode == 5 && index + 2 < params_.size()) {
                    const int palette = params_[index + 2];
                    index += 2;
                    color = palette_color(palette);
                } else if (mode == 2 && index + 4 < params_.size()) {
                    const int red = params_[index + 2];
                    const int green = params_[index + 3];
                    const int blue = params_[index + 4];
                    index += 4;
                    color = rgb_color(red, green, blue);
                }
            }
        }
    }
}

int Terminal::private_status(int mode) const
{
    bool active;
    switch (mode) {
    case 1: active = application_cursor_; break;
    case 5: active = reverse_video_; break;
    case 6: active = origin_mode_; break;
    case 7: active = auto_wrap_; break;
    case 12: active = blink_mode_; break;
    case 25: active = cursor_visible_; break;
    case 45: active = reverse_wrap_; break;
    case 66: active = application_keypad_; break;
    case 67: active = backspace_bs_; break;
    case 69: active = horizontal_margins_; break;
    case 1034: active = meta_high_bit_; break;
    case 1035: active = num_lock_override_; break;
    case 1036: active = meta_escape_; break;
    case 47: case 1047: case 1049: active = alternate_; break;
    case 1000: active = mouse_mode_ == 1; break;
    case 1001: return 4; // Highlight tracking is permanently reset.
    case 1002: active = mouse_mode_ == 2; break;
    case 1003: active = mouse_mode_ == 3; break;
    case 1007: active = alternate_scroll_; break;
    case 9: active = mouse_mode_ == 4; break;
    case 1005: case 1006: case 1015: case 1016: active = mouse_format_ == mode; break;
    case 2048: active = report_size_; break;
    case 80: active=display_image_; break;
    case 1070: active=private_colors_; break;
    case 8452: active=right_image_; break;
    case 1042: active = bell_enabled_; break;
    case 1004: active = report_focus_; break;
    case 2004: active = bracketed_paste_; break;
    case 2031: active = report_theme_; break;
    case 2033: active = report_visibility_; break;
    case 2026: active = render_delay() != 0; break;
    case 2027: active = grapheme_; break;
    case 737769: active = ime_enabled_; break;
    default: return 0;
    }
    return active ? 1 : 2;
}

void Terminal::set_private_mode(int mode, bool enabled)
{
    switch (mode) {
    case 1: application_cursor_ = enabled; break;
    case 5: reverse_video_ = enabled; break;
    case 6:
        origin_mode_ = enabled;
        cursor_column_ = absolute_column(0);
        cursor_row_ = enabled ? scroll_top_ : 0;
        wrap_pending_ = false;
        break;
    case 7:
        auto_wrap_ = enabled;
        wrap_pending_ = false;
        break;
    case 12: blink_mode_ = enabled; break;
    case 25: cursor_visible_ = enabled; break;
    case 45: reverse_wrap_ = enabled; break;
    case 66: application_keypad_ = enabled; break;
    case 67: backspace_bs_ = enabled; break;
    case 69:
        horizontal_margins_ = enabled;
        if (!enabled) {
            left_ = 0;
            right_ = columns_ - 1;
        }
        break;
    case 1034: meta_high_bit_ = enabled; break;
    case 1035: num_lock_override_ = enabled; break;
    case 1036: meta_escape_ = enabled; break;
    case 47: case 1047: case 1049: {
        if (alternate_ == enabled) return;
        const auto col = cursor_column_, row = cursor_row_;
        if (enabled) enter_alternate_screen();
        else leave_alternate_screen();
        if (mode != 1049) {
            cursor_column_ = col;
            cursor_row_ = row;
        }
        break;
    }
    case 1048:
        if (enabled) save_cursor();
        else restore_cursor();
        break;
    case 9: case 1000: case 1002: case 1003: {
        const uint8_t tracking = mode == 9 ? 4 : mode == 1000 ? 1 : mode == 1002 ? 2 : 3;
        if (enabled) mouse_mode_ = tracking;
        else if (mouse_mode_ == tracking) mouse_mode_ = 0;
        break;
    }
    case 1007: alternate_scroll_ = enabled; break;
    case 1005: case 1006: case 1015: case 1016:
        if (enabled) mouse_format_ = mode;
        else if (mouse_format_ == mode) mouse_format_ = 0;
        break;
    case 2048:
        report_size_ = enabled;
        if (enabled) size_reply(48);
        break;
    case 80: display_image_=enabled; break;
    case 1070: private_colors_=enabled; break;
    case 8452: right_image_=enabled; break;
    case 1042: bell_enabled_ = enabled; break;
    case 1004:
        report_focus_ = enabled;
        if (enabled) focus(focused_);
        break;
    case 2004: bracketed_paste_ = enabled; break;
    case 2031: report_theme_ = enabled; break;
    case 2033:
        report_visibility_=enabled;
        if (enabled) report_visibility();
        break;
    case 2026:
        render_deadline_ = enabled ? std::chrono::steady_clock::now() + std::chrono::seconds(1)
                                   : std::chrono::steady_clock::time_point{};
        break;
    case 2027: grapheme_ = enabled; join_next_ = false; break;
    case 737769: ime_enabled_ = enabled; break;
    }
}

void Terminal::save_cursor()
{
    saved_[alternate_] = {cursor_column_, cursor_row_, foreground_, background_, attributes_, underline_color_, charsets_};
}

void Terminal::restore_cursor()
{
    const auto& cursor = saved_[alternate_];
    cursor_column_ = std::min(cursor.column, static_cast<uint16_t>(columns_ - 1));
    cursor_row_ = std::min(cursor.row, static_cast<uint16_t>(rows_ - 1));
    foreground_ = cursor.foreground;
    background_ = cursor.background;
    attributes_ = cursor.attributes;
    underline_color_ = cursor.underline_color;
    charsets_=cursor.charsets;
    wrap_pending_ = false;
}

uint32_t Terminal::render_delay() const
{
    using namespace std::chrono;
    if (render_deadline_ == steady_clock::time_point{}) return 0;
    const auto now = steady_clock::now();
    if (now >= render_deadline_) return 0;
    return static_cast<uint32_t>(ceil<milliseconds>(render_deadline_ - now).count());
}

void Terminal::commit_size(uint16_t width, uint16_t height, bool grid_changed)
{
    if (width && height) {
        grid_changed |= width != cell_width_ || height != cell_height_;
        cell_width_ = width;
        cell_height_ = height;
    }
    if (grid_changed) {
        render_deadline_ = {};
        if (report_size_) size_reply(48);
    }
}

void Terminal::size_reply(int query, int option)
{
    if (option && !(option==2 && (query==13 || query==14))) return;
    const auto& p = window_pixels_;
    const unsigned w = cell_width_, h = cell_height_, cols = columns_, rows = rows_;
    char bytes[64];
    switch (query) {
    case 11: respond(visible_ ? "\033[1t" : "\033[2t"); return;
    case 13: respond("\033[3;0;0t"); return; // Never disclose desktop coordinates.
    case 14:
        if (option==2 && p.client_width && p.client_height)
            std::snprintf(bytes,sizeof bytes,"\033[4;%u;%ut",p.client_height,p.client_width);
        else std::snprintf(bytes,sizeof bytes,"\033[4;%u;%ut",rows*h,cols*w);
        break;
    case 15: std::snprintf(bytes,sizeof bytes,"\033[5;%u;%ut",p.monitor_height,p.monitor_width); break;
    case 16: std::snprintf(bytes,sizeof bytes,"\033[6;%u;%ut",h,w); break;
    case 18: std::snprintf(bytes,sizeof bytes,"\033[8;%u;%ut",rows,cols); break;
    case 19:
        std::snprintf(bytes,sizeof bytes,"\033[9;%u;%ut",p.monitor_height/std::max(1u,h),
                      p.monitor_width/std::max(1u,w));
        break;
    case 48: std::snprintf(bytes,sizeof bytes,"\033[48;%u;%u;%u;%ut",rows,cols,rows*h,cols*w); break;
    default: return;
    }
    respond(bytes);
}

void Terminal::respond(std::string_view text)
{
    if (respond_) respond_(text);
}

const Cell& Terminal::document_cell(int row, int column) const
{
    static const Cell empty{};
    int history = static_cast<int>(scrollback_line_count());
    if (row < 0 || column < 0 || column >= columns_ || row >= history + rows_) return empty;
    if (row < history) {
        const auto& line = scrollback_[row];
        return static_cast<size_t>(column) < line.size() ? line[column] : empty;
    }
    return cells_[row_offset(row - history) + column];
}

Snapshot Terminal::snapshot(int scroll_offset) const
{
    Snapshot result;
    result.columns = columns_;
    result.rows = rows_;
    result.cells.assign(static_cast<size_t>(columns_) * rows_, Cell{});
    const int history = static_cast<int>(scrollback_line_count());
    const int offset = std::clamp(scroll_offset, 0, history);
    const int first_row = history - offset;
    for (int row = 0; row < rows_; ++row) {
        const int absolute = first_row + row;
        for (int column = 0; column < columns_; ++column) {
            result.cells[static_cast<size_t>(row) * columns_ + column] = document_cell(absolute, column);
        }
    }
    result.cursor_column = cursor_column_;
    result.cursor_row = cursor_row_;
    result.cursor_visible = offset == 0 ? cursor_visible_ : false;
    return result;
}

int Terminal::prompt_offset(int offset, int direction) const
{
    const int history = static_cast<int>(scrollback_line_count());
    offset = std::clamp(offset, 0, history);
    if (!direction || alternate_) return offset;
    const int step = direction < 0 ? -1 : 1;
    for (int row = history-offset+step; row >= 0 && row < history; row += step)
        if (scrollback_[row].prompt) return history-row;
    return step > 0 ? 0 : offset;
}

uint16_t Terminal::document_wrap(int row) const
{
    const int history = static_cast<int>(scrollback_line_count());
    if (row < history) return scrollback_[row].wrapped;
    return wraps_[row - history];
}

std::string Terminal::selection_text(int start_row, int start_column, int end_row,
                                     int end_column, bool block, bool pad) const
{
    const int history = static_cast<int>(scrollback_line_count());
    const int total_rows = history + rows_;
    int first_row = std::clamp(start_row, 0, total_rows - 1);
    int first_column = std::clamp(start_column, 0, columns_ - 1);
    int last_row = std::clamp(end_row, 0, total_rows - 1);
    int last_column = std::clamp(end_column, 0, columns_ - 1);
    if (block) {
        if (first_row > last_row) std::swap(first_row, last_row);
        if (first_column > last_column) std::swap(first_column, last_column);
    } else if (first_row > last_row || (first_row == last_row && first_column > last_column)) {
        std::swap(first_row, last_row);
        std::swap(first_column, last_column);
    }

    std::string result;
    for (int row = first_row; row <= last_row; ++row) {
        int begin = block || row == first_row ? first_column : 0;
        while (begin && document_cell(row, begin).continuation) --begin;
        const int wrap = document_wrap(row);
        int end = block || row == last_row ? last_column : columns_ - 1;
        if (wrap) end = std::min(end, wrap - 1);
        else if (!pad) while (end >= begin && !document_cell(row, end).character &&
                    !document_cell(row, end).continuation) --end;
        for (int column = begin; column <= end; ++column) {
            const Cell& cell = document_cell(row, column);
            if (cell.continuation) continue;
            append_utf8(result, cell.character == 0 ? U' ' : cell.character);
            for (const char32_t combining : cell.combining) append_utf8(result, combining);
        }
        if (row != last_row && (block || !wrap)) result.push_back('\n');
    }
    return result;
}

std::string Terminal::text(int offset) const
{
    if (offset==-1 && scrollback_line_count()) {
        auto history=scrollback_text();
        auto visible=text(0);
        if (!visible.empty() && !scrollback_.back().wrapped) history.push_back('\n');
        history+=visible;
        return history;
    }
    std::vector<std::string> rows;
    rows.reserve(rows_);
    int last_content_row = -1;

    const int history = static_cast<int>(scrollback_line_count());
    const int top = history - std::clamp(offset, 0, history);
    for (uint16_t row = 0; row < rows_; ++row) {
        const int absolute = top + row;
        const auto wrap = document_wrap(absolute);
        std::string line = absolute < history
            ? line_text(scrollback_[absolute], wrap ? wrap : scrollback_[absolute].size(), !wrap)
            : line_text(cells_.data() + row_offset(absolute - history), wrap ? wrap : columns_, !wrap);
        if (!line.empty()) last_content_row = static_cast<int>(row);
        rows.push_back(std::move(line));
    }

    if (last_content_row < 0) return {};

    std::string result;
    for (int row = 0; row <= last_content_row; ++row) {
        result += rows[static_cast<size_t>(row)];
        if (row != last_content_row && !document_wrap(top + row)) result.push_back('\n');
    }
    return result;
}

std::string Terminal::scrollback_text() const
{
    std::string result;
    for (size_t index = 0; index < scrollback_line_count(); ++index) {
        if (index && !scrollback_[index - 1].wrapped) result.push_back('\n');
        const auto& row = scrollback_[index];
        result += line_text(row, row.wrapped ? row.wrapped : row.size(), !row.wrapped);
    }
    return result;
}

} // namespace termole
