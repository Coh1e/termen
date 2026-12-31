# Windows-first simplification

Approved for sequential implementation. Stages 00–10 passed both gates under the approved scope. Visible desktop checks remain open. Start from [the previous review](contracts.md). Use the existing private desktop scheduler. Keep host input, focus, settings and clipboard untouched. Explicit approval of scope and timing is required before any foreground check. Do not replace Windows Sandbox with another virtual machine, automation agent, protocol or framework. Do not disable or uninstall Windows features.

Each row has separate architecture and Windows gates. Both must pass before advancing. Record failed and skipped checks explicitly. Document any manual check that remains open. Changes to public commitments or acceptance criteria need approval. Other platforms get source and build-logic review only.

| Stage | Retire or simplify | Architecture gate | Windows gate |
|---|---|---|---|
| 00 | Permanent migration quotas | Freeze the tree, classify contracts and identify every Sandbox consumer | Verify the previous reports and retest affected baseline behavior |
| 01 | Test-only confirmation property and UI timing protocol | No production observer or replacement hook. Reuse paste and confirmation tests | Exact plain and bracketed bytes, Unicode, long text, no early input, accept, reject, cancel, script errors and fallback in a real terminal |
| 02 | All Sandbox scripts, flags, guest roles, legacy input patch and exclusive helpers | No active dependency or substitute orchestration. Keep independent window station isolation | Clean and incremental builds, discovery, clipboard API, GUI lifecycle and safe failure with no host side effects |
| 03 | Test-only LegacySdk export, relocation, historical docs, consumer project generation and package checks | No test mutation of production exports. Keep minimal external callers | Compile, link and run C and C++ callers. Check session and embedded window lifetime, errors and incompatible inputs |
| 04 | Old source tree, rewriting, migration replay and obsolete comparison tools | No historical checkout requirement. Retain only independent current behavior evidence | Old configuration paths and profiles, script alias, pipes, startup, exit status, diagnostics and public API |
| 05 | Redundant hosted roles, wrappers, protocols and duplicate scenarios | Keep only essential probes, RAII, bounded waits, stream draining and actual target dependencies | Real shell and ConPTY, server, client, environment, directory, bytes, failures, timeouts and descendants. Repeat critical paths three times |
| 06 | Mirrored internal test inventories and duplicate CI orchestration | Ordinary additions need no PowerShell name list. Keep independent critical checks and isolated discovery | Discovery, filtering, shuffle, repeat, missing critical coverage, empty, skip, failure, crash, timeout, clean local CI and delivery metadata |
| 07 | Duplicate diagnostic literals, option inventories and redundant CLI launches | Separate option semantics, wording, transport, manual structure and package checks | Layered help, width, manual, version, licenses, priority, Unicode, quoting, three shells, both streams and injected errors |
| 08 | Obsolete targets, properties, flags, generators and unused scripts | No complexity transfer or new normal build dependency. Preserve hashes, notices and QuickJS fixes | Offline Ninja Debug and Release, multi-config, testing on and off, cold, warm, incremental, corruption, RC, manifest, ConPTY, docs, install and package |
| 09 | Prescribed edit paths in maintenance trials | Start from behavior only. Measure facts duplicated, files, technologies, build scope, diagnosis, rollback and elapsed time. Correct avoidable duplication | Compile, break, verify and revert each isolated trial. Check unrelated targets and production regression |
| 10 | Remaining obsolete infrastructure | Review total costs, deleted responsibilities, ownership, dependencies and remaining manual work | All retained automated checks, three critical rounds, 512 resource cycles, build matrix, local CI, packages and alternating performance measurements |

The six trials cover an option alias, a wording change, a paste rule, a pipe error, the fallback configuration path and a hosted exit scenario. Do not replay the old edit list. Compare workload and failure diagnosis with [the previous trials](contracts.md). Line counts are observations only.

## 00 — Baseline and responsibility

Current CLI, configuration migration, script aliases, published interfaces, terminal behavior, input protection and delivery remain product responsibilities. SDK package reconstruction, old document anchors, historical screenshot quotas and three-version comparisons are migration evidence. Internal class names, window properties and fixture roles are implementation details. Real foreground focus, IME experience and multi-display appearance require explicit human observation.

The Sandbox consumers are the clipboard, shell paste, keyboard layout, font, composition and recovery branches in tests/CMakeLists.txt, historical input in tests/legacy_windows.cmake and the standalone text-services replay. Keep the independent clipboard station test. A private desktop alone cannot isolate the clipboard. Check other capture callers before removing any shared target.

Architecture passed. build/slim-next/before contains all 478 hash-verified inventory files. The frozen executable SHA-256 is D92F1595691E080A2C4EA39F6643D7279AE0D1FA27481C940D577926AE3E5CFB. The snapshot includes the 62-case report, 103-case regression, 14 repeated cases and 16 legacy and isolation results. These are evidence, not quotas.

Windows baseline passed. The existing isolated environment passed both real shell paste and delayed clipboard checks (pilotON/slim00.xml). The eight other checks passed locally. Stage 02 must verify the host path independently. build/contract00/base00.xml recorded eight passes and one skip. CreateWindowStationW returned access denied (5). The probe exited 77 before accessing any clipboard. Six minimal creation attempts, including read attributes alone, all returned 5 (slim-next/station-modes.log).

## 01 — Confirmation

Architecture passed. Removed the production confirmation property and its lifecycle. The outgoing shell test used visible dialog or preview changes without a new hook. Source and test searches found no observer references.

Windows passed. All five cases in pilotON/slim01.xml passed, including paste, confirmation, TUI, historical input and shell paste. These last two guest runs close the migration baseline.

## 02 — Retire Windows Sandbox

Architecture passed. Removed the four guest scripts, guest paste role, layout switch, guest-only glyph presentation, historical input patch, associated build branches and cache options. No replacement runner or host fallback. Active source, scripts, CI, test instructions and fresh CMake discovery contain no guest dependency. Historical evidence and workspace policy remain intact. No Windows feature was changed.

Windows passed. The non-admin Ninja Release build completed 253 steps. The next build had no work. Discovery listed 180 tests. See build/slim-next for logs and build/slim02 for XML. Nine gate02 checks passed, including window lifetime, resize, dialog, keys and OSC 52. One skipped. The new probe returned 77 on error 5 before clipboard access. The first UAC run used the contract00 probe (elevated02.log). A separately approved single run with slim02/termen_check and the rebuilt slim02/private_clipboard_test passed (newprobe02.log, exit 0, SHA-256 67B78E3BE564B548218868C62AF5E15A38398FB86076E787499AF8EFFBBAD9CD). Both approvals are spent.

The optional GPU build passed both hardware and WARP glyph tests. GDI rendering, launch state and reload passed. The extra windows_recovery_offscreen test failed on both contract00 and slim02 (oldoff02.log and gui02.log). Splitting the original assertion identified surface->synced (present02.log). No condition was dropped. A memory DC still uses a real swap chain here. The original result remains in the logs. No foreground testing was authorized.

The diagnostic run (inspect02.log) measured synced=0 both before and after the edit. The upload covered [0,84), exactly the full height required by win_surface_draw_band when the prior buffer cannot be reused. The original assertion required a partial update regardless of that precondition. With explicit approval the test now checks the upload range against prior synchronization. Visible modes still require synchronization and a middle-row update. Offscreen reads the actual GDI fallback pixels without replaying over them. Resize, failure recovery, overlays and adjacent pixels passed three consecutive runs (retest02.log). Visible presentation remains a separate manual check. No production rendering changes.

## 03 — External callers

Architecture passed. Removed the LegacySdk export, target property rewrites, generated consumer, relocation, compiler inspection and package fixtures. No SDK entries remain in regenerated install or test metadata.

Windows passed. Corrected the build target name from legacy_window to legacy_window_test. All eight checks passed in pilotON/gate03.xml. The final old C GUI, C++ host and script caller ran alongside current session, script error and invalid ABI, window and resize tests.

## 04 — Historical replay

Architecture passed. Removed the old checkout option and all source rewriting, old launcher adapter, standalone replay, desktop patch, latency and three-version chart comparison scripts. Kept the current window fixtures and independently used capture tool. No active references remain.

Windows passed. All 31 checks in slim02/gate04.xml passed without an archive. Coverage includes configuration discovery, profiles, script alias and ABI, hosted pipes and exit codes, startup, diagnostics, GUI and C/C++ sessions.

## 05 — Hosted roles

Architecture passed. Merged the duplicate peer wait with hold and both launch sinks into one. Each existing executable dependency has a live caller, including the login probe in config.cpp. Retained distinct success, nonzero exit, binary, blocking and descendant behavior. No new transport or role registry.

Windows passed on repeat. 22 cases passed three times in slim02/gate05.xml. hosted_geometry once missed interactive-output. Its unchanged rerun passed three consecutive times (gate05geometry.xml). Cause unconfirmed. Recheck during CI and final repetitions.

## 06 — CI selection

Architecture passed. Labels own ordinary membership. PowerShell keeps only independent critical names and validates every reported result. An added passing case needed no second registration. Missing critical coverage, duplicate names, skipped or failed ordinary cases, empty, truncated and inconsistent reports were rejected.

Windows passed. Clean slim06 CI verified 1 parser, 9 CLI and 20 integration cases including geometry, plus the package, digest, version and CLI report. Filtered random repeat passed. Real skip, empty selection, failure, exception and timeout fixtures stopped before the next build (slim-next/fail-*.log). No remote run.

## 07 — CLI evidence

Architecture passed. The spelling inventory independently checks exact definitions and topic membership. Removed repeated option fragments, a second GUI help launch and repeated unknown-option expectations. The Windows CLI contract owns the complete mixed Unicode diagnostic. ConPTY checks the quoted Unicode token and help destination.

Windows passed. slim02/gate07.xml passed 12 cases including three shells, priority, quoting, both streams, Unicode, width, licenses and version. Corrected a misquoted version argument in the scratch command. Both missing and duplicate GUI opacity definitions were rejected by the manual check.

## 08 — Build and delivery

Architecture passed. Removed the unused chart input script, the unconditional QuickJS test switch and unreachable disabled-engine assertions. Consolidated Windows PTY setup. Kept the shared document target, GCC manifest handling, experiment flags, archive digest and single-site QuickJS patches. No new dependency.

Windows passed. Offline Debug and Ninja Multi-Config Release each passed four checks and had no work after reconfiguration. Release passed seven cases. Tests-off Release rebuilt only the requested package on repeat. The installed and packaged binaries matched the CLI report. Five PE checks found one matching manifest, the icon and matching ConPTY pair. Scratch archive corruption and duplicate QuickJS patch sites were rejected and restored. Resource and manual edits rebuilt their consumers (slim-next/inc-*.log).

## 09 — Maintenance trials

Architecture passed. Work began from six behavior changes in slim-source. Only the shared unknown-option rejection and its boundary checks carried back to the product tree. The Windows diagnostic expectation also has one wording owner. Keep the independent portable CLI and manual checks.

| Behavior | Files now / prior | Languages | Observed failure and rebuild | Seconds through rollback |
|---|---|---|---|---|
| Extra directory alias | 3 / 3 | C++, text | Parser and man definition rejected it. Parser, generator, CLI and links | 18.1 |
| Unknown option wording | 3 / 4 | C++, CMake | Portable and Windows text mismatches. Parser and CLI test | 36.5 |
| Plain tab confirmation | 2 / 2 | C | Wrong paste status. Input tests and core dependents | 5.0 |
| Pipe error output | 1 / 2 | C++, cmd | Exact CRLF mismatch. One hosted object and link | 43.4 |
| Fallback filename | 2 / 2 | C, CMake | Real child returned 36. Config archive and consumers | 11.9 |
| Hosted exit | 1 / 3 | C++, cmd | Expected 72, observed 73. One hosted object and link | 20.6 |

Windows passed. All six failed as intended, passed after correction and passed after byte restoration. A first copy preserved an old timestamp and left stale help (stale09.log). Repeated the alias trial with a fresh write. Times in trials09.log include builds, checks and rollback, exclude design and editing time. These are different tasks, especially paste vs. a window property and adding an assertion vs. a registered test. They do not prove a general speedup. The build logs show relinks even where no unrelated source recompiled. All 11 production regression cases passed in slim02/gate09.xml.

## 10 — Final review

Architecture passed. The frozen inventory lost 18 files and 1,644 lines across 35 changed paths. Counts exclude working records, build scratch and external dependencies. See build/slim-next/changes10.csv. No replacement VM, new framework or production test channel was introduced. Removed migration replay and guest orchestration account for most of the reduction. The remaining PowerShell handles CI, report and package checks, lease verification and capture. Ordinary test additions no longer require updating a complete second list. A short list of critical cases, independent option spellings and genuine desktop observations still cost maintenance.

| Inventory | Before | After |
|---|---:|---:|
| Product | 38,914 | 38,902 |
| Native tests | 30,647 | 30,129 |
| CMake | 2,036 | 1,622 |
| PowerShell | 658 | 147 |
| Other fixtures | 3,790 | 3,601 |

Original Windows run. slim02/full10.xml recorded 175 passes, two failures and three skips in 185 seconds. windows_font_desktop failed on a partial presentation and 17,280 mismatched screen pixels. windows_composition reported screen DC unavailable. windows_recovery_warp and windows_recovery_hardware skipped. Opening the input desktop does not establish that the private test desktop is visible. The user approved manual verification of those four modes. Removing their registrations also removed the unused CMake helper. A comparison of the full test names removed exactly those four entries (slim-next/diff10.log). The three probe sources match their pre-change SHA-256 values. Reconfiguration required no recompilation.

Windows automation passed under the approved scope. slim02/default10.xml and slim-next/default10.log record 176 tests, 175 passes, zero failures and one skip in 177.75 seconds. gdi_render, windows_recovery_offscreen and windows_opacity passed. The only skip was windows_private_clipboard. The final SHA-256 matches the independent stage 02 pass (newprobe02.log). No new elevation or foreground interaction occurred.

**Manual checks outstanding.** windows_font_desktop, windows_recovery_warp, windows_recovery_hardware and windows_composition remain unverified on a visible desktop. See the [probe arguments and checks](../agents/testing.md#windows-可见桌面人工验收). Each foreground check requires separate approval of scope and timing.

The 16 critical cases passed all 48 executions, including geometry and offscreen recovery (check10repeat.log). Final local CI passed 1 + 9 + 20 and package verification. The resource probe linked the current process object and passed 512 cycles with 74 handles before and after (handles10.log). Repeated the Debug, multi-config Release and testing-off matrix after the parser change. Seven Release tests and installed and packaged CLI comparisons passed (release10.log). No remote CI or Unix execution.

### Alternating Windows measurements

30 measured pairs per mode after warm-up, milliseconds. Each entry gives median / P95. Raw data in slim-next/times30.csv. These are local observations. The spread and small sample do not establish a general performance improvement.

| Mode | Frozen | Current |
|---|---:|---:|
| Help | 18.43 / 20.38 | 19.03 / 21.16 |
| Configuration | 18.71 / 20.53 | 19.08 / 20.90 |
| Pipe | 225.80 / 282.21 | 189.90 / 280.29 |
| Window | 261.50 / 268.39 | 173.16 / 265.92 |
| Server ready | 14.70 / 15.93 | 14.86 / 17.46 |

Executable size increased from 8,176,730 to 8,177,242 bytes. At readiness both servers had 158 handles. Median working set changed from 9,764,864 to 9,766,912 bytes. These are main-process samples only.
