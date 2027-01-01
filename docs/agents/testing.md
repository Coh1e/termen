# Verification

[Build](../../README.md) first. Run `termen_check` from the build directory.
Use `--build --target NAME` for a target and `-- PROGRAM ARG...` for a tool.
Do not nest runners or call CTest directly. Check which tests ran on each platform.

## Automated checks

- CLI and hosted sessions. Use `-R '^cli_parser$'` for parsing, `-L hosted` on Windows and `-R '^hosted_io$'` on Linux. Check concurrent pipe traffic, byte fidelity, stderr, EOF, disconnects, exit status and window isolation.
- Reload. Check rollback, session continuity and cleanup of callbacks and timers.
- Windows clipboard. Use `-R '^windows_private_clipboard$' -V`. A private desktop shares the clipboard. If the window station fails, record the skip. Do not elevate or fall back.
- Performance. Compare the same workload on the same machine. Use sanitizers for memory and concurrency changes where available.
- Release. Run `--build --config Release --target release_artifact`. Verify the archive or executable in `dist/`, its checksum, installed files and documentation links.

Install optional tools before configuration. See [test registration](../../tests/CMakeLists.txt)
for discovery conditions. Check `windows_clink` explicitly with Clink, `x11_pinyin`
with Fcitx 5 and `-L application` for detected programs. Use `--no-tests=error`
for required selections. A missing test cannot establish coverage.

For Windows CI, bootstrap only `termen_check` in a clean Ninja Release tree.
Run `./tests/windows_ci.ps1 -Build build/ci` from the repository root with
PowerShell 7.3 or later. The [script](../../tests/windows_ci.ps1) calls the runner.

## Windows foreground checks

Follow the [approval and isolation rules](../../AGENTS.md#tests).
Use one build, absolute paths and an unobstructed display.
Record the build, driver, diagnostics and pixel evidence.
Exit 0 means pass, 77 means unverified. Other codes mean failure.

| Probe | Check |
|---|---|
| `gdi_render_test.exe desktop-fonts` | Font pixels and partial redraw |
| `presentation_test.exe warp` | WARP display, resize and recovery |
| `presentation_test.exe hardware` | Hardware display, resize and recovery |
| `windows_opacity.exe <termen.exe> <tests/window.toml> desktop` | Composition, opacity and blur |

Record real shell paste, keyboard layout changes and IME behavior separately.
