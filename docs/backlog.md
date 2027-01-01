# Backlog

## Lua migration

Use one LuaJIT 2.1 build for configuration, plugins and full terminal applications.
Use Lua 5.1 syntax for the public library. List supported extensions.
Follow WezTerm for configuration tables and window objects.
Follow Neovim for modules, commands, events and plugin setup.
Keep the native VT, PTY, renderer, event loop and configuration model.
Keep public CLI options separate from internal IPC and Lua bindings.
The table records the agreed plan. See the migration evidence for results.

| Phase | Work and acceptance checks |
|---|---|
| P0 | Record the revision, dependencies, CLI, settings, script interfaces, examples and tests. Identify TinyC references. Separate existing failures and skips from regressions. |
| P1 | Pin LuaJIT 2.1 source and license. Build a static library locally with CMake on Windows x64 and Linux. Test independent states, memory limits, error recovery, timeouts and cleanup. Require no system Lua. |
| P2 | Load init.lua from the configuration search path or -c. Accept a table or termen.config(). Resolve modules in lua/ with require. Validate names, types, ranges and nested values. Apply defaults, Lua, repeated typed -o values and dedicated options in that order. Keep explicit --env precedence. Check -C without windows, plugin execution or process creation. |
| P3 | Port window and session handles, events, commands, shortcuts, timers, HTTP, files, streams and process tasks. Resume coroutines on the owner thread. Check cancellation, stale handles and reload. Prepare a fresh state and native resources before replacement. Keep the old state on failure. |
| P4 | Load explicit plugins from plugins/name.lua or plugins/name/init.lua. Support setup(opts) and disposal. Track registrations and tasks per owner. Test synchronous selection commands and clipboard commit on success. Port markdown-quote. |
| P5 | Port hello, confirm, select and paste. Preserve tty, arguments, environment, mouse, keys, resize, Unicode widths, exit codes and separate display and pipe streams. Test --lua FILE, --app NAME, --pipe and arguments after --. Search apps/ for files and directories. |
| P6 | After parity checks, remove QuickJS, TOML and any confirmed TinyC integration. Replace fixtures, help, manuals, examples, notices and build rules. Diagnose obsolete inputs. Verify dependency closure, one Windows executable and Linux installation. |
| P7 | Run each application in a child of the same executable with private IPC. Enable JIT there and allow optional FFI for trusted applications only. Test termination, crash isolation and window response. Deliver Screen, UI components, LuaLS declarations, guides and performance comparisons. |

Use require("termen") as the public entry point. Use module functions and object methods.
Provide api, window, session, keymap, command, plugin, app, tty, ui, fs, path,
process, async, timer, http, json, text, clipboard, log and standard streams.
Expose config, data, cache and state paths. Embed the Lua library from source.
Distribute source modules. Keep native pointers private.

Use a temporary state for checks, one state per window with its plugins and one per application.
Keep JIT off in process. Compiled loops can bypass instruction hooks.
Limit memory, stack use and execution time. Prevent native module and FFI access in checks.
Defer external effects until activation where possible. Reload must preserve running applications.

Build Screen over tty and VT. Batch text width, wrapping, truncation and cell slices.
Test clipping and partial updates. Build row, column, stack, label, text, border,
input, button, checkbox, list, menu, select, scroll, dialog, status and progress in Lua.
Use the components in the bundled applications.

Use [the test procedure](agents/testing.md) for each phase.
Compare startup, idle memory, reload, input latency, wrapping, scrolling,
filtering and binding costs on the same machine with the same workloads.
Record failures and missing coverage before release.

### Migration evidence

P0 started at 4979f55. Git tracked 57 JavaScript files and 17 TOML files.
No TinyC, TinyCC or libtcc integration was found in the source or build rules.
The three QuickJS entry points were apps/cgui/script.c, apps/cgui/tui.c and
src/script/script.c. The TOML reader in apps/cgui/config.c also parsed -o values.
Use the bindings at this revision as the comparison set. Include shared values,
environment, text and block selection, file operations, session launch and close,
window modes, clipboard, pipe task attachment, process and HTTP cancellation.
Compare section handling in apply_table, theme selection, imports, path discovery,
plugin paths and command-line precedence. Preserve test intent when converting fixtures.

Windows x64 Release, GCC 16.2.0, build/lua-p0, termen_check.
The sandbox could not create the private desktop. The isolated runner outside
the sandbox built all targets. Of 173 tests, 171 passed. hosted_links could
not find the prompt-input-isolated window. windows_private_clipboard skipped.
Keep the clipboard isolation requirement. See baseline-tests.log in the build directory.
The first Linux configuration used an incorrect library path. The second found
the project headers and system libraries in Ubuntu with GCC 15.2.0.
The isolated Windows retry of hosted_links passed with the original binary.

The Linux baseline could not compile x11.c at 4979f55. It included a missing
invocation.h. The existing cli.h declares the request types. After removal of
the obsolete include, 110 of 112 tests passed in build/lua-linux-base.
The archive extractor changed the name of tests/modules/主题.js. Restoring
that file under its original name let both config and x11_script pass on retry.

P1 and P2 use build/lua-win and build/lua-linux. Both Release builds passed
the first eight lua_ tests. These cover independent states, error recovery,
execution timeout, memory exhaustion, recursion, text input, configuration
values, module caching, recursive imports, invalid settings and CLI precedence.
On Windows, automatic platform detection first produced ELF assembly.
The next build used a POSIX shell for Windows commands. Explicit platform
and shell selection fixed both. The SDK also needs WINVER before luaconf.h.

At P2 two native libraries still depended on the old source archive.
Search uses Unicode case conversion. The regular expression engine uses
libregexp with local changes. See P6 for the replacement archive.

P3 and P4 now retain the Lua state with the window. Both platforms passed
ten lua_ tests. The host test uses a simulated session and clipboard.
It checks resize coalescing, timers, command dispatch, callback errors,
reload rollback, removal of old bindings, plugin disposal and a child process
that returns text to a coroutine. The configuration check validates plugin
paths without execution. Later task tests cover HTTP and cancellation.
The initial Windows subset also passed 20 configuration and script tests.

P5 adds --lua and --app. The four examples have Lua versions. The first
Windows tui and cli_parser runs passed. Lua confirmation programs receive
a structured request. A read request excludes clipboard contents.
The first port ran in process with JIT off. P7 moved it to a worker.

The first Windows migration run passed 181 of 183 tests. The private clipboard
test skipped. spawn_held failed twice. The override parser now accepts triple
quotes. All 25 tests in quoted-test.log passed after the change.
The Linux run needed separate CLI definitions for --lua and --app.
All 124 Linux tests passed in verify-test.log and again in ui-test.log.
The latter run includes Screen, partial redraws and Unicode cell clipping.
The Windows UI subset passed all three tests.

The script ABI and the Windows selection menu now use restricted Lua states.
Set selection_plugins to an array of local Lua file names on Windows.
A selection command can supply a menu label as the third argument to
command.create. The host commits clipboard text only after the callback
returns. The first Windows run exposed a path length error. The suffix
check now accounts for the final null character. All four tests in
menu-test.log passed with Lua configuration and plugins.

P3 now supports session handles, peer requests, window modes, selection,
clipboard reads and callback settings. The Lua registry tests cover removed
sessions, request timeouts and full mode queues. The runtime supports pcall.
A test checks that it cannot suppress an execution timeout. All 14 Windows
tests in notice-test.log and all 124 Linux tests in notice-test.log passed.
Both platforms then passed 16 tests in task-test.log. These include HTTP
limits, cancellation, failed reload, binary process I/O and process cleanup.

P5 now uses only Lua for TUI programs and confirmation dialogs.
The first Windows run passed 21 of 22 tests. hosted_wire expected Lua help.
The old usage line still showed --js first. The parser now diagnoses --js
and the usage line names --lua. The CLI and hosted tests passed on retry.

P6 removed the script engine, TOML parser, old fixtures and build rules.
The [notices](../THIRD_PARTY_NOTICES.md) identify the retained C sources
for regular expressions and Unicode. The Release binaries on both systems
contain lua_newstate and luaJIT_setmode. Symbol and dependency checks found
no JS_, toml_ or tcc_ functions and no external Lua library.
The first conversion exposed a CLI help mismatch, old discovery expectations,
Windows command quoting and an empty configuration in the latency probe.
The corrections passed the affected tests.

P7 starts a worker from the same executable for each Lua application.
The host limits the input queue to 4 MiB. The worker sends a heartbeat
every 250 ms. Three seconds without output ends the application.
The window keeps its own Lua state with JIT off. Normal application
workers use JIT. Only local applications can opt into FFI.
Confirmation requests exclude clipboard data for reads.
The C embedding tests also use a direct interpreter without a worker.
The isolation subset passed 48 Windows tests and 28 Linux tests.
These cover FFI access, unexpected exit, timeout and process streams.
Windows also completed two hosted applications while a third stalled.

### Performance sample

Use Ubuntu on WSL, Xvfb, GCC 15 Release and the P0 Linux baseline above.
The comparison used one warm-up and five measured runs per version.
Alternate the order on each run. Measure from process creation to the
first ready line after construction of 10,000 strings. After 150 ms,
sum VmRSS for the process tree. This can count shared pages twice.
Use a fresh server with a title setting and cat for three reloads per run.
Send one byte through --pipe and wait for a result line five times per run.
Time each remaining operation once per run through the same pipe.
Both programs returned the same counts. These measurements include IPC.
They do not measure physical keyboard or display latency.

| Median | P0 | Lua worker |
|---|---:|---:|
| Startup (ms) | 37.193 | 38.586 |
| Idle RSS (KiB) | 22424 | 35660 |
| Reload command (ms) | 32.894 | 17.287 |
| Input round trip (ms) | 16.162 | 0.197 |
| Filter 10,000 entries for 77, 20 passes (ms) | 25.354 | 8.889 |
| Wrap six words at 20 cells, 20,000 passes (ms) | 29.323 | 10.495 |
| Measure A中 30,000 times (ms) | 18.192 | 1.540 |
| Send 1,000 rows to the display stream (ms) | 17.026 | 1.459 |

The first worker used periodic polling. Its input median was 32.399 ms.
X11 now waits for input and worker output descriptors in its event loop.
The extra process increases the total RSS and adds startup time.
The sample precedes the final change to close tasks before the exit frame.
See build/lua-linux/event.log for these local measurements.

### Release checks

Windows first failed windows_regex. The command preview lost argument
quotes. Only cmd.exe now uses the exception for simple arguments.
Windows passed both windows_regex and hosted_controller on retry.
The full Release run passed 185 tests with one skip and no failures.
See build/lua-win/verify-final-tests.log. CreateWindowStation failed with
access denied (5). The private clipboard test did not access the clipboard.
The Windows package passed the CLI contract, file inventory, version and
checksum checks. See build/lua-win/package-contract.log.

Linux passed all 125 tests in both final-test.log and release-test.log
under build/lua-linux. The release target produced the archive and checksum.
The package check verified the digest, archive entries and installation.
Groff rendered all three manual pages. The guide checks loaded a plugin,
started a named application, ran a process task and selected Violet with
the filter example. See build/lua-linux/package.log.
The LuaLS declarations passed a Lua syntax check only. LuaLS and makeinfo
were unavailable. The Linux test image lacks Fcitx 5 and xdotool for
x11_pinyin. No macOS build or foreground hardware check ran.

### Migration audit

The P0 inventory and P6 removal checks found no remaining integration
with TinyC, QuickJS or the TOML parser. The manual Unicode data generator
in scripts/grapheme-data.mjs uses Node. Termen does not run it during
a build or at runtime. Keep the old option names in migration errors
and negative tests. Keep the origin of the C libraries in the notices.

P1 and P2 retain the restricted interpreter for configuration checks.
The module cache previously used the same key for a module name and
a direct file path. The two lookup tables now share results only when
the loader resolves both inputs to the same file. The lua_config test
checks the name collision and a valid path alias.

P3 and P4 now track each plugin instance separately. A command uses
the owner of its registration. The caller gets its previous owner back
after the command returns or fails. A failed setup removes registrations
and cancels pending tasks. An error in dispose no longer prevents cleanup.
The lua_settings test checks a failed setup, a second load, nested command
registration, multiple return values and an error in dispose.

P5 and P7 now keep all visible cells when text starts left of the screen.
The widget loop transfers focus when a smaller layout hides the selected
control. The tui test checks clipping and keyboard input after resize.
The LuaLS declarations include the cancellation handle from async.run
and the size argument to the resize callback.

The audit builds passed 185 Windows tests and all 125 Linux tests.
The Windows private clipboard test skipped again. The Windows focus
and plugin subset passed all three tests after the resize test changed.
Both packages passed verification. See audit-test.log and audit-package.log
in build/lua-win and build/lua-linux, and audit-focus.log on Windows.

## Verification

- [ ] Recheck `windows_private_clipboard` in an isolated window station. The previous full run skipped it.
- [ ] Verify fonts, WARP, hardware recovery and composition with the [foreground probes](agents/testing.md#windows-foreground-checks).
- [ ] Check IME candidates, long combining sequences, touch, cursor and font scaling across mixed-DPI displays.
- [ ] Reproduce private desktop restoration and workspace startup failures with identical binaries in different directories.
- [ ] Check configuration discovery, reload shortcuts, PTYs and packaging on macOS.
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

- Resolve gaps in dependency versions, CLI status codes, Lua signatures and performance thresholds.
- Screen reading, session attachment and remote input are unscheduled. Persistence and public IPC remain out of scope.

See the [original checks and evidence](https://github.com/Coh1e/termen/blob/7af0fd9f7de3ef00a46c5421a5d2bbae4fa7fa18/docs/plan/backlog.md).
For the full index, use `git show 7af0fd9:docs/plan/README.md`. Compare later Windows runs with `configuration-boundaries.md` and `configuration-decoupling.md` in that revision.
