#pragma once
#include <string_view>

namespace termole::platform {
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
