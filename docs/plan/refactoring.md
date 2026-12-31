# Termen 重构路线（Windows 优先）

本路线已获批准。按顺序逐阶段验收，通过后自动进入下一阶段。当前任务见[执行计划](README.md)。未通过或缺证据时保留当前阶段，注明差距。每次验收记录变更、消除的复杂度、实际命令与结果、兼容性、遗留问题和结论。未批准的接口变化单独决策。不得通过删测试、降低断言、缩小范围或忽略缺失依赖达标。

## 目标与约束

- Windows x64 是本轮交付平台。通过 [termen_check](../agents/testing.md) 串行验证，私有桌面不隔离剪贴板，涉及剪贴板时必须使用独立窗口站或隔离沙箱。保留 Linux、macOS 及 Unix 的平台边界、代码和测试，本轮不投入其实机验收，不声称通过。
- 以可复现实机结果、当前源码、既有测试契约、设计文档、README 的顺序核对事实。区分已知缺陷、应保留行为和待定设计，最后同步 README。
- 保留简单的 C、C ABI、VT 与渲染核心。宏、样板、状态组合和手工资源管理复杂时优先使用现代 C++ 值语义、RAII、有界视图、类型化结果。明确所有权、借用、线程和失败路径，异常不得越过 C ABI。不追求语言比例或代码行数。
- 以简洁、消除知识重复、数据与过程抽象为原则。每项职责有稳定边界，保留接收端独立验证。随阶段维护契约注释、测试和文档，避免引入复杂模板语言、大型框架或无关搬迁。
- 保留根 CMakeLists.txt 单一构建入口、分层帮助、80 列纯文本、单一 termen(1)、Windows 单 exe 及既有安装打包方式。未纳入新增 --manual、Info、Texinfo、自动发布、整体 C++ 化或放宽隔离。远端推送、权限和发布另行授权。

## 01 Windows 行为基准与测试保护

- [x] 记录工作树、基准制品和工具链。盘点公开命令、别名、平台、模式、值语法、重复、冲突、优先级以及兼容和内部入口。
- [x] 核实程序和脚本边界、配置重载、环境继承、退出码及输出。建立独立于选项表的黑盒测试，覆盖正常、错误、Unicode、重定向、边界和副作用。
- [x] 稳定复现中文诊断截断、检查帮助漏项、客户端校验顺序、旧窗口诊断等问题。测量干净构建、增量、测试耗时与制品大小。

**验收** 每个公开选项可追溯到实现或实测，前后可比较 stdout、stderr、状态与副作用。已有缺陷单列，不能作为正确行为锁定。列出有歧义的行为及待决事项，保存可复建的 Release 基准。

[Windows 基准与验收记录](windows-cli-baseline.md)

## 02 原生文本与统一诊断

- [x] 统一原生文本、借用视图和拥有型存储，复用 Windows 转换工具。收敛重复字符宏，保留 POSIX 原始字节语义。
- [x] 分离错误类别、参数、原因、帮助主题和输出。覆盖未知、缺值、非法、重复、冲突、缺操作数、非法组合、配置与系统错误。修复中文截断并保留日志与退出契约。

**验收** 真实 CMD、PowerShell、Windows 控制台、文件和管道中验证中英文与混合 Unicode，输出流分离、诊断定位准确、原始字节完整。检查转换失败与生命周期，复测阶段 01。

Windows Release 验收通过。native_char、NativeView 和 NativeText 区分原生单元、借用和拥有，诊断参数只借用到同步输出结束。复用有长度与返回值检查的 wide_to_utf8，异常在 C 边界内处理。控制台与日志共享写入逻辑。初测异步日志队列将管道 CRLF 改成 LF，改为同步写用法错误后逐字节通过。配置检查仍返回 230，普通用法错误 2，系统失败 1。旧窗口能定位选项或文件。POSIX 按字节拼接，未实测。

以 build/refactor 重跑阶段 01 命令并加 windows_shell、windows_cli_contract、windows_console_diagnostic、windows_log_color。18/18 通过，31.76 s。制品执行 41 次，含 CMD 文件、两代 PowerShell 管道、混合中文和非 BMP 字符。与基准逐项比对，35 个共有用例仅 unicodeName、unicodeValue、legacy 的诊断按预期改变。ConPTY 检查实际屏幕。客户端顺序和剩余按字符串判断的解析逻辑归阶段 03。

## 03 CLI 核心

- [x] 统一 ID、短长名称、别名、取值形式、枚举、模式和平台。区分兼容与内部参数，复杂规则保留普通函数。
- [x] 独立 C++ 扫描与解析，输入只读，返回类型化请求或错误。分离语法和组合校验，统一帮助优先级与 --、-e、--js 边界，去掉帮助预扫描和客户端重复语法。
- [x] 独立单元测试验证正常与非法组合、顺序、传参及所有模式的适用范围。

**验收** 解析测试无需 GUI、PTY、配置、脚本、Server 或 IPC，不修改 argv。新增普通选项无需修改多套字符串分派。合法调用与透传回归通过，各模式真实能力可查询。

Windows Release 验收通过。共享表增加语法与适用入口，生成稳定名称的选项 ID 和扫描表。独立解析器只借用输入，返回带模式、动作、参数位置、值和错误的请求。删除帮助预扫描、argv 原地重排和客户端语法副本。服务端重新解析并验证绝对路径、环境和私有字段。旧窗口使用同一解析结果，保留 --font_size 兼容拼写。

build/refactor/termen_check.exe --build --target cli_parser_test 构建的测试只链接 libtermen_cli.a。阶段 02 集合加 cli_parser 共 19/19 通过，31.59 s。修正 PID 缺值提示后复跑 cli_help、cli_parser、windows_cli_contract、legacy_window 均通过。制品 41 次调用通过，clientOrder 改为退出 2，clientValue 正确提示缺程序。配置值求值与运行期错误仍由执行层负责。非 Windows 未实测。

## 04 执行解耦与生命周期

- [x] 分离分派、配置求值、启动与窗口。以类型表达互斥状态，启动请求拥有环境和重载需长期存活的数据。
- [x] 收拢 spawn 参数组装，保留 Windows 引号、空参数和反斜杠规则。IPC 移除帮助回调，仍独立校验接收内容。
- [x] 用 RAII 管理句柄、部分初始化和失败清理，明确 C 边界、线程局部环境、异步任务及销毁顺序。

**验收** 逐项核对借用范围、容器扩容、重载和并发窗口环境隔离。正常、异常、中途失败均释放资源。CMD、PowerShell、ConPTY、Server/Client 集成回归及适用的内存诊断通过，列明工具限制。

Windows Release 验收通过。cli.c 将分派与配置求值分开，窗口入口根据 disposition 接管资源。C 适配器在解析前复制参数，直到窗口及重载结束才释放。配置环境和后置 term 覆盖在地址稳定后建立指针。异步 server_spawn 在返回前复制参数。托管环境按线程保存与恢复，禁止复制作用域守卫。spawn 共用参数列表，Windows 与 PTY 共用引号实现，句柄由 RAII 回收。

阶段 03 加 t17_cmd_target、windows_interactive_conpty、windows_launch_retry、server_ready、windows_reload、windows_launch_state，私有桌面 25/25 通过，40.77 s。覆盖失败重试、并发重载、CMD、两代 PowerShell、ConPTY 与托管。512 轮参数往返、失败路径和释放后 HeapValidate 通过，句柄数不变。单独调用测试端 CommandLineToArgvW 就会增加两个句柄，故在测量前初始化它。当前 MinGW 未找到 ASan 运行库，PATH 无 AppVerifier、Dr. Memory 或 clang++。进程堆与句柄检查不能证明没有内存泄漏。

## 05 GNU 帮助与手册

- [x] 选项定义驱动两种独立文案，排版与 roff 逻辑移出构建系统。修正模式漏项、误列、导航和操作数说明。
- [x] 覆盖默认值、覆盖顺序、环境、限制、生命周期与退出状态。核实 Windows 示例，建立独立文档契约测试。

**验收** 逐层实读并对照 GNU 工具。每个诊断引导页可找到相关规则，必要说明无遗漏，选项定义不重复，80 列与平台过滤通过，实际执行示例。非 Windows 渲染未测时标明。

Windows Release 验收通过。参考 [GNU Screen 启动选项](https://www.gnu.org/software/screen/manual/screen.pdf#page=15) 核对按模式解释选项的做法，参考 [GNU env](https://www.gnu.org/s/coreutils/manual/coreutils.pdf#page=229) 核对命令边界、环境与退出状态。实读 11 层帮助及生成的 termen.1。补齐检查模式、脚本、窗口配置、旧入口差异与 Windows 示例。C++ 构建工具负责换行与 roff 转义，只有内容变化才写文件。

build/refactor/termen_check.exe --build --target release_artifact 后运行 cli_parser、cli_help、windows_cli_contract、version、licenses、server_ready 共 6/6 通过，5.70 s。独立断言覆盖 80 列、模式标题、必需规则、手册段落和示例，实测配置检查与 CMD 透传。Windows 保留单 exe。未在非 Windows 平台渲染、安装或验包。

## 06 测试与 PowerShell

- [x] 盘点并分层单元、契约、进程、集成和平台场景。拆解 hosted_io，独立选择、报告和清理，抽取共享夹具、超时、捕获与进程探针。
- [x] 评估迁移重复的 C# 和 P/Invoke，保留真实 Shell、Sandbox 和系统编排。评估 CTest 与其他框架、内存、资源和静态分析工具。

**验收** 按场景比对迁移前后能力，单项失败不遮蔽无关结果，报告输入、预期、实际和依赖缺失。区分未注册、跳过、失败。隔离、超时、进程回收与覆盖不退化。

Windows 验收通过。build/refactor/termen_check.exe -R '^hosted_' 独立报告 11/11，33.60 s。原 hosted_geometry 对应 geometry。原 hosted_io 按职责映射到 examples（手册）、atomic（配置投票）、sessions（会话快照）、discovery（路径与身份）、startup（启动中断）、settings（登录、引号、环境与日志）、wire（二进制与退出状态）、io（保持三个 TUI 客户端并验证断开隔离）、streams（并发重载）及 shutdown（进程树）。首次运行 sessions 失败，后续 7 项仍独立完成。原来它依赖 atomic 留下的共享值。atomic 现在另验写入者退出后的值，sessions 在独立服务上创建真实写入者，两项单跑及全组通过。

保留 CTest 统一原生单元、CLI 黑盒与平台集成，现有断言无需新增 Catch2 或 GoogleTest 依赖。PowerShell 负责真实 Shell、异步管道与进程编排。共用启动、就绪、回收和重载断言。高频窗口轮询只在需要时加载进程内 C#，逐次启动探针会改变时序，原生控制台和协议检查仍由独立探针完成。阶段 04 记录内存工具边界，未作全仓静态分析。旧 hosted_spawn、hosted_links、hosted_controller 脚本未在本组注册，不计通过。缺少 pwsh 时登记缺口，探针缺失要失败，退出 77 仅按明确测试属性视为跳过。

## 07 CMake 与工程组织

- [x] 整理目标与依赖图，独立 CLI 和测试目标。压缩重复注册及配置期写入，复核第三方校验、补丁、平台条件、并行限制及生成依赖。
- [x] 整理 CLI、IPC、平台与测试目录，收敛实现型头文件，审阅接口、所有权和特殊行为注释。

**验收** 与阶段 01 同环境测量全新配置、无改动重配与构建、分别改帮助、手册、解析器及单独构建 CLI 测试。无关核心不重编，CLI 测试不链接 GUI/PTY，Release 仍为单 exe。性能依据测量判断。

Windows 验收通过。src/cli 收纳选项表、解析、生成与用法诊断，apps/cgui/cli.c 负责配置和分派。根 CMake 以自定义命令声明四个生成输出，生成工具按内容更新。测试夹具单行常量使用 file(CONFIGURE)。保留 QuickJS 固定归档 SHA-256、引擎与正则补丁锚点检查，ConPTY 资源有文件依赖，按原生平台编译生成器。调度器限制构建并行度 2。不声称支持交叉编译。

同工具链 build/ref07 单次观测。按 [01 命令](windows-cli-baseline.md) 配置 3.36 s、引导 4.00 s、release_artifact 110 步 60.24 s（基准 57.33 s），无改动 0.12 s。重配 0.89 s，重配后无工作 0.22 s。单独 --build --target cli_parser_test 编译测试并链接 1.06 s，链接图只有 libtermen_cli.a。逐一改帮助、手册、解析器后 --build --target termen 分别 1.22 s（只编 cli.c）、0.25 s（只生成）、1.53 s（只编 parser.cpp），未重编渲染或 PTY。重打包后 exe 8166845 字节，另有校验文件。cli_help、cli_parser、version、licenses、windows_cli_contract 5/5 通过。单次观测无整体提速结论。

## 08 Windows CI

- [x] 核实仓库、触发条件、运行器及权限，固定所需工具和依赖。复用本地入口执行干净构建、快速测试、可隔离集成和制品检查。
- [x] 分离提交验证、专项和发布检查，关联提交、日志、校验和与测试报告，检查失败和缺项路径。

**验收** 干净环境可复现，提交与结果可追踪，必须项缺失不得显示通过，失败可定位，隔离条件不足明确待验。无自动发布。远端验证需独立授权时记录具体缺口。

本地验收通过。Coh1e/termen 的 60c7fc1 未查到 push 工作流运行。新增 [.github/workflows/windows.yml](../../.github/workflows/windows.yml)，按 main 推送、PR、手动触发，contents 只读，checkout 与报告上传固定提交，不保留 Git 凭据。Windows 2025 镜像要求 x64 MinGW GCC 15 以上，记录实际编译器、Ninja、CMake、PowerShell、镜像及提交。使用镜像工具版本范围，未锁定镜像内每个补丁版本。只保留报告和校验值，不发布程序。

本地 build/ci 空目录按工作流配置并串行构建 139 步。termen_check -R 配合 --output-junit，快速 14/14、集成 20/20，分别 3.68 s、44.45 s。verify_report.ps1 确认每个名字出现且通过，缺项、跳过、失败三种反例均被拒绝。windows_contract.ps1 -Package 验证单文件校验和及 42 次调用。源码含未提交改动，本地证据属于当前工作树。未授权推送或触发远端运行。托管环境的桌面与 Job 限制、Actions 语法执行、上传均待远端确认，不能据此宣称远端通过。

## 09 Windows 实机综合验收

- [x] 全部 CLI、版本许可、Unicode、引号、重定向、异常及 GNU 文档实读。覆盖 CMD、两代 PowerShell、ConPTY、独立和旧式窗口、托管、管道、JS、重载与实际应用。
- [x] 验证重复启停、并发、失败与断开、Server 退出、句柄、内存及性能。干净构建后检查单文件、运行时依赖、版本、图标、SHA-256 并从制品冒烟。
- [x] 最终核对 README，复审代码、架构与文档，保留证据、未验平台、跳过和暂缓项。

**验收** 既有合法 Windows 行为无退化，已批准缺陷全部复测，必需测试通过，候选制品可交付。正式发布另行授权。

**Windows x64 本地验收通过**。按阶段 01 的方式从空目录 build/ref09 配置 Release，配置 5.23 s，引导 3.97 s，制品 60.03 s，无改动 0.12 s，探针 13.45 s。私有桌面实测，未在用户桌面操作或使用共享剪贴板。最终修正 --js 缺文件时的帮助主题，PE 版本资源与 --version 共用 CMake 版本。README 已核对参数边界、诊断和测试入口。

### 复验命令

以下从仓库根目录执行，先按阶段 01 配置并引导 build/ref09。测试名按阶段 08 的快速和集成清单加实际应用及平台专项选取。单独核对 JUnit，防止漏注册或跳过。

```powershell
$b = 'build/ref09'
$env:TERMOLE_CHECK_RUNNER = (Resolve-Path "$b/termen_check.exe").Path
& $env:TERMOLE_CHECK_RUNNER --build --target release_artifact share_test hosted_window login_probe process_reload_test windows_pty_contract legacy_window_test windows_shell cli_parser_test windows_reload windows_launch_state config_test windows_fzf windows_clink windows_log_pipe
$fast = 'cli_parser|cli_help|version|licenses|windows_launch_state|windows_cli_contract|config_cli|config_cli_app_id|config_cli_invalid_id|config_cli_inactive|config_cli_invalid|config_cli_pixels|config_cli_chars|config_cli_size_conflict'
$integration = 'share_metadata|t17_cmd_target|windows_interactive_conpty|windows_launch_retry|windows_console_diagnostic|windows_log_color|windows_reload|legacy_window|server_ready|hosted_examples|hosted_geometry|hosted_atomic|hosted_sessions|hosted_discovery|hosted_startup|hosted_settings|hosted_wire|hosted_io|hosted_streams|hosted_shutdown'
$extra = 'windows_log_pipe|config|windows_font_reload|windows_physical_reload|cgui_product_smoke|cgui_product_options|cgui_product_program|windows_history_powershell_exe|windows_history_powershell_exe_bound|windows_history_pwsh_exe|windows_history_pwsh_exe_bound|windows_clink_exe|t06_fzf|visual_fzf_interaction|visual_fzf_standalone|windows_system_console|windows_invalid_console_cache|windows_pty_contract'
$cases = "$fast|$integration|$extra"
& $env:TERMOLE_CHECK_RUNNER -R "^($cases)$" --output-junit s09all.xml
& $env:TERMOLE_CHECK_RUNNER -- pwsh -NoProfile -File tests/cli/verify_report.ps1 -Report "$b/s09all.xml" -Expected $cases
& $env:TERMOLE_CHECK_RUNNER -R '^(windows_launch_state|server_ready|hosted_shutdown|hosted_io|windows_launch_retry)$' --repeat until-fail:3
& $env:TERMOLE_CHECK_RUNNER -- pwsh -NoProfile -File tests/cli/windows_contract.ps1 -Package -Exe "$b/dist/termen.exe" -Report "$b/contract.json"
& $env:TERMOLE_CHECK_RUNNER -- cmake --install $b --prefix "$b/install"
```

- 52/52，63.19 s，报告中无缺失、跳过或失败。涵盖 CLI、CMD、Windows PowerShell、pwsh、Clink、三种 fzf 路径、系统和内嵌 ConPTY、旧式窗口、托管、并发重载、脚本、引号、管道及故障清理。5 个资源及生命周期场景各重复 3 次通过，28.95 s。
- 制品 43 次调用通过。与阶段 01 的 35 个共有样本逐个对照，只有 clientOrder 的退出状态改变。非法日志级别在帮助前报错，0 改为 2。其余差异限于帮助文案与用法诊断。中文、混合 Unicode 和旧窗口错误复测通过。
- dist/termen.exe 8167869 字节，比基准增加 30195 字节。文件版本、产品版本和命令行均为 0.3.2。objdump -p 核对 25 个系统及 UCRT 导入项，无额外 MinGW 运行库。含图标组 100、清单、版本及 ConPTY 资源，实取图标 48×48。安装副本和包的 SHA-256 均为 `679bf4a2c998d094025212b4743102fb68d925abaabf16af9a5efafe35d993fc`。
- build/ref09 保留本机日志、s09all.xml、contract.json、pe.txt 和 times30.csv。上述校验值对应本次未提交工作树的实际构建，重编时可能变化。

### 耗时对照

同机同桌面，临时配置目录，重定向标准流。每种命令各预热一次，两版轮换先后各测 30 次，计时从创建进程到退出并读完输出。P95 取第 29 个有序样本。首次 10 次管道测试中候选版最大 266 ms，扩样后两版都出现长尾。

|调用|基准中位数 / P95（ms）|候选中位数 / P95（ms）|
|---|---:|---:|
|--help|13.61 / 14.82|13.52 / 15.43|
|-C|14.29 / 15.94|13.76 / 15.45|
|--pipe -- cmd.exe /d /c exit 0|169.34 / 249.95|172.00 / 251.92|

这些样本用于检视启动与退出开销，不能推出交互延迟或整体性能提升。未执行所有无关的图形和剪贴板专项。非 Windows 只审查平台分支，未实测。阶段 04 记录内存检测局限，阶段 08 记录远端 CI 缺口。未提交、推送或发布。
