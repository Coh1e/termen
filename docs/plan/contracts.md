# 行为契约收敛与历史机制退役

Completed stages 00–11 under the approved Windows-first plan.

以[上轮实测](reconstruction.md)为起点。只推进首个未完成阶段。先核对独有行为，再删除重复机制。替代前后均需证据，退役后复测。失败、跳过或待验证均不签收。涉及公共承诺、范围或验收条件变化先取得批准。

以 KISS、DRY、SICP 和实际修改成本为准。先问能否取消、复用或交给成熟工具。需要原生抽象时用明确所有权和 RAII。保留独立测试预期，不引入测试 DSL。行数、依赖、链接数、用例数均为观察值，不以迁移语言或合并程序达标。

按[验证规则](../agents/testing.md)串行使用 termen_check。Windows 私有桌面，剪贴板和系统操作使用独立窗口站或禁网且关闭剪贴板重定向的隐藏沙箱。其他平台只审逻辑与构建。远程 CI、提交、发布不在本轮。实验留在 build 下。

## 00 行为与维护基准

- [x] 架构 · 冻结上轮源码与产物，区分公共行为、平台要求、历史缺陷、内部细节、重复或待定。建立六项维护对照，不建立新框架。
- [x] Windows · 干净 Release、空建、增量、52 项、上轮新增和生命周期、CLI 62 条逐字段、隔离桌面、输入、剪贴板、安装与分发。

架构通过。build/rel10/after12.csv 中 473 份文件与开工快照一致，产物对照保留于 rel10/dist。公共 CLI、配置、ABI、字节流、生命周期、输入和平台回归保留。迁移计数、重复执行层、角色名与历史窗口属性分别在 02–07 证明等价后退出。未知或独有行为暂留。

六项试改仅在 build/contract00/source 中完成，tasks.json 保存改动样本。以下为源码触点与预期影响，非编译结果。10 阶段按相同任务实际构建并验证反例。

|实验|试改文件数|维护路径和验证范围|
|---|---:|---|
|新增 --release-id 别名|3|选项表、解析样例、独立清单，重建解析和文档，检查 EXE 与手册|
|修改未知选项诊断|4|解析、EXE、CMake 文档测试与真实 Shell 预期同步|
|确认窗口增加状态属性|2|视图属性和原生粘贴探针，来宾验证接受与拒绝|
|管道部分输出后失败|2|新增子进程角色和 wire 断言，重编 hosted|
|改变旧 XDG 配置路径|2|配置读取与发现脚本，重建配置及消费者，复验优先级|
|增加客户端退出场景|3|GoogleTest、CTest 和 CI 列表同时维护，重配及单项复验|

Windows通过。build/contract00 引导后四并发冷建 96.64 秒，空建 0.156 秒，触碰生成的 input_driver.c 仅两步并通过 keyboard。baseline12.xml 52/52，extra12.xml 14 项各三轮，input.xml 6/6，clipboard.log 隐藏沙箱通过。dist.json 和 install.json 各 62 条的名称、参数、状态、两流和错误字节十六进制与冻结基准相同，副本哈希匹配。

## 01 Windows 进程与流

- [x] 架构 · 区分短命令和交互进程，取消无条件三管道与先等退出再排空。分离 GoogleTest 和资源所有权。
- [x] Windows · 双流超容量、二进制、空输出、EOF、Unicode 与引用、提前退出、非零、异常、超时、后代持管道、512 次资源检查和 CLI、hosted 回归。

Architecture evidence. The windows_process object no longer links GoogleTest. IsolatedProcess owns test setup. Short commands use NUL input and two captured streams. Window-only and sandbox probes can use NUL for all three handles. Interactive tests retain real pipes. collect drains one chunk per stream under a single deadline before waiting for exit. It also bounds the wait for inherited handles. No async library, worker pool or larger buffer was added. Interactive input remains synchronous. The existing full duplex wire test starts a reader before sending large input.

Windows evidence. build/contract00/probe1.log reproduced the 8 s exit timeout. The first retest omitted --stderr. With forwarding enabled both 512 KiB streams matched in 273 ms (both01.log). paste01.log passed in the hidden sandbox. fin01.log recorded a failed first F6 transition. Visibility precedes focus and shortcut binding in apps/cgui/main.c. The test now waits for the existing startup message. The exact cause remains unconfirmed. geo1.log passed three times and again1.xml passed 25/25. resources01.cpp and resfinal.log cover binary output, EOF, empty output, early and abnormal exit, timeout, inherited pipes and heap validation. 512 runs left the handle count at 68.

## 02 CLI 契约

- [x] 架构 · 解析、EXE、文档和制品各有归属。退役固定 62、重复调用和只看失败的断言。独立预期保留。
- [x] Windows · 原 62 条逐项比较，错误优先级、两流原始字节、三种 Shell、80 列、分层帮助、版本许可、手册遗漏重复拼写、错误注入及两种制品。

Architecture evidence. Removed the fixed case count, duplicate version invocation and four WILL_FAIL checks. The existing CLI probe now checks status, streams and diagnostics. Packaging compares case identities with the build report. Independent manual and parser expectations remain.

Windows evidence. cli2.xml passed 10/10. dist2.json and install2.json match all six baseline fields for every case including cmd, PowerShell and pwsh. The real help probe passed. Wrong status, wrong diagnostic, missing, duplicate and misspelled manual entries failed. Package controls accepted the original and rejected missing and duplicate cases.

## 03 CMake 行为测试

- [x] 架构 · 审查 cli_help、config_discovery、login_shell、script_diagnostics。复用现有测试删除重复执行层，不逐行翻译，不损失 Unix 独有行为。
- [x] Windows · 文档、配置优先级及回退、Shell 参数和目录、脚本错误、中文空格路径、文件缺失与错误预期。

Architecture evidence. Shared the PTY child assertion and registration for discovery and login. Kept distinct working directories, timeouts, Unix SHELL and Xvfb paths. Manual structure and exact JS diagnostics need different expectations. Neither requires another native executor.

Windows evidence. group3.xml passed all four suites, including Unicode paths, argv quoting, bare executable lookup, fallback and invalid profiles. wrong-03.log rejected login versus regular with child status 0. absent-03.log rejected an absent probe with status 1.

## 04 hosted 探针

- [x] 架构 · 区分现成命令、共享能力、必要原生探针和过渡角色。取消未知角色兜底、特殊字符串协议和无依据合并。
- [x] Windows · 服务就绪、客户端连接脱离、发现、配置环境与目录、原始字节、进程树、窗口控制台和真实 Shell，关键场景三轮。

Architecture evidence. Use cmd for simple commands. Keep raw bytes, console state, environment and descendant ownership in native probes. The caller takes only mode and optional PID. Unknown roles no longer spawn a tree. EOF replaces three command strings.

Windows evidence. Three serial rounds each passed 13 hosted cases and six additional readiness, console, ConPTY, Clink, PowerShell and pwsh cases (host4 and extra4 reports). Unknown role, missing mode, invalid mode and malformed PID returned 2.

## 05 同步和生命周期

- [x] 架构 · 优先句柄、就绪协议、EOF、窗口状态和事件。淘汰无依据休眠、无界轮询、多层时限及非行为文件信号。
- [x] Windows · 启动关闭重载、TUI、spawn、paste、hosted、后代退出、延迟及无信号、乱序重复、残留和耗时分布。

Investigation. In build/contract00, life5-1.log and links5.log show the lost link input when all key pacing was removed or only cancellation was paced. Waiting at the label-to-confirmation transition passed three times (labels5.log). The cancellation path has no launch record. The view polls at 33 ms. round5-3.log recorded a TUI output timeout. Its cause is unconfirmed. Command and PID diagnostics now identify each child. A separate run (tui5.log) matched msedge.exe by parent PID alone. Compare process creation times before classifying descendants. tui5b.log passed ten consecutive runs. event5.log covers repeated early signals, a delayed signal and an unsignaled event (53 after 25.06 s).

Architecture evidence. Replaced four unbounded file gates with one bounded manual-reset event per scenario. Startup uses the existing diagnostic. TUI checks actual window bounds. Paste checks visible pixel changes and hit testing. Kept intentional fragmented input, negative observation periods and the detached child output that verifies its working directory.

Windows evidence. final5-1 through final5-3 passed 23/23 each in randomized order (41, 42, 42 s). Links took 2.51–2.76 s, TUI 2.96–3.33 s, streams 2.06–2.20 s. No matching running binaries or temporary fixture directories remained. paste5.log passed in the isolated Windows Sandbox.

## 06 历史兼容

- [x] 架构 · 分开 ABI、API、配置、CLI、脚本、界面承诺与内部属性。审查两份 legacy CMake 和输入补丁。旧调用方和独立证据不可丢。
- [x] Windows · 实际旧 SDK、旧 CLI 与配置、嵌入及独立窗口、粘贴接受拒绝回退和字节。以 54 帧和 206 条断言对照，注入错误。

Compatibility boundary. The archived C and C++ callers exercise old headers linked against current libraries. They do not prove binary compatibility with every distributed application. The static SDK package is a test fixture. The original CLI/config scripts, script stub and pipe text expectations remain independent. Window class names, launcher spelling adapters and the standalone smoke marker belong to the fixture. The live legacy input test checks bytes before and after confirmation. The separate shell paste test still observes the inline preview property.

Investigation. The first t22 filter selected nothing because CMake did not discover objdump behind the compiler shim. before6.log passed both consumers with an explicit tool path. compat6.log exposed the mismatched class and marker. An intermediate import probe accepted only the first archive due to list expansion. The checked-in probe now reads the installed archives directly. bad-import6.log rejected extra.a. no-dump6.log rejected a missing tool and restore6.log used compiler discovery. fix6.xml passed both consumers, the old pipe actions and standalone marker.

Architecture evidence. Kept two independent header builds and their import isolation, hashes and pixels. Retired the duplicate metadata and manual validation, generated probe project and archive delimiter protocol. The compiler locates the required inspection tool. The old input patch no longer treats a private property as proof of withheld bytes.

Windows evidence. build/pilotON/final6.xml passed 13/13 including the two v0.1.1 consumer builds with 90 passes each. legacy-input-ed2b117a matched all 54 frame names and 102 + 104 assertions against 1c0136d1. Only four pre-confirmation checks changed as recorded above. neg6.log caught one extra expected byte in both modes. The isolated paste5 run covers acceptance, refusal and fallback.

## 07 框架和注册

- [x] 架构 · 按故障边界选择 CTest、GoogleTest、简单断言和真实 C 调用方。评估生成入口、特殊命名和双重注册。发现不绕过隔离。
- [x] Windows · 发现、筛选、单项、乱序、重复、零项、缺失、跳过、失败、异常、超时、ABI、分配器、串行桌面和构建成本。

Architecture evidence. Kept standard CMake group drivers for plain C/C++ cases and distinct processes for allocator replacement and ABI callers. Renamed the module entry and file together. Groups use a uniform unit label and default timeout with existing per-case overrides. Kept explicit GoogleTest filters to preserve CTest names, timeouts and lease verification without running executable discovery during configure. A shared check rejects skipped and empty selections.

Windows evidence. list7.log and register7.log matched 23 distinct filters out of 180 registrations. Unit tests passed 32/32 shuffled. module_imports passed three times. repeat7.xml passed ten cases twice in random order under the serial desktop runner, including the allocator and C ABI cases. Missing filters returned 1 in GoogleTest and 8 in CTest. neg7.log rejected skipped, failed, throwing, hung and missing programs. The change rebuilt the group driver, module and two fixture users. noop7.log found no work.

## 08 构建与依赖

- [x] 架构 · 比较现有 QuickJS 变换、标准补丁、固定源码、上游修复。保留哈希、离线、许可和扩展。移除失效目标、属性和默认辅助工具。
- [x] Windows · Ninja Debug/Release、多配置、测试开关、离线冷热、QuickJS、CLI 文档、图标、manifest、ConPTY 增量、安装与分发。

Architecture evidence. The pinned local archive remains the single source. A second patched tree would duplicate upstream code. A Git patch would add a normal-build tool dependency. An upstream-only copy lacks the local context job and ERE semantics. Use one unique-site check and a C template. Both generated C files match their previous SHA-256. Removed the resource phony target, kept the shared document dependency. The default executable audit found only required console, document and scheduler helpers outside CTest commands. Capture and gtest_main are opt-in.

Windows evidence. Ninja Release off08 (tests off) and Debug debug08 (tests on), and Ninja Multi-Config multi08 Release all built, installed and returned no work on a second build. Release contract00 and Debug passed 11/11 each. Four binaries passed pe8.log checks including the sole manifest, icon load and both embedded ConPTY files. Both release installations and packages passed the CLI contract. Seven off08/inc-* logs isolate resource, CLI and docs rebuilds. Corrupt archive and duplicate source site failed. The offline source copy was restored.

## 09 系统脚本和 CI

- [x] 架构 · 本地与 CI 共用执行入口，运行选择与独立完整性检查分离。退役重复编排，保留必要 Sandbox、报告、系统工具和被测 Shell。
- [x] Windows · 干净本地 CI、提前失败、空集、删项、重复、跳过、异常、超时、报告损坏缺失、制品版本及摘要，检查失败证据。

Architecture evidence. Local and hosted CI use windows_ci.ps1. CTest labels select integration tests independently of the expected names. The workflow retains both CLI reports. Comparison covers the complete deterministic bytes and validates uniqueness and PE metadata. Kept the Windows Sandbox control scripts, shell clients and historical latency comparison. No dynamic C# was found in test scripts.

Windows evidence. Clean ci09/local.log passed parser 1, CLI 9, integration 20 and the packaged CLI. build/fail11/out09 stopped before the default target for zero tests, failure, skip, timeout and exception. Logs and XML were retained. fault09.log rejected missing, truncated, dropped, extra, duplicate, skipped, failed and inconsistent XML, altered output, incomplete, malformed, missing and duplicate JSON, a banner inconsistent with the PE version and a bad checksum. No remote run.

## 10 维护实验

- [x] 架构 · 在独立副本重复六项修改，逐项评价文件扩散、重复知识、隐式协议、重建范围、定位、撤回和依赖。撤回明显恶化的抽象。
- [x] Windows · 实际编译，每项正向及反向验证，无关目标不重建，正式树不含实验功能并通过回归。

Maintenance evidence in build/study10. The experiments used one isolated source copy under build. Each trial restored its edits. The first failing wire run exposed a missing dependency masked by full builds (deps10.log). Declare the actual hosted helper dependencies. The failed discovery experiment printed only code 36. Print the expected TERM before checking it.

| Trial | Files | Measured impact and decision |
|---|---:|---|
| Alias | 3 | Parser and spelling checks failed independently. The option header rebuilt parser, document generator, generated help and CLI. Keep the independent inventory. |
| Diagnostic | 4 | Help, EXE and console cases all caught stale wording. One parser object changed in the product. The separate console route checks real ConPTY output. Sharing the product literal with its expectations would mask regressions. |
| Window property | 2 | The sandbox rejected the missing flag and passed with the view change. Host output identified only exit 1. This private protocol adds maintenance and weak diagnostics. Keep it out of the product. |
| Partial output | 2 | Unknown role returned 2 and no bytes. The expected 43 and partial stderr passed after one helper object and relink. No new executable or framework. |
| XDG fallback | 2 | The child rejected the stale lookup after XDG and APPDATA. Only the config object, archive and EXE rebuilt for the product fix. Retain a real child observation. |
| Client exit | 3 | A compiled but unregistered case returned an empty selection. Registering the case required reconfiguration and no recompilation. The CI inventory remains independent. |

Architecture evidence. The six experiments retained the 3/4/2/2/2/3 source footprints. Integration selection no longer needs the expected list to choose what runs. Real targeted builds exposed one dependency gap. No test-only feature was promoted. See the per-trial evidence above.

Windows evidence. study10/1–6 negative and positive logs show all six reversals. plus.xml passed 21 cases, rejected by the old expected list and accepted by the updated list. Production regression10.xml passed 10/10 and noalias10.log returned 2. No experimental names were found in product or tests.

## 11 最终复审

- [x] 架构 · 复核删除与新增机制、依赖、生成物、全口径成本、资源所有权和注释。清退临时设施，说明保留理由。
- [x] Windows · 完整基准和新增回归、文档与制品、兼容、hosted、关键三轮、输入和隔离、512 次、构建矩阵和本地 CI。交替测帮助、配置、管道、窗口、服务、内存句柄、进程、体积与时间。

Architecture evidence. The scope and remaining costs are below. Experimental tools and copies stayed under ignored build directories. No experiment is linked into the product. The six maintenance trials found no new dependency on a host tool. MinGW legacy tests require the existing toolchain inspection utility.

Windows evidence. build/contract00/final11.xml passed 103/103 with no skips. This union covers the original baseline through retained cases and the consolidated CLI checks, plus input, unit and lifecycle tests. repeat11.xml and repeat11.log cover 14 critical cases three times. handles11.log passed 512 cycles at 68 handles before and after. Both delivered executables matched the build and all six fields for 62 CLI cases. build/pilotON/final11.xml passed 16/16 including four isolated guest checks. The e19ce6d9 export matched 54 frame names and 206 assertions. The stage 08 matrix and stage 09 clean CI were supplemented by a final local CI run (lastci11.log, 1 + 9 + 20 and the package). No matching project processes, test lease or fixture directories remained. macOS, Unix and Linux were not run. No remote CI or publication.

### Whole-tree review

The scope matches build/rel10/after12.csv. build/contract00/inventory11.csv includes new CMake files and the QuickJS C template, not just the root build file. Local build artifacts, plans and historical snapshots are outside both inventories.

| Scope | Before | After | Change in lines |
|---|---:|---:|---:|
| Product including C template | 38,895 | 38,914 | +19 |
| Native tests | 30,560 | 30,647 | +87 |
| CMake | 2,048 | 2,036 | −12 |
| PowerShell | 648 | 658 | +10 |
| CI | 59 | 60 | +1 |
| Other fixtures | 3,795 | 3,790 | −5 |
| Public headers, Python, shell and vendor inputs | unchanged | unchanged | 0 |

Net change is +100 lines and +4,732 bytes across 473 to 478 files. The extra product lines are the context job implementation previously embedded in CMake. No application or public header changed. The root file alone overstates savings by 120 lines. The main native cost is stream handling, fixture separation and a real overflow regression. Keep process and pipe handles under RAII. Keep the explicit abandonment path only for the caller-death tests. Preserve the test comments about inherited pipe handles, cursor hit testing, old PID reuse and delayed confirmation. New report checks account for the script growth. No new runtime package, code generator, benchmark target or permanent experiment driver is required.

Six changes still touched the same number of source files. Independent assertions and the CI inventory deliberately cost edits. No evidence establishes a general reduction in change time. The verified gains are bounded waits, more specific failures and fewer silent omissions. Open limitations include the unconfirmed TUI timeout, fixed link pacing, the sandbox failure detail and the inline preview property. Product behavior and SDK scope are unchanged.

### Release measurements

build/contract00/times30.csv alternates rel10/dist and contract00/dist, discarding one warm-up pair per workload. Values are milliseconds for 30 pairs on this Windows machine. Timing ends at the PID record for a server and at exit for the other workloads.

| Workload | Previous median | Current median | Previous P95 | Current P95 |
|---|---:|---:|---:|---:|
| Help | 15.62 | 15.73 | 18.52 | 20.28 |
| Check configuration | 16.11 | 16.17 | 21.14 | 20.66 |
| Pipe | 266.17 | 188.12 | 284.36 | 281.32 |
| Ordinary window | 173.81 | 174.56 | 266.88 | 266.07 |
| Server ready | 12.02 | 12.02 | 14.94 | 15.49 |

The follow-up reversed the initial order for 90 additional pipe pairs (pipe90.csv). Median 175.09 → 174.83 ms, P95 270.69 → 267.66 ms. The first median difference did not recur.

Each release was 8,176,730 bytes. The raw SHA-256 values differ. In memory, masking the four-byte PE timestamp and checksum fields left identical bytes. Both server samples had 158 handles and a median working set of 9,768,960 bytes at readiness. These observations cover the main server process, not peak whole-tree memory. The startup, shutdown and stream cases check descendant exit by process handle. No performance improvement is inferred.
