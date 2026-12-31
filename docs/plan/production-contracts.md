# Production architecture and product contracts

Completed stages 00–11 within the approved Windows scope. See the final audit for outstanding verification. [Previous baseline](simplification.md). Start each stage from actual callers and measured behavior. Check architecture and Windows separately before advancing. Record failures, skips, coverage loss and recovery. Obtain approval for additional changes to public behavior or acceptance. Do not trade automation for manual work or move complexity to a new framework.

Keep ordinary GUI, Pipe, server/client, JS and TUI, config checks and reload, public C ABI including ABI 3 lengths, GNU help, manual, diagnostics, Unicode, ConPTY fallback and paste protection. Preserve the old config path fallback and termole script alias. Retain explicit profiles and their data. Remove --c-gui and its exclusive options, including --smoke and --font_size, and the ignored -S / --log-no-syslog. Treat --cwd as a directory alias. Give -c and --config identical behavior. No command translator or hidden legacy mode.

Use simple C for plain calculations and ABI boundaries. Prefer RAII and modern C++ values when ownership or macro-based abstractions warrant it. Avoid line quotas, universal registries and new test protocols. Use the [private desktop scheduler](../agents/testing.md). No foreground operation, UAC, change to user settings or host clipboard access. Keep the four visible desktop probes pending. Other platforms receive source and build review only.

| Stage and task | Architecture gate | Windows gate |
|---|---|---|
| 00 Audit public behavior and freeze baseline | Identify callers, preserved responsibilities and approved breaks | Release, discovery, current and historical startup, CLI, config, scripts, streams, resource and timing baseline |
| 01 Remove the historical launcher | No dedicated parser mode, launcher, translation, help or test-only smoke path. Preserve profile and plugin behavior | Rejected old commands, modern windows, dimensions, Unicode, placement, title, alpha, failure, profiles, plugins, docs and ABI |
| 02 Unify option semantics | One decision per alias, duplicate and conflict. No ignored flags or spelling-driven config | Values, delimiters, errors, three shells, streams, profiles and help |
| 03 Simplify the parsed request | No second spelling interpretation. Explicit lifetimes and ownership | Standalone parser, retained inputs, all modes, overrides, package parity |
| 04 Consolidate effective settings | One lookup and precedence policy shared by launch, check and reload | Paths, imports, old fallback, explicit files, profiles, overrides, failed reload rollback |
| 05 Simplify Windows launch | Explicit inputs and cleanup across local and hosted execution | Shells, Unicode, pipes, PID, concurrent clients, early exit, hold, tray and fallback |
| 06 Separate GUI decisions from Win32 | Remove unnecessary probes and duplicate entry builds without losing isolation | Input, IME logic, selection, paste, DPI, redraw, offscreen recovery, reload and teardown |
| 07 Review session and process ownership | One owner per resource. Bounded cancellation and cleanup | ABI callers, stream capacity, EOF, crash, timeout, descendants, disconnect, 512 cycles and memory checks |
| 08 Reduce native test machinery | Keep only necessary child behavior. Diagnose exact failed conditions | Hosted, Spawn, sessions, isolated discovery, faults, shuffle, three critical rounds and geometry investigation |
| 09 Consolidate build and CI | Local registration and real dependencies. Separate fast, full and manual scopes | Offline Ninja Debug and Release, multi-config, tests on/off, incremental, corruption, resources, install, package and negative CI |
| 10 Compare equivalent maintenance tasks | Same behavior and verification strength on both trees | Break, verify, restore bytes, rebuild and retest each trial |
| 11 Final audit | Account for removed responsibilities, new abstractions, manual work and residual risk | Full regression, three critical rounds, 512 cycles, matrix, CI, delivery and paired performance |

## Frozen maintenance trials

Use isolated copies of the before and final trees. No prescribed edit paths. M1 adds --workdir as an exact -D alias with duplicate rejection, topic help and one manual definition. M2 changes the unknown option wording to "unknown option" across CMD, both PowerShell editions, ConPTY and the package. M3 requires confirmation for an unconfirmed plain tab, preserves the accepted byte and leaves bracketed tabs unchanged. M4 forwards partial stderr without a newline, empty stdout and status 64. M5 changes the old XDG fallback filename to old.toml while preserving priority, observed by a child. M6 adds an independently discoverable hosted exit-73 scenario that checks server survival. Keep inputs and expected observations identical. Record investigation, editing, build, diagnosis, verification and rollback separately, including facts, files, languages, relinks, CI and manual work. Do not reconstruct unmeasured time.

## 00 — Baseline

Architecture passed. build/prod-next/before freezes the working sources including existing local changes. The old launcher shares numeric limits, [window] data and dimensions with ordinary profiles. Keep the data and their validation. No change to ABI 3, selection, pipe bindings, script alias or fallback locations. M1–M6 above define both runs before any code edit.

Windows passed. Release recheck had no build work. slim02/prod00.xml and prod-next/run00.log record 175 passes, zero failures and the known private clipboard skip in 176.64 seconds. The frozen package SHA-256 is 43734DAEB80730E243B0741DF41A1201A43316C5564E85E57EC79A7236A1AC06. Use the previous final measurements for this binary and repeat paired runs at stage 11.

## 01 — Retire the old launcher

Architecture passed. Deleted the old mode, option family, parser context, launch override, timer, help and three obsolete smoke registrations. No replacement adapter. Profile-only limits remain in the TOML reader. Retained [window] dimensions and invalid-file validation for modern profiles. The old pixel check now exercises the normal GUI. README includes migration guidance.

Windows passed. 22/22 in slim02/prod01.xml including rejected old switches, help, ABI, profile rendering, placement, shell startup, plugin popup, opacity and three-shell CLI.

## 02 — Unified semantics

Architecture passed. -c and --config use the same profile detection. Removed long_name, the cwd-specific ID and exit status, and the ignored server options. --cwd now shares -D and --working-directory syntax, conflicts, client path resolution and diagnostics. Updated POSIX server smoke commands too.

Windows passed. 36/36 in slim02/prod02.xml including ordinary and profile configuration, identical directory failures, server rejection of both ignored switches, hosted paths, startup and three-shell diagnostics.

## 03 — Parsed request

Architecture passed. The parser owns retained strings and resolves effective fields. Startup no longer scans option occurrences. Hosted path rewriting still needs occurrence positions.

Windows passed. 52/52 including retained mutable inputs, modes and overrides. Built cli_parser_test and release_artifact and verified the packaged CLI report against the build.

## 04 — Effective settings

Architecture passed. Launch, check and reload already converge on config_prepare_options and load_settings. Keep that policy. Remove the second CLI window value. Require a name or recognized key before profile fallback. Explicit GUI paths still require format detection before the ordinary loader can resolve includes.

Windows passed. 33/33 including discovery, scripts, overrides, profiles and reload. Both GUI config spellings rejected the same malformed TOML at line 1 with status 2. The first shell wrapper propagated failure for expected nonzero exits. A second run asserted both codes explicitly.

## 05 — Windows launch

Architecture passed. The window borrows the prepared CLI state for the synchronous run. Removed the mirrored config, profile, launch flags and paths, and nullable host ownership protocol. The caller releases the latest host after reload. Explicit command binding preserves the parser index.

Windows passed. 51/51, including hosted geometry, shell quoting, streams, plugins, reload, concurrent launches and fallback.

## 06 — Window loop

Architecture passed. Reuse startup, window and tray objects. Only the console entry belongs to the executable. Keep isolated cursor calls and private selection assertions in the test view. Public selection text alone cannot prove primary bytes or release of drag state.

Windows passed within the approved noninteractive scope. 41 passed and one existing private clipboard skip, plus 7/7 including offscreen recovery. No elevated clipboard or visible desktop verification.

## 07 — Process lifetime

Architecture passed. Acquire input pipe ownership before the second CreatePipe. Preserve the actual failure code and reject failed inheritance changes. Keep reader drainage during console shutdown and existing session termination ordering.

Windows passed. 26/26. The independent native process helper exercised 512 KiB per stream, crash, descendant and direct timeout, EOF and 512 launches. Handles 74 to 74, process heap valid. This measures the helper, not 512 full GUI sessions or sanitizer coverage.

## 08 — Native behavior checks

Architecture passed. Share the byte-copy implementation but preserve its two exit statuses. The leaf and idle processes have different descendant contracts. Window readiness now uses an elapsed deadline and reports the failed condition, title and target PID for a timeout. Keep the delayed output observation and input check.

Windows passed. 27 tests × 3 shuffled, including geometry at 7.20, 7.28 and 7.17 seconds. The previous intermittent shortcut failure did not reproduce. Its cause remains unconfirmed.

## 09 — Build and CI

Architecture passed. Startup dependencies follow the shared objects. Remove the CI name exclusion for controller and links. Keep independent report checks. No additional registry or PowerShell runner.

Windows passed. Clean Release verified 1 parser, 9 fast, 22 integration and package parity. Rejected missing, skipped, duplicate, failed, empty, inconsistent and truncated reports, accepted a new ordinary case. Real skip, zero, failure, exception and timeout stopped CI. Ninja Debug and multi-config Release each passed 4/4, warm rebuilds idle. Testing off built, repackaged without recompilation and installed. Both QuickJS corruption checks fired. Incremental icon, manifest, ConPTY and manual builds and five PE checks passed.

## 10 — Equivalent maintenance

Architecture passed for comparability. No reduction in edit breadth or relinks. Windows passed on frozen and final Release copies. Each trial failed for the expected reason, passed after correction, then rebuilt and passed after byte restoration. Hashes matched. No manual tests, CI edits or permanent experiment framework.

| Trial and observed fault | Edited files per tree and languages | Executable links per tree across three steps | Corrected build / test ms before → after |
|---|---|---:|---|
| M1 parser and topic reject new spelling | 3 C++ and text | 9 | 4041 / 1339 → 3975 / 1220 |
| M2 old wording in help check, three shells and ConPTY | 4 C++, C and CMake | 10 | 2273 / 5292 → 2685 / 6666 |
| M3 plain tab accepted without confirmation | 2 C | 11 | 1504 / 224 → 1444 / 208 |
| M4 wrong final stderr byte | 1 C++ | 3 | 9540 / 2706 → 10206 / 2937 |
| M5 child missed renamed XDG fallback | 2 C and CMake | 6 | 2635 / 2408 → 2740 / 2348 |
| M6 independently registered exit expected 72 instead of 73 | 2 C++ and CMake | 3 | 4500 / 1220 → 4977 / 1231 |

M1 traced definitions to the option table and independent topic inventory. The final table additionally required widening names[3]. M2 verified both packages separately. M3 checked confirmed and bracketed bytes. M4 and M6 already worked and only changed tests. M5 retained the other locations. See build/prod-next/trialsP.log for separate failing, corrected and rollback build and test times. Investigation, editing, diagnosis and packaging were not timed. Single runs do not establish performance trends.

## 11 — Final audit

Architecture passed within scope. Against build/prod-next/before, src and apps together lost 179 lines including the new Windows entry file. Tests excluding CMake and PowerShell lost 34. CMake lost one across both files. PowerShell line count did not change. Removed one launcher, redundant profile state, spelling-based choices and duplicate startup compilation. Added explicit request fields, shared startup objects and more precise diagnostics. Three registrations retired with their product behavior. No new manual checks. Remaining costs include fixed alias capacity, profile detection before ordinary loading, IPC token positions, CLI to launch field copies and the isolated pointer build. The six trials do not show a general reduction in change cost.

Windows passed within the approved scope. build/prod-next/prod11.log records 172 passes, zero failures and one private clipboard skip in 171.96 seconds. check11repeat.log records 16 × 3 passes. ci11.log verifies 1 + 9 + 22 and package parity. The stage 09 matrix used unchanged production sources. handles11.log records 512 helper cycles, 68 handles before and after and a valid heap. The private clipboard result on this build and the four previously deferred visible probes remain unverified. No UAC, foreground operation or non-Windows runtime validation.

Release SHA-256 265f2ff4589ed3c66e98c5b729ad755dc0118780d4e11f80b7119a8ec31263a7. Size 8,177,242 → 8,267,565 bytes, reproduced in clean builds. PE raw code −2,560, read-only data +8,704, COFF symbols and strings +84,179 bytes. Both servers had 158 handles at readiness. Median main-process working set 9,838,592 → 9,826,304 bytes.

30 alternating pairs per scenario after warmup, milliseconds from times30.csv. No consistent speedup.

| Scenario | Before median / p95 | After median / p95 |
|---|---:|---:|
| Help | 13.43 / 15.39 | 13.79 / 15.24 |
| Config check | 13.77 / 15.53 | 14.16 / 15.42 |
| Pipe | 173.06 / 265.99 | 185.03 / 266.76 |
| Window | 179.91 / 267.08 | 172.98 / 265.57 |
| Server ready | 12.22 / 13.73 | 11.97 / 13.75 |
