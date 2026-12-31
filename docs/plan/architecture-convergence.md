# Architecture convergence and product behavior contracts

Approved. Stages 00–11 complete within scope. [Previous audit](production-contracts.md). Work in order. Require separate architecture and Windows gates before advancing. Record failures, recovery, evidence and remaining risk. No line, target or language quotas. Prefer deletion, simple values and explicit ownership. Preserve independent assertions. No new framework, test language, permanent measurement harness or manual substitution.

## Approved changes

1. Remove implicit GUI selection. Dimensions alone confer no other permissions.
2. Retire TERMOLE_CGUI_ TITLE, WIDTH, HEIGHT, COLUMNS, ROWS, FONT, FONT_SIZE and THEME.
3. Do not infer the configuration grammar from root keys.
4. Use one TOML model for windows, profiles and plugins.
5. Fail explicit missing, invalid or unknown configuration and profile requests. Retain the last good state on reload failure.
6. --no-config controls file discovery only. Reject explicit file or profile conflicts.

Keep ordinary GUI, Pipe and standard streams, server/client, JS, TUI, include, reload, named profiles, plugins, GNU help and manual, C ABI, Unicode, IME, paste protection, ConPTY fallback, historical path fallback and the termole script alias. No additional public breaks without approval. Use [termen_check](../agents/testing.md) and private Windows desktops only. No elevation, foreground, personal clipboard, settings changes, Sandbox or dynamic C#. Carry the clipboard permission gap and four visible probes separately. Review other platforms at source level.

## Sequential gates

| Stage | Architecture | Windows |
|---|---|---|
| 00 Baseline | Freeze working sources, artifacts, callers and trials | Clean Release, discovery and full suite, old behavior, build, resources and trial baseline |
| 01 Explicit inputs | Remove implicit GUI, eight hidden defaults and profile coupling of --no-config | Dimensions, conflicts, settings, GUI, Pipe, JS, client, diagnostics, help and migration |
| 02 One TOML model | Remove format sniffing, duplicate reads and silent profile fallback. Preserve plugin validation | Discovery, Unicode, includes, profile, plugin, invalid inputs, M5/M8 |
| 03 Configuration lifecycle | Share interpretation across check, launch and transactional reload. Separate side effects | No check-time terminal or child, profile validation, rollback, live tasks, M9 |
| 04 Windows startup | Single resource owners and shared launch decisions without mirrors | Shells, quotes, Unicode, streams, fallback, tray, concurrent clients, M7/M14 |
| 05 CLI | Remove alias capacity and redundant request copies | Modes, errors, retained inputs, three shells, ConPTY, docs, package, M1/M2 |
| 06 IPC | Normalize caller semantics at CLI boundary. Preserve peer validation | Paths, colors, streams, environment, concurrency, disconnect, M4/M10 |
| 07 GUI | Remove full CLI dependency. Separate decisions from Win32 and retain isolation | DPI, placement, font, input, IME, paste, selection, rendering, plugins, M7/M8/M11 |
| 08 Native tests | Retire redundant roles and probes only with equivalent observations | Hosted, Spawn, Session, streams, faults, tree cleanup, shuffle and three rounds, M4/M6/M14 |
| 09 Build | Remove redundant registration and proven unrelated dependencies. Evaluate native discovery safely | Offline Ninja Debug, Release, multi-config, tests on/off, warm builds, resources, corruption, install, CI failures, M3/M6/M12/M13 |
| 10 Maintenance | Compare responsibilities, edits, states, dependencies, manual work and regressions | Matched faults, corrections, byte restoration, retests and actual timings |
| 11 Audit | Account for mechanisms, assumptions, ABI, other platforms and uncovered behavior | Clean full regression, three critical rounds, 512 helper cycles, real sessions, CI and package, paired startup/size/resources |

## Frozen comparisons

Reuse [M1–M6](production-contracts.md#frozen-maintenance-trials) including independent expectations. M7 add a window attribute and observe native state. M8 change default grid and preserve explicit size. M9 add a reloadable setting with invalid rollback. M10 add --project DIR to start in DIR/src, resolve against the caller and verify a marker from the hosted child. M11 change a selection decision and verify selected bytes. M12 add an independently discoverable ordinary GoogleTest. M13 change GUI input policy and trace PTY and shell relinks. M14 force a mid-startup failure and verify cleanup. Use isolated copies. Record smallest relevant build, product and full build separately, including incidental links. Distinguish production decisions from tests and build declarations. Never infer human effort from elapsed build time.

## 00 — Baseline

Frozen executable SHA-256 265F2FF4589ED3C66E98C5B729AD755DC0118780D4E11F80B7119A8EC31263A7. Source snapshot build/converge-next/before. Prior resource and timing evidence in the previous audit applies to this exact binary. The eight environment names appear only in apps/cgui/main.c in current code. CLI validation grants implicit placement in parser.cpp while actual profile loading in cli.c tests explicit GUI. config.c and main.c both default the column count. hosted.cpp rewrites paths by token position. The reload test still needs private pointer isolation.

Specific trial observations: M7 topmost window style, M8 85 default columns and explicit 120×30, M9 badge text reflected in the locked title with failed and successful reload, M10 child reads project/src/token, M11 slash as word delimiter with unchanged token mode, M12 independent path component assertion, M13 touch delay equality, M14 failed process creation after window preparation with server recovery. Build each correction in minimum, product and remaining full order. Counts in later scopes are incremental. Rebuild the full baseline after each restoration.

Architecture passed. The 14 comparisons cover configuration, process recovery, CLI, hosted calls, selection, touch, registration and three incremental scopes. The last complete minimum/product/additional executable link counts in build/converge-next/measures.log for M1–M14 were 3/0/4, 1/0/5, 1/1/38, 1/0/0, 1/0/30, 1/0/0, 2/0/29, 2/0/29, 2/0/29, 4/0/31, 1/1/38, 1/0/0, 1/1/16, 1/0/0. M4 and M14 used intentionally incorrect expectations for existing behavior. M14 verified three exit-1 failures followed by an empty server list and a successful command. No per-failure handle counts inferred.

Windows passed within scope. Clean Ninja Release build/converge-base, 172 passed, one known private clipboard skip, no failures, 176.60 s. Setting TERMOLE_CGUI_COLUMNS=85 broke the default grid probe with child exit 15. Invalid named profile with --gui reported the error then ran the child (exit 0), while --columns alone returned 2 on the root columns key. A first argument array was incorrectly splatted, then an exit-17 test retained its private GUI and required stopping just that test process. Corrected both. A single-target PowerShell splat interrupted M1. M13 had two equality cases: moved the scrolling sample to delay−1 and checked drag at equality. Repeated affected experiments. All 14 failed as intended, passed corrected and restored tests and matched original source hashes.

## 01 — Explicit inputs

Architecture passed. Removed implicit_gui and eight environment lookups. Dimensions no longer change placement permissions. --no-config selects built-ins through config_source and preserves normal override and script processing, including on reload. No profile state is set for this choice.

Windows passed. 42/42 in run01.log, 4/4 with all eight retired variables set in env01.log. --columns with profile, position or icon failed with status 2. Conflicting explicit config failed with 2. A no-config Pipe child with -D and an override observed TERM=probe.

## 02 — Unified TOML

Architecture passed. The old file reader and format detection are gone. The common include loader owns each TOML tree. Windows consumes window fields, global pipe bindings, root profile selection and plugin path validation from that tree. The Windows module still owns those field rules. Profiles and plugins belong in the root file. Explicit failures no longer use defaults. Temporary profile storage is allocated only for callers that need those fields.

Windows passed after correction. The first 29/30 run exposed a theme override during finalization. Set the base theme before applying fields, added explicit theme checks, retained the pixel probe and passed 30/30. Invalid and unknown profiles returned 2. A Unicode-path file mixing main, window and a named profile produced work-override in a real Pipe child. M5 and M8 passed fault, correction and recovery. M8 now changes one production default.

## 03 — Configuration lifecycle

Architecture passed. Profile selection is retained on the live config and reapplied to a candidate on reload. Removed the general profile.active switch. Pipe bindings carry their own shell behavior. -C validates named settings without starting a window, plugin or external script process. Documented launch-only placement, program and plugin choices.

Windows passed. 47/47 in run03.log plus 2/2 after adding real named-window rollback coverage. The original HWND and title survived a missing profile and the next reload updated the same window. The CLI check rejected a script process and left no child marker. M9 failed, passed and restored.

## 04 — Windows startup

Architecture passed. A single C cleanup path handles failed startup. The view takes the renderer by clearing the prepared pointer. Removed the second grid assignment. Metadata shutdown now covers early failures. No new wrapper or ABI.

Windows passed after addressing an input race. 57/58 initially, hello.js timed out after Escape. Its test now reads the existing startup diagnostic before resizing and sending input. Original assertions and collection limit retained. Three consecutive TUI runs passed. The exact original timeout cause is unconfirmed. M7 and M14 each failed, passed and restored on the phase copy.

## 05 — CLI

Architecture passed. Variable-length constexpr name lists eliminate the shared capacity. Removed copied first index, share and pipe flags. Windows and X11 retain the worker's borrowed request through the window lifetime. Only locally owned requests are released. Other platforms reviewed at source level.

Windows passed. 31/31 and M1/M2 failed, passed and restored including package parity. M1 required one production data edit without a storage change. Independent parser and topic expectations remain.

## 06 — IPC boundary

Architecture passed. Only the CLI owner keeps path offsets and automatic color positions for client calls. The public request view no longer exports the occurrence array. The transport does not scan option IDs, spellings or equals signs. Sender normalization and independent receiver checks share the CLI path classification. Wire format, peer and environment checks retained.

Windows passed. 30/30. M4 and M10 passed fault, correction and recovery. M10 exercised a new --project path semantic with a child reading a marker under project/src. The correction required no IPC edit.

## 07 — GUI inputs

Architecture passed. Window code receives window_settings and session resources. The parser writes into caller storage. One function applies input policy at startup and reload. Keep pointer isolation, drag, release and independent primary byte assertions.

Windows passed. run07.log recorded 48 passes and the private clipboard skip. M7, M8 and M11 each rejected the fault and passed correction and restoration (s07 logs).

## 08 — Native test observations

Architecture passed. One copy child accepts its exit status. Keep the binary wire marker, separate console sink, ownership and descendant probes. Use RAII for wide arguments. Wait for the existing startup message before geometry actions in every mode.

Windows passed. run08 recorded a snapshot pipe timeout and fullscreen restore mismatch. run08b with the old binary missed interactive-output. Only the fullscreen case had a clear early input risk. No increased timeout or weaker assertion. run08c passed 36 shuffled cases three times. M4/M6/M14 failed as expected then passed corrected and restored. handles08 recorded expected timeouts, crash, bulk and tree checks and 512 cycles with 74 handles before and after. Other transient causes remain open.

## 09 — Build dependencies

Architecture passed. Compile paste once outside the general core. Link through the TUI and directly into input and render tests. Measure the full cost in 10. Keep explicit registration. The leased executable lists 23 GoogleTests (list09.log). GoogleTest discovery can enumerate them but the local CMake module adds prefixes or suffixes and retains suite names. Matching existing filters, timeouts and CI names would require another mapping or a contract change. No scanner added. M6 and M12 still need registration.

Windows passed. Clean converge-ci verified parser 1, fast 9, integration 22 and dist. New test accepted, seven bad reports and five failing jobs rejected. 173 discovered. Debug and Multi-Config passed four checks each. Tests-off release, install and warm builds passed. Package still runs on request. QuickJS archive and patch-site corruption blocked configure and recovered. Icon, manifest and ConPTY changed the executable, manual alone did not. Five PE checks passed. M3/M6/M12/M13 rejected faults then passed corrections and restoration. See ci09, discovery09, gtest09, *08, inc-* and s09 logs.

## 10 — Matched maintenance trials

Architecture passed with limited gains. Sum of touched files across the trials fell from 35 to 33. M8 removed the second grid default and M10 removed the IPC edit. M1 still touches three files but no longer resizes a name array. M6 and M12 retain registration. M3 saved 20 additional links. Shell and PTY still link transitively through session. All other link counts stayed unchanged. No manual substitutions. The extra paste archive trades one declaration and archive operation for a narrower dependency. These samples do not establish a general speedup.

Windows passed. All 14 rejected faults, passed corrected and restored runs and restored 23 unique file hashes. See build/converge-next/measures.log and end-* logs. Times below are single correction builds in milliseconds, minimum/product/additional. Use the last complete sample per trial. Links use the same order.

| Trial | Files before → after | Links after | Before ms | After ms |
|---|---|---|---|---|
| M1 | 3 → 3 | 3/0/4 | 3473/165/600 | 3459/134/580 |
| M2 | 4 → 4 | 1/0/5 | 1729/127/718 | 2151/127/841 |
| M3 | 2 → 2 | 1/1/18 | 785/529/2924 | 775/544/1864 |
| M4 | 1 → 1 | 1/0/0 | 9912/138/132 | 10181/124/113 |
| M5 | 2 → 2 | 1/0/30 | 3560/162/3504 | 2555/139/2471 |
| M6 | 2 → 2 | 1/0/0 | 5938/151/140 | 4479/132/116 |
| M7 | 4 → 4 | 2/0/29 | 7510/166/11030 | 5075/132/7404 |
| M8 | 3 → 2 | 2/0/29 | 2667/131/2413 | 2563/126/2377 |
| M9 | 2 → 2 | 2/0/29 | 2539/140/2301 | 2560/127/2343 |
| M10 | 5 → 4 | 4/0/31 | 7129/165/5498 | 4646/128/3765 |
| M11 | 2 → 2 | 1/1/38 | 4261/688/5169 | 3150/520/3591 |
| M12 | 2 → 2 | 1/0/0 | 5973/168/138 | 4500/130/117 |
| M13 | 2 → 2 | 1/1/16 | 628/3924/4382 | 473/2683/2870 |
| M14 | 1 → 1 | 1/0/0 | 6044/173/142 | 4404/127/110 |

## 11 — Final audit

Architecture passed within scope. Compared with the frozen working tree, production gained 7 lines (460 added, 453 removed), tests excluding CMake gained 35, both CMake files together gained 4 and PowerShell was unchanged. Public include files and CI workflows did not change. No additional manual checks. Removed the separate TOML read, hidden defaults, duplicated launch decisions and path option knowledge in IPC. Added explicit validation, rollback coverage and one library. Most trials still touch the same files and link the same executables. No general reduction in maintenance effort established. Retain explicit registration and pointer isolation. Non-Windows review was source only.

Windows passed within scope. See build/converge-next/prod11.log (172 passed, zero failed, one private clipboard skip, 175.14 s), check11repeat.log (16 × 3), ci11.log (1 + 9 + 22, package parity), handles11.log (512 helper cycles, valid heap, 68 handles before and after). No elevation or foreground. The private clipboard and [four visible checks](../agents/testing.md) remain unverified. The intermittent TUI, snapshot and held-window failures described above did not recur in final regression. No claim that all races are resolved.

Windows artifact build/converge-ci/dist/termen.exe SHA-256 14EC968D2EC61D151B6CEE1D3D1577367C65C1B175091E57CDE872E4212C1230. Size 8,267,565 → 8,274,388 bytes. Manual build/converge-ci/termen.1. No publication.

Thirty samples per binary and scenario after warmup, alternating order. See times30.csv and perf11.log. Server median working set stayed at 9,826,304 bytes and handles at 158. Small median changes in both directions. No consistent speedup.

| Scenario | Median ms before → after | P95 ms before → after |
|---|---|---|
| Help | 13.21 → 13.62 | 14.91 → 16.31 |
| Check | 13.91 → 14.11 | 16.31 → 15.56 |
| Server PID | 11.63 → 11.81 | 13.04 → 14.90 |
| Ordinary command | 170.41 → 171.06 | 263.56 → 249.39 |
| Pipe command | 171.87 → 170.87 | 265.41 → 264.51 |
