# Configuration decoupling, script lifecycle and startup resolution

Frozen for v0.4.0 after stages 00–13. Windows x64 release. Preserve public C ABI, existing work,
previous retirements and standalone delivery. Review other platforms in source.
[Previous evidence](configuration-boundaries.md). Local logs in build/decouple-log.
Use isolated termen_check. No foreground interaction or changes to user settings.
Keep the clipboard skip and four visible checks open. A required missing check
blocks the stage. Never weaken assertions or mask a failure by retrying.

## Decisions

D01 / N01 Reject host replacement during active script streams. Keep tasks and
the session alive. Allow a fresh request after completion. Remove migration.
D02 / N02 Validate all settings. Apply only live ones on reload. Distinguish
existing processes from future child settings. Keep rollback and plugin policy.
D03 / N06 Pass only necessary directory and environment data to child processes.
D04 / N07 Keep script lifetime out of configuration rules.
D05 / N08 Retire test wrappers only where they have no independent meaning.
D06 / N09–10 Test policy in process. Retain representative real Windows checks
and prove equivalent automatic coverage with faults before removing duplicates.
D07 / N03–04 Keep both axes, login flags, priority and GNU help. Reuse existing
configuration routes where simpler. Do not require a flag for every key.
D08 / N05 Trial IPC simplification only in copies. Preserve protocol, ownership,
caller paths, Unicode, argument boundaries, color and receiver validation.

## Ordered stages

Complete both gates in each row before starting the next. Record original
failures, costs removed, new obligations and actual dependencies. No generic
frameworks, file quotas or moving tests to manual checks.

|Task|Architecture gate|Windows gate|
|---|---|---|
|00 Freeze inputs|Map headers, ownership, lifecycle and test costs|Clean Release, full suite, CLI, docs and timing baseline|
|01 Remove stray includes|File paths independent of QuickJS, direct declarations|Build, configuration, Unicode paths, imports, TUI, GUI and deps|
|02 Separate host interface|Data consumers independent of script definitions|ABI, session, config, host header rebuild and window tests|
|03 Narrow process inputs|No GUI configuration in basic pipe/process. Check font edits|Environment, paths, pipe, Job cleanup, bell, notification and handles|
|04 Separate rules and coordination|No host creation or transfer in rules, shared setters|TOML alone, JS, CLI precedence, invalid inputs and plugin deferral|
|05 Retire task migration|One safe refusal rule, no reattachment or automatic retry|Busy refusal, task survival, retry after completion, rollback and cleanup|
|06 Reduce reload state|One owner per candidate, no ineffective live updates|Missing file, bad script, repeated reloads, live UI and shutdown|
|07 Resolve startup|Decisions testable without window or duplicated settings|Modes, retention including 47, axes, environment, login and invalid inputs|
|08 Lower policy tests|Fault parity before removing redundant launches|Client size, DPI, positions, fewer starts and repeated geometry timings|
|09 Review CLI|Trial login mapping preserving priority. Keep simpler proven path|Both flags, both override orders, pipe, hosted, diagnostics and manual|
|10 Trim wrappers and trial IPC|No duplicated ownership, schemas or pointless adapters|ABI, forwarding, lifetime, Unicode, empty arguments, limits and errors|
|11 Diagnose timing failures|Observable readiness and distinct failure stages. Unresolved causes block closure|TUI hello, fullscreen restore, geometry exit individually and together|
|12 Audit build and CI|True consumers, no added permanent script layer or cycles|Fresh Release, Debug, product, no-op, CI, install and package|
|13 Final audit|Compare experiments and check for transferred costs|Full isolated suite, resources, repeatability, package and regressions|

## Experiments in copies

A01–10 Change columns, opacity, boolean, alias, login removal, retention,
axis rules, discovery, script reload and a behavior test. Count production
facts, expectations, documentation and omitted work separately.
B Compare config, defaults, script files, TUI, spawn, pipe, parser, startup,
plugins and no-op. Separate objects, archives, product and remaining links.
C01–10 Measure config, host, pipe, CLI, script files, QuickJS, font field,
host callback, environment and plugin changes. Follow moved declarations too.
D01–08 Count application instances, windows, shells, observation dependencies,
in-process cost, geometry and full times, and failure distribution.
E01–10 Inject stale pixel fallback, TOML range drift, startup state changes,
lost task, failed candidate replacement, ignored axis, login precedence,
retention drift, header and archive regressions. Verify intended failure and
restored pass. Keep original evidence. No permanent experiment harness.

## Evidence

00 started. Current working tree copied to before/ prior to plan edits.
00 passed. fields00.log and lifetime00.log map current readers, candidate,
active and pending states. 0-deps.csv config/host 37 each, pipe 19,
script files 7, parser 10, QuickJS 7. Geometry 9.82 s. Four area pairs
request eight local Termen windows and cmd children, each waits for startup
and reads the client area. Counts from call sites, not a system trace.
Clean Ninja Release full00.log 172 passed in 179.17 s, one known skip.
01 passed. config.c uses script_files.h directly. modules.h no longer
imports config or script_files. Fixed missing bool include from build01.
1-deps.csv config and host 36, QuickJS and file header 6. run01b.log 9/9.
02 passed. Host now owns script operation declarations. config.h keeps
only the opaque script_host type for coordination. 2-deps.csv 36 config,
17 host. Host header edit rebuilt 17 objects, no process or file archive.
run02 19/19 and run02h 4/4.
03 passed. Child launch borrows directory and environment only. Low-level
code left bell.c for child_process.c. GUI launch, bell and notice now sit
with their existing app consumers. Fixed missing wchar and test stdio
includes exposed by the split. 3-deps.csv config 31, host 17, pipe 9,
child_process 13. font03.log config header timestamp edit left process
archive and four independent clients untouched. run03d 24/24, handles03 4/4.
04 passed. startup.c owns preparation, script creation and cleanup.
config.c reads settings, validates paths without activation and applies
shared rules. No reverse call into JS. symbols04.log windows_render_test,
notice_command_test and gdi_render_test retain config_load without
JS_NewRuntime or script_load_candidate. run04 35/35.
05 passed. One preflight in startup.c rejects active streams before loading.
Removed transfer, reservations and detached callbacks across all three GUIs.
Same-host handler changes remain supported. run05 29/29 including two hosted
sessions with native echo, backpressure, identity, two refusals and explicit
retry to exit 43. transfer_test covers replacement with and without a script.
06 passed. Script evaluation mutates the unpublished startup candidate directly.
Removed the second allocation and two full copies on the product path. Direct
peer loading retains rollback for callers that pass published data. Windows
uses initial sizing, scrollback and login only at creation. No replay of these
settings or plugin activation on reload. Keep validation, future launch data
and post-commit theme notification. run06 49/49 including hosted atomic,
module imports, missing configuration, reload and settings.
07 passed. One exit policy from parser to GUI replaces two independent
flags and the Windows conversion. config_grid resolves partial and full cell
overrides. Preserve explicit window mode for subsequent spawns. run07 exposed
five failures from missing OPT_HOLD in seen. Recorded without changing duplicate
handling. run07b passed 28 plus the existing clipboard skip, including status
47, axes, login, diagnostics and hosted/standalone retention.
08 passed. pixel, axis and cells faults each failed config and the original
hosted_geometry for the intended reason. clean08 and clean08b passed. Moved
the two character-base comparisons to config. Kept both real pixel comparisons,
DPI, positions, client size, standalone and hosted checks. Four fewer launches
and shells. run08 5/5. Geometry 9.79, 9.65, 9.76 s vs 9.82 baseline and 9.78
before the change. No material speedup claimed.
09 passed. login09 trial appended login-shell=true and passed login_shell,
but incremented override_count. This registers reload for an otherwise bare
launch and forwards -o to new windows via spawn_args.cpp. Rejected the mapping.
Kept direct -L after overrides and added both orders with false. run09 8/8.
Help and manual share OPT_LOGIN in documents.cpp.
10 passed. Removed config_script and script_load. Tests explicitly choose
a peer or NULL. Keep transactional peer loading and the short config_prepare
for callers without directory, host or overrides. ipc10 5/5 in copy.
Removing offset moved prefix arithmetic into append_forwarded and required
matching two separate inputs. Kept parser metadata and wire format. run10
34/34 including script ABI, lifetime, receiver and CLI contracts.
11 initial investigation. Original boundary-log/run03.log records a hello.js output timeout
after the startup diagnostic. full04.log records two fullscreen observations,
one restore and normal exit. Its final title came from a style change, not
necessarily the final frame. Neither log identifies the failing operation.
repro11 passed six runs each unchanged. Now require the TUI view before
posting, report key delivery, process vs open pipe timeout, changes in title
and bounds independent of style, and separate key down and up errors.
Lab trace11 first wrote to stderr and interfered with the startup check.
Discard that run. File tracing in trace11b and trace11c passed 50 + 150
hello.js launches. frames11 passed ten runs. No timeout extension or retry
on failure. run11, fullmode11, geo11 and together11 passed individually
and together.

F9 diagnosis confirmed in copy. Delaying release by 150 ms in f911 produced
invalid HWND on key up after a successful quit key down. Owner approved
an exception only for interactive-output F9 when the view is already gone,
the error is ERROR_INVALID_WINDOW_HANDLE and the caller verifies timely exit
with the expected code. f911b passed under the same forced timing. Removed
the delay and tracing from lab sources. run11b passed without delay.
order11 passed 10/10 including immediate predecessors from the old logs.
together11b passed 3/3. Windows gate passed. Architecture gate initially blocked.
The TUI timeout and missing second restore have no confirmed cause. Retain
new diagnostics. On recurrence compare the target, key, process and pipe
state for TUI and the final observed style, bounds, title and edge checks
for fullscreen. Preserve the first failing log before any further runs.
Stages 12 and 13 initially held pending evidence and owner review.

### Stage 11 follow-up

Two reproducible test dependencies. No production changes in this follow-up.
before11c in a copy dispatched Escape directly without the outer loop's
frame-to-view rewrite. Posting succeeded, but hello.js remained running.
Pausing the observer for 4200 ms after the second fullscreen toggle let
the fixed-lifetime child exit normally with initial=2 changed=1. Both match
the original symptoms. The old logs cannot identify the exact interleaving.

after11c exposed the same routing assumption in confirm.js. after11d found
the PowerShell wrapper's frame before its view existed. after11e and final11f
passed both perturbations. Resolve the real view for every keyboard case.
Keep frame geometry, mouse and close checks. Reuse the existing pixel probe
event for fullscreen. Signal only after both restored grids, styles and edge
pixels pass. No new sleep, retry, fixture process or production hook.
CTest still enforces 10 seconds for fullscreen. defect11 dropped Escape
and suppressed the second restore in a copy. Both tests failed.
run11g, fullscreen11g and geometry11g passed separately. combined11g 11/11
in 33.82 s. Fullscreen 0.79 s alone and 0.57 s combined. No claim that the
old incidents exclude another product fault.
defect11g repeated both product faults against the final tests. Both failed
and restored11g passed 2/2 after restoring the product. Windows gate passed.
11 passed. Owner accepted reproduced mechanisms, perturbation and negative
controls as architecture evidence. Exact causes of the historical incidents
remain uncertain. This decision supersedes the earlier hold.

### 12 passed

Architecture. graph12.csv has 54 executable edges. All 15 linking
termole_config contain config_load. symbols12.log used GCC's nm after bare
nm was unavailable. Four consumers exclude JS_NewRuntime. Parser, low-level
pipe, process, launch and session checks have no config archive dependency.
Corrected the audit target from c_session to c_session_test. No cycle or new
build layer. Keep CI's independent JUnit sentinels and package comparison.
12-deps.csv includes config_test directly using host.h after wrapper removal.

Windows. Clean Release product12 then all12, local CI verified 1 + 9 + 22,
package contract, install and distribution SHA256 match. Generated termen.1.
runDebug12 first failed config. crash12 GDB showed ___chkstk_ms in
bind_shortcuts with the extra 353136-byte test grid on the stack. Reapply
each size to cfg instead. No stack limit or assertion change. runDebug12b
4/4 and runDebug12c 9/9 including reload. Release run12b passed and noop12b
had no work. No production change after packaging.

### 13 audit

The first copy was from 08. Restoring script.c after E05 exposed stale
script_load callers at the restoredE link. Discard the initial A and E
results for acceptance. Sync the copy by hash before the fresh series.
The initial A13 discovery failure exposed a real fixture issue. The APPDATA
negative case wrote the XDG path and depended on Termen and termen naming
the same Windows directory. Share the APPDATA fixture with the PTY case.
Keep status 230 and the malformed file.

D01–08. Axis comparison counts from tests/hosted/windows.cpp go from
8 to 4 local application launches, top-level windows and cmd children each.
The remaining pairs still observe startup diagnostics, title lookup and
client rectangles on both axes. Four policy assertions use the existing
config test with no window or child. Its total time including other work was
1.19 / 1.07 s, not an isolated microbenchmark. Geometry 9.82 / 9.38 s,
fullscreen 3.93 / 0.66 s, TUI 3.03 / 2.98 s. full00 and full13 passed
172 each with one clipboard skip in 179.17 / 184.35 s. No general speedup.
No new manual verification. Count the 07 diagnostic regression and Debug
stack overflow separately from the lab fault controls.

Relative to the frozen working tree size13.csv records production +52 lines,
native tests and fixtures +50 and CMake including test scripts +4.
No PowerShell or workflow changes. The child process extraction moved
environment and launch work out of bell.c and added a borrowed context.
It did not delete that work. startup.c holds coordination and the peer
entry still needs rollback. Removed cross-host migration, reservations,
unbound callbacks, a second product candidate and two loading wrappers.
The main test growth is the fullscreen lifetime check and diagnostics.


#### A maintenance trials

freshA01 tested the default separately with config and real geometry.
freshA combined the remaining changes in a disposable build. Nine selected
tests passed. freshA.1 retains generated examples. Counts below are distinct
files per change in that copy. Help descriptions count as production inputs.
Tests include inventories. Documentation counts exclude generated outputs.

|Trial|Production|Tests|Docs|Scope and limits|
|---|---:|---:|---:|---|
|01 columns 85|1|2|0|Default, config and pixel fallback comparison|
|02 opacity minimum 9|1|3|0|Range, TOML rejection at 8, parser and diagnostic|
|03 lock-caption flag|5|2|0|ID and field, table, parser, application, help. No interactive title change trial|
|04 keep-output alias|1|2|0|Table plus parser and exact help inventory|
|05 remove login switches|5|3|1|Kept TOML and override behavior. Removed switch expectations from topics, child and hosted cases|
|06 exempt borderless from retention|2|1|0|Parser, description and real exit 47|
|07 square rows-only pixel override|2|2|0|Rule, description, config and real client check|
|08 APPDATA path|1|1|3|One fixture, manual template, README and design|
|09 require script on replacement|1|1|0|Preflight and peer test only. No public documentation change simulated|
|10 hold and close conflict|0|1|0|No new runner or registration|

The combined run measures edit surfaces and selected outcomes, not ten
independent product releases. None of the trial semantics ship. Dedicated
flags still span five production files. Moving login into the generic
override list would change behavior as noted in 09. No universal reduction
in edit count.


#### B and C dependencies

BC13.csv combines Ninja link edges from a configuration of the frozen copy
and the clean final tree with actual 0-deps.csv and 12-deps.csv. All 22
final rows match dry13.csv from timestamp edits and Ninja dry runs in the
restored copy. Counts predict scheduled work, not elapsed times. O is object
compilations, A static archives, T other executable links including build
tools. Each changed input also links termen once. No-op schedules nothing.

|Input|O before / after|A before / after|T before / after|
|---|---:|---:|---:|
|B01 config.c and B02 default in it|1 / 1|1 / 1|14 / 14|
|B03 script_files.c|1 / 1|1 / 1|25 / 25|
|B04 tui.c|1 / 1|1 / 1|16 / 16|
|B05 spawn.c|1 / 1|1 / 1|18 / 14|
|B06 pipe_job.c including observed_pipe|2 / 2|1 / 1|18 / 18|
|B07 parser.cpp|1 / 1|1 / 1|5 / 5|
|B08 CLI application cli.c|1 / 1|0 / 0|1 / 1|
|B09 plugins.c|1 / 1|1 / 1|14 / 14|
|B10 no change|0 / 0|0 / 0|0 / 0|
|C01 config.h, C07 font_step and C09 child_env storage|37 / 32|2 / 1|18 / 14|
|C02 host.h and C08 host callback|37 / 18|2 / 1|18 / 14|
|C03 pipe_job.h|19 / 9|2 / 2|18 / 18|
|C04 parser.h|10 / 10|3 / 3|19 / 19|
|C05 script_files.h|7 / 6|3 / 3|25 / 25|
|C06 quickjs.h|7 / 6|4 / 4|26 / 26|
|C10 plugins.h|7 / 7|1 / 1|14 / 14|
|New child_process.h including borrowed environment|— / 13|— / 2|— / 18|
|New startup.c for preparation previously in config.c|1 / 1|1 / 1|14 / 14|

Changes to the child interface still reach both archives. Changing stored
environment fields and the borrowed representation together costs the union
of their consumers, 38 objects and 18 other links versus 37 and 18 before.
Do not add overlapping counts or claim a universal link
reduction. Script file changes and the shared static config archive remain
broad. Splitting the archive again would require independent evidence.

#### E negative controls

freshRestore passed 9/9 after A. freshE01–08 each failed at the intended
observation. Tests caught stale pixels, TOML accepting 9, incorrect initial
fullscreen, replacement with a live stream, publication after invalid JS,
ignored rows, login lost to a generic override and immediate exit under hold.
freshE0910 measured both an injected config.h dependency in the pipe object
and a config archive link in process_stream_test. freshRestoredEdges found
neither after reversal. freshRestoredE passed 10/10. Hash comparison showed
only this evolving log differed from the restored source copy.


E04 also tested a stricter failure. lost13 removed a live task while still
returning refusal. The next attempt at line 127 of transfer_test.c correctly
failed the test. postLost13 passed 3/3 after restoring the original code.
No fault injections or timing perturbations were applied to the product tree.

resources13 passed 24 invocations across eight tests. windows_launch_state
checks 512 launch, refusal and parse cycles per invocation with heap and
process handle checks. Pipe cleanup, reload, stream completion, shutdown
and discovery also passed three consecutive runs each. repeat13 passed
7/7 including the three timing cases. finalNoop13 had no work.

13 passed within scope. Architecture evidence is recorded in A–E above.
Windows finalFull13 after the discovery fixture change passed 172 of 173
in 175.04 s with only windows_private_clipboard skipped. Geometry 9.58 s,
TUI 2.98 s and fullscreen 0.68 s. Two post-change runs straddle the baseline.
package13 and packageAudit13 passed. The CLI report matches windows-cli.json
byte for byte and the installed EXE matches the distribution and checksum.
Windows delivery stays EXE plus checksum. The generated manual is separate.

Stages 00–13 complete under the approved scope. The clipboard isolation
skip and four visible desktop checks in [testing](../agents/testing.md)
remain unverified. No foreground or elevation used for these checks.
No macOS, Linux or other Unix machine acceptance. Historical attribution
remains uncertain as recorded in 11.
