// Reuse the v0.1.1 launcher probes and their helper entry points. The old
// standalone detach and console rejection cases use Termole's current policy.
#define wmain original_launcher_main
#include "launcher_streams.inc"
#undef wmain

static void standalone_waits(const Scenario& scenario)
{
    const std::wstring title = L"T26 normal " + std::to_wstring(::GetCurrentProcessId());
    const auto report = scenario.root / L"normal-report.txt";
    std::filesystem::remove(report);
    set_report_env(report);
    const auto start = std::chrono::steady_clock::now();
    Process launcher = spawn(scenario.app, L"--title " + quote(title) + L" -- " +
        quote(scenario.helper) + L" alpha \"a b\" --linger-ms 3500", FALSE, 0, nullptr);
    clear_report_env();
    check(launcher.started, "standalone: launcher starts");
    if (!launcher.started) return;
    check(wait_for_file(report, 10000), "standalone: target writes report");
    const auto content = read_file(report);
    check(line_value(content, "arg1") == "alpha", "standalone: preserved argument");
    check(line_value(content, "arg2") == "a b", "standalone: preserved spaced argument");
    const HWND window = wait_for_window(title, 5000);
    check(window != nullptr, "standalone: target window exists during wait");
    if (window) {
        ::Sleep(1200);
        check(::WaitForSingleObject(launcher.info.hProcess, 0) == WAIT_TIMEOUT,
              "standalone: launcher still waiting for the running command");
        const auto pixels = capture_window_pixels(window, 1000, 640, scenario.root / L"window-capture.bmp");
        check(pixels.captured, "standalone: real window captured");
        check(pixels.colors >= 8 && pixels.dark > 100 && pixels.bright > 100,
              "standalone: rendered text and background pixels");
    }
    check(wait_for(launcher, 10000) == 0, "standalone: launcher returns 0");
    check(std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(3500),
          "standalone: waits for full target lifetime");
    check(!::IsWindow(window), "standalone: no window left after return");
    close(launcher);
}

static void console_pipe(const Scenario& scenario)
{
    for (bool legacy : {false, true}) {
        const std::wstring option = legacy ? L"--stdio " : L"--pipe -e ";
        Process launcher = spawn(scenario.app, option + quote(scenario.helper) + L" --lines 1",
                                 FALSE, CREATE_NEW_CONSOLE, nullptr);
        check(launcher.started, "console: launcher starts");
        if (!launcher.started) continue;
        const DWORD code = wait_for(launcher, 15000);
        close(launcher);
        check(code == (legacy ? 2u : 0u), legacy ? "console: --stdio rejected" :
              "console: --pipe accepts real console streams");
        ::Sleep(400);
    }
}

int wmain(int argc, wchar_t **argv)
{
    if (argc != 4 || std::wstring_view(argv[1]).starts_with(L"--"))
        return original_launcher_main(argc, argv);
    Scenario scenario;
    scenario.app = argv[1];
    scenario.helper = argv[2];
    scenario.root = argv[3];
    std::filesystem::create_directories(scenario.root);

    standalone_waits(scenario);
    execute_mode_waits(scenario);
    stdio_forwards_bytes(scenario);
    stdio_forwards_program_arguments(scenario);
    stdio_stream_probe(scenario);
    stdio_large_slow_consumer(scenario);
    console_pipe(scenario);
    stdio_start_failure_is_distinguishable(scenario);
    stdio_locked_program_fails_cleanly(scenario);
    allocated_console_is_hidden(scenario);
    shared_console_is_preserved(scenario);
    canceling_the_window_returns_130(scenario);
    stdio_cancel_returns_130(scenario);
    closed_output_pipe_ends_cleanly(scenario);
    start_failure_is_distinguishable(scenario);
    return failures ? 1 : 0;
}
