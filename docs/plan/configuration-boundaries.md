# Configuration boundaries and product contracts

Approved. Owner Codex. Windows first. Preserve existing work and public C ABI.
Use [previous evidence](product-retirement.md) for the starting comparison only.
Keep prior retirements in force. No publication, user settings changes, foreground
checks or elevation. Review non-Windows code without claiming live acceptance.

## Decisions for this round

- D01 / R01. Discover only the current default configuration. Keep explicit
  --config and --no-config. Never migrate or delete old files automatically.
- D02 / R04. Drop blanket internal test name compatibility. Protect selectors
  used by CI, release checks and known external callers. No forwarding layer.
- D03 / R06. Placement may apply to an already graphical invocation. It must
  neither switch execution mode nor change failure retention. Keep explicit --gui.
- D04 / R06. Keep complete and single-axis size overrides. A single axis keeps
  the other configured cell dimension, or the cell default after pixel sizing.
- D05. Remove unconsumed state including has_size and test effective results.
- D06. No hidden adapters for retired behavior. Keep R02 JS alias, R03 client
  forwarding and caller paths, R05 nonfatal plugin load errors after validation,
  R07 standalone Windows executable.

## Ordered gates

Finish both gates before the next row. Record failures and repeat failed checks.
Do not lower coverage or move checks to manual work. Keep the existing private
clipboard skip and four visible desktop checks open. A required affected check
blocks its stage. Use termen_check for isolated execution. Prefer direct code,
single decision points and existing targets. Avoid generic frameworks, duplicate
configurations and cycles. Justify new mechanisms by work they remove.

|Stage and task|Architecture gate|Windows gate|
|---|---|---|
|00 Freeze baseline|Snapshot current inputs, classify links and define behavior experiments|Release build, default suite, CLI, manual, actual binary symbols and incremental build|
|01 Trace consumers|Explain all 28 edges with target, object, archive and executable evidence|Repeat B05 and run consumers|
|02 Separate process and pipe|Remove unrelated config edges without source copies or test branches|Streams, drain, job, handles, launch, exit and incremental rebuild|
|03 Separate TUI and session|File reads independent of config and unnecessary runtime dependencies|Paths, errors, Unicode, scripts, session, shell, title, Clink, fzf and relink check|
|04 Audit remaining consumers|Explain every remaining link and check reverse propagation across modules|Clean build, product alone, full suite, repeated increments, no-op and standalone EXE|
|05 Unify defaults and ranges|Remove duplicate dimensions, range checks and has_size|Cells, pixels, full and single overrides, invalid values, opacity, help, manual and mutation to 85|
|06 Remove old discovery|No fallback, migration code or obsolete fixtures. Update user docs|Isolated new, old, both, explicit old, invalid and disabled configurations|
|07 Resolve launch once|Separate mode, layout, retention and side effects|Normal and GUI, exit 0 and 47, hold, close, placement, opacity, pipe, JS and invalid config|
|08 Simplify CLI|Remove redundant flags, preserve meaningful presence and shared conversions|Short/long parity, help, version, errors, Unicode, end of options and alias trial|
|09 Review IPC and plugins|Keep ownership and receiver validation, remove proven redundant data only|Forward paths, caller lifetime, plugin success, failure, side effects and leaks|
|10 Retire test obligations|Map retired assertions to behavior, preserve actual selectors and regressions|Default suite, selector checks and deliberate faults, no new skips|
|11 Review build and CI|Keep explicit real dependencies, no new script layer, dynamic C# or Windows Sandbox|Fresh Release, key Debug, product, tests, install, package, manual and no-op|
|12 Compare costs|Audit all tasks below, explain regressions and remaining obligations|Full isolated suite, resources, distribution and repeated comparable builds|

## Experiments

Use disposable copies. Find edit sites from tasks, not preset replacement lists.
Separate production decisions, independent expectations, docs and registration.
Record actual edits, missed facts, eliminated obligations and unexpected work.

A01–10 in order. Set default columns to 85. Set opacity minimum to 9 across
CLI, TOML and docs. Add a boolean. Add an alias. Remove a boolean. Change
failure retention, single-axis sizing, discovery and IPC path handling separately.
Add a behavior test.

B01–10 in order. Change configuration implementation, defaults, script reading,
TUI, process, pipe, CLI, Windows launch and plugins. Repeat unchanged build.
Record compilation, archives, product and test links, unrelated links and final
symbols. Compare product-only and complete builds separately. Keep raw runs
and medians. Do not set file, target or line quotas.

C01–10 in order. Detect stale pixel defaults, CLI/TOML drift, stale documentation,
old discovery, placement affecting retention, ignored overrides, early plugin
activation, lost caller paths, incorrect window close and unrelated config links.
Run faults only in copies. No permanent mutation framework.

## Evidence

Local evidence under build/boundary-log. Logs and disposable experiments are
not product dependencies. Each numbered entry supersedes earlier pending checks.
00 passed. Archive before/ and hashes.csv under build/boundary-log.
Architecture stage00-symbols.csv confirms 13 with all 24 definitions and 15
without (11 TUI, 4 others). One compile and one archive. Windows Release
full00-private.log 172 passed, private clipboard skipped, 181.49 s. CLI help,
version contract, config and launch passed. Generated termen.1 present.
The restricted runner could not create a desktop. The isolated runner outside
that restriction succeeded. No foreground interaction.
01 passed. stage01-symbols.csv and archive01.log trace 28 consumers.
13 take config.c and its parser/script closure, 11 reach modules.c, module_url.c
and script_files.c via TUI script_path/script_source (including explicit redundant
test links), three take pipe_job, spawn, spawn_args, bell and notice_command,
one takes spawn_args only. Repeated B05 28 links in 2348 ms. run01.log 8/8.
02 passed. One process archive owns the five existing process sources.
stage02-all.log excludes exactly pipe_job_test, process_stream_test,
process_drain_test and windows_launch_state. 28 to 24. run02.log 17/17.
03 passed on repeat. Moved shared path and source reads into script_files
with module_url in a QuickJS-free archive. TUI and session no longer link
config via modules. stage03-symbols.csv shows only 13 config consumers.
Initial missing private src include fixed. run03.log 37/38, hello.js timed
out once. Unchanged windows_tui test passed five consecutive times in
run03b.log. Timing cause unresolved. Recheck in full suite.
04 architecture audit. direct04.log lists actual undefined symbols of the
13 remaining consumers. Each calls config_* directly. The HTTP and process
script tests read empty settings, but their script runtime also calls
config_assign and related operations. Config in turn prepares scripts.
Keep those together. edges04.log compares preceding Release Ninja edges with
the clean build including product and settings_tests. Config 30 to 15, TUI
17 to 17, process 30 to 19 and shared files 30 to 26. No added reverse edges.
Windows evidence follows.
04 passed. Clean build/boundary-release built product alone then all.
noop04.log clean. Two runs 13 extra links in 1163 and 1212 ms, all include
config.c (stage04b-symbols.csv). full04.log missed second fullscreen restore.
Unchanged probe passed 5 times and full04b.log passed 172 with the known
clipboard skip in 181.43 s including standalone and TUI. Timing risk remains.
05 passed. Defaults drive both pixel fallbacks. No has_size consumers
or assertions remain. CLI, string and integer opacity already share window_range.
Manual points to the generated range and README to help. run05.log 15/15.
A01.log 2/2 on isolated default 85 with updated independent expectations.
The actual pixel plus rows client area matched 85x17, and cell overrides
retained their other dimension. Production stays 80x24.
06 passed. Removed both legacy root searches including APPDATA.
run06.log 9/9. Isolated old explicit file supplied TERM to the child,
broken old files ignored, current locations, invalid current file, explicit
override and --no-config checked. No user files changed.
07 passed. Placement now leaves mode and retention alone on independent
windows. Explicit GUI still controls retention and plugin activation. Existing
pipe restriction kept. Main and GUI help checked. run07.log 20/20 including
position and icon without --gui, failure 47 with and without centering,
config override, GUI close, hold, TUI, invalid combinations and fullscreen.
08 passed. Login, GUI, hold, border, center and no-config flags now set
their final fields directly. Directory and grid detect repeats from retained
values. Keep original tokens for singleton checks and conflict diagnostics.
run08.log 16/16. A04.log alias accepted in lab, one production edit in
options.hpp plus independent test. Generated help and manual contain alias.
09 passed. Wire packing, limits and independent receive checks now live
in hosted.cpp. The CLI exposes a read-only span. Keep offsets for attached
arguments and owned storage for C callers. Plugin validation reuses the file
buffer and owns one deferred copy only when activation is requested. No
protocol change. run09.log 40/40 and repeat09.log 6 x 3 including handle
checks and plugin lifetimes. This is not a general leak proof.
10 passed. Replaced the internal legacy_window selector with windows_render
and updated the local verification guide. Kept pixel, invalid input and popup
checks. No external selector found in workflows. 19/19 run10.log.
Lab initially had stale plugin header then an older compiled 85-column
expectation. Discard those results. Refreshed timestamps and verified
C01c.log fails at the intended default_cols comparison for injected 81.
11 passed. Fresh boundary-final Release and boundary-debug builds.
Product alone, all and no-op succeeded. Install bin/termen.exe matches dist.
R07 keeps Windows distribution EXE plus checksum, manual generated separately.
CI first failed posting the interactive-output shortcut. failure11.log cannot
distinguish key down from key up. Unchanged hosted_geometry passed 3 repeats
and local Windows CI passed 1 + 9 + 22 with package parity in ci11b.log.
runDebug11.log 4/4. No workflow or PowerShell replacement needed. JUnit
checks protect skipped and missing cases. Non-Windows source review only.

### 12 Architecture and maintenance costs

B matrix, two rounds per side, Release Ninja with four jobs. Source timestamp
changes except B02 (80 to 85 and back) and B10 (no change). Product first,
then remaining tests including settings_tests. Times in ms are medians of
two runs, including runner overhead. No statistical speed claim.
Raw commands and counts in matrix12.log and before-B*/after-B* logs.

|Input|Product ms before / after|Remaining links before / after|Remaining ms before / after|
|---|---:|---:|---:|
|B01 config.c|2494 / 2382.5|29 / 14|2675.5 / 1391.5|
|B02 defaults|2593 / 2341.5|29 / 14|2682 / 1323.5|
|B03 script_files.c|1434 / 1319.5|29 / 25|2656 / 2454|
|B04 TUI|1511.5 / 1463.5|16 / 16|1852.5 / 1861.5|
|B05 spawn|1356 / 1322|29 / 18|2769.5 / 1636|
|B06 pipe_job|1449.5 / 1358|29 / 18|2926.5 / 1801.5|
|B07 parser|2002 / 1570|5 / 5|925 / 823.5|
|B08 Windows CLI application|1124.5 / 1082|1 / 1|527 / 528.5|
|B09 plugins|1415.5 / 1296|29 / 14|2671 / 1317|
|B10 unchanged|117.5 / 110|0 / 0|120 / 121|

Every changed input still links the product once. The rest of the build
improves most for configuration, plugins and process sources. No extra
test links on any measured edit. File changes still propagate through TUI
and configuration. Script and configuration retain mutual function calls.
No target per file. Relative to before/, production +3 lines, test sources
and fixtures +37 including discovery checks, CMakeLists +12, PowerShell
unchanged. Count the unchanged renamed render probe once. IPC packing and
file reads moved, not deleted. The gains are narrower dependencies,
one source of dimensions, no legacy lookup and fewer duplicated flags.

### A trials in disposable copies

|Task|Observed change and result|
|---|---|
|01|One production default, independent config and window expectations. 2 passed at 85.|
|02|One range definition and three test files. 4 passed. Repeated after correcting the evidence query. A02-man.1 and A02-help.h both show 9 to 100.|
|03|Temporary frame flag needed parser.h, options.hpp, parser.cpp, documents.cpp, cli.c and two tests. Parser and help passed. No claim of a cheaper new flag.|
|04|One alias table edit plus parser case. Generated manual and help followed.|
|05|Removing login flags still required five production files, topics, parser test, login_shell.cmake, hosted/config.cpp and README. Four checks passed. The old experiment missed part of the maintenance surface.|
|06|Trial exemption from retention for borderless windows changed parser decision, option description and hosted exit expectation. Geometry and help passed.|
|07|Trial square grid after a rows-only pixel override changed cli.c, description and real window expectation. Geometry and help passed.|
|08|Trial APPDATA subdirectory changed one lookup, discovery fixture, manual, README and design. Discovery and help passed.|
|09|Trial lexical normalization in hosted.cpp and caller path case in hosted/config.cpp. Settings and wire passed. Not adopted, link traversal can differ.|
|10|Added hold/close conflict to existing parser test in one file without registration changes. Passed.|

No trial product change was adopted. See A*.log. Discovery and CLI removal
still require multiple edits. No universal editing cost improvement claimed.

### C fault detection

C01c caught an 81-column pixel fallback. C02 rejected a wrong TOML lower
bound. C03 caught a stale manual option spelling. C04 caught old discovery.
C05 timed out on unexpected retention. C06 caught a wrong row override
by client area. C07 detected plugin activation during preparation. C08
caught relative config forwarding. C09 caught premature close at status 47.
C10detect-build.log shows pipe_job_test relinked after reintroducing the
config dependency. Restored copy 9/9, then restoreRange 4/4. No claim that
all possible stale prose, timing or ownership faults are automatically caught.

### 12 Windows and handoff

Both gates passed within the agreed scope. full12.log 172 passed, 0 failed,
1 known private clipboard skip in 186.04 s. No new manual checks. The final
14 remaining test links including settings_tests all contain the 24 config
definitions (after-B1-1-symbols.csv). resources12b.log rebuilt the standalone
helper statically with the final windows_process object after an inconclusive
dynamic launch. Expected timeout probes, 512 EOF cycles, 68 to 68 handles,
valid process heap and status 0. No claim about all GUI resources.

Local deliverables build/boundary-final/dist/termen.exe and .sha256,
build/boundary-final/termen.1. No commit, push or publication. No user
configuration migration. Keep private clipboard, visible fonts, WARP,
hardware recovery and composition unverified. The earlier intermittent
TUI, fullscreen and shortcut failures did not recur in the final run.
Their causes remain unresolved. No non-Windows live tests.
