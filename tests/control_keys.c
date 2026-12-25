#include <termole/cview.h>
#include <stdio.h>

static int child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (!SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT)) return 2;
    static const wchar_t expected[] = L"\x12\x01\x05\x08\x09\r\rxx\xd83d\xde00!"
        L"\033OP\033OQ\033OR\033OS\033[15~\033[17~\033[18~\033[19~\033[20~\033[21~\033[23~\033[24~"
        L"\033[1;5D\033[Z\033x.";
    wchar_t units[ARRAYSIZE(expected) - 1];
    for (DWORD i = 0; i < ARRAYSIZE(units);) {
        DWORD n;
        if (!ReadConsoleW(in, units + i, ARRAYSIZE(units) - i, &n, NULL) || !n) return 3;
        i += n;
    }
    for (size_t i = 0; i < ARRAYSIZE(units); ++i)
        if (units[i] != expected[i]) return (int)((i+1)*65536 + units[i]);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1) return child();
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) return 1;
    const wchar_t *args[] = {L"child"};
    termole_session_options o = TERMOLE_SESSION_OPTIONS_INIT;
    o.program = path;
    o.arguments = args;
    o.argument_count = 1;
    o.columns = 80;
    o.rows = 24;
    termole_session *s = NULL;
    if (termole_session_create(&o, &s) != TERMOLE_STATUS_OK) return 1;
    HWND parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 600, 400, NULL, NULL, NULL, NULL);
    termole_cview *view = NULL;
    if (termole_cview_create(parent, s, NULL, &view) != TERMOLE_STATUS_OK) return 1;
    HWND hwnd = termole_cview_hwnd(view);
    Sleep(250);
    BYTE original[256], keys[256] = {0};
    GetKeyboardState(original);
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    const char *input = "RAEHIM\r";
    for (; *input; ++input) {
        if (*input == '\r') { keys[VK_CONTROL] = 0; SetKeyboardState(keys); }
        MSG msg = {hwnd, WM_KEYDOWN, *input, 1 | (MapVirtualKeyW(*input, MAPVK_VK_TO_VSC) << 16)};
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        while (PeekMessageW(&msg, hwnd, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&msg);
    }
    SendMessageW(hwnd, WM_CHAR, 'x', 2);
    SendMessageW(hwnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(hwnd, WM_CHAR, 0xde00, 1);
    SendMessageW(hwnd, WM_CHAR, '!', 1);
    for (int vk = VK_F1; vk <= VK_F12; ++vk)
        SendMessageW(hwnd, vk == VK_F10 ? WM_SYSKEYDOWN : WM_KEYDOWN, vk, 1);
    keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(hwnd, WM_KEYDOWN, VK_LEFT, 1);
    keys[VK_CONTROL] = 0;
    keys[VK_SHIFT] = 0x80;
    SetKeyboardState(keys);
    SendMessageW(hwnd, WM_KEYDOWN, VK_TAB, 1);
    keys[VK_SHIFT] = 0;
    keys[VK_MENU] = 0x80;
    SetKeyboardState(keys);
    MSG alt = {hwnd, WM_SYSKEYDOWN, 'X', (1L << 29) | (MapVirtualKeyW('X', MAPVK_VK_TO_VSC) << 16) | 1};
    TranslateMessage(&alt);
    DispatchMessageW(&alt);
    while (PeekMessageW(&alt, hwnd, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE)) DispatchMessageW(&alt);
    SetKeyboardState(original);
    SendMessageW(hwnd, WM_CHAR, '.', 1);
    int running = 1;
    for (int i = 0; running && i < 100; ++i) {
        Sleep(20);
        termole_session_is_running(s, &running);
    }
    int32_t code = -1;
    termole_session_get_exit_code(s, &code);
    termole_cview_destroy(view);
    DestroyWindow(parent);
    termole_session_destroy(s);
    if (running || code) fprintf(stderr, "Control, repeat or Unicode input failed, running=%d code=%d\n", running, (int)code);
    return running || code;
}
