#pragma once
#include "core/notice_icon.h"
#include "core/sixel.h"
#include "core/sixel_tile.h"

#include <cstdint>
#include <chrono>
#include <array>
#include <termole/core.h>
#include "core/tray_queue.h"
#include <deque>
#include <map>
#include <memory>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace termole {

inline constexpr uint32_t kColorDefault = 0xFFFFFFFFu;
inline constexpr uint32_t kDefaultForeground = 0x00CCCCCCu;
inline constexpr uint32_t kDefaultBackground = 0x000C0C0Cu;

// Literal RGB uses the low 24 bits. Keep indexed color identity until paint.
inline constexpr uint32_t kIndexedColor = 0x01000000u;
inline constexpr uint16_t color_slot(uint32_t color)
{
    return (color & 0xffffff00u) == kIndexedColor ? (color & 255u) + 1 : 0;
}
uint32_t color_rgb(uint32_t color);

enum CellAttribute : uint16_t {
    kAttrBold = 1u << 0,
    kAttrUnderline = 1u << 1,
    kAttrInverse = 1u << 2,
    kAttrDim = 1u << 3,
    kAttrItalic = 1u << 4,
    kAttrHidden = 1u << 5,
    kAttrStrike = 1u << 6,
    kAttrBlink = 1u << 7,
    kAttrOverline = 1u << 8,
    kUnderlineKind = 7u << 9, // style minus one, if underlined
};

struct Hyperlink {
    std::string id, uri;
};

// Keep short marks inline. Longer suffixes are immutable and can be shared
// by different cell widths, history rows and snapshots on other threads.
class CellSuffix {
    std::shared_ptr<const std::u32string> text_;
    char32_t marks_[3]{};
    uint8_t count_=0;
public:
    operator std::u32string_view() const noexcept {
        if (text_) return *text_;
        return {marks_,count_};
    }
    bool operator==(std::u32string_view s) const noexcept { return std::u32string_view(*this)==s; }
    const char32_t *begin() const noexcept { return text_ ? text_->data() : marks_; }
    const char32_t *end() const noexcept { return begin()+size(); }
    size_t size() const noexcept { return text_ ? text_->size() : count_; }
    size_t capacity() const noexcept { return text_ ? text_->capacity() : std::size(marks_); }
    bool empty() const noexcept { return !count_ && !text_; }
    char32_t back() const noexcept { return end()[-1]; }
    char32_t operator[](size_t i) const noexcept { return begin()[i]; }
    void clear() noexcept { text_.reset(); count_=0; }
    void push_back(char32_t cp) {
        if (!text_ && count_<std::size(marks_)) marks_[count_++]=cp;
        else {
            auto next=std::make_shared<std::u32string>(begin(),end());
            next->push_back(cp);
            text_=std::move(next);
            count_=0;
        }
    }
    void assign(std::u32string_view s,std::weak_ptr<const std::u32string> *slot);
};

struct CellText {
    char32_t character = 0; // An untouched cell differs from a printed space.
    uint32_t foreground = kColorDefault;
    uint32_t background = kColorDefault;
    uint16_t attributes = 0;
    uint8_t width = 1;
    bool continuation = false;
    bool protected_cell = false;
    bool sized = false;
    uint32_t underline_color = kColorDefault;
};

struct Cell : CellText {
    std::shared_ptr<const Hyperlink> link;
    CellSuffix combining;
    std::shared_ptr<const SixelTile> tile;
    bool has_extras() const { return link || tile || !combining.empty(); }
};

struct Snapshot {
    uint16_t columns = 0;
    uint16_t rows = 0;
    std::vector<Cell> cells;
    uint16_t cursor_column = 0;
    uint16_t cursor_row = 0;
    bool cursor_visible = true;
    int first_document_row = 0;
    bool live_alternate_screen = false;
    bool has_selection = false;
    int16_t selection_start_row = 0;
    int16_t selection_start_column = 0;
    int16_t selection_end_row = 0;
    int16_t selection_end_column = 0;
};

class Terminal {
public:
    bool set_terminfo_name(std::string_view name) {
        if (name.size()>128) return false;
        terminfo_name_=name;
        return true;
    }
    Terminal(uint16_t columns, uint16_t rows, uint32_t history_limit = 1000);

    bool alternate_screen() const noexcept { return alternate_; }
    int prompt_offset(int offset, int direction) const;
    uint16_t document_wrap(int row) const;
    [[nodiscard]] const Cell& document_cell(int row, int column) const;
    enum class ClipboardPolicy { Disabled, Copy, Paste, Enabled };
    struct ClipboardRequest {
        char target = 0, alternate = 0;
        bool bell = false, query = false;
        std::string text;
    };
    uint64_t clipboard_epoch() const { return clipboard_epoch_; }
    void clipboard_policy(ClipboardPolicy policy);
    std::vector<ClipboardRequest> take_clipboard();
    void reset();
    void resize(uint16_t columns, uint16_t rows, int* tracked_row = nullptr);
    void input(char32_t codepoint, bool malformed = false);
    // printable_end belongs to this feed only and survives wraps in the same buffer.
    size_t input_ascii(std::string_view bytes,const char *&printable_end);
    enum class WidthMethod { DoubleWidth, Max, Wcswidth };
    void width_method(WidthMethod method) { width_method_ = method; }
    void grapheme_default(bool enabled) {
        grapheme_default_ = grapheme_ = enabled;
        join_next_ = false;
    }

    void set_colors(termole_color_defaults colors);
    void set_default_alpha(float alpha) { default_alpha_=alpha; }
    termole_dynamic_colors dynamic_colors() const;
    const auto& palette_overrides() const { return palette_overrides_; }
    uint32_t resolve_palette(uint32_t color) const;
    [[nodiscard]] Snapshot snapshot(int scroll_offset = 0) const;
    [[nodiscard]] std::string text(int offset = 0) const;
    void use_tray(TrayQueue *queue) { tray_ = queue; }
    void active_notification(const termole_notification* message);
    void reset_shell_events(bool enable) {
        shell_enabled_ = enable;
        shell_.count = shell_.used = shell_.script_ring = 0;
        shell_.script_start = shell_.notification_count;
    }
    bool take_app_id(char *id) {
        if (!app_id_pending_) return false;
        app_id_.copy(id,app_id_.size());
        id[app_id_.size()]=0;
        app_id_pending_=false;
        return true;
    }
    notice_icon *get_icon(unsigned index) const;
    void take_shell_events(termole_shell_batch& out) {
        delivered_icons_ = pending_icons_;
        pending_icons_.fill(0);
        if (shell_.count || shell_.ring || shell_.flash || shell_.reset || shell_.request_count) {
            out = shell_;
            shell_ = {};
        } else {
            out.count = out.used = out.ring = out.script_ring = out.flash = 0;
            out.notification_count = out.script_start = out.reset = 0;
            out.request_count = out.ids_used = out.reset_before[0] = 0;
        }
        out.pointer_shape = pointer_shape_;
    }
    [[nodiscard]] const std::string& directory_uri() const { return directory_uri_; }
    [[nodiscard]] const std::string& command_output() const { return commands_[alternate_].last; }
    [[nodiscard]] std::string scrollback_text() const;
    [[nodiscard]] std::string selection_text(int start_row, int start_column, int end_row,
                                             int end_column, bool block = false, bool pad = false) const;
    [[nodiscard]] uint64_t screen_generation() const noexcept { return generation_; }
    [[nodiscard]] uint64_t evicted_lines() const noexcept { return evicted_; }
    [[nodiscard]] size_t scrollback_line_count() const noexcept { return alternate_ ? 0 : scrollback_.size(); }
    [[nodiscard]] const std::wstring& title() const noexcept { return title_; }
    [[nodiscard]] uint16_t columns() const noexcept { return columns_; }
    [[nodiscard]] uint16_t rows() const noexcept { return rows_; }
    [[nodiscard]] uint8_t mouse_mode() const noexcept { return mouse_mode_; }
    [[nodiscard]] bool sgr_mouse() const noexcept { return mouse_format_ == 1006 || mouse_format_ == 1016; }
    int mouse_format() const noexcept { return mouse_format_; }
    void set_cursor_default(uint8_t code) { cursor_default_ = code <= 8 ? code : 0; }
    uint8_t cursor_code() const noexcept {
        auto code = cursor_override_ ? cursor_override_ : cursor_default_;
        if (cursor_default_ >= 7 && (code == 1 || code == 2)) code += 6;
        if (blink_mode_ && code) code = (code - 1) / 2 * 2 + 1;
        return code;
    }
    void set_light_theme(bool light);
    void allow_focused_notifications(bool allow) { allow_focused_notifications_ = allow; }
    void focus(bool gained);
    void configure_sixel(bool enabled,const uint32_t *colors=nullptr,uint32_t background=kColorDefault);
    void set_window_pixels(termole_window_pixels pixels) { window_pixels_ = pixels; }
    void visibility(bool visible);
    void report_visibility();
    void alternate_scroll_default(bool enabled) { alternate_scroll_ = scroll_default_ = enabled; }
    bool alternate_scroll(int lines);
    [[nodiscard]] bool bracketed_paste() const noexcept { return bracketed_paste_; }
    [[nodiscard]] bool ime_enabled() const noexcept { return ime_enabled_; }
    bool application_keypad() const noexcept { return application_keypad_; }
    bool num_lock_override() const noexcept { return num_lock_override_; }
    bool backspace_bs() const noexcept { return backspace_bs_; }
    uint8_t meta_mode() const noexcept { return meta_escape_ ? 0 : meta_high_bit_ ? 1 : 2; }
    uint8_t kitty_flags() const noexcept { return keyboard_[alternate_].flags; }
    uint8_t modify_other_keys() const noexcept { return modify_other_keys_; }
    [[nodiscard]] bool application_cursor() const noexcept { return application_cursor_; }

    [[nodiscard]] uint32_t render_delay() const;
    void commit_size(uint16_t width, uint16_t height, bool grid_changed);
    void set_response_handler(std::function<void(std::string_view)> handler)
    {
        respond_ = std::move(handler);
    }

    void set_title_handler(std::function<void(std::wstring_view)> handler)
    {
        on_title_ = std::move(handler);
    }

    void set_bell_handler(std::function<void()> handler)
    {
        on_bell_ = std::move(handler);
    }

private:
    friend size_t test_osc_capacity(const Terminal&) noexcept;
    friend struct StringStateProbe;

    enum class State {
        Ground,
        Escape,
        EscapeIntermediate,
        CsiParam,
        CsiIgnore,
        OscString,
        OscEscape,
        IgnoreString,
        IgnoreStringEscape,
    };

    [[nodiscard]] Cell blank() const;
    [[nodiscard]] Cell& at(uint16_t column, uint16_t row);
    [[nodiscard]] const Cell& at(uint16_t column, uint16_t row) const;

    void handle_escape(char32_t codepoint);
    void handle_csi(char32_t codepoint);
    void edit_rectangle(char32_t op);
    void dispatch_csi(char32_t final);
    struct CommandRange {
        int row = -1, column = 0;
        std::string last;
    };
    CommandRange commands_[2];
    bool shell_enabled_ = false;
    TrayQueue *tray_ = nullptr;
    std::string directory_uri_;
    termole_shell_batch shell_{};
    std::string app_id_;
    bool app_id_pending_ = false;
    uint8_t pointer_shape_ = TERMOLE_POINTER_TEXT;
    struct Icon {
        std::string key, symbol, png;
        uint64_t serial = 0;
    };
    std::array<Icon,8> icons_{};
    std::array<uint64_t,8> pending_icons_{}, delivered_icons_{};
    size_t next_icon_ = 0;
    uint64_t icon_serial_ = 0;
    uint64_t resolve_icon();
    struct PendingNotification {
        Icon icon;
        termole_notification message{};
        std::string title, body;
        size_t label_bytes = 0, label_units = 0;
        PendingNotification() {
            message.focus = message.urgency = 1;
            message.timeout_ms = -1;
        }
    } notice_;
    std::array<char,129> active_notice_id_{};
    bool active_report_close_ = false;
    void reset_notifications();
    void push_notification(const termole_notification& message, uint64_t serial = 0);
    void notification_control(std::string_view id, bool close);
    bool notification_packet(std::u32string_view packet, bool bell);
    void simple_notification(std::u32string_view payload, bool growl);
    void shell_marker(termole_shell_kind kind, std::u32string_view fields);
    void finish_command(bool explicit_end);
    void dispatch_osc(bool bell);
    void append_osc(char32_t cp);
    void reset_osc();
    void selective_erase(bool line, int mode);
    using Palette = std::array<uint32_t,256>;
    Palette theme_palette_{};
    termole_dynamic_colors theme_colors_{}, dynamic_{};
    float default_alpha_=1.0f;
    struct PaletteSnapshot { Palette palette; termole_dynamic_colors colors; };
    std::vector<PaletteSnapshot> palette_stack_;
    size_t palette_position_ = 0;
    bool palette_param_ = false;
    uint32_t active_color(unsigned role) const;
    uint32_t palette_entry(unsigned slot) const;
    void palette_stack(char32_t op);
    bool dynamic_command(std::u32string_view payload, bool bell);
    std::map<unsigned,uint32_t> palette_overrides_;
    void palette_command(std::u32string_view payload, bool reset, bool bell);
    void queue_clipboard(bool bell);
    ClipboardPolicy clipboard_policy_ = ClipboardPolicy::Disabled;
    std::vector<ClipboardRequest> clipboard_;
    uint64_t clipboard_epoch_ = 0;
    bool clipboard_started_ = false;
    bool osc_overflow_ = false;
    enum class OscKind { Other, Sized, Directory, Link, Notice, Shell, Clipboard, AppId };
    OscKind osc_kind_ = OscKind::Other;
    size_t osc_limit() const;
    void reset_modes();
    void reset_tabs();
    void move_tabs(int direction,int count,bool fallback);
    void enter_alternate_screen();
    void leave_alternate_screen();
    void set_scroll_region(int top, int bottom);

    void execute_control(char32_t codepoint);
    void print(char32_t codepoint);
    void sized_text();
    void place(char32_t codepoint, int width, std::u32string_view suffix = {}, bool sized = false);
    void write_head(Cell& cell, char32_t cp, uint8_t width, bool sized);
    void repeat_character(int requested);
    void append_combining(char32_t codepoint);
    void clear_cell(uint16_t column, uint16_t row, bool keep_image = false);
    void linefeed(uint16_t wrapped = 0);
    void shift_wraps(int first, int count, bool down);
    void reverse_index();
    void scroll_up(int lines);
    void scroll_down(int lines);
    void erase_in_display(int mode);
    void erase_in_line(int mode);
    void insert_lines(int count);
    void delete_lines(int count);
    void insert_chars(int count);
    void delete_chars(int count);
    void erase_chars(int count);
    void apply_sgr();
    void set_private_mode(int mode, bool enabled);
    int private_status(int mode) const;
    void save_cursor();
    void restore_cursor();

    [[nodiscard]] int param(size_t index, int fallback) const;
    void respond(std::string_view text);
    void push_param();
    void start_csi();

    uint16_t columns_;
    uint16_t rows_;
    std::vector<Cell> cells_;
    // Only cell storage rotates. Wrap and prompt metadata stay in logical order.
    uint16_t first_row_ = 0;
    size_t row_offset(unsigned row) const
    {
        const unsigned physical = first_row_ + row;
        return static_cast<size_t>(physical >= rows_ ? physical - rows_ : physical) * columns_;
    }
    void linearize_rows();
    // Zero ends a logical line. Otherwise the value excludes any spacer
    // before a double-width character that moved to the next physical row.
    struct HistoryRow {
        std::vector<Cell> cells;
        uint16_t wrapped = 0;
        bool prompt = false;
        // Default ASCII needs one byte per column, including untouched NULs.
        // Styled rows and non-ASCII glyphs keep the complete Cell representation.
        std::string ascii;
        size_t size() const { return ascii.empty() ? cells.size() : ascii.size(); }
        const Cell& operator[](size_t index) const;
    };
    size_t history_limit_;
    std::deque<HistoryRow> scrollback_;
    uint64_t generation_ = 0, evicted_ = 0;
    std::vector<uint8_t> prompts_, primary_prompts_;
    std::vector<uint16_t> wraps_, primary_wraps_;
    bool primary_pending_ = false;
    std::vector<Cell> primary_cells_;
    bool alternate_ = false;
    uint16_t primary_cursor_column_ = 0;
    uint16_t primary_cursor_row_ = 0;
    bool primary_cursor_visible_ = true;
    uint32_t primary_foreground_ = kColorDefault;
    uint32_t primary_background_ = kColorDefault;
    uint16_t primary_attributes_ = 0;
    uint16_t scroll_top_ = 0;
    uint16_t scroll_bottom_ = 0;
    bool origin_mode_ = false;
    bool horizontal_margins_ = false;
    uint16_t left_ = 0, right_ = 0;
    bool in_columns() const { return cursor_column_ >= left_ && cursor_column_ <= right_; }
    int line_limit() const { return cursor_column_ <= right_ ? right_ + 1 : columns_; }
    int absolute_column(int column) const;
    void scroll_columns(int first, int lines, bool down);
    uint8_t mouse_mode_ = 0;
    int mouse_format_ = 0;
    bool focused_ = false;
    bool alternate_scroll_ = true, scroll_default_ = true;
    bool allow_focused_notifications_ = false;
    bool light_theme_ = false, report_theme_ = false;
    bool report_focus_ = false;
    bool visible_ = false, report_visibility_ = false;
    bool bell_enabled_ = true;
    bool bracketed_paste_ = false;
    bool application_cursor_ = false;
    bool application_keypad_ = false;
    bool num_lock_override_ = true;
    bool backspace_bs_ = false;
    struct KeyboardState {
        uint8_t flags = 0;
        std::vector<uint8_t> saved;
    } keyboard_[2];
    uint8_t modify_other_keys_ = 1;
    bool meta_high_bit_ = true, meta_escape_ = true;
    uint16_t cell_width_ = 0, cell_height_ = 0;
    std::chrono::steady_clock::time_point render_deadline_{};
    bool report_size_ = false;
    termole_window_pixels window_pixels_{};
    void size_reply(int query, int option=0);
    bool ime_enabled_ = true;
    bool insert_mode_ = false;
    bool params_overflow_ = false;
    std::map<int, bool> saved_modes_;
    std::shared_ptr<const Hyperlink> link_, primary_link_;
    bool protected_ = false, primary_protected_ = false;
    bool cursor_param_ = false, blink_mode_ = false;
    uint8_t cursor_default_ = 2, cursor_override_ = 0;
    void place_sixel();
    void graphics_query();
    bool sixel_enabled_=true;
    uint32_t sixel_colors_[16]{},sixel_bg_=kColorDefault;
    void reset_graphics();
    sixel_state graphics_{};
    bool display_image_=false,right_image_=false,private_colors_=true;
    std::shared_ptr<SixelTile::Budget> tile_bytes_;
    bool dcs_ = false;
    std::string request_;
    std::string terminfo_name_ = "xterm-256color";
    void query_capabilities(std::string_view names);
    void finish_string();
    bool protection_param_ = false;
    bool mode_query_ = false;
    bool colon_params_ = false;
    uint32_t colon_after_ = 0;
    uint16_t cursor_column_ = 0;
    uint16_t cursor_row_ = 0;
    bool cursor_visible_ = true;
    std::vector<uint8_t> tabs_;
    bool reverse_wrap_ = true;
    bool reverse_video_ = false;
    bool auto_wrap_ = true;
    bool wrap_pending_ = false;

    uint32_t underline_color_ = kColorDefault, primary_underline_color_ = kColorDefault;
    uint32_t foreground_ = kColorDefault;
    uint32_t background_ = kColorDefault;
    uint16_t attributes_ = 0;

    struct Charsets {
        std::array<char32_t,4> sets{U'B',U'B',U'B',U'B'};
        unsigned active=0, single=0;
    } charsets_,primary_charsets_;
    char32_t intermediate_=0;
    struct SavedCursor {
        uint16_t column = 0, row = 0;
        uint32_t foreground = kColorDefault, background = kColorDefault;
        uint16_t attributes = 0;
        uint32_t underline_color = kColorDefault;
        Charsets charsets;
    };
    SavedCursor saved_[2];

    State state_ = State::Ground;
    std::vector<int> params_;
    int current_param_ = 0;
    bool have_current_param_ = false;
    char32_t private_marker_ = 0;
    std::u32string osc_payload_;
    std::vector<std::weak_ptr<const std::u32string>> compositions_;
    std::wstring title_;
    std::vector<std::wstring> title_stack_;
    void change_title(std::wstring title);
    char32_t last_printed_ = U' ';
    bool join_next_ = false;
    bool grapheme_default_ = true, grapheme_ = true;
    WidthMethod width_method_ = WidthMethod::DoubleWidth;

    std::function<void(std::string_view)> respond_;
    std::function<void(std::wstring_view)> on_title_;
    std::function<void()> on_bell_;
};

} // namespace termole
