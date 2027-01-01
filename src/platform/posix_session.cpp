#include "common/diagnostic.h"
#include "platform/posix_session.h"
#include "common/render_trace.h"
#include "platform/posix_view.h"
#include "core/app_id.h"
#include "core/notification_policy.h"
#include "core/terminfo.h"

#include <algorithm>
#include <utility>
#include <cstdlib>
#ifdef __linux__
#include <cerrno>
#include <sys/eventfd.h>
#include <unistd.h>
#endif

namespace termole::platform {

std::unique_ptr<PosixSession> PosixSession::create(const PosixSessionOptions& options,
                                                    std::string& error)
{
    std::unique_ptr<PosixSession> session(new PosixSession());
    session->pty_ = Pty::spawn(
        PtyOptions{ options.arguments, options.working_directory, options.columns, options.rows, options.pipe_io, options.pipe_error, options.environment, options.confirm_exec, options.streams, options.login_shell },
        error);
    if (!session->pty_) return nullptr;
    if (termole_vt_create_with_history(options.columns, options.rows, options.scrollback_lines, &session->vt_) != TERMOLE_CORE_OK) {
        error = "could not create the terminal core";
        session->stop();
        return nullptr;
    }
    termole_vt_window_pixels(session->vt_,options.pixels);
    termole_vt_resize_grid(session->vt_, options.columns, options.rows, options.cell_width, options.cell_height);
    termole_vt_set_width(session->vt_, options.width_policy);
    for (const auto& entry : options.environment)
        if (entry.starts_with("TERM="))
            termole_vt_set_terminfo(session->vt_,entry.c_str()+5);
    termole_vt_set_light_theme(session->vt_, options.light_theme);
    vt_allow_focused_notifications(session->vt_, options.allow_focused_notifications);
    termole_vt_set_colors(session->vt_,options.colors);
    vt_configure_graphics(session->vt_,options.graphics,options.colors.background);
    termole_vt_reset_shell_events(session->vt_, options.shell_events);
    termole_vt_set_cursor_default(session->vt_, options.cursor_default);
    termole_vt_set_alternate_scroll(session->vt_, !options.disable_alternate_scroll);
    const termole_vt_callbacks callbacks = {
        session.get(), [](void *ctx, const void *data, size_t size) {
            auto *s = static_cast<PosixSession *>(ctx);
            // Queue while holding the VT lock so UI focus reports and reader
            // replies preserve their order. Only the writer touches the PTY.
            std::string error;
            (void)s->write({static_cast<const char *>(data), size}, error);
        }, nullptr, nullptr
    };
    termole_vt_set_callbacks(session->vt_, &callbacks);
    session->writer_ = std::thread([raw = session.get()] { raw->write_loop(); });
    session->reader_ = std::thread([raw = session.get()] { raw->read_loop(); });
    return session;
}

PosixSession::~PosixSession()
{
    stop();
#ifdef __linux__
    if (output_fd_ >= 0) ::close(output_fd_);
#endif
    if (vt_) {
        termole_vt_free(vt_);
        vt_ = nullptr;
    }
}

int PosixSession::output_fd()
{
    std::lock_guard lock(mutex_);
#ifdef __linux__
    if (output_fd_ < 0) output_fd_ = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
#endif
    return output_fd_;
}

// Called under mutex_. The counter coalesces bursts. EAGAIN means a wakeup
// is already pending, so the reader never waits on a slow or hidden window.
void PosixSession::notify_output()
{
#ifdef __linux__
    if (output_fd_ >= 0)
        while (::eventfd_write(output_fd_, 1) < 0 && errno == EINTR) {}
#endif
}

void PosixSession::read_loop()
{
#ifdef __linux__
    auto& buffer = read_buffer_;
#else
    char buffer[4096];
#endif
    for (;;) {
        TRACE_TIME(read_start);
        const ssize_t read = pty_ ? pty_->read(buffer, sizeof(buffer)) : 0;
        TRACE_TIME(read_end);
        if (read <= 0) break;
        // Preserve one wakeup for cheap bursts. For expensive output, publish
        // progress and release the session lock at the first slice boundary
        // after 1 ms so input and resize need not wait for the full read.
        const size_t total = static_cast<size_t>(read);
        size_t offset = 0;
        while (offset < total) {
            TRACE_TIME(request);
            std::lock_guard lock(mutex_);
            const size_t begin = offset;
            const uint64_t parse_start = render_ticks();
            do {
                const size_t chunk = std::min<size_t>(total-offset, 32*1024);
                if (vt_) (void)termole_vt_feed(vt_, buffer+offset, chunk);
                offset += chunk;
            } while (offset < total && render_ticks()-parse_start < 10000);
            ++revision_;
            const uint64_t parsed = render_ticks();
            TRACE_BIND(this,revision_);
            if (!begin) TRACE_SPAN("read_including_idle",read_start,read_end,total);
            TRACE_SPAN("reader_lock",request,parse_start,0);
            TRACE_SPAN("vt",parse_start,parsed,offset-begin);
            if (batch_.lower && batch_.upper) render_extend(&batch_,parsed);
            notify_output();
        }
    }
    cancel_writes();
    const int code = pty_ ? pty_->wait() : -1;
    std::lock_guard lock(mutex_);
    exit_code_ = code;
    stopped_ = true;
    batch_.due=0;
    notify_output();
}

bool PosixSession::write(std::string_view bytes, std::string& error)
{
    if (bytes.empty()) return true;
    std::lock_guard lock(input_mutex_);
    if (input_closed_) { error = "PTY is closed"; return false; }
    if (bytes.size() > POSIX_INPUT_QUEUE_LIMIT - queued_bytes_) {
        error = "PTY input queue is full";
        return false;
    }
    pending_input_.append(bytes);
    queued_bytes_ += bytes.size();
    input_ready_.notify_one();
    return true;
}

void PosixSession::cancel_writes()
{
    std::lock_guard lock(input_mutex_);
    input_closed_ = true;
    pending_input_.clear();
    input_ready_.notify_one();
}

void PosixSession::write_loop()
{
    std::string batch;
    for (;;) {
        {
            std::unique_lock lock(input_mutex_);
            input_ready_.wait(lock, [this] { return input_closed_ || !pending_input_.empty(); });
            if (input_closed_) return;
            batch.swap(pending_input_);
        }
        const auto sent = pty_->write(batch.data(), batch.size());
        if (sent < 0 || static_cast<size_t>(sent) != batch.size()) {
            cancel_writes();
            return;
        }
        {
            std::lock_guard lock(input_mutex_);
            queued_bytes_ -= batch.size();
        }
        if (batch.capacity() > 65536) std::string{}.swap(batch);
        else batch.clear();
    }
}

bool PosixSession::resize(unsigned short columns, unsigned short rows, std::string& error, uint16_t width, uint16_t height)
{
    if (!columns || !rows || columns > 1000 || rows > 1000) {
        error = "terminal rows and columns must be between 1 and 1000";
        return false;
    }
    if (!pty_) { error = "PTY is closed"; return false; }
    // TIOCSWINSZ can immediately trigger a child redraw. Keep the reader
    // from feeding that redraw to the old grid before the resize commits.
    std::lock_guard lock(mutex_);
    if (!pty_->resize(columns, rows, error)) return false;
    if (termole_vt_resize_grid(vt_, columns, rows, width, height) != TERMOLE_CORE_OK) {
        error = "could not resize the terminal core";
        return false;
    }
    ++revision_;
    return true;
}

void PosixSession::configure_render(uint32_t lower,uint32_t upper)
{
    std::lock_guard lock(mutex_);
    render_configure(&batch_,lower,upper);
}

uint64_t PosixSession::render_wait() const
{
    std::lock_guard lock(mutex_);
    if (!batch_.due) return 0;
    uint64_t now=render_ticks();
    // An expired deadline between frame_after and poll needs an immediate retry.
    return now>=batch_.due ? 1 : batch_.due-now;
}

std::optional<PosixFrame> PosixSession::frame_after(uint64_t revision) const
{
    TRACE_TIME(request);
    std::lock_guard lock(mutex_);
    TRACE_TIME(acquired);
    if (batch_.due && render_remaining(&batch_,render_ticks())) return std::nullopt;
    if (revision_ == revision || termole_vt_render_delay(vt_)) return std::nullopt;
    const termole_frame* frame = nullptr;
    if (termole_vt_frame(vt_, &frame) != TERMOLE_CORE_OK || !frame) return std::nullopt;
    auto snapshot=PosixFrame::copy(revision_,*frame);
    TRACE_BIND(this,revision_);
    TRACE_SPAN("view_lock",request,acquired,0);
    TRACE_SPAN("snapshot",acquired,render_ticks(),snapshot.cells.size());
    return snapshot;
}

bool PosixSession::running() const
{
    std::lock_guard lock(mutex_);
    return !stopped_;
}

void PosixSession::set_width(termole_width_policy policy)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_width(vt_, policy);
}

bool PosixSession::set_word_delimiters(const char* text)
{
    std::lock_guard lock(mutex_);
    return termole_vt_set_word_delimiters(vt_,text)==TERMOLE_CORE_OK;
}

void PosixSession::set_colors(termole_color_defaults colors,const vt_graphics_config *graphics)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_colors(vt_,colors);
    if (graphics) vt_configure_graphics(vt_,*graphics,colors.background);
    ++revision_;
}

void PosixSession::set_osc52(osc52_policy policy)
{
    std::lock_guard lock(mutex_);
    vt_osc52_policy(vt_,policy);
}

bool PosixSession::check_osc52(uint64_t epoch,std::string_view reply)
{
    std::lock_guard lock(mutex_);
    if (!vt_ || stopped_ || vt_osc52_epoch(vt_)!=epoch) return false;
    std::string error;
    return reply.empty() || write(reply,error);
}

notice_icon *PosixSession::get_icon(unsigned index)
{
    std::lock_guard lock(mutex_);
    return vt_notice_icon(vt_,index);
}

void PosixSession::take_osc52(osc52_batch *batch)
{
    std::lock_guard lock(mutex_);
    vt_osc52_take(vt_,batch);
}

void PosixSession::active_notification(const termole_notification *notice)
{
    std::lock_guard lock(mutex_);
    termole_vt_active_notification(vt_,notice);
}

void PosixSession::reset_shell_events(bool enable)
{
    std::lock_guard lock(mutex_);
    termole_vt_reset_shell_events(vt_, enable);
}

bool PosixSession::find(termole_find *f,int op,const char *text,size_t n,int offset)
{
    std::lock_guard lock(mutex_);
    if (!find_apply(vt_,f,op,text,n,offset)) return false;
    ++revision_;
    return true;
}

termole_links *PosixSession::links(int offset,const termole_alphabet *alphabet,bool copy,const char *pattern,bool urls) const
{
    std::lock_guard lock(mutex_);
    return termole_links_match(vt_,offset,alphabet,copy,pattern,urls);
}

bool PosixSession::directory_uri(char *buffer,size_t capacity) const
{
    std::lock_guard lock(mutex_);
    return termole_vt_directory_uri(vt_,buffer,capacity)==TERMOLE_CORE_OK;
}

bool PosixSession::take_app_id(char *id)
{
    std::lock_guard lock(mutex_);
    return termole_vt_take_app_id(vt_,id);
}

void PosixSession::take_shell_events(termole_shell_batch& batch)
{
    std::lock_guard lock(mutex_);
    termole_vt_take_shell_events(vt_, &batch);
}

void PosixSession::set_cursor_default(uint8_t code)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_cursor_default(vt_, code);
    ++revision_;
}

void PosixSession::allow_focused_notifications(bool allow)
{
    std::lock_guard lock(mutex_);
    vt_allow_focused_notifications(vt_, allow);
}

void PosixSession::set_light_theme(bool light)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_light_theme(vt_, light);
}

void PosixSession::set_alternate_scroll(bool enabled)
{
    std::lock_guard lock(mutex_);
    termole_vt_set_alternate_scroll(vt_, enabled);
}

bool PosixSession::drag(int row,int col,int begin)
{
    std::lock_guard lock(mutex_);
    if (termole_vt_drag(vt_,row,col,begin)!=TERMOLE_CORE_OK) return false;
    ++revision_;
    return true;
}

static bool select_cells(termole_vt *vt,const int *coords,bool block)
{
    if (!coords) {
        termole_vt_clear_selection(vt);
        return true;
    }
    return termole_vt_select_range(vt,coords[1],coords[0],coords[3],coords[2],block)==TERMOLE_CORE_OK;
}

bool PosixSession::select_visible(const int *coords,bool block)
{
    std::lock_guard lock(mutex_);
    if (!select_cells(vt_,coords,block)) return false;
    ++revision_;
    return true;
}

static char *snapshot_bytes(termole_vt *vt,bool document,bool output,size_t *length,bool history=false)
{
    auto read=[&](char *buffer,size_t capacity) {
        if (history) return termole_vt_history_text(vt,buffer,capacity,length);
        if (output) return termole_vt_command_output(vt,buffer,capacity,length);
        if (document) return termole_vt_text_at(vt,-1,buffer,capacity,length);
        return termole_vt_text(vt,buffer,capacity,length);
    };
    if (read(nullptr,0)!=TERMOLE_CORE_OUT_OF_SPACE || *length>16*1024*1024) return nullptr;
    char *data=static_cast<char *>(std::malloc(*length+1));
    if (data && read(data,*length+1)!=TERMOLE_CORE_OK) {
        std::free(data);
        return nullptr;
    }
    return data;
}

char *PosixSession::snapshot_text(bool document,bool output,size_t *length,bool history) const
{
    std::lock_guard lock(mutex_);
    return snapshot_bytes(vt_,document,output,length,history);
}

char *PosixSession::selected_text(size_t *length) const
{
    std::lock_guard lock(mutex_);
    size_t n=0;
    if (termole_vt_selected_text(vt_,nullptr,0,&n)!=TERMOLE_CORE_OUT_OF_SPACE || !n ||
        n>16*1024*1024) return nullptr;
    auto *text=static_cast<char *>(std::malloc(n+1));
    if (!text) return nullptr;
    if (termole_vt_selected_text(vt_,text,n+1,length)!=TERMOLE_CORE_OK) {
        std::free(text);
        return nullptr;
    }
    return text;
}

void PosixSession::scroll_prompt(int direction)
{
    std::lock_guard lock(mutex_);
    if (termole_vt_scroll_prompt(vt_,direction)==TERMOLE_CORE_OK) ++revision_;
}

void PosixSession::scroll(int lines, bool wheel)
{
    std::lock_guard lock(mutex_);
    if (wheel && termole_vt_alternate_scroll(vt_, lines)) return;
    if (termole_vt_scroll(vt_, lines) == TERMOLE_CORE_OK) ++revision_;
}

bool PosixSession::report_mouse(const termole_mouse_event* event)
{
    std::lock_guard lock(mutex_);
    return termole_vt_report_mouse(vt_, event) != 0;
}

void PosixSession::window_pixels(termole_window_pixels pixels)
{
    std::lock_guard lock(mutex_);
    termole_vt_window_pixels(vt_,pixels);
}

void PosixSession::visibility(bool visible)
{
    std::lock_guard lock(mutex_);
    if (vt_) (void)termole_vt_visibility(vt_,visible);
}

void PosixSession::focus(bool gained)
{
    std::lock_guard lock(mutex_);
    (void)termole_vt_focus(vt_, gained);
}

termole_modes PosixSession::modes() const
{
    std::lock_guard lock(mutex_);
    termole_modes result{};
    (void)termole_vt_modes(vt_, &result);
    return result;
}

bool PosixSession::title(char *out, size_t capacity) const
{
    std::lock_guard lock(mutex_);
    size_t length = 0;
    return termole_vt_title(vt_, out, capacity, &length) == TERMOLE_CORE_OK;
}

std::string PosixSession::command_output() const
{
    std::lock_guard lock(mutex_);
    size_t size = 0;
    if (termole_vt_command_output(vt_,nullptr,0,&size)!=TERMOLE_CORE_OUT_OF_SPACE) return {};
    std::string result(size+1,'\0');
    if (termole_vt_command_output(vt_,result.data(),result.size(),nullptr)!=TERMOLE_CORE_OK) return {};
    result.resize(size);
    return result;
}

std::string PosixSession::text() const
{
    std::lock_guard lock(mutex_);
    if (!vt_) return {};
    size_t needed = 0;
    if (termole_vt_text(vt_, nullptr, 0, &needed) != TERMOLE_CORE_OUT_OF_SPACE) return {};
    std::string buffer(needed + 1, '\0');
    size_t written = 0;
    if (termole_vt_text(vt_, buffer.data(), buffer.size(), &written) != TERMOLE_CORE_OK)
        return {};
    buffer.resize(written);
    return buffer;
}

int PosixSession::wait()
{
    if (reader_.joinable()) reader_.join();
    std::lock_guard lock(mutex_);
    return exit_code_;
}

int PosixSession::hangup()
{
    if (pty_) pty_->hangup();
    stop();
    return wait();
}

void PosixSession::stop()
{
    cancel_writes();
    if (pty_) pty_->close();
    if (writer_.joinable()) writer_.join();
    if (reader_.joinable()) reader_.join();
}

} // namespace termole::platform

#include <cstdio>

struct posix_view {
    std::unique_ptr<termole::platform::PosixSession> session;
    std::optional<termole::platform::PosixFrame> cache;
    termole_vt *vt = nullptr;
    tui_program *app = nullptr;
    char title[2049]{};
    uint64_t drawn = 0;
    int code = 0;
    ~posix_view() { tui_close(app); termole_vt_free(vt); }
};

// Launch the configured program directly so argv[0] reaches it, not a sh -c wrapper.
// Accept quoted words and escapes without evaluating shell substitutions.
static bool login_arguments(const char *p, std::vector<std::string>& args)
{
    while (*p) {
        while (*p==' ' || *p=='\t') ++p;
        if (!*p) break;
        const bool quoted_image = args.empty() && (*p=='"' || *p=='\'');
        char quote=0;
        std::string word;
        while (*p && (quote || (*p!=' ' && *p!='\t'))) {
            char c=*p++;
            if (c==quote) {
                if (quoted_image && *p && *p!=' ' && *p!='\t') return false;
                quote=0;
                continue;
            }
            if (!quote && (c=='\'' || c=='"')) { quote=c; continue; }
            if (c=='\\' && quote!='\'') {
                if (!*p) return false;
                if (!quote || *p=='"' || *p=='\\' || *p=='$' || *p=='`') c=*p++;
            }
            word.push_back(c);
        }
        if (quote) return false;
        args.push_back(std::move(word));
    }
    return !args.empty() && !args.front().empty();
}

posix_view *posix_open(char **args, int count, const char *directory, const char *const *env, int env_count, unsigned short cols, unsigned short rows,
                       bool pipe_io, bool pipe_error, const tui_options *tui, termole_width_policy policy, bool disable_scroll,
                       bool light, bool allow_focused, uint32_t history, uint8_t cursor_code, termole_color_defaults colors, vt_graphics_config graphics, bool shell_events, uint16_t width, uint16_t height, termole_window_pixels pixels, bool confirm_exec, const int *streams, bool login_shell, const char *configured_shell)
try {
    auto view = std::make_unique<posix_view>();
    if (tui && tui->path) {
        if (termole_vt_create_with_history(cols, rows, history, &view->vt) != TERMOLE_CORE_OK) return nullptr;
        termole_vt_window_pixels(view->vt,pixels);
        termole_vt_resize_grid(view->vt, cols, rows, width, height);
        termole_vt_set_width(view->vt, policy);
        termole_vt_set_alternate_scroll(view->vt, !disable_scroll);
        termole_vt_set_light_theme(view->vt, light);
        vt_allow_focused_notifications(view->vt, allow_focused);
        termole_vt_set_colors(view->vt,colors);
        vt_configure_graphics(view->vt,graphics,colors.background);
        termole_vt_reset_shell_events(view->vt, shell_events);
        termole_vt_set_cursor_default(view->vt, cursor_code);
        view->app = tui_open(tui, view->vt, cols, rows);
        if (!view->app) {
            app_log(APP_ERROR,"termen: TUI load failed\n");
            return nullptr;
        }
        return view.release();
    }
    termole::platform::PosixSessionOptions opts;
    if (directory) opts.working_directory=directory;
    if (env_count) opts.environment.assign(env, env + env_count);
    opts.login_shell = login_shell && !pipe_io;
    if (configured_shell && opts.login_shell) {
        if (!login_arguments(configured_shell, opts.arguments)) {
            app_log(APP_ERROR,"termen: invalid login shell command\n");
            return nullptr;
        }
    } else if (configured_shell) opts.arguments = {"/bin/sh", "-c", configured_shell};
    else if (count) opts.arguments.assign(args, args + count);
    else {
        const char *shell = std::getenv("SHELL");
        opts.arguments = {shell && *shell ? shell : "/bin/sh"};
    }
    opts.columns = cols;
    opts.rows = rows;
    opts.width_policy = policy;
    opts.disable_alternate_scroll = disable_scroll;
    opts.light_theme = light;
    opts.allow_focused_notifications = allow_focused;
    opts.colors = colors;
    opts.graphics = graphics;
    opts.cursor_default = cursor_code;
    opts.scrollback_lines = history;
    opts.pixels = pixels;
    opts.cell_width = width;
    opts.cell_height = height;
    opts.shell_events = shell_events;
    opts.pipe_io = pipe_io;
    opts.pipe_error = pipe_error;
    opts.confirm_exec = confirm_exec;
    opts.streams = streams;
    std::string error;
    view->session = termole::platform::PosixSession::create(opts, error);
    if (!view->session) {
        app_log(APP_ERROR,"termen: %s\n", error.c_str());
        return nullptr;
    }
    return view.release();
} catch (...) { return nullptr; }

bool posix_set_word_delimiters(posix_view *v,const char *text)
{
    return v->app ? termole_vt_set_word_delimiters(v->vt,text)==TERMOLE_CORE_OK :
                    v->session->set_word_delimiters(text);
}

void posix_set_colors(posix_view *v,termole_color_defaults colors,vt_graphics_config graphics)
{
    if (v->app) {
        termole_vt_set_colors(v->vt,colors);
        vt_configure_graphics(v->vt,graphics,colors.background);
    } else v->session->set_colors(colors,&graphics);
}

void posix_osc52_set(posix_view *v,osc52_policy policy)
{
    if (!v->app) v->session->set_osc52(policy);
}

void posix_osc52_take(posix_view *v,osc52_batch *batch)
{
    if (!v->app) v->session->take_osc52(batch);
    else *batch={};
}

bool posix_osc52_check(posix_view *v,uint64_t epoch,const char *reply,size_t size)
try {
    return !v->app && v->session->check_osc52(epoch,reply ? std::string_view(reply,size) : std::string_view{});
} catch (...) { return false; }

void posix_active_notification(posix_view *v,const termole_notification *notice)
{
    if (v->app) termole_vt_active_notification(v->vt,notice);
    else v->session->active_notification(notice);
}

void posix_reset_shell_events(posix_view *v, bool enable)
{
    if (v->app) termole_vt_reset_shell_events(v->vt, enable);
    else v->session->reset_shell_events(enable);
}

bool posix_find(posix_view *v,termole_find *f,int op,const char *text,size_t n)
{
    if (!v->app) return v->session->find(f,op,text,n,-1);
    if (!find_apply(v->vt,f,op,text,n,-1)) return false;
    v->drawn=~uint64_t(0);
    return true;
}

termole_links *posix_links(posix_view *v,const termole_alphabet *alphabet,bool copy)
{
    return posix_match_links(v,alphabet,copy,nullptr,false);
}

termole_links *posix_match_links(posix_view *v,const termole_alphabet *alphabet,bool copy,
                                 const char *pattern,bool urls)
{
    return v->app ? termole_links_match(v->vt,-1,alphabet,copy,pattern,urls) :
                    v->session->links(-1,alphabet,copy,pattern,urls);
}

bool posix_directory_uri(posix_view *v,char *buffer,size_t capacity)
{
    return v->app ? termole_vt_directory_uri(v->vt,buffer,capacity)==TERMOLE_CORE_OK :
                    v->session->directory_uri(buffer,capacity);
}

bool posix_take_app_id(posix_view *v,char *id)
{
    return v->app ? termole_vt_take_app_id(v->vt,id) : v->session->take_app_id(id);
}

notice_icon *posix_notice_icon(posix_view *v,unsigned index)
{
    if (!v) return nullptr;
    return v->app ? vt_notice_icon(v->vt,index) : v->session->get_icon(index);
}

void posix_take_shell_events(posix_view *v, termole_shell_batch *batch)
{
    if (v->app) termole_vt_take_shell_events(v->vt, batch);
    else v->session->take_shell_events(*batch);
}

void posix_set_cursor_default(posix_view *v, uint8_t code)
{
    if (v->app) termole_vt_set_cursor_default(v->vt, code);
    else v->session->set_cursor_default(code);
}

void posix_allow_focused_notifications(posix_view *v, bool allow)
{
    if (v->app) vt_allow_focused_notifications(v->vt, allow);
    else v->session->allow_focused_notifications(allow);
}

void posix_set_light_theme(posix_view *v, bool light)
{
    if (v->app) termole_vt_set_light_theme(v->vt, light);
    else v->session->set_light_theme(light);
}

void posix_set_alternate_scroll(posix_view *v, bool enabled)
{
    if (v->app) termole_vt_set_alternate_scroll(v->vt, enabled);
    else v->session->set_alternate_scroll(enabled);
}

bool posix_report_mouse(posix_view *v, const termole_mouse_event *event)
try {
    return !v->app && v->session->report_mouse(event);
} catch (...) { return false; }

bool posix_drag(posix_view *v,int row,int col,int begin)
{
    return !v->app && v->session->drag(row,col,begin);
}

bool posix_select_visible(posix_view *v,const int *coords,bool block)
try {
    if (!v->app) return v->session->select_visible(coords,block);
    if (!termole::platform::select_cells(v->vt,coords,block)) return false;
    v->drawn=~uint64_t(0);
    return true;
} catch (...) { return false; }

char *posix_snapshot_text(posix_view *v,bool document,bool output,size_t *length)
try {
    return v->app ? termole::platform::snapshot_bytes(v->vt,document,output,length)
                  : v->session->snapshot_text(document,output,length);
} catch (...) { return nullptr; }

char *posix_history_text(posix_view *v,size_t *length)
try {
    return v->app ? termole::platform::snapshot_bytes(v->vt,false,false,length,true)
                  : v->session->snapshot_text(false,false,length,true);
} catch (...) { return nullptr; }

char *posix_selected_text(posix_view *v,size_t *length)
{
    if (!v->app) return v->session->selected_text(length);
    if (termole_vt_selected_text(v->vt,nullptr,0,length)!=TERMOLE_CORE_OUT_OF_SPACE) return nullptr;
    char *data=static_cast<char *>(std::malloc(*length+1));
    if (data && termole_vt_selected_text(v->vt,data,*length+1,length)!=TERMOLE_CORE_OK) {
        std::free(data);
        return nullptr;
    }
    return data;
}

void posix_scroll_prompt(posix_view *v, int direction)
try {
    if (!v->app) v->session->scroll_prompt(direction);
} catch (...) {}

void posix_scroll_history(posix_view *v, int lines)
try {
    if (!v->app) v->session->scroll(lines,false);
} catch (...) {}

void posix_scroll(posix_view *v, int lines)
try {
    if (!v->app) v->session->scroll(lines);
} catch (...) {}

void posix_set_width(posix_view *v, termole_width_policy policy)
{
    if (v->app) termole_vt_set_width(v->vt, policy);
    else v->session->set_width(policy);
}

void posix_close(posix_view *v) { delete v; }
void posix_configure_render(posix_view *v,uint32_t lower,uint32_t upper)
{
    if (v->session) v->session->configure_render(lower,upper);
}
uint64_t posix_render_wait(posix_view *v) { return v->session ? v->session->render_wait() : 0; }
int posix_app_fd(posix_view *v,bool input) { return tui_poll_fd(v->app,input); }
int posix_output_fd(posix_view *v) { return v->session ? v->session->output_fd() : -1; }
bool posix_running(posix_view *v) { return v->app ? tui_poll(v->app, &v->code) : v->session->running(); }
void posix_mouse(posix_view *v, const char *type, int x, int y) { tui_mouse(v->app, type, x, y); }
int posix_hangup(posix_view *v) { return v->session->hangup(); }
int posix_wait(posix_view *v) { return v->app ? v->code : v->session->wait(); }
void posix_window_pixels(posix_view *v, termole_window_pixels pixels)
try {
    if (v->app) termole_vt_window_pixels(v->vt,pixels);
    else v->session->window_pixels(pixels);
} catch (...) {}

void posix_visibility(posix_view *v, bool visible)
try {
    if (v->app) (void)termole_vt_visibility(v->vt,visible);
    else v->session->visibility(visible);
} catch (...) {}

void posix_focus(posix_view *v, bool gained)
try {
    if (!v->app) v->session->focus(gained);
} catch (...) {}

termole_modes posix_modes(posix_view *v) { return v->app ? termole_modes{} : v->session->modes(); }

bool posix_send(posix_view *v, const char *data, size_t len)
try {
    std::string error;
    if (v->app) { tui_key(v->app, data, len); return true; }
    return v->session->write({data, len}, error);
} catch (...) { return false; }

bool posix_resize(posix_view *v, unsigned short cols, unsigned short rows, uint16_t width, uint16_t height)
try {
    std::string error;
    if (v->app) {
        if (termole_vt_resize_grid(v->vt, cols, rows, width, height) != TERMOLE_CORE_OK) return false;
        tui_resize(v->app, cols, rows);
        return true;
    }
    return v->session->resize(cols, rows, error, width, height);
} catch (...) { return false; }

const char *posix_title(posix_view *v, const char *fallback, bool locked)
{
    if (locked) return fallback;
    size_t length = 0;
    bool ok = v->app ? termole_vt_title(v->vt, v->title, sizeof v->title, &length) == TERMOLE_CORE_OK
                     : v->session->title(v->title, sizeof v->title);
    return ok && v->title[0] ? v->title : fallback;
}

bool posix_refresh(posix_view *v, termole_frame *frame)
try {
    if (v->app) {
        auto revision = tui_revision(v->app);
        if (revision == v->drawn || termole_vt_render_delay(v->vt)) return false;
        const termole_frame *current = nullptr;
        if (termole_vt_frame(v->vt, &current) != TERMOLE_CORE_OK) return false;
        *frame = *current;
        v->drawn = revision;
        return true;
    }
    auto next = v->session->frame_after(v->cache ? v->cache->revision : 0);
    if (!next) return false;
    v->cache = std::move(next);
    *frame = v->cache->view();
    return true;
} catch (...) { return false; }
