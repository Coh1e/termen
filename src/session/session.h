#pragma once
#include "core/sixel.h"
#include "core/notice_icon.h"

#include "common/error.h"
#include "session/view_notify.h"
#include "common/render_batch.h"
#include "common/limits.h"
#include "common/win.h"
#include "common/win_pipe_writer.h"
#include "core/frame.h"
#include "core/terminal.h"
#include "platform/windows_pty.h"

#include <termole/core.h>
#include "core/links.h"
#include "core/clipboard.h"
#include "gui/find.h"
#include <termole/termole.h>

#include <atomic>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace termole {

using SessionOptions = platform::WindowsPtyOptions;

// Owns the ConPTY, the managed process tree and the terminal screen. It does
// not create a top-level window and can continue consuming output with no NativeView
// attached.
class NativeSession {
public:
    static Result<std::shared_ptr<NativeSession>> create(const SessionOptions& options);

    NativeSession(const NativeSession&) = delete;
    NativeSession& operator=(const NativeSession&) = delete;

    ~NativeSession();

    Result<void> resize(uint16_t columns, uint16_t rows, uint16_t width=0, uint16_t height=0);
    Result<void> write(std::string_view bytes);
    Result<void> send_key(termole_key key);
    Result<void> terminate();
    void pump_tui();
    void mouse(const char *type, int x, int y) { tui_mouse(tui_, type, x, y); }

    [[nodiscard]] Snapshot snapshot(int scroll_offset = 0) const;
    [[nodiscard]] std::optional<SessionFrame> frame_after(uint64_t revision, int offset=0, bool force=false, bool *alternate=nullptr) const;
    bool set_word_delimiters(const char* text);
    void set_colors(termole_color_defaults colors,const vt_graphics_config *graphics=nullptr);
    void set_osc52(osc52_policy policy);
    bool check_osc52(uint64_t epoch, std::string_view reply);
    notice_icon *get_icon(unsigned index);
    void take_osc52(osc52_batch *batch);
    void active_notification(const termole_notification *message);
    void reset_shell_events(bool enable);
    bool find(termole_find*,int,const char*,size_t,int);
    termole_links *links(int offset,const termole_alphabet *alphabet,bool copy,const char *pattern=nullptr,bool urls=false) const;
    bool directory_uri(char *buffer,size_t capacity) const;
    bool take_app_id(char *id);
    [[nodiscard]] bool tray_backpressured() const {
        std::lock_guard lock(mutex_);
        return tray_waiting_;
    }
    void dispatch_tray(tray_dispatch dispatch, void *context);
    void take_shell_events(termole_shell_batch& batch);
    void set_cursor_default(uint8_t code);
    void set_light_theme(bool light);
    void allow_focused_notifications(bool allow);
    void set_alternate_scroll(bool enabled);
    bool alternate_scroll(int lines);
    bool report_mouse(const termole_mouse_event* event);
    void focus(bool gained);
    void window_pixels(termole_window_pixels pixels);
    void visibility(bool visible);
    [[nodiscard]] termole_modes modes() const;
    void set_width(termole_width_policy policy);
    void view_notify(HWND window, view_notification action);
    uint64_t view_delay(HWND window, bool configure, uint32_t lower, uint32_t upper);
    [[nodiscard]] std::pair<uint16_t, uint16_t> size() const;
    [[nodiscard]] std::string screen_text(int offset=0) const;
    [[nodiscard]] std::string selection_text(int start_row, int start_column, int end_row,
                                             int end_column, bool block = false, bool pad = false) const;
    [[nodiscard]] std::string command_output() const;
    [[nodiscard]] std::string scrollback_text() const;
    bool unit_range(int64_t anchor, int64_t tip, int unit, int64_t* first, int64_t* last) const;
    [[nodiscard]] int prompt_offset(int offset,int direction) const;
    [[nodiscard]] termole_document_state document_state() const;
    [[nodiscard]] size_t scrollback_line_count() const;
    [[nodiscard]] std::wstring title() const;
    [[nodiscard]] uint8_t mouse_mode() const;
    [[nodiscard]] bool sgr_mouse() const;
    [[nodiscard]] bool bracketed_paste() const;
    [[nodiscard]] bool application_cursor() const;
    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_acquire); }
    [[nodiscard]] HANDLE data_event() const noexcept { return data_event_.get(); }
    Result<int32_t> exit_code() const;

    struct EventRecord {
        termole_event_type type = TERMOLE_EVENT_NONE;
        int32_t exit_code = 0;
        std::string text;
    };

    // Pops one queued event. Returns false when the queue is empty.
    bool poll_event(EventRecord& out);

    // The NativeSession owns at most one NativeView, as required by the accepted design.
    [[nodiscard]] bool attach_view() noexcept;
    void detach_view() noexcept;

private:
    explicit NativeSession(uint16_t columns, uint16_t rows, uint32_t history);

    void read_loop();
    static void on_write_pty(void* userdata, const void* data, size_t size);
    static void on_bell(void* userdata);
    static void on_title_changed(void* userdata);
    void exit_loop();
    Result<void> write_raw(std::string_view bytes);
    void push_event(termole_event_type type, int32_t exit_code = 0, std::string text = {});

    mutable std::mutex mutex_;
    TrayQueue tray_;
    std::atomic<bool> tray_waiting_{false};
    void release_tray_reader() {
        if (tray_waiting_.exchange(false)) tray_waiting_.notify_one();
    }
    std::mutex terminate_mutex_;
    std::mutex event_mutex_;
    termole_vt* vt_ = nullptr;
    tui_program* tui_ = nullptr;
    struct Observer { HWND window; bool pending; render_batch batch{}; };
    std::vector<Observer> observers_;
    uint64_t revision_ = 1;

    std::unique_ptr<platform::WindowsPty> pty_;
    std::unique_ptr<pipe_writer,decltype(&pipe_writer_finish)> input_{nullptr,pipe_writer_finish};
    win::unique_handle data_event_;
    std::thread reader_;
    std::thread exit_thread_;

    std::atomic<bool> running_{ true };
    std::atomic<bool> stopping_{ false };
    std::atomic<bool> view_attached_{ false };
    std::atomic<int32_t> exit_code_{ 0 };
    std::deque<EventRecord> events_;
};

} // namespace termole
