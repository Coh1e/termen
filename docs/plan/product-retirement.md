# Product contracts, retirement and dependencies

Approved. Codex owns execution. [Previous evidence](architecture-convergence.md). Stages 00–12 complete within scope. Advance only after separate architecture and Windows acceptance. Record changes, retained costs, failures, recovery, remaining checks and evidence per stage. Preserve working edits. No new exemptions. Follow [isolation rules](../agents/testing.md). No foreground, UAC, personal clipboard, Sandbox or dynamic C#. Carry the four visible checks and private clipboard permission gap as unverified. Review Unix sources without claiming runtime coverage.

## Decisions

Remove the following without compatibility adapters, hidden switches or format detection. Reject retired syntax with ordinary errors. Document migration.

- D01 Remove size-dependent close status. Preserve completed child status including hold. Use 130 when a user closes a running ordinary session.
- D02 Remove size-dependent default fonts.
- D03–D06 Remove v0.1.1 pipe tables, legacy selection and scrollback, global shell_pipe_bindings and implicit cmd execution. Use explicit shells and standard visible, scrollback, selected and command-output snapshots.
- D07–D08 Remove the separate window table and outer-frame sizing. Preserve unique capabilities through ordinary settings. Use grid or client pixels.
- D09–D12 Remove --profile, named profiles, their program, arguments and environment grammar and reload state. Use ordinary configuration files, includes, explicit programs and environment settings.
- D13 Separate plugin activation from profiles. Keep path checks free of execution.
- D14 Remove only tests exclusive to retired contracts. Keep independent coverage and rejection checks.

Retain R01 historical search paths, R02 termole JS alias, R03 client forwarding scope, R04 internal CTest names, R05 nonfatal plugin load errors, R06 Windows startup options and R07 standalone Windows executable. Preserve GNU CLI and manual, public C ABI, native GUI, VT, Unicode, IME, paste protection, ConPTY fallback, Pipe, standard streams, IPC validation, JS, TUI, plugins and transactional reload. Keep CMake, CTest, GoogleTest, offline builds and packaging.

Use one source for each decision. Defaults, files and includes, generic overrides and dedicated options feed effective settings. Preserve script precedence. --no-config only bypasses files. Separate startup effects from validation. Keep simple C and use modern C++ for real ownership needs. No framework, language, line or target quotas.

## Sequential gates

| Stage | Architecture | Windows evidence required |
|---|---|---|
| 00 Baseline | Freeze sources, consumers, behavior and A/B/C cases | Clean Release, full suite, CI and package, old size, close, mixed Pipe and profile behavior, experiments and five timing scenarios |
| 01 Window | Remove D01–02. Separate exit and font from size | Normal, max, fullscreen, grid, pixels, hosted, hold, 0/1/47, running close, DPI, restore and fonts |
| 02 Pipe | Remove D03–06 through internal API | Four snapshots, Unicode, empty and multiline, explicit shells, quoting, failure, cancellation, concurrency, hosted, old syntax |
| 03 Settings | Remove D07–08 and duplicated sizing rules | Grid, client area, DPI, fonts, appearance, placement, restore, overrides, invalid input |
| 04 Profiles | Remove D09–12 and temporary profile storage | Includes, separate files, Unicode, shells, environment, errors, rollback, hosted and rejection |
| 05 Plugins | D13. Pure loading, explicit activation and cleanup | Paths, invalid and valid menu plugins, scripts, check, active tasks and failure cleanup |
| 06 CLI | Remove redundant state and dispatch, keep lifetime and C ABI | Three shells, arguments, diagnostics, help, version, manual and package |
| 07 IPC | Keep wire format and peer checks. Remove duplicate startup decisions | Directories, Unicode, streams, concurrent clients, disconnect, recovery and fallback |
| 08 GUI | Separate session, PTY and view responsibilities | Real sessions, input, rendering, offscreen recovery, dialogs, tray, plugin and teardown |
| 09 Build | Narrow actual dependencies, starting with windows_pty_contract | B cases, offline Ninja Debug, Release, multi-config, tests off/on, resources, corruption, install and ABI |
| 10 Tests | D14. Retain independent oracles. Inspect timing and CI failures | Full suite, shuffled runs, three critical rounds, 512 helpers, crash, descendants, timeout, negative CI and package |
| 11 Comparison | Account for removed decisions, residual dependencies and all added mechanisms | Repeat A/B/C on isolated copies, verify faults, correction, restoration hashes and repeated samples |
| 12 Audit | Review all decisions, ABI, docs, dependency and coverage changes | Clean full regression, critical ×3, CI, package hash, 512 helpers, session resources and paired timings |

## Experiments

Use working copies under ignored build directories. Keep product, tests, documentation and build edits separate. Record decision owners, prerequisites, compatibility states and lifetimes. No composite score. Verify replacements for retired cases.

A01–12 in order: alias, default grid, shared numeric limit, reloadable setting, launch attribute, client path option, Pipe source, exit policy, plugin activation, ordinary test, option removal and help description. Reuse matched previous probes where inputs agree.

B01–10 in order: paste, touch, Windows font, CLI copy, config default, PTY implementation, IPC transport, test only, manual template and no change. Record objects, archives, executable names and minimum, product and additional full times. Explain each unrelated link.

C01–10 in order: wrong option mapping, precedence, rollback, Pipe bytes, exit status, client path, window size, partial launch failure, timeout/crash/descendants and invalid CI reports. Prefer actual production faults against unchanged assertions. Never substitute a wrong expectation for a production fault.

Compare help, check, ordinary command, Pipe and server PID with 30 alternating samples after warmup. Record median, P95, maximum, working set, handles and bytes. Investigate regressions.

## 00 — Baseline

Frozen build/retire-log/before and termen.exe (14EC968D2EC61D151B6CEE1D3D1577367C65C1B175091E57CDE872E4212C1230). All 435 files checked under apps, src, tests, include and scripts matched the previous final snapshot. Use that exact binary's paired measurements in the prior audit for the five reference scenarios. Clean Release build/retire-base. full00.log recorded Spawn.resize exit 107 at the first console buffer read after a valid VT size report. resize00.log passed five unchanged repetitions. No root cause established.

Config scripts see file settings before generic overrides. A dedicated directory then supersedes them. CLI term follows generic overrides. Window size affects font and close status in main.c. The old Pipe switch reaches selection, scrollback and shell wrapping. The named profile owns launch buffers, plugin state and placement, and config retains the name on reload. Legacy tests, hosted config, CLI contract, fixtures, docs and examples need separate migration checks.

Use A01/02/04/05/06/10 matching M1/8/9/7/10/12. Additional changes in the experiment copy only are opacity minimum 9, selected to visible snapshot, close 129, activate plugins on ordinary launches, remove login-shell option and change opacity help. B touches the input, font, document generator, config, PTY, transport, test and manual sources twice. C changes real production decisions in a separate tree. C09 and C10 use prior native process and CI negative checks from this identical baseline.

Architecture passed. old-size and old-mixed reproduce zero status for both running close and held 47 with explicit frame size, and lost visible rows on a modern scrollback binding after adding an unrelated old selection binding. A baseline combines matched previous experiments with A3/7/8/9/11/12 red, green and restored logs. B minimum/product/extra executable counts in both rounds were 1/1/18, 1/1/16, 1/1/17, 1/0/0, 1/1/29, 1/1/19, 2/0/2, 1/0/0, 0/0/0 and 0/0/0. See costs.log and individual build logs.

Windows passed. full00b.log recorded 172 passes, private clipboard skipped and no failure. ci00.log verified 1 + 9 + 22 and the newly built package (0da7ebdeb3ac0737d7617be6e7b39ed42ab73875fa56c5d44415310f8a3584da). C1–8 rejected production faults and passed restoration. Removing directory normalization alone did not fail hosted_settings. Removing config path normalization did. Review the difference in 07. Restored 437 hashes. All experiment scripts and logs are local to build/retire-log.

## 01 — Window exit and default font

Architecture passed. Removed size-conditioned status and default font branches from startup and reload. Retain sizing only until 03. Keep the same session status rule for every window. No new state.

Windows passed. run01.log 18/18 including geometry, hold 0/1/47, fonts, DPI, restore, grid and resize. size01.log repeated the old outer-frame input in direct and hosted windows with 130 for a running close and 0/47 after hold. The previous zero-only test now requires 130.

## 02 — Pipe retirement

Architecture passed. Removed the legacy grammar, global shell flag, shell command builder, dedicated API/view/session selection helpers and padded VT mode. All four sources use script_snapshot. No public ABI change. README documents explicit shells.

Windows passed. run02.log 56/56 including retired syntax rejection, exact direct and hosted snapshots, key and mouse bindings, Pipe jobs, streams, shell and script checks, concurrency and cancellation.

## 03 — Window settings

Architecture passed. Removed the outer frame model and window parser. Use ordinary main grid, client pixels, fonts, theme and csd. Windows main.center and main.opacity preserve placement capabilities. Explicit columns or rows clear file pixel sizing. Kept root program/profile grammar for 04 only.

Windows passed. run03.log 35/35 including invalid old syntax, client pixels and rendered ink, grid, DPI, restoration, styles, placement, plugins, CLI and reload.

## 04 — Named profiles retired

Architecture passed. Removed legacy_window.c and its header, dedicated program and argument arrays, profile selection and reload state. CLI and manual no longer advertise the removed option. Use ordinary includes and config files. Keep CTest names and Clink's own --profile. Invalid plugin fixtures no longer contain unrelated obsolete keys.

Windows passed. run04.log 54/54. Includes, shell, environment, CLI rejection, ordinary file rollback and update in the same live window, hosted and direct cases passed.

## 05 — Plugin lifecycle

Architecture passed. Validation resolves paths once without executing plugins. The window activates them after creating its view. Pending paths are freed on activation or close, including failed startup. The runtime allocates the script array once. Keep R05 nonfatal load diagnostics.

Windows passed. run05.log 27/27. The native menu test checks zero loaded scripts before activation and two afterward, including action failure handling. Covered path rejection, popup, JS, active tasks, checks, failed launches and reload.

## 06 — CLI

Architecture passed. One scan owns retained values in stable deque storage, records explicit settings and checks conflicts. Removed cli_option and the second pass. Child tokens remain borrowed only during parsing. Preserve --term precedence and standalone error string ownership.

Windows passed. run06.log 27/27 and pkg06.log package parity. Covered parser lifetime, modes, help/manual, color, three shells, arguments, UTF-8, diagnostics, streams and ConPTY.

## 07 — IPC forwarding

Architecture passed. Borrow the original argument span for synchronous forwarding. Append normalized arguments directly to the bounded payload, without copying and splicing the full string vector. Keep async spawn storage and wire format. A relative directory can also resolve via client_base. This does not cover all drive paths or independent peer validation, so keep path normalization and receiver checks.

Windows passed. run07.log 35/35. Direct, hosted and detached requests, paths, color, environment, stream relay, disconnect, recovery, spawn, ConPTY fallback and peer validation.

## 08 — View and session

Architecture passed. Session owns API and session sources, without GDI or confirmation UI. Real view callers link termole_view. The TUI only shares the inline preview character rule. Both POSIX window targets keep paste linkage. No public header changes. windows_shell links session without GDI or paste.

Windows passed. run08.log 116 passes, one known clipboard skip. Real views, PTY streams and resize, IME and input checks within isolation, dialogs, offscreen rendering, tray, plugins, scripts, reload and teardown.

## 09 — Build dependencies

Architecture passed. windows_pty_contract links PTY and VT without session, script, config or view. Two rounds each of B1–10 agreed. Additional links changed 18→11 paste, 16→10 touch, 17→11 font, 0→0 CLI copy, 29→28 config, 19→19 PTY, 2→2 transport and zero for test-only, manual and no change. No pure PTY or shell relinks on input/font edits. Remaining view tests call the Windows view or its helpers. Session still owns TUI and configuration transitively. See after-B* logs and costs.log.

Windows passed. run09.log 6/6 including normal, system and bad-cache ConPTY. Clean retire-matrix-ci verified 1 + 9 + 22 and package parity. Debug and Multi-Config 4/4 each. Tests off, install, warm builds, two QuickJS corruption failures with recovery, resource edits and five PE checks passed. CI accepted additions and rejected seven bad reports and five failed jobs.

## 10 — Test contracts

Architecture passed. D14 removed redundant profiles and nested profile fixtures. CLI rejection still has independent cases. Invalid opacity now exercises the active setting. Keep R04 and explicit registrations. No new CI list or PowerShell layer. The VT reports before the PTY resize call in NativeSession::resize. Added a fresh query of the same grid before the unchanged console check with distinct read and mismatch failures. No sleep or increased timeout. The original 107 remains inconclusive.

Windows passed. run10resize 10/10, shuffled full10 172 passes and one known skip, repeat10 16 × 3, pkg10 parity. handles10 verified bulk, crash, EOF, timeout, descendant cleanup and 512 launches, 74 handles both ends. after-C1–8 each detected the production fault then passed after restoration. C10 uses stage 09 negative jobs on unchanged CI. No added manual cases. Snapshot and held-window failures did not recur.

## 11 — Maintenance comparison

Architecture passed with specific gains. A cases still touch the same number of files. Production file counts A01–12 were 1, 1, 1, 1, 3, 3, 1, 1, 1, 0, 5 and 1. Separate test, expectation and registration files were 2, 1, 2, 1, 1, 1, 1, 1, 1, 2, 3 and 1. A10 retains explicit registration for R04. A11 removes login flags in a copy only. A06 needs no transport edit. A07 no longer competes with historical snapshots or shell wrapping. A08 has no size override. A09 no longer activates scripts during parsing. A05 still spans declaration, parsing and application. No general editing speed claim.

Windows passed. See after-A1–12 red, green and restored logs. Each failed at its expected case and passed correction and restoration. A10 uses a bad assertion to exercise discovery only. B evidence is the two rounds on each side in 09, C evidence the production faults and process/CI checks in 10. No product or dependency changes after those measurements. All 432 checked current files in the experiment tree matched the final source snapshot. Retain raw elapsed times in costs.log, without combining dissimilar workloads. Relative to before, production −312 lines, tests and fixtures excluding CMake −29, both CMake files +7, PowerShell unchanged. No added manual burden.

## 12 — Final audit

Architecture passed within scope. D01–D14 complete. R01–R07 retained. No production profile parser, legacy Pipe or padded selection path remains. README has migration steps. The old internal CTest name legacy_window remains for R04. Public headers and CI workflows unchanged. No new manual tests. Non-Windows source review only. The additional CMake edges identify real consumers. Configuration still reaches 28 additional executables. Removing a CLI flag remains a multi-file change.

Windows passed within scope. Clean Ninja Release build/retire-final, logs under build/retire-log. full12.log 172 passes, no failures, known private clipboard skip, 178.33 s. check12repeat.log 16 × 3 passed. ci12.log 1 + 9 + 22 and distribution parity. handles12.log 512 helper cycles, 68 → 68 handles, heap valid. The isolated clipboard and visible fonts, WARP, hardware recovery and composition remain unverified. No foreground or elevation. No publication.

Windows dist/termen.exe SHA-256 9D1752480FDEEABA3A3920AD8A501E3FFC901B6F5025DD2689FCE71C9D215CA3 matches the checksum. Size 8,274,388 → 8,264,994 bytes. Manual build/retire-final/termen.1.

Alternating 30 runs each after warmup, times30.csv. Milliseconds before → after.

| Workload | Median | P95 | Maximum |
|---|---|---|---|
| Help | 13.66 → 13.79 | 16.28 → 15.64 | 20.58 → 15.67 |
| Check | 14.02 → 14.30 | 15.31 → 16.05 | 15.99 → 16.24 |
| Ordinary | 170.56 → 171.75 | 250.00 → 249.95 | 250.03 → 280.97 |
| Pipe | 171.86 → 171.77 | 264.53 → 267.55 | 264.64 → 267.67 |
| Server PID | 12.35 → 11.98 | 13.49 → 12.77 | 14.42 → 13.28 |

The ordinary maximum did not recur in an additional 30 pairs (ordinary30.csv). Median 170.77 → 171.29, P95 250.67 → 251.35, max 261.23 → 263.47. No consistent speedup. Server handles 158 both, median working set 9,828,352 → 9,781,248 bytes. Five separate samples per binary and command type (resources12.csv) observed ordinary peak handle ranges 428–436 → 383–474 and Pipe 430–472 → 437–471. Largest sampled working sets 38,535,168 → 39,325,696 and 39,219,200 → 39,108,608 bytes respectively. These short process samples do not prove long-term resource stability.
