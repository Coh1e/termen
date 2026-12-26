/*
 * Termole core VT ABI (C).
 *
 * This is the replaceable boundary between the C terminal core and any UI
 * layer. No C++ types cross this header.
 *
 * Frame lifetime: the frame returned by termole_vt_frame() is owned by the
 * termole_vt instance and stays valid until the next call that mutates the
 * terminal or produces a new frame.
 */
#ifndef TERMOLE_CORE_H
#define TERMOLE_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TERMOLE_CORE_ABI_VERSION 1u

typedef enum termole_core_status {
    TERMOLE_CORE_OK = 0,
    TERMOLE_CORE_INVALID_ARGUMENT = 1,
    TERMOLE_CORE_OUT_OF_MEMORY = 2,
    TERMOLE_CORE_INVALID_STATE = 3,
    TERMOLE_CORE_UNSUPPORTED = 4,
    TERMOLE_CORE_OUT_OF_SPACE = 5
} termole_core_status;

typedef enum termole_selection_target {
    TERMOLE_SELECTION_NONE = 0,
    TERMOLE_SELECTION_PRIMARY = 1,
    TERMOLE_SELECTION_CLIPBOARD = 2,
    TERMOLE_SELECTION_BOTH = 3
} termole_selection_target;

typedef enum termole_cell_attribute {
    TERMOLE_CELL_BOLD = 1u << 0,
    TERMOLE_CELL_UNDERLINE = 1u << 1,
    TERMOLE_CELL_INVERSE = 1u << 2,
    TERMOLE_CELL_FAINT = 1u << 3,
    TERMOLE_CELL_ITALIC = 1u << 4,
    TERMOLE_CELL_INVISIBLE = 1u << 5,
    TERMOLE_CELL_STRIKETHROUGH = 1u << 6,
    TERMOLE_CELL_BLINK = 1u << 7,
    TERMOLE_CELL_OVERLINE = 1u << 8,
    TERMOLE_CELL_UNDERLINE_KIND = 7u << 9, /* 0 single, 1 double, 2 curly, 3 dotted, 4 dashed */
    TERMOLE_CELL_UNDERLINE_RGB = 1u << 12,
    TERMOLE_CELL_UNDERLINE_INDEX = 1u << 13,
    TERMOLE_CELL_HYPERLINK = 1u << 14,
    TERMOLE_CELL_URL_HINT = 1u << 15
} termole_cell_attribute;

#define TERMOLE_CELL_MAX_CODEPOINTS 8u

enum termole_indicator_position {
    TERMOLE_INDICATOR_RELATIVE, TERMOLE_INDICATOR_FIXED, TERMOLE_INDICATOR_NONE
};

typedef struct termole_alphabet {
    uint16_t letters[36];
    unsigned count;
} termole_alphabet;

typedef struct termole_style {
    uint32_t palette[256], cursor_color, cursor_text, selection_fg, selection_bg;
    uint32_t palette_mask[8];
    uint32_t dim_palette[8];
    float dim_amount, bold_amount;
    uint8_t dim_mask, dim_white, bold_bright; /* bold 0 off, 1 blend, 2 palette */
    uint16_t pad_x, pad_y;
    uint32_t blink_ms;
    uint8_t unfocused_cursor; /* 0 hidden, 1 hollow, 2 unchanged */
    float underline_thickness, beam;
    uint32_t cursor_dpi;
    uint8_t underline_points, beam_points;
    uint8_t cursor_shape, has_cursor, has_selection_fg, has_selection_bg, blink;
    uint32_t indicator_fg, indicator_bg;
    uint32_t search_fg[2], search_bg[2]; /* valid, invalid */
    uint8_t has_search_colors[2];
    uint8_t indicator_position, has_indicator_colors;
    char indicator_format[256];
    termole_alphabet url_letters;
    uint32_t url_color, jump_fg, jump_bg;
    uint8_t has_url_color, has_jump_colors, osc8_always;
    uint8_t insert_uppercase;
    uint8_t url_style; /* 0 none, 1 single, 2 double, 3 curly, 4 dotted, 5 dashed */
} termole_style;

typedef struct termole_cell {
    uint32_t codepoints[TERMOLE_CELL_MAX_CODEPOINTS];
    uint8_t codepoint_count;
    uint8_t width;       /* Cell span, up to 7 for OSC 66 or 18 for summed ZWJ sequences. */
    uint8_t continuation; /* 1 when this is the tail of a wide cell */
    uint8_t sized; /* Explicit OSC 66 width. */
    uint16_t attributes; /* TERMOLE_CELL_* bits */
    uint8_t selected;
    uint8_t foreground_is_default;
    uint8_t background_is_default;
    /* Reuse alignment gaps to preserve cell size. INDEX stores slot 0..255 in red. */
    uint8_t underline_red;
    /* 1..256 identifies an ANSI slot. Zero preserves literal RGB values. */
    uint16_t foreground_slot, background_slot;
    uint8_t underline_green, underline_blue;
    uint32_t foreground; /* 0x00RRGGBB */
    uint32_t background; /* 0x00RRGGBB */
} termole_cell;

enum termole_color_role {
    TERMOLE_FG, TERMOLE_BG, TERMOLE_CURSOR, TERMOLE_SELECTION_BG, TERMOLE_SELECTION_FG,
    TERMOLE_COLOR_ROLES
};
typedef struct termole_dynamic_colors {
    uint32_t rgb[TERMOLE_COLOR_ROLES];
    uint32_t mask;
    float background_alpha;
    uint8_t has_alpha;
} termole_dynamic_colors;
/* Borrowed only during initialization or a theme change. */
typedef struct termole_color_defaults {
    const termole_style *style;
    uint32_t foreground, background;
} termole_color_defaults;

typedef struct termole_unicode_input {
    uint32_t value;
    uint8_t digits, active;
} termole_unicode_input;

typedef struct termole_frame_text termole_frame_text;
typedef struct termole_frame {
    uint16_t columns;
    uint16_t rows;
    termole_cell* cells; /* row-major, columns * rows; owned by the VT */
    uint16_t cursor_column;
    uint16_t cursor_row;
    uint8_t cursor_visible;
    uint8_t dirty; /* 0 = clean, 1 = partial, 2 = full */
    uint64_t serial;
    uint32_t history_rows, scroll_offset; /* Offset from the live bottom. */
    uint64_t output_serial;
    uint8_t cursor_code; /* DECSCUSR 1..6, hollow 7/8, 0 uses renderer style */
    uint8_t text_dim; /* renderer phase for SGR 5/6 */
    termole_dynamic_colors colors;
    uint32_t flash_argb; /* Transient display overlay. Zero alpha disables it. */
    termole_unicode_input unicode_input;
    const termole_frame_text *extended;
    const struct termole_find *find; /* Borrowed only during rendering. */
} termole_frame;

/* Full codepoints of a frame cell. Valid for the lifetime of the frame. */
const uint32_t *termole_frame_codepoints(const termole_frame *frame,size_t index,size_t *count);

typedef struct termole_vt termole_vt;
typedef struct termole_links termole_links;

typedef struct termole_width_policy {
    uint8_t method; /* 0 double-width, 1 max, 2 wcswidth */
    uint8_t disable_shaping;
} termole_width_policy;
void termole_vt_set_width(termole_vt *vt, termole_width_policy policy);

/* Physical history rows, excluding the active grid. Zero disables retention. */
termole_core_status termole_vt_create_with_history(uint16_t columns, uint16_t rows,
                                                    uint32_t history_lines, termole_vt** out);
termole_core_status termole_vt_create(uint16_t columns, uint16_t rows, termole_vt** out_vt);
void termole_vt_free(termole_vt* vt);

termole_core_status termole_vt_feed(termole_vt* vt, const void* data, size_t size);
termole_core_status termole_vt_resize(termole_vt* vt, uint16_t columns, uint16_t rows);
/* Commit grid and cell pixels together. Two zeroes retain existing metrics. */
termole_core_status termole_vt_resize_grid(termole_vt* vt, uint16_t columns, uint16_t rows,
                                           uint16_t width, uint16_t height);

enum termole_mouse_action { TERMOLE_MOUSE_PRESS, TERMOLE_MOUSE_RELEASE, TERMOLE_MOUSE_MOTION };
typedef struct termole_mouse_event {
    int32_t x, y; /* Pixel position relative to the text grid. */
    uint16_t cell_width, cell_height, columns, rows;
    uint8_t action;
    uint8_t button; /* Left/middle/right/none 0..3, wheels 64..67, side buttons 128..129. */
    uint8_t modifiers; /* Shift 4, Alt 8, Ctrl 16. */
} termole_mouse_event;
/* Returns nonzero if tracking owns the event, even when no report is sent. */
int termole_vt_report_mouse(termole_vt* vt, const termole_mouse_event* event);

typedef struct termole_modes {
    uint8_t mouse_tracking;
    uint8_t mouse_sgr;
    uint8_t bracketed_paste;
    uint8_t application_cursor;
    uint8_t alternate_screen;
    uint8_t ime_disabled;
    uint8_t application_keypad;
    uint8_t num_lock_override;
    uint8_t backspace_bs;
    uint8_t modify_other_keys;
    uint8_t meta_mode; /* 0 escape prefix, 1 high bit on ASCII, 2 plain */
    uint8_t kitty_flags;
} termole_modes;

typedef struct termole_vt_callbacks {
    void* userdata;
    void (*write_pty)(void* userdata, const void* data, size_t size);
    void (*bell)(void* userdata);
    void (*title_changed)(void* userdata);
} termole_vt_callbacks;

/* Installs optional I/O/effect callbacks. Borrowed; may be NULL. */
termole_core_status termole_vt_set_callbacks(termole_vt* vt,
                                             const termole_vt_callbacks* callbacks);

/* Document coordinates are valid within one generation. Evictions shift surviving rows up. */
typedef struct termole_document_state {
    uint64_t generation;
    uint64_t evicted;
    uint32_t history;
    uint64_t output_serial;
    uint8_t cursor_code;
    uint16_t columns, rows;
    termole_dynamic_colors colors;
} termole_document_state;
termole_core_status termole_vt_document_state(termole_vt* vt, termole_document_state* out);

/* UTF-8 punctuation. NULL restores defaults, "" keeps only whitespace. */
termole_core_status termole_vt_set_word_delimiters(termole_vt* vt, const char* text);
void termole_vt_set_colors(termole_vt* vt, termole_color_defaults colors);
void termole_vt_set_cursor_default(termole_vt* vt, uint8_t code);
void termole_vt_set_light_theme(termole_vt* vt, int light);
void termole_vt_set_alternate_scroll(termole_vt* vt, int enabled);
/* Returns 0 on primary. Alternate consumes the event and sends up to 1000
   arrow keys via write_pty when mode 1007 is set. Negative lines scroll up. */
int termole_vt_alternate_scroll(termole_vt* vt, int lines);
/* Update host focus without scrolling. DEC 1004 reports use write_pty. */
/* Milliseconds until presentation may resume. Parsing and replies remain live. */
uint32_t termole_vt_render_delay(const termole_vt* vt);
/* Dimensions only. Zero pairs mean that the host has no measurement. */
typedef struct {
    uint32_t client_width, client_height, monitor_width, monitor_height;
} termole_window_pixels;
void termole_vt_window_pixels(termole_vt* vt, termole_window_pixels pixels);
termole_core_status termole_vt_visibility(termole_vt* vt, int visible);
termole_core_status termole_vt_focus(termole_vt* vt, int gained);
termole_core_status termole_vt_modes(termole_vt* vt, termole_modes* out_modes);

/* Copies the OSC 0/2 title as UTF-8. Returns OUT_OF_SPACE with required size. */
termole_core_status termole_vt_title(termole_vt* vt, char* buffer, size_t capacity,
                                     size_t* out_len);

/* Scrolls the viewport: negative moves up (older rows), positive moves down. */
/* Prompt navigation uses offsets measured from the live viewport. */
int termole_vt_prompt_offset(termole_vt* vt, int offset, int direction);
termole_core_status termole_vt_scroll_prompt(termole_vt* vt, int direction);
termole_core_status termole_vt_scroll(termole_vt* vt, int32_t lines);

typedef enum {
    TERMOLE_SEARCH_UPDATE, TERMOLE_SEARCH_OLDER, TERMOLE_SEARCH_NEWER,
    TERMOLE_SEARCH_REFRESH, TERMOLE_SEARCH_CANCEL, TERMOLE_SEARCH_RESTORE, TERMOLE_SEARCH_ACCEPT
} termole_search_action;
typedef enum {
    TERMOLE_EXTEND_CHARACTER, TERMOLE_EXTEND_WORD, TERMOLE_EXTEND_TOKEN, TERMOLE_EXTEND_LINE
} termole_search_extent;
typedef struct {
    uint64_t total, position; /* Newest is 1. Zero indicates no selection. */
    int64_t first, last; /* Inclusive document cells, or -1. */
    uint32_t scroll_offset, cached;
} termole_search_result;
/* UPDATE takes literal UTF-8 and an optional preferred document cell (-1 for newest).
 * Other actions reuse the active query. CANCEL restores the starting viewport.
 * RESTORE does the same while keeping the query available for further navigation. */
termole_core_status termole_vt_search(termole_vt* vt, termole_search_action action,
    const char* query, size_t length, int64_t preferred, termole_search_result* out);

/* Extend the active hit left (-1) or right (+1). Writes UTF-8 without a terminator.
 * A zero length means no extension fits, leaving the query and selection unchanged. */
termole_core_status termole_vt_search_extend(termole_vt* vt, int direction,
    termole_search_extent extent, char* buffer, size_t capacity, size_t* length,
    termole_search_result* out);

/* Selects a range in active-screen cell coordinates (viewport rows). */
termole_core_status termole_vt_select_range(termole_vt* vt, int32_t r, int32_t c,
                                             int32_t end_r, int32_t end_c, int block);
termole_core_status termole_vt_select(termole_vt* vt, int32_t start_row, int32_t start_column,
                                      int32_t end_row, int32_t end_column);

/* Begin anchors a drag without selecting a cell. Updates use viewport coordinates. */
enum { TERMOLE_DRAG_UPDATE, TERMOLE_DRAG_BEGIN, TERMOLE_DRAG_BLOCK,
       TERMOLE_DRAG_EXTEND, TERMOLE_DRAG_EXTEND_CELL, TERMOLE_DRAG_END,
       TERMOLE_DRAG_WORD, TERMOLE_DRAG_TOKEN, TERMOLE_DRAG_QUOTE, TERMOLE_DRAG_ROW,
       /* For SCROLL, row is a signed line count, negative toward history. */
       TERMOLE_DRAG_SCROLL,
       /* Range query only. Report missing paired quotes instead of selecting a row. */
       TERMOLE_RANGE_INNER };
termole_core_status termole_vt_unit_range(termole_vt* vt, int64_t anchor, int64_t tip,
    int unit, int64_t* first, int64_t* last);
termole_core_status termole_vt_drag(termole_vt* vt, int32_t row, int32_t column, int begin);
void termole_vt_clear_selection(termole_vt* vt);
termole_core_status termole_vt_selected_text(termole_vt* vt, char* buffer, size_t capacity, size_t* length);

/* Inclusive document coordinates, starting at the oldest history row. */
termole_core_status termole_vt_block_text(termole_vt* vt, int32_t r, int32_t c,
    int32_t end_r, int32_t end_c, char* buffer, size_t capacity, size_t* length);
termole_core_status termole_vt_selection_text(termole_vt* vt, int32_t r, int32_t c,
    int32_t end_r, int32_t end_c, char* buffer, size_t capacity, size_t* length);
typedef enum termole_shell_kind {
    TERMOLE_PROMPT_START, TERMOLE_INPUT_START, TERMOLE_COMMAND_START, TERMOLE_COMMAND_END
} termole_shell_kind;

typedef struct termole_shell_event {
    termole_shell_kind kind;
    int32_t exit_code;
    uint16_t offset, length;
    uint8_t has_exit_code;
} termole_shell_event;

/* UTF-8 storage for at most 63 and 255 UTF-16 code units, respectively. */
typedef struct termole_notification {
    char title[192], body[768];
    char id[129], app_name[256], category[256], sound_name[256];
    char labels[768];
    uint16_t label_offsets[8];
    uint8_t button_count, button; /* 0 for body clicks, otherwise one-based. */
    uint8_t urgency, visibility; /* low/normal/critical, always/unfocused/invisible */
    int32_t timeout_ms; /* -1 uses the desktop default */
    uint8_t focus, report_click, report_close;
} termole_notification;

typedef enum termole_notice_action {
    TERMOLE_NOTICE_SHOW, TERMOLE_NOTICE_CLOSE, TERMOLE_NOTICE_ALIVE
} termole_notice_action;

typedef struct termole_notice_request {
    termole_notice_action action;
    uint16_t offset; /* Display index for SHOW, byte offset in control_ids otherwise. */
    uint8_t length;
} termole_notice_request;

enum termole_pointer_shape {
    TERMOLE_POINTER_TEXT, TERMOLE_POINTER_ARROW, TERMOLE_POINTER_HAND, TERMOLE_POINTER_HELP,
    TERMOLE_POINTER_PROGRESS, TERMOLE_POINTER_WAIT, TERMOLE_POINTER_CROSS, TERMOLE_POINTER_MOVE,
    TERMOLE_POINTER_FORBIDDEN, TERMOLE_POINTER_HORIZONTAL, TERMOLE_POINTER_VERTICAL,
    TERMOLE_POINTER_NWSE, TERMOLE_POINTER_NESW, TERMOLE_POINTER_COUNT
};

typedef struct termole_shell_batch {
    termole_shell_event items[32];
    char bytes[4096];
    uint16_t count, used;
    termole_notification notifications[8];
    uint8_t notification_count, script_start, ring, script_ring, reset;
    termole_notice_request requests[136];
    char control_ids[8192];
    uint16_t request_count, ids_used;
    uint8_t reset_before[137]; /* Includes a possible reset after the last request. */
    uint8_t flash; /* One-shot OSC 555 request, independent of BEL. */
    uint8_t pointer_shape; /* Current OSC 22 shape, including on empty polls. */
} termole_shell_batch;

/* Call after the desktop backend confirms display or dismissal. NULL clears the active notice. */
void termole_vt_active_notification(termole_vt* vt, const termole_notification* message);
/* Returns the reply length. A click on the body uses button zero, labels are one-based. */
size_t termole_notification_response(const termole_notification* message, int clicked,
                                     unsigned button, char buffer[320]);
int termole_notification_allowed(const termole_notification* message, int inhibit_focused,
                                 int focused, int visible);

/* Reset changes script subscriptions without losing pending native alerts. Taking drains both. */
void termole_vt_reset_shell_events(termole_vt* vt, int enable);
void termole_vt_take_shell_events(termole_vt* vt, termole_shell_batch* batch);

/* Raw OSC 7 report. Treat as untrusted metadata. */
enum { TERMOLE_DIRECTORY_URI_CAPACITY=16385 };
termole_core_status termole_vt_directory_uri(termole_vt *vt,char *buffer,size_t capacity);

/* Last completed OSC 133 output on the active screen. Empty or absent returns INVALID_STATE. */
termole_core_status termole_vt_command_output(termole_vt* vt, char* buffer, size_t capacity, size_t* length);
termole_core_status termole_vt_history_text(termole_vt* vt, char* buffer, size_t capacity, size_t* length);

/* Copies the terminal as plain text (formatter, trailing whitespace trimmed).
 * Returns OUT_OF_SPACE with the required capacity when the buffer is too small. */
/* offset -1 selects the complete document. Nonnegative offsets select a viewport. */
termole_core_status termole_vt_text_at(termole_vt* vt, int offset, char* buffer, size_t capacity, size_t* length);
termole_core_status termole_vt_text(termole_vt* vt, char* buffer, size_t capacity,
                                    size_t* out_len);

/* Number of scrollback rows before the active viewport. */
termole_core_status termole_vt_history_rows(termole_vt* vt, uint32_t* out_rows);

/* Reads one cell in full-screen coordinates (0 = oldest scrollback row). */
termole_core_status termole_vt_cell(termole_vt* vt, int32_t row, int32_t column,
                                    termole_cell* out_cell);

/* Reads complete UTF-8 text at a document coordinate, including long OSC 66
 * compositions. Continuations resolve to their head. An untouched cell is
 * empty. out_len excludes the terminating NUL. Pass NULL to query size. */
termole_core_status termole_vt_cell_text(termole_vt* vt, int32_t row, int32_t column,
                                         char* buffer, size_t capacity, size_t* out_len);

/* Produces a fresh frame and returns a borrowed pointer. */
termole_core_status termole_vt_frame(termole_vt* vt, const termole_frame** out_frame);

/* Encode the inline codepoints of one cell. For the full text beyond
 * TERMOLE_CELL_MAX_CODEPOINTS use termole_vt_cell_text or termole_frame_codepoints.
 * out_len receives the UTF-8 byte count
 * (excluding the NUL). Returns OUT_OF_SPACE with required size when cap is too
 * small. */
termole_core_status termole_cell_text(const termole_cell* cell, char* buffer, size_t capacity,
                                      size_t* out_len);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* TERMOLE_CORE_H */
