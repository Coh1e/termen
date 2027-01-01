# Backlog

## Verification

- [ ] Recheck `windows_private_clipboard` in an isolated window station. The previous full run skipped it.
- [ ] Verify fonts, WARP, hardware recovery and composition with the [foreground probes](agents/testing.md#windows-foreground-checks).
- [ ] Check IME candidates, long combining sequences, touch, cursor and font scaling across mixed-DPI displays.
- [ ] Reproduce private desktop restoration and workspace startup failures with identical binaries in different directories.
- [ ] Check configuration discovery, reload shortcuts, PTYs and packaging on Linux and macOS.
- [ ] Compare uncovered C and Zig assertions with current tests for VT, input, scripting, sessions and applications. Check URL labels, Unicode regex, XKB, font fallback and terminal queries.
- [ ] If TUI, fullscreen, geometry, shortcut, hosted reload, F7 or early pipe-close failures recur, capture process state, bytes, window state and exit codes.

## Rendering and performance

- [ ] Complete Windows probe groups 2 and 3 and combined statistics. Distinguish occlusion, readback failure and process exit.
- [ ] Compare software and GPU timings on one revision. Correlate input, presentation and readback to explain the 94 ms versus 16 ms observations.
- [ ] Check D3D11 and OpenGL partial uploads, redraw, atlas eviction, screenshots, device loss, fallback and recovery from the same snapshot. Keep software rendering as default.
- [ ] On authorized Linux hardware, compare Xorg, Xvfb and existing WSL data. Separate hybrid and GPU first frames. Recheck startup and the 3.2256 ms key latency P95 limit.
- [ ] Benchmark Linux ASCII, Unicode, CSI, long escapes, SIMD and PTY throughput against Kitty, foot, WezTerm and Alacritty. Measure writes and presentation separately.
- [ ] Track live allocations, retained memory, threads and handles during sustained output and concurrent window creation and shutdown.

## Open decisions

- Resolve gaps in dependency versions, CLI status codes, JavaScript signatures and performance thresholds.
- Screen reading, session attachment and remote input are unscheduled. Persistence and public IPC remain out of scope.

See the [original checks and evidence](https://github.com/Coh1e/termen/blob/7af0fd9f7de3ef00a46c5421a5d2bbae4fa7fa18/docs/plan/backlog.md).
For the full index, use `git show 7af0fd9:docs/plan/README.md`. Compare later Windows runs with `configuration-boundaries.md` and `configuration-decoupling.md` in that revision.
