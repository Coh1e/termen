// Reuse the v0.1.1 launcher probes and their helper entry points. The old
// standalone detach policy and console rejection have separate contracts.
#define wmain original_launcher_main
#include "launcher_streams.inc"
#undef wmain

int wmain(int argc, wchar_t **argv)
{
    if (argc != 4 || std::wstring_view(argv[1]).starts_with(L"--"))
        return original_launcher_main(argc, argv);
    Scenario scenario;
    scenario.app = argv[1];
    scenario.helper = argv[2];
    scenario.root = argv[3];
    std::filesystem::create_directories(scenario.root);

    execute_mode_waits(scenario);
    stdio_forwards_bytes(scenario);
    stdio_forwards_program_arguments(scenario);
    stdio_stream_probe(scenario);
    stdio_large_slow_consumer(scenario);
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
