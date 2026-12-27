#pragma once
#include "core/sixel.h"

#include "platform/pty.h"
#include <termole/core.h>

#include "platform/console_forwarder.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace termole::platform {

struct WindowsPtyOptions {
    const tui_options *tui = nullptr;
    termole_width_policy width_policy{};
    uint32_t scrollback_lines = 1000;
    uint8_t cursor_default = 2;
    sixel_config sixel{};
    termole_color_defaults colors{nullptr,0xcccccc,0x0c0c0c};
    bool light_theme = false;
    bool allow_focused_notifications = false;
    bool disable_alternate_scroll = false;
    bool shell_events = false;
    bool tray_controls = false;
    bool login_shell = false;
    // Borrowed only for the synchronous launch, before ResumeThread.
    bool (*owner_alive)(void *) = nullptr;
    void *owner_context = nullptr;
    std::wstring program;
    std::wstring command_line;
    std::vector<std::wstring> arguments;
    std::wstring working_directory;
    std::vector<std::wstring> environment;
    std::wstring stdin_path;
    std::wstring stdout_path;
    // Direct child stdin/stdout handles (application data channel). Exclusive
    // with the file paths above; both are set together.
    HANDLE stdin_handle = nullptr;
    HANDLE stdout_handle = nullptr;
    HANDLE stderr_handle = nullptr;
    uint16_t columns = 80;
    uint16_t rows = 24;
};

class WindowsPty final : public Pty {
public:
    static std::unique_ptr<Pty> spawn(const PtyOptions& options, std::string& error);
    static Result<std::unique_ptr<WindowsPty>> spawn_native(const WindowsPtyOptions& options);
    ~WindowsPty() override;

    Result<size_t> read_output(void* buffer, size_t capacity);
    Result<void> write_input(std::string_view bytes);
    Result<void> resize_console(uint16_t columns, uint16_t rows);
    int32_t wait_for_exit() const;
    Result<void> terminate_process(bool was_running);
    // Borrowed by the standalone window writer until close_input().
    HANDLE input_handle() const { return input_write_.get(); }
    void close_input();
    // A session reader must keep draining output until the console closes.
    void close_console();

    ssize_t read(void* buffer, size_t capacity) override;
    ssize_t write(const void* data, size_t size) override;
    bool resize(unsigned short columns, unsigned short rows, std::string& error) override;
    int wait() override;
    void close() override;

private:
    WindowsPty() = default;

    ConsoleForwarder console_streams_[3];
    std::mutex input_mutex_;
    std::mutex pseudo_mutex_;
    win::unique_handle input_write_;
    win::unique_handle output_read_;
    // Child stderr stays attached to the terminal in direct stdio mode.
    win::unique_handle console_output_write_;
    win::unique_handle process_;
    win::unique_handle job_;
    win::unique_pseudo_console pseudo_console_;
};

} // namespace termole::platform
