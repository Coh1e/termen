#pragma once
#include "core/sixel.h"
#include "core/notice_icon.h"

#include <termole/core.h>
#include "core/links.h"
#include "core/clipboard.h"
#include "common/render_batch.h"
#include "gui/find.h"

#include "core/frame.h"
#include "platform/pty.h"

#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace termole::platform {

struct PosixSessionOptions {
    std::vector<std::string> arguments;
    std::string working_directory;
    std::vector<std::string> environment;
    unsigned short columns = 80;
    unsigned short rows = 24;
    bool pipe_io = false;
    bool pipe_error = false;
    bool confirm_exec = false;
    const int *streams = nullptr;
    bool login_shell = false;
    termole_width_policy width_policy{};
    uint32_t scrollback_lines = 1000;
    termole_window_pixels pixels{};
    uint16_t cell_width=0, cell_height=0;
    uint8_t cursor_default = 2;
    vt_graphics_config graphics{};
    termole_color_defaults colors{nullptr,0xcccccc,0x0c0c0c};
    bool light_theme = false;
    bool allow_focused_notifications = false;
    bool disable_alternate_scroll = false;
    bool shell_events = false;
};

using PosixFrame = SessionFrame;

// Minimal interactive POSIX session: PTY reader thread feeds the C core.
// This is the Linux counterpart of NativeSession; it deliberately exposes
// only a small surface until the platform/pty interface is shared.
class PosixSession {
public:
    static std::unique_ptr<PosixSession> create(const PosixSessionOptions& options,
                                                std::string& error);
    ~PosixSession();

    PosixSession(const PosixSession&) = delete;
    PosixSession& operator=(const PosixSession&) = delete;

    // Success means the complete input was queued, not that the child read it.
    bool write(std::string_view bytes, std::string& error);
    bool resize(unsigned short columns, unsigned short rows, std::string& error, uint16_t width=0, uint16_t height=0);
    std::string text() const;
    std::string command_output() const;
    bool title(char *out, size_t capacity) const;
    std::optional<PosixFrame> frame_after(uint64_t revision) const;
    bool set_word_delimiters(const char* text);
    void set_colors(termole_color_defaults colors,const vt_graphics_config *graphics=nullptr);
    void set_osc52(osc52_policy policy);
    bool check_osc52(uint64_t epoch,std::string_view reply);
    notice_icon *get_icon(unsigned index);
    void take_osc52(osc52_batch *batch);
    void active_notification(const termole_notification *notice);
    void reset_shell_events(bool enable);
    bool find(termole_find*,int,const char*,size_t,int);
    termole_links *links(int offset,const termole_alphabet *alphabet,bool copy,const char *pattern=nullptr,bool urls=false) const;
    bool directory_uri(char *buffer,size_t capacity) const;
    bool take_app_id(char *id);
    void take_shell_events(termole_shell_batch& batch);
    void set_cursor_default(uint8_t code);
    void set_light_theme(bool light);
    void allow_focused_notifications(bool allow);
    void set_alternate_scroll(bool enabled);
    void scroll_prompt(int direction);
    void scroll(int lines, bool wheel=true);
    bool drag(int row,int col,int begin);
    bool select_visible(const int *coords,bool block);
    char *snapshot_text(bool document, bool output, size_t *length,bool history=false) const;
    char *selected_text(size_t *length) const;
    bool report_mouse(const termole_mouse_event* event);
    void focus(bool gained);
    void window_pixels(termole_window_pixels pixels);
    void visibility(bool visible);
    termole_modes modes() const;
    void set_width(termole_width_policy policy);
    bool running() const;
    int wait();
    int hangup();
    int output_fd();
    void configure_render(uint32_t lower,uint32_t upper);
    uint64_t render_wait() const;

private:
    PosixSession() = default;
    void read_loop();
    void notify_output();
    int output_fd_ = -1;
    void write_loop();
    void cancel_writes();
    void stop();

    std::unique_ptr<Pty> pty_;
#ifdef __linux__
    // Keep the burst buffer off the reader thread's stack.
    char read_buffer_[128 * 1024];
#endif
    termole_vt* vt_ = nullptr;
    mutable std::mutex mutex_;
    std::thread reader_, writer_;
    std::mutex input_mutex_;
    std::condition_variable input_ready_;
    std::string pending_input_;
    size_t queued_bytes_ = 0;
    bool input_closed_ = false;
    bool stopped_ = false;
    int exit_code_ = -1;
    mutable render_batch batch_{};
    uint64_t revision_ = 1;
};

} // namespace termole::platform
