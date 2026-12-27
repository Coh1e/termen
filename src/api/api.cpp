#include <termole/termole.h>

#include "common/win.h"
#include "session/session.h"
#include "session/tray_session.h"
#include "session/paint_frame.h"
#include "core/decoration.h"
#include "core/app_id.h"


#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>

namespace {

thread_local std::string last_error;

void clear_error()
{
    last_error.clear();
}

termole_status fail(termole_status status, std::string message)
{
    last_error = std::move(message);
    return status;
}

template <class Function>
termole_status guard(Function&& function)
{
    clear_error();
    try {
        return function();
    } catch (const std::bad_alloc&) {
        return fail(TERMOLE_STATUS_OUT_OF_MEMORY, "out of memory");
    } catch (const std::exception& exception) {
        return fail(TERMOLE_STATUS_SYSTEM_ERROR, exception.what());
    } catch (...) {
        return fail(TERMOLE_STATUS_SYSTEM_ERROR, "unknown exception");
    }
}

termole_status copy_string(const std::string& text, char** out_text, size_t* out_size)
{
    char* buffer = static_cast<char*>(std::malloc(text.size() + 1));
    if (!buffer) return fail(TERMOLE_STATUS_OUT_OF_MEMORY, "out of memory");
    if (!text.empty()) std::memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    *out_text = buffer;
    if (out_size) *out_size = text.size();
    return TERMOLE_STATUS_OK;
}

} // namespace

struct termole_session {
    std::shared_ptr<termole::NativeSession> implementation;
};



extern "C" {

termole_status termole_retain_view_session(termole_session *source,termole_session **out)
{
    return guard([&]() -> termole_status {
        if (!source || !source->implementation || !out)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT,"invalid session");
        auto retained=std::make_unique<termole_session>(*source);
        if (!retained->implementation->attach_view())
            return fail(TERMOLE_STATUS_INVALID_STATE,"session already has a view");
        *out=retained.release();
        return TERMOLE_STATUS_OK;
    });
}

void termole_release_view_session(termole_session *retained)
{
    if (!retained) return;
    retained->implementation->detach_view();
    termole_session_destroy(retained);
}

termole_status termole_view_status(termole_status status)
{
    return guard([&]() -> termole_status {
        switch (status) {
        case TERMOLE_STATUS_OK: return status;
        case TERMOLE_STATUS_ABI_MISMATCH: return fail(status,"invalid view options size or ABI version");
        case TERMOLE_STATUS_INVALID_ARGUMENT: return fail(status,"invalid view argument");
        case TERMOLE_STATUS_INVALID_STATE: return fail(status,"view operation unavailable in current state");
        case TERMOLE_STATUS_OUT_OF_MEMORY: return fail(status,"view allocation failed");
        default: return fail(status,"native view operation failed");
        }
    });
}

uint64_t termole_view_delay(termole_session *session,HWND window,bool configure,uint32_t lower,uint32_t upper)
{
    if (!session || !session->implementation) return 0;
    return session->implementation->view_delay(window,configure,lower,upper);
}

void termole_view_notify(termole_session *session, HWND window, view_notification action)
{
    if (!session || !session->implementation) return;
    // Allocation failure when attaching leaves the timer fallback active.
    try { session->implementation->view_notify(window, action); }
    catch (const std::bad_alloc&) {}
}

uint32_t TERMOLE_CALL termole_abi_version(void)
{
    return TERMOLE_ABI_VERSION;
}

const char* TERMOLE_CALL termole_last_error(void)
{
    return last_error.c_str();
}

static termole_status create_session(const termole_session_options*,termole_session**,bool,bool,vt_graphics_config,const hosted_io*,bool);

termole_status termole_create_tray_session(const termole_session_options* options,termole_session** out,int login_shell,vt_graphics_config graphics,const hosted_io *host,bool allow_focused)
{
    return create_session(options,out,true,login_shell!=0,graphics,host,allow_focused);
}

termole_status TERMOLE_CALL termole_session_create(const termole_session_options* options,
                                                   termole_session** out_session)
{
    return create_session(options,out_session,false,false,{},nullptr,false);
}

static termole_status create_session(const termole_session_options* options,
                                     termole_session** out_session,bool tray,bool login_shell,vt_graphics_config graphics,const hosted_io *host,bool allow_focused)
{
    return guard([&]() -> termole_status {
        if (!out_session) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_session is null");
        *out_session = nullptr;
        if (!options) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "options is null");
        // v0.1.1 ABI 3 ends immediately after stdout_handle.
        if (options->size < offsetof(termole_session_options, stderr_handle) ||
            (options->size < sizeof(*options) && options->size % alignof(termole_session_options)))
            return fail(TERMOLE_STATUS_ABI_MISMATCH, "incomplete termole_session_options layout");
        if (options->abi_version != TERMOLE_ABI_VERSION)
            return fail(TERMOLE_STATUS_ABI_MISMATCH, "ABI version mismatch");

        termole::SessionOptions internal;
        if (options->size >= offsetof(termole_session_options, width_policy))
            internal.tui = options->tui;
        if (options->size >= offsetof(termole_session_options, width_policy) + sizeof(options->width_policy))
            internal.width_policy = options->width_policy;
        if (options->size >= offsetof(termole_session_options, command_line))
            internal.disable_alternate_scroll = options->disable_alternate_scroll != 0;
        if (options->size >= offsetof(termole_session_options, scrollback_lines))
            internal.allow_focused_notifications = allow_focused;
            internal.light_theme = options->light_theme != 0;
        if (options->size >= offsetof(termole_session_options, colors)) internal.cursor_default = options->cursor_default;
        if (host) {
            internal.owner_alive = host->alive;
            internal.owner_context = host->context;
        }
        internal.tray_controls = tray;
        internal.login_shell = login_shell;
        if (options->size >= sizeof(termole_session_options)) internal.shell_events = options->shell_events != 0;
        internal.graphics=graphics;
        if (options->size >= offsetof(termole_session_options, shell_events) && options->colors) internal.colors = *options->colors;
        if (options->size >= offsetof(termole_session_options, cursor_default)) {
            if (options->scrollback_lines > UINT32_MAX)
                return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid scrollback capacity");
            internal.scrollback_lines = static_cast<uint32_t>(options->scrollback_lines);
        }
        if (options->size >= offsetof(termole_session_options, light_theme) && options->command_line) {
            if (options->argument_count || !options->program || !*options->program || !*options->command_line)
                return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "command_line requires a program and no arguments");
            internal.command_line = options->command_line;
        }
        if (options->program) internal.program = options->program;
        if (options->argument_count != 0) {
            if (!options->arguments) {
                return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "arguments array is null");
            }
            internal.arguments.reserve(options->argument_count);
            for (uint32_t index = 0; index < options->argument_count; ++index) {
                if (!options->arguments[index]) {
                    return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "argument entry is null");
                }
                internal.arguments.emplace_back(options->arguments[index]);
            }
        }
        if (options->working_directory) internal.working_directory = options->working_directory;
        if (options->stdin_path) internal.stdin_path = options->stdin_path;
        if (options->stdout_path) internal.stdout_path = options->stdout_path;
        if (internal.stdin_path.empty() != internal.stdout_path.empty()) {
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT,
                        "stdin_path and stdout_path must both be set or both be empty");
        }
        internal.stdin_handle = options->stdin_handle;
        internal.stdout_handle = options->stdout_handle;
        if (options->size >= offsetof(termole_session_options, tui))
            internal.stderr_handle = options->stderr_handle;
        if (internal.stderr_handle && !internal.stdin_handle)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "stderr requires pipe mode");
        if ((internal.stdin_handle == nullptr) != (internal.stdout_handle == nullptr) ||
            internal.stdin_handle == INVALID_HANDLE_VALUE ||
            internal.stdout_handle == INVALID_HANDLE_VALUE) {
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT,
                        "stdin_handle and stdout_handle must both be valid or both be null");
        }
        if (internal.stdin_handle && !internal.stdin_path.empty()) {
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT,
                        "stdin_path/stdout_path and stdin_handle/stdout_handle are exclusive");
        }
        if (options->environment_count != 0) {
            if (!options->environment) {
                return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "environment array is null");
            }
            internal.environment.reserve(options->environment_count);
            for (uint32_t index = 0; index < options->environment_count; ++index) {
                if (!options->environment[index]) {
                    return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "environment entry is null");
                }
                internal.environment.emplace_back(options->environment[index]);
            }
        }
        internal.columns = options->columns;
        internal.rows = options->rows;

        auto created = termole::NativeSession::create(internal);
        if (!created) return fail(created.error().status, created.error().message);

        try {
            auto* wrapper = new termole_session{ std::move(*created) };
            *out_session = wrapper;
            return TERMOLE_STATUS_OK;
        } catch (const std::bad_alloc&) {
            return fail(TERMOLE_STATUS_OUT_OF_MEMORY, "out of memory");
        }
    });
}

void TERMOLE_CALL termole_session_destroy(termole_session* session)
{
    try {
        delete session;
    } catch (...) {
        // No C++ exception may cross the C ABI, including from a destructor.
    }
}

termole_status TERMOLE_CALL termole_session_terminate(termole_session* session)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        const auto result = session->implementation->terminate();
        if (!result) return fail(result.error().status, result.error().message);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_resize(termole_session* session, uint16_t columns,
                                                   uint16_t rows)
{
    return termole_session_resize_grid(session,columns,rows,0,0);
}

termole_status TERMOLE_CALL termole_session_resize_grid(termole_session* session, uint16_t columns,
                                                        uint16_t rows, uint16_t width, uint16_t height)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        const auto result = session->implementation->resize(columns, rows, width, height);
        if (!result) return fail(result.error().status, result.error().message);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_write(termole_session* session, const void* data,
                                                  size_t size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (size != 0 && !data) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "data is null");
        std::string_view bytes;
        if (size != 0) bytes = std::string_view(static_cast<const char*>(data), size);
        const auto result = session->implementation->write(bytes);
        if (!result) return fail(result.error().status, result.error().message);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_send_key(termole_session* session, termole_key key)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        const auto result = session->implementation->send_key(key);
        if (!result) return fail(result.error().status, result.error().message);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_size(termole_session* session, uint16_t* out_columns,
                                                     uint16_t* out_rows)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_columns || !out_rows)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "size outputs are null");
        const auto [columns, rows] = session->implementation->size();
        *out_columns = columns;
        *out_rows = rows;
        return TERMOLE_STATUS_OK;
    });
}

void TERMOLE_CALL termole_session_set_width(termole_session* session, termole_width_policy policy)
{
    if (session && session->implementation) session->implementation->set_width(policy);
}

termole_status TERMOLE_CALL termole_session_set_word_delimiters(termole_session* session, const char* text)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        return session->implementation->set_word_delimiters(text) ? TERMOLE_STATUS_OK :
            fail(TERMOLE_STATUS_INVALID_STATE, "cannot set word delimiters");
    });
}

void termole_tray_colors(termole_session *session,termole_color_defaults colors,vt_graphics_config graphics)
{
    if (session && session->implementation) session->implementation->set_colors(colors,&graphics);
}

void TERMOLE_CALL termole_session_set_colors(termole_session* session, termole_color_defaults colors)
{
    if (session && session->implementation) session->implementation->set_colors(colors);
}

void session_osc52_set(termole_session *s,osc52_policy policy)
{
    if (s && s->implementation) s->implementation->set_osc52(policy);
}

notice_icon *session_notice_icon(termole_session *s,unsigned index)
{
    return s && s->implementation ? s->implementation->get_icon(index) : nullptr;
}

void session_osc52_take(termole_session *s,osc52_batch *batch)
{
    if (s && s->implementation) s->implementation->take_osc52(batch);
    else *batch = {};
}

bool session_osc52_check(termole_session *s,uint64_t epoch,const char *reply,size_t size)
{
    return s && s->implementation && s->implementation->check_osc52(epoch,
        reply ? std::string_view(reply,size) : std::string_view{});
}

void TERMOLE_CALL termole_session_active_notification(termole_session* session,const termole_notification* message)
{
    if (session && session->implementation) session->implementation->active_notification(message);
}

void TERMOLE_CALL termole_session_reset_shell_events(termole_session* session, int enable)
{
    if (session && session->implementation) session->implementation->reset_shell_events(enable != 0);
}

bool termole_session_take_app_id(termole_session *session,char *id)
{
    return session && session->implementation && session->implementation->take_app_id(id);
}

void termole_dispatch_tray(termole_session* session,tray_dispatch dispatch,void* context)
{
    if (session && session->implementation && dispatch)
        session->implementation->dispatch_tray(dispatch,context);
}

void TERMOLE_CALL termole_session_take_shell_events(termole_session* session, termole_shell_batch* batch)
{
    if (session && session->implementation && batch) session->implementation->take_shell_events(*batch);
}

termole_links *TERMOLE_CALL termole_session_links(termole_session *session,int offset,
                                                 const termole_alphabet *alphabet,int copy)
{
    return session && session->implementation ?
        session->implementation->links(offset,alphabet,copy!=0) : nullptr;
}

termole_links *session_match_links(termole_session *session,int offset,const termole_alphabet *alphabet,
                                   bool copy,const char *pattern,bool urls)
{
    return session && session->implementation ?
        session->implementation->links(offset,alphabet,copy,pattern,urls) : nullptr;
}

int TERMOLE_CALL termole_session_directory_uri(termole_session *session,char *buffer,size_t capacity)
{
    return session && session->implementation && session->implementation->directory_uri(buffer,capacity);
}

void TERMOLE_CALL termole_session_set_cursor_default(termole_session* session, uint8_t code)
{
    if (session && session->implementation) session->implementation->set_cursor_default(code);
}

void termole_tray_allow_focused_notifications(termole_session *session, bool allow)
{
    if (session && session->implementation) session->implementation->allow_focused_notifications(allow);
}

void TERMOLE_CALL termole_session_set_light_theme(termole_session* session, int light)
{
    if (session && session->implementation) session->implementation->set_light_theme(light != 0);
}

void TERMOLE_CALL termole_session_set_alternate_scroll(termole_session* session, int enabled)
{
    if (session && session->implementation) session->implementation->set_alternate_scroll(enabled != 0);
}

int TERMOLE_CALL termole_session_report_mouse(termole_session* session, const termole_mouse_event* event)
{
    return session && session->implementation && session->implementation->report_mouse(event);
}

int TERMOLE_CALL termole_session_alternate_scroll(termole_session* session, int lines)
{
    return session && session->implementation && session->implementation->alternate_scroll(lines);
}

void TERMOLE_CALL termole_session_window_pixels(termole_session* session, termole_window_pixels pixels)
{
    if (session && session->implementation) session->implementation->window_pixels(pixels);
}

termole_status TERMOLE_CALL termole_session_visibility(termole_session* session, int visible)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        session->implementation->visibility(visible != 0);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_focus(termole_session* session, int gained)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        session->implementation->focus(gained != 0);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_prompt_offset(termole_session* session, int offset, int direction, int* out)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation || !out)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid prompt offset arguments");
        *out = session->implementation->prompt_offset(offset,direction);
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_document_state(termole_session* session,
                                                           termole_document_state* out)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation || !out)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid document state arguments");
        *out = session->implementation->document_state();
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_modes(termole_session* session,
                                                      termole_modes* out_modes)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_modes) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_modes is null");
        *out_modes = session->implementation->modes();
        return TERMOLE_STATUS_OK;
    });
}
termole_status TERMOLE_CALL termole_session_get_cursor(termole_session* session, uint16_t* out_column,
                                                       uint16_t* out_row, int* out_visible)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_column || !out_row || !out_visible)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "cursor outputs are null");
        const termole::Snapshot snapshot = session->implementation->snapshot(0);
        *out_column = snapshot.cursor_column;
        *out_row = snapshot.cursor_row;
        *out_visible = snapshot.cursor_visible ? 1 : 0;
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_scrollback_line_count(termole_session* session,
                                                                      size_t* out_count)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_count) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_count is null");
        *out_count = session->implementation->scrollback_line_count();
        return TERMOLE_STATUS_OK;
    });
}
static termole_status selection_text(bool block, bool pad,
    termole_session* session, int32_t start_row, int32_t start_column, int32_t end_row,
    int32_t end_column, char** out_text, size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_text || !out_size)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "selection outputs are null");
        return copy_string(
            session->implementation->selection_text(start_row, start_column, end_row, end_column, block, pad),
            out_text, out_size);
    });
}
termole_status session_legacy_selection(termole_session* session, int r, int c, int end_r, int end_c,
                                        char** text, size_t* size)
{
    return selection_text(false, true, session, r, c, end_r, end_c, text, size);
}

termole_status TERMOLE_CALL termole_session_get_selection_text(
    termole_session* session, int32_t r, int32_t c, int32_t end_r, int32_t end_c,
    char** out_text, size_t* out_size)
{
    return selection_text(false, false, session, r, c, end_r, end_c, out_text, out_size);
}
termole_status TERMOLE_CALL termole_session_get_block_text(
    termole_session* session, int32_t r, int32_t c, int32_t end_r, int32_t end_c,
    char** out_text, size_t* out_size)
{
    return selection_text(true, false, session, r, c, end_r, end_c, out_text, out_size);
}
termole_status TERMOLE_CALL termole_session_unit_range(termole_session* session,
    int64_t anchor, int64_t tip, int unit, int64_t* first, int64_t* last)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation || !first || !last)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid unit selection arguments");
        return session->implementation->unit_range(anchor,tip,unit,first,last)
            ? TERMOLE_STATUS_OK : TERMOLE_STATUS_INVALID_STATE;
    });
}
struct termole_paint_cache {
    termole::SessionFrame data{};
    bool alternate = false;
    ULONGLONG deadline = 0, limit = 0;
    size_t remaining = 0;

    // A TUI can hide its cursor, replace the header, then clear the tail
    // in separate writes. Only actual removal of old glyphs buys more time.
    bool retain(const termole::SessionFrame& next) {
        if (!alternate || !data.cursor_visible || next.cursor_visible ||
            next.columns != data.columns || next.rows != data.rows) return false;
        const auto now = GetTickCount64();
        if (deadline && now < deadline) return true;
        if (deadline && now >= limit) return false;
        size_t same = 0;
        for (size_t i = 0; i < data.cells.size(); ++i) {
            const auto& a = data.cells[i];
            const auto& b = next.cells[i];
            if (a.codepoint_count && a.codepoint_count <= TERMOLE_CELL_MAX_CODEPOINTS &&
                a.codepoints[0] > ' ' && a.codepoint_count == b.codepoint_count &&
                !std::memcmp(a.codepoints, b.codepoints, a.codepoint_count * sizeof(uint32_t))) ++same;
        }
        if (!same || (deadline && same >= remaining)) return false;
        if (!deadline) limit = now + 1600;
        remaining = same;
        deadline = std::min(limit, now + 320);
        return true;
    }
};

termole_status termole_painted_text(const termole_paint_cache *cache, uint64_t live_serial, int row, int col,
                                    int end_row, int end_col, char **text, size_t *size)
{
    if (!cache || !cache->alternate || cache->data.output_serial == live_serial)
        return TERMOLE_STATUS_EMPTY;
    if (!text) return TERMOLE_STATUS_INVALID_ARGUMENT;
    return guard([&]() -> termole_status {
        const auto& data = cache->data;
        termole::FrameSelection range;
        if (row < 0) {
            range.begin(0);
            range.focus = data.cells.size() - 1;
        } else {
            if (row >= data.rows || end_row < 0 || end_row >= data.rows)
                return TERMOLE_STATUS_EMPTY;
            auto index = [&](int r, int c) {
                return size_t(r) * data.columns + std::clamp(c, 0, int(data.columns) - 1);
            };
            range.begin(index(row, col));
            range.focus = index(end_row, end_col);
        }
        return copy_string(range.text(data), text, size);
    });
}

int termole_session_paint(termole_session *session,int offset,termole_paint_cache **cache,termole_frame *frame)
try {
    if (!session || !session->implementation || !cache || !frame) return 0;
    bool alternate = false;
    auto next=session->implementation->frame_after(0,offset,true,&alternate);
    if (!next) return 0;
    if (!*cache) *cache=new termole_paint_cache;
    if (alternate && (*cache)->retain(*next)) return PAINT_RETAINED;
    (*cache)->deadline = 0;
    (*cache)->alternate = alternate;
    (*cache)->data=std::move(*next);
    *frame=(*cache)->data.view();
    return 1;
} catch (...) { return 0; }

int termole_session_find(termole_session *s,termole_find *f,int op,const char *text,size_t n,int offset)
{
    return s && s->implementation && s->implementation->find(f,op,text,n,offset);
}

void termole_paint_free(termole_paint_cache *cache) { delete cache; }

termole_status TERMOLE_CALL termole_session_snapshot(termole_session* session, int32_t scroll_offset,
                                                     termole_cell* out_cells, size_t capacity,
                                                     size_t* out_required)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_required)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_required is null");
        const termole::Snapshot snapshot = session->implementation->snapshot(scroll_offset);
        const size_t needed = snapshot.cells.size();
        *out_required = needed;
        if (!out_cells) return TERMOLE_STATUS_OK;
        if (capacity < needed) {
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT,
                        "snapshot buffer is too small; use out_required");
        }
        for (size_t index = 0; index < needed; ++index) {
            const termole::Cell& cell = snapshot.cells[index];
            termole_cell& out = out_cells[index];
            memset(&out, 0, sizeof(out));
            out.width = cell.width == 0 ? 1 : cell.width;
            out.continuation = cell.continuation ? 1 : 0;
            out.sized = cell.sized;
            out.attributes = cell.attributes;
            termole::encode_underline(out,cell.underline_color);
            if (!cell.continuation) {
                out.codepoints[0] = static_cast<uint32_t>(
                    cell.character == 0 ? U' ' : cell.character);
                out.codepoint_count = 1;
                for (const char32_t combining : cell.combining) {
                    if (out.codepoint_count >= TERMOLE_CELL_MAX_CODEPOINTS) break;
                    out.codepoints[out.codepoint_count++] = static_cast<uint32_t>(combining);
                }
            }
            if (cell.foreground == termole::kColorDefault) {
                out.foreground_is_default = 1;
            } else {
                out.foreground = termole::color_rgb(cell.foreground);
                out.foreground_slot = termole::color_slot(cell.foreground);
            }
            if (cell.background == termole::kColorDefault) {
                out.background_is_default = 1;
            } else {
                out.background = termole::color_rgb(cell.background);
                out.background_slot = termole::color_slot(cell.background);
            }
        }
        return TERMOLE_STATUS_OK;
    });
}
termole_status TERMOLE_CALL termole_session_is_running(termole_session* session, int* out_running)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_running) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_running is null");
        session->implementation->pump_tui();
        *out_running = session->implementation->running() ? 1 : 0;
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_exit_code(termole_session* session,
                                                          int32_t* out_exit_code)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_exit_code) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_exit_code is null");
        const auto code = session->implementation->exit_code();
        if (!code) return fail(code.error().status, code.error().message);
        *out_exit_code = *code;
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_scrollback_text(termole_session* session,
                                                                char** out_text, size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_text) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_text is null");
        *out_text = nullptr;
        if (out_size) *out_size = 0;
        return copy_string(session->implementation->scrollback_text(), out_text, out_size);
    });
}

termole_status TERMOLE_CALL termole_session_get_command_output(termole_session* session,
                                                               char** out_text, size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation || !out_text)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid command output arguments");
        *out_text = nullptr;
        if (out_size) *out_size = 0;
        const auto output = session->implementation->command_output();
        if (output.empty()) return TERMOLE_STATUS_EMPTY;
        return copy_string(output, out_text, out_size);
    });
}

termole_status TERMOLE_CALL termole_session_poll_event(termole_session* session,
                                                       termole_event* out_event)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_event) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_event is null");
        if (out_event->size < sizeof(termole_event))
            return fail(TERMOLE_STATUS_ABI_MISMATCH, "termole_event is too small");

        termole::NativeSession::EventRecord event;
        if (!session->implementation->poll_event(event)) {
            out_event->type = TERMOLE_EVENT_NONE;
            out_event->exit_code = 0;
            out_event->text = nullptr;
            out_event->text_size = 0;
            return TERMOLE_STATUS_EMPTY;
        }

        out_event->type = event.type;
        out_event->exit_code = event.exit_code;
        out_event->text = nullptr;
        out_event->text_size = 0;
        if (!event.text.empty()) {
            char* buffer = static_cast<char*>(std::malloc(event.text.size() + 1));
            if (!buffer) return fail(TERMOLE_STATUS_OUT_OF_MEMORY, "out of memory");
            std::memcpy(buffer, event.text.data(), event.text.size());
            buffer[event.text.size()] = '\0';
            out_event->text = buffer;
            out_event->text_size = event.text.size();
        }
        return TERMOLE_STATUS_OK;
    });
}

termole_status TERMOLE_CALL termole_session_get_text_at(termole_session* session, int offset,
                                                       char** out_text, size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation || !out_text || offset < -1)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "invalid viewport arguments");
        return copy_string(session->implementation->screen_text(offset),out_text,out_size);
    });
}

termole_status TERMOLE_CALL termole_session_get_screen_text(termole_session* session, char** out_text,
                                                            size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_text) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_text is null");
        *out_text = nullptr;
        if (out_size) *out_size = 0;
        return copy_string(session->implementation->screen_text(), out_text, out_size);
    });
}

termole_status TERMOLE_CALL termole_session_get_title(termole_session* session, char** out_text,
                                                      size_t* out_size)
{
    return guard([&]() -> termole_status {
        if (!session || !session->implementation)
            return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "session is null");
        if (!out_text) return fail(TERMOLE_STATUS_INVALID_ARGUMENT, "out_text is null");
        *out_text = nullptr;
        if (out_size) *out_size = 0;
        return copy_string(termole::win::wide_to_utf8(session->implementation->title()), out_text,
                           out_size);
    });
}

void termole_session_mouse(termole_session *session, const char *type, int x, int y)
{
    if (session && session->implementation) session->implementation->mouse(type, x, y);
}
} // extern "C"
