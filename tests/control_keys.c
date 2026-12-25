#include <termole/cview.h>
#include <stdio.h>

static int child(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (!SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT)) return 2;
    static const wchar_t expected[] = L"\x12\x01\x05\x08\x09\r\rxx\xd83d\xde00!";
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
    SetKeyboardState(original);
    SendMessageW(hwnd, WM_CHAR, 'x', 2);
    SendMessageW(hwnd, WM_CHAR, 0xd83d, 1);
    SendMessageW(hwnd, WM_CHAR, 0xde00, 1);
    SendMessageW(hwnd, WM_CHAR, '!', 1);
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
