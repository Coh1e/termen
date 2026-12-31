#pragma once
#include <string_view>

namespace termole::platform {
// The hosted worker owns this snapshot for the duration of the window.
// PTY creation runs synchronously on that thread. Never replace the process
// environment, even briefly, while other windows may be starting.
#ifdef _WIN32
using EnvironmentBase = const wchar_t*;

// A bounded Windows block must end exactly at the first double NUL.
// Drive-specific entries use a leading '=' as part of the variable name.
inline bool valid_windows_environment(std::wstring_view block)
{
    if (block.size()<2 || block.find(std::wstring_view(L"\0\0",2))!=block.size()-2) return false;
    if (block.size()==2) return true;
    while (block.size()>1) {
        const auto end=block.find(L'\0');
        if (block.substr(0,end).find(L'=',1)==block.npos) return false;
        block.remove_prefix(end+1);
    }
    return true;
}
#else
using EnvironmentBase = char**;
#endif
inline thread_local EnvironmentBase client_environment = nullptr;

struct ScopedClientEnvironment {
    EnvironmentBase previous;
    explicit ScopedClientEnvironment(EnvironmentBase base) : previous(client_environment)
    {
        client_environment = base;
    }
    ScopedClientEnvironment(const ScopedClientEnvironment&)=delete;
    ScopedClientEnvironment& operator=(const ScopedClientEnvironment&)=delete;
    ~ScopedClientEnvironment() { client_environment = previous; }
};

// An inner PTY has no ownership of the outer window, integration or control
// socket. Filter inherited values only. Explicit child settings win.
inline constexpr std::string_view outer_terminal_keys[] = {
    "WT_SESSION", "WT_PROFILE_ID", "TERM_PROGRAM", "TERM_PROGRAM_VERSION",
    "TERMINAL_NAME", "TERMINAL_VERSION_STRING", "TERMINAL_VERSION_TRIPLE",
    "XTERM_SHELL", "XTERM_VERSION", "XTERM_LOCALE", "MLTERM", "ZUTTY_VERSION",
    "GHOSTTY_BIN_DIR", "GHOSTTY_SHELL_INTEGRATION_NO_SUDO", "GHOSTTY_RESOURCES_DIR",
    "KITTY_WINDOW_ID", "KITTY_PID", "KITTY_PUBLIC_KEY", "KITTY_LISTEN_ON", "KITTY_INSTALLATION_DIR",
    "CONTOUR_PROFILE", "WEZTERM_PANE", "WEZTERM_EXECUTABLE", "WEZTERM_CONFIG_FILE",
    "WEZTERM_EXECUTABLE_DIR", "WEZTERM_UNIX_SOCKET", "WEZTERM_CONFIG_DIR",
    "ALACRITTY_LOG", "ALACRITTY_WINDOW_ID", "ALACRITTY_SOCKET", "VTE_VERSION",
    "GNOME_TERMINAL_SERVICE", "GNOME_TERMINAL_SCREEN"
};
} // namespace termole::platform
