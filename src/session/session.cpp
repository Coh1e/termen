#include "session/session.h"
#include "common/render_trace.h"
#include "session/tray_session.h"
#include "core/app_id.h"
#include "core/notification_policy.h"
#include "core/terminfo.h"
#include "core/legacy_selection.h"
#include "core/utf8.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace termole {
namespace {

Cell cell_from_c(const termole_cell& in)
{
    Cell out;
    out.character = in.codepoint_count > 0 ? static_cast<char32_t>(in.codepoints[0]) : U' ';
    out.width = in.width;
    out.sized = in.sized != 0;
    out.continuation = in.continuation != 0;
    for (uint8_t index = 1; index < in.codepoint_count; ++index)
        out.combining.push_back(static_cast<char32_t>(in.codepoints[index]));
    out.foreground = in.foreground_is_default ? kColorDefault :
        in.foreground_slot ? kIndexedColor + in.foreground_slot - 1 : in.foreground;
    out.background = in.background_is_default ? kColorDefault :
        in.background_slot ? kIndexedColor + in.background_slot - 1 : in.background;
    out.attributes = in.attributes & ~(TERMOLE_CELL_UNDERLINE_RGB | TERMOLE_CELL_UNDERLINE_INDEX);
    if (in.attributes & TERMOLE_CELL_UNDERLINE_INDEX) out.underline_color=kIndexedColor | in.underline_red;
    else if (in.attributes & TERMOLE_CELL_UNDERLINE_RGB)
        out.underline_color=(in.underline_red<<16) | (in.underline_green<<8) | in.underline_blue;
    return out;
}

template<class Read>
std::string read_text(Read read)
{
    size_t size = 0;
    if (read(nullptr, 0, &size) != TERMOLE_CORE_OUT_OF_SPACE || !size) return {};
    std::string result(size + 1, '\0');
    if (read(result.data(), result.size(), &size) != TERMOLE_CORE_OK) return {};
    result.resize(size);
    return result;
}

std::wstring utf8_to_wide_local(std::string_view text)
{
    if (text.empty()) return {};
    const int length = ::MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                             static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<size_t>(length), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                          result.data(), length);
    return result;
}

} // namespace

void NativeSession::on_write_pty(void* userdata, const void* data, size_t size)
{
    auto* session = static_cast<NativeSession*>(userdata);
    if (session && data && size) {
        const std::string_view bytes(static_cast<const char*>(data),size);
        // The protocol callback already holds mutex_. Don't let CSI replies
        // overtake a notification waiting for its actual tray state.
        if (!session->tray_.pending.empty() || session->tray_.busy)
            session->tray_.add(TRAY_REPLY,0,bytes);
        else
            (void)session->write_raw(bytes);
    }
}

void NativeSession::on_bell(void* userdata)
{
    auto* session = static_cast<NativeSession*>(userdata);
    if (session) session->push_event(TERMOLE_EVENT_BELL);
}

void NativeSession::on_title_changed(void* userdata)
{
    auto* session = static_cast<NativeSession*>(userdata);
    if (!session) return;
    char buffer[2049];
    size_t length = 0;
    if (termole_vt_title(session->vt_, buffer, sizeof(buffer), &length) == TERMOLE_CORE_OK) {
        session->push_event(TERMOLE_EVENT_TITLE_CHANGED, 0, std::string(buffer, length));
    }
}

NativeSession::NativeSession(uint16_t columns, uint16_t rows, uint32_t history)
{
    if (termole_vt_create_with_history(columns, rows, history, &vt_) != TERMOLE_CORE_OK) {
        vt_ = nullptr;
        return;
    }
    const termole_vt_callbacks callbacks{ this, &NativeSession::on_write_pty,
                                          &NativeSession::on_bell,
                                          &NativeSession::on_title_changed };
    (void)termole_vt_set_callbacks(vt_, &callbacks);
}

NativeSession::~NativeSession()
{
    try {
        (void)terminate();
    } catch (...) {
        // A destructor reached through the C ABI must never throw.
    }
    tui_close(tui_);
    termole_vt_free(vt_);
    vt_ = nullptr;
}

Result<std::shared_ptr<NativeSession>> NativeSession::create(const SessionOptions& options)
{
    if (options.columns != 0 &&
        (options.columns < kMinColumns || options.columns > kMaxColumns)) {
        return std::unexpected(make_error(TERMOLE_STATUS_INVALID_ARGUMENT,
                                          "columns must be between 1 and 1000"));
    }
    if (options.rows != 0 && (options.rows < kMinRows || options.rows > kMaxRows)) {
        return std::unexpected(
            make_error(TERMOLE_STATUS_INVALID_ARGUMENT, "rows must be between 1 and 1000"));
    }

    const uint16_t columns = options.columns == 0 ? 80 : options.columns;
    const uint16_t rows = options.rows == 0 ? 24 : options.rows;

    auto session = std::shared_ptr<NativeSession>(new NativeSession(columns, rows, options.scrollback_lines));
    session->data_event_.reset(::CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!session->data_event_) {
        return std::unexpected(win::system_error("CreateEventW", ::GetLastError()));
    }
    if (!session->vt_) return std::unexpected(make_error(TERMOLE_STATUS_OUT_OF_MEMORY, "VT creation failed"));
    if (options.graphics.initial_cell_width && options.graphics.initial_cell_height &&
        termole_vt_resize_grid(session->vt_,columns,rows,options.graphics.initial_cell_width,
                               options.graphics.initial_cell_height)!=TERMOLE_CORE_OK)
        return std::unexpected(make_error(TERMOLE_STATUS_INVALID_ARGUMENT,"invalid initial cell size"));
    termole_vt_set_width(session->vt_, options.width_policy);
    for (const auto& entry : options.environment)
        if (entry.starts_with(L"TERM="))
            termole_vt_set_terminfo(session->vt_,win::wide_to_utf8(entry.substr(5)).c_str());
    termole_vt_set_light_theme(session->vt_, options.light_theme);
    vt_allow_focused_notifications(session->vt_, options.allow_focused_notifications);
    termole_vt_set_colors(session->vt_,options.colors);
    vt_configure_graphics(session->vt_,options.graphics,options.colors.background);
    if (options.tray_controls) termole_vt_use_tray(session->vt_,&session->tray_);
    termole_vt_reset_shell_events(session->vt_, options.shell_events);
    termole_vt_set_cursor_default(session->vt_, options.cursor_default);
    termole_vt_set_alternate_scroll(session->vt_, !options.disable_alternate_scroll);
    if (options.tui) {
        termole_vt_set_callbacks(session->vt_, nullptr);
        session->tui_ = tui_open(options.tui, session->vt_, columns, rows);
        if (!session->tui_) return std::unexpected(make_error(TERMOLE_STATUS_SYSTEM_ERROR, "TUI load failed"));
        return session;
    }
    auto pty = platform::WindowsPty::spawn_native(options);
    if (!pty) return std::unexpected(std::move(pty.error()));
    session->pty_ = std::move(*pty);
    // Only standalone windows have a GUI-owned session. SDK callers retain
    // synchronous WriteFile completion and error reporting.
    if (options.tray_controls) {
        session->input_.reset(pipe_writer_start(session->pty_->input_handle(),false));
        if (!session->input_)
            return std::unexpected(make_error(TERMOLE_STATUS_SYSTEM_ERROR,"cannot start input writer"));
    }

    // The reader holds a raw pointer, not a shared_ptr: the NativeSession's
    // destructor joins this thread, and a shared_ptr cycle here would keep the
    // session (and its process tree) alive forever after termole_session_destroy.
    session->reader_ = std::thread([pointer = session.get()] { pointer->read_loop(); });
    session->exit_thread_ = std::thread([pointer = session.get()] { pointer->exit_loop(); });
    return session;
}

void NativeSession::pump_tui()
{
    if (!tui_ || !running()) return;
    int code = 0;
    if (!tui_poll(tui_, &code)) {
        exit_code_.store(code);
        running_.store(false);
        push_event(TERMOLE_EVENT_EXITED, code);
    }
    revision_ = tui_revision(tui_);
}

uint64_t NativeSession::view_delay(HWND window,bool configure,uint32_t lower,uint32_t upper)
{
    std::lock_guard lock(mutex_);
    for (auto& observer : observers_) if (observer.window==window) {
        if (configure) render_configure(&observer.batch,lower,upper);
        return render_remaining(&observer.batch,render_ticks());
    }
    return 0;
}

void NativeSession::view_notify(HWND window, view_notification action)
{
    std::lock_guard lock(mutex_);
    auto it = std::find_if(observers_.begin(), observers_.end(),
                           [window](const Observer& o) { return o.window == window; });
    if (action == VIEW_ATTACH) {
        if (it == observers_.end()) observers_.push_back({window, false});
    } else if (it != observers_.end()) {
        if (action == VIEW_DETACH) observers_.erase(it);
        else {
            it->pending=false;
            it->batch.due=0;
        }
    }
}

void NativeSession::read_loop()
{
    std::array<char, 32 * 1024> buffer{};
    for (;;) {
        TRACE_TIME(read_start);
        const auto read = pty_->read_output(buffer.data(), buffer.size());
        TRACE_TIME(read_end);
        if (!read) {
            push_event(TERMOLE_EVENT_ERROR, 0, read.error().message);
            break;
        }
        if (*read == 0) break;
        {
            std::unique_lock lock(mutex_);
            TRACE_TIME(locked);
            // Bound queued work to the high water mark plus one PTY read.
            if (tray_.bytes >= 65536) {
                // Publish before checking stop. Consumption holds mutex_, but
                // termination must also wake us without acquiring that lock.
                tray_waiting_.store(true);
                if (stopping_.load()) {
                    tray_waiting_.store(false);
                } else {
                    lock.unlock();
                    tray_waiting_.wait(true);
                    lock.lock();
                }
            }
            TRACE_TIME(parse_start);
            if (vt_ && !stopping_.load()) (void)termole_vt_feed(vt_, buffer.data(), *read);
            ++revision_;
            TRACE_TIME(parsed);
            TRACE_BIND(this,revision_);
            TRACE_SPAN("read_including_idle",read_start,read_end,*read);
            TRACE_SPAN("reader_lock",read_end,locked,0);
            TRACE_SPAN("backpressure",locked,parse_start,0);
            TRACE_SPAN("vt",parse_start,parsed,*read);
            // One wake-up per view until its next paint. Never synchronously
            // call a window procedure while holding the session lock.
            for (auto& observer : observers_) {
                if (observer.batch.lower && observer.batch.upper) render_extend(&observer.batch,render_ticks());
                if (!observer.pending)
                    observer.pending = ::PostMessageW(observer.window, TERMOLE_VIEW_OUTPUT, 0, 0) != FALSE;
            }
        }
        if (data_event_) ::SetEvent(data_event_.get());
    }

    const int32_t process_exit_code = pty_->wait_for_exit();
    exit_code_.store(process_exit_code, std::memory_order_release);
    running_.store(false, std::memory_order_release);
    push_event(TERMOLE_EVENT_EXITED, static_cast<int32_t>(process_exit_code));
    if (data_event_) ::SetEvent(data_event_.get());
}

void NativeSession::exit_loop()
{
    (void)pty_->wait_for_exit();
    pipe_writer_stop(input_.get());
    // A descendant can inherit the PTY output writer as stderr. Waiting
    // for EOF before terminating the job would then block session exit.
    // The root has already exited, so its status is immutable.
    (void)pty_->terminate_process(false);
    // Closing the pseudoconsole lets the reader drain the final bytes before
    // the session reports completion.
    pty_->close_console();
}

void NativeSession::push_event(termole_event_type type, int32_t exit_code, std::string text)
{
    constexpr size_t kMaxEventQueue = 256;
    std::lock_guard lock(event_mutex_);

    if (type == TERMOLE_EVENT_TITLE_CHANGED && !events_.empty() &&
        events_.back().type == TERMOLE_EVENT_TITLE_CHANGED) {
        events_.back().text = std::move(text);
    } else {
        if (events_.size() >= kMaxEventQueue) {
            const auto disposable = std::find_if(
                events_.begin(), events_.end(), [](const EventRecord& event) {
                    return event.type != TERMOLE_EVENT_EXITED && event.type != TERMOLE_EVENT_ERROR;
                });
            if (disposable != events_.end()) events_.erase(disposable);
            else events_.pop_front();
        }
        events_.push_back(EventRecord{ type, exit_code, std::move(text) });
    }
    if (data_event_) ::SetEvent(data_event_.get());
}

bool NativeSession::poll_event(EventRecord& out)
{
    std::lock_guard lock(event_mutex_);
    if (events_.empty()) return false;
    out = std::move(events_.front());
    events_.pop_front();
    return true;
}

Result<int32_t> NativeSession::exit_code() const
{
    if (running()) {
        return std::unexpected(
            make_error(TERMOLE_STATUS_INVALID_STATE, "session is still running"));
    }
    return exit_code_.load(std::memory_order_acquire);
}

std::string NativeSession::command_output() const
{
    std::lock_guard lock(mutex_);
    return read_text([&](char* data, size_t capacity, size_t* size) {
        return termole_vt_command_output(vt_, data, capacity, size);
    });
}

std::string NativeSession::scrollback_text() const
{
    std::lock_guard lock(mutex_);
    return read_text([&](char* data, size_t capacity, size_t* size) {
        return termole_vt_history_text(vt_, data, capacity, size);
    });
}

bool NativeSession::unit_range(int64_t anchor, int64_t tip, int unit, int64_t* first, int64_t* last) const
{
    std::lock_guard lock(mutex_);
    return termole_vt_unit_range(vt_,anchor,tip,unit,first,last)==TERMOLE_CORE_OK;
}

int NativeSession::prompt_offset(int offset,int direction) const
{
    std::lock_guard lock(mutex_);
    return termole_vt_prompt_offset(vt_,offset,direction);
}

termole_document_state NativeSession::document_state() const
{
    std::lock_guard lock(mutex_);
    termole_document_state state{};
    if (vt_) (void)termole_vt_document_state(vt_, &state);
    return state;
}

size_t NativeSession::scrollback_line_count() const
{
    std::lock_guard lock(mutex_);
    if (!vt_) return 0;
    uint32_t history = 0;
    if (termole_vt_history_rows(vt_, &history) != TERMOLE_CORE_OK) return 0;
    return history;
}

Result<void> NativeSession::terminate()
{
    std::lock_guard terminate_lock(terminate_mutex_);
    if (stopping_.exchange(true)) return {};
    release_tray_reader();

    const bool was_running = running_.exchange(false, std::memory_order_acq_rel);
    if (!pty_) return {};
    pipe_writer_stop(input_.get());
    auto terminated = pty_->terminate_process(was_running);
    pty_->close_input();
    // Keep the reader draining while the pseudoconsole closes.
    pty_->close_console();

    try {
        if (reader_.joinable()) reader_.join();
        if (exit_thread_.joinable()) exit_thread_.join();
    } catch (const std::exception& exception) {
        if (terminated)
            return std::unexpected(make_error(TERMOLE_STATUS_SYSTEM_ERROR, exception.what()));
    }

    return terminated;
}

Result<void> NativeSession::write(std::string_view bytes)
{
    return write_raw(bytes);
}

Result<void> NativeSession::write_raw(std::string_view bytes)
{
    if (bytes.empty()) return {};
    if (!running() || stopping_.load(std::memory_order_acquire)) {
        return std::unexpected(make_error(TERMOLE_STATUS_INVALID_STATE, "session input is closed"));
    }
    if (tui_) {
        tui_key(tui_, bytes.data(), bytes.size());
        return {};
    }
    if (input_) {
        if (!pipe_writer_enqueue(input_.get(),bytes.data(),bytes.size()))
            return std::unexpected(make_error(TERMOLE_STATUS_INVALID_STATE,"window input closed or queue full"));
        return {};
    }
    return pty_->write_input(bytes);
}

Result<void> NativeSession::send_key(termole_key key)
{
    const bool application = application_cursor();
    const char* bytes = nullptr;
    switch (key) {
    case TERMOLE_KEY_ENTER:
        bytes = "\r";
        break;
    case TERMOLE_KEY_TAB:
        bytes = "\t";
        break;
    case TERMOLE_KEY_BACKSPACE:
        bytes = "\x7f";
        break;
    case TERMOLE_KEY_ESCAPE:
        bytes = "\x1b";
        break;
    case TERMOLE_KEY_ARROW_UP:
        bytes = application ? "\x1bOA" : "\x1b[A";
        break;
    case TERMOLE_KEY_ARROW_DOWN:
        bytes = application ? "\x1bOB" : "\x1b[B";
        break;
    case TERMOLE_KEY_ARROW_RIGHT:
        bytes = application ? "\x1bOC" : "\x1b[C";
        break;
    case TERMOLE_KEY_ARROW_LEFT:
        bytes = application ? "\x1bOD" : "\x1b[D";
        break;
    case TERMOLE_KEY_HOME:
        bytes = application ? "\x1bOH" : "\x1b[H";
        break;
    case TERMOLE_KEY_END:
        bytes = application ? "\x1bOF" : "\x1b[F";
        break;
    case TERMOLE_KEY_DELETE:
        bytes = "\x1b[3~";
        break;
    case TERMOLE_KEY_INSERT:
        bytes = "\x1b[2~";
        break;
    case TERMOLE_KEY_PAGE_UP:
        bytes = "\x1b[5~";
        break;
    case TERMOLE_KEY_PAGE_DOWN:
        bytes = "\x1b[6~";
        break;
    case TERMOLE_KEY_CTRL_C:
        bytes = "\x03";
        break;
    case TERMOLE_KEY_CTRL_D:
        bytes = "\x04";
        break;
    default:
        return std::unexpected(make_error(TERMOLE_STATUS_INVALID_ARGUMENT, "unknown key"));
    }

    return write_raw(bytes);
}

Result<void> NativeSession::resize(uint16_t columns, uint16_t rows, uint16_t width, uint16_t height)
{
    if (columns < kMinColumns || columns > kMaxColumns || rows < kMinRows || rows > kMaxRows) {
        return std::unexpected(make_error(TERMOLE_STATUS_INVALID_ARGUMENT,
                                          "columns and rows must be between 1 and 1000"));
    }

    std::lock_guard terminate_lock(terminate_mutex_);
    if (stopping_.load(std::memory_order_acquire)) {
        return std::unexpected(
            make_error(TERMOLE_STATUS_INVALID_STATE, "session is already terminated"));
    }

    {
        std::lock_guard lock(mutex_);
        if (vt_ && termole_vt_resize_grid(vt_, columns, rows, width, height) != TERMOLE_CORE_OK)
            return std::unexpected(make_error(TERMOLE_STATUS_SYSTEM_ERROR, "VT resize failed"));
        ++revision_;
    }
    if (tui_) {
        tui_resize(tui_, columns, rows);
        return {};
    }
    auto resized = pty_->resize_console(columns, rows);
    if (!resized) return resized;
    if (data_event_) ::SetEvent(data_event_.get());
    return {};
}

bool NativeSession::attach_view() noexcept
{
    bool expected = false;
    return view_attached_.compare_exchange_strong(expected, true, std::memory_order_acq_rel);
}

void NativeSession::detach_view() noexcept
{
    view_attached_.store(false, std::memory_order_release);
}

Snapshot NativeSession::snapshot(int scroll_offset) const
{
    std::lock_guard lock(mutex_);
    Snapshot result;
    if (!vt_) return result;
    const termole_frame* frame = nullptr;
    if (termole_vt_frame(vt_, &frame) != TERMOLE_CORE_OK || !frame) return result;
    uint32_t history = 0;
    (void)termole_vt_history_rows(vt_, &history);
    result.columns = frame->columns;
    result.rows = frame->rows;
    result.cells.assign(static_cast<size_t>(frame->columns) * frame->rows, Cell{});
    const int offset = std::clamp(scroll_offset, 0, static_cast<int>(history));
    for (int row = 0; row < frame->rows; ++row) {
        for (int column = 0; column < frame->columns; ++column) {
            const size_t index = static_cast<size_t>(row) * frame->columns + column;
            if (row >= offset) {
                result.cells[index] = cell_from_c(frame->cells[
                    static_cast<size_t>(row - offset) * frame->columns + column]);
                continue;
            }
            termole_cell cell;
            if (termole_vt_cell(vt_, static_cast<int>(history) - offset + row, column, &cell) ==
                TERMOLE_CORE_OK) {
                result.cells[index] = cell_from_c(cell);
            }
        }
    }
    result.cursor_column = frame->cursor_column;
    result.cursor_row = frame->cursor_row;
    result.cursor_visible = offset == 0 && frame->cursor_visible != 0;
    termole_modes modes{};
    result.first_document_row = static_cast<int>(history) - offset;
    result.live_alternate_screen = offset == 0 &&
        termole_vt_modes(vt_, &modes) == TERMOLE_CORE_OK && modes.alternate_screen;
    return result;
}

std::optional<SessionFrame> NativeSession::frame_after(uint64_t revision,int offset,bool force,bool *alternate) const
{
    TRACE_TIME(request);
    std::lock_guard lock(mutex_);
    TRACE_TIME(acquired);
    if (!vt_ || (!force && revision_ == revision) || termole_vt_render_delay(vt_)) return std::nullopt;
    const termole_frame* frame = nullptr;
    if (frame_at(vt_,offset,&frame) != TERMOLE_CORE_OK || !frame) return std::nullopt;
    if (alternate) {
        termole_modes modes{};
        *alternate = termole_vt_modes(vt_, &modes) == TERMOLE_CORE_OK && modes.alternate_screen;
    }
    auto snapshot=SessionFrame::copy(revision_,*frame);
    TRACE_BIND(this,revision_);
    TRACE_SPAN("view_lock",request,acquired,0);
    TRACE_SPAN("snapshot",acquired,render_ticks(),snapshot.cells.size());
    return snapshot;
}

void NativeSession::set_width(termole_width_policy policy)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_width(vt_, policy);
}

bool NativeSession::set_word_delimiters(const char* text)
{
    std::lock_guard lock(mutex_);
    return termole_vt_set_word_delimiters(vt_,text)==TERMOLE_CORE_OK;
}

void NativeSession::set_colors(termole_color_defaults colors,const vt_graphics_config *graphics)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_colors(vt_,colors);
    if (graphics) vt_configure_graphics(vt_,*graphics,colors.background);
    ++revision_;
}

void NativeSession::set_osc52(osc52_policy policy)
{
    std::lock_guard lock(mutex_);
    vt_osc52_policy(vt_,policy);
}

bool NativeSession::check_osc52(uint64_t epoch, std::string_view reply)
{
    std::lock_guard lock(mutex_);
    if (!vt_ || tui_ || stopping_.load() || vt_osc52_epoch(vt_) != epoch) return false;
    return reply.empty() || write_raw(reply).has_value();
}

notice_icon *NativeSession::get_icon(unsigned index)
{
    std::lock_guard lock(mutex_);
    return vt_notice_icon(vt_,index);
}

void NativeSession::take_osc52(osc52_batch *batch)
{
    std::lock_guard lock(mutex_);
    vt_osc52_take(vt_,batch);
}

void NativeSession::active_notification(const termole_notification *message)
{
    std::lock_guard lock(mutex_);
    termole_vt_active_notification(vt_,message);
}

void NativeSession::reset_shell_events(bool enable)
{
    std::lock_guard lock(mutex_);
    termole_vt_reset_shell_events(vt_, enable);
}

bool NativeSession::find(termole_find *f,int op,const char *text,size_t n,int offset)
{
    std::lock_guard lock(mutex_);
    if (!find_apply(vt_,f,op,text,n,offset)) return false;
    if (!f->active) termole_vt_clear_selection(vt_);
    return true;
}

termole_links *NativeSession::links(int offset,const termole_alphabet *alphabet,bool copy,const char *pattern,bool urls) const
{
    std::lock_guard lock(mutex_);
    return termole_links_match(vt_,offset,alphabet,copy,pattern,urls);
}

bool NativeSession::directory_uri(char *buffer,size_t capacity) const
{
    std::lock_guard lock(mutex_);
    return termole_vt_directory_uri(vt_,buffer,capacity)==TERMOLE_CORE_OK;
}

bool NativeSession::take_app_id(char *id)
{
    std::lock_guard lock(mutex_);
    return termole_vt_take_app_id(vt_,id);
}

void NativeSession::take_shell_events(termole_shell_batch& batch)
{
    std::lock_guard lock(mutex_);
    termole_vt_take_shell_events(vt_, &batch);
    tray_.take();
    release_tray_reader();
}

void NativeSession::dispatch_tray(tray_dispatch dispatch, void *context)
{
    // UI thread only. Calls into the shell and writes to ConPTY must run
    // outside mutex_, while the reader continues into the next batch.
    if (tray_.draining.empty()) return;
    for (const auto& event : tray_.draining)
        dispatch(context,event.action,event.index,event.data.c_str(),event.data.size());
    tray_.draining.clear();
    std::lock_guard lock(mutex_);
    tray_.busy = false;
}

void NativeSession::set_cursor_default(uint8_t code)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_cursor_default(vt_, code);
    ++revision_;
}

void NativeSession::allow_focused_notifications(bool allow)
{
    std::lock_guard lock(mutex_);
    vt_allow_focused_notifications(vt_, allow);
}

void NativeSession::set_light_theme(bool light)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_light_theme(vt_, light);
}

void NativeSession::set_alternate_scroll(bool enabled)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_alternate_scroll(vt_, enabled);
}

bool NativeSession::alternate_scroll(int lines)
{
    std::lock_guard lock(mutex_);
    return termole_vt_alternate_scroll(vt_, lines) != 0;
}

bool NativeSession::report_mouse(const termole_mouse_event* event)
{
    std::lock_guard lock(mutex_);
    return termole_vt_report_mouse(vt_, event) != 0;
}

void NativeSession::window_pixels(termole_window_pixels pixels)
{
    std::lock_guard lock(mutex_);
    termole_vt_window_pixels(vt_,pixels);
}

void NativeSession::visibility(bool visible)
{
    std::lock_guard lock(mutex_);
    if (vt_) (void)termole_vt_visibility(vt_,visible);
}

void NativeSession::focus(bool gained)
{
    std::lock_guard lock(mutex_);
    if (vt_) (void)termole_vt_focus(vt_, gained);
}

termole_modes NativeSession::modes() const
{
    std::lock_guard lock(mutex_);
    termole_modes result{};
    if (vt_) (void)termole_vt_modes(vt_, &result);
    return result;
}

std::string NativeSession::selection_text(int start_row, int start_column, int end_row,
                                          int end_column, bool block, bool pad) const
{
    std::lock_guard lock(mutex_);
    if (pad && !block) return legacy_selection(vt_, start_row, start_column, end_row, end_column);
    return read_text([&](char* data, size_t capacity, size_t* size) {
        return (block ? termole_vt_block_text : termole_vt_selection_text)(vt_, start_row, start_column, end_row, end_column,
                                         data, capacity, size);
    });
}

std::pair<uint16_t, uint16_t> NativeSession::size() const
{
    const auto state = document_state();
    return { state.columns, state.rows };
}

std::string NativeSession::screen_text(int offset) const
{
    std::lock_guard lock(mutex_);
    return read_text([&](char* data, size_t capacity, size_t* size) {
        return termole_vt_text_at(vt_, offset, data, capacity, size);
    });
}

std::wstring NativeSession::title() const
{
    std::lock_guard lock(mutex_);
    if (!vt_) return {};
    size_t needed = 0;
    if (termole_vt_title(vt_, nullptr, 0, &needed) != TERMOLE_CORE_OUT_OF_SPACE) return {};
    std::vector<char> buffer(needed + 1);
    if (termole_vt_title(vt_, buffer.data(), buffer.size(), &needed) != TERMOLE_CORE_OK) return {};
    return utf8_to_wide_local(std::string_view(buffer.data(), needed));
}

uint8_t NativeSession::mouse_mode() const
{
    std::lock_guard lock(mutex_);
    termole_modes modes;
    if (!vt_ || termole_vt_modes(vt_, &modes) != TERMOLE_CORE_OK) return 0;
    return modes.mouse_tracking;
}

bool NativeSession::sgr_mouse() const
{
    std::lock_guard lock(mutex_);
    termole_modes modes;
    if (!vt_ || termole_vt_modes(vt_, &modes) != TERMOLE_CORE_OK) return false;
    return modes.mouse_sgr != 0;
}

bool NativeSession::bracketed_paste() const
{
    std::lock_guard lock(mutex_);
    termole_modes modes;
    if (!vt_ || termole_vt_modes(vt_, &modes) != TERMOLE_CORE_OK) return false;
    return modes.bracketed_paste != 0;
}

bool NativeSession::application_cursor() const
{
    std::lock_guard lock(mutex_);
    termole_modes modes;
    if (!vt_ || termole_vt_modes(vt_, &modes) != TERMOLE_CORE_OK) return false;
    return modes.application_cursor != 0;
}

} // namespace termole
