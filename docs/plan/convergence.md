# Windows 优先架构收敛

以源码、制品和真实行为为准。每关记录删除的机制、消除的重复、减少的依赖、新抽象的实际用途、增加功能的修改点和实机证据。未通过留在当前阶段。保持现有公开语法和 IPC 边界，不新增生产依赖。保留简单的 C，优先用标准库、值语义和 RAII 替代复杂宏或胶水。其他平台仅审查源码与构建条件。

## 0 · 冻结基准

- [x] 保留 build/ref09，在 build/converge 全新配置 Ninja Release，记录全量、无修改、单文件增量和目标规模。
- [x] 统计源码、脚本、生成物、参数表示及解析次数，区分已注册、间接使用和历史测试。
- [x] 对照[上一轮验收](refactoring.md)的 52 项、43 次制品调用、11 个 hosted 场景、生命周期、资源和性能数据。冻结帮助、手册、制品及测试清单，确认基准可复现。

Windows x64，GCC 16.2，Ninja Release，隔离运行器并行度 2。引导后默认构建 278 步 108.32 s（上一轮选定目标耗时不可直接比较），无修改 0.155 s 无工作。只刷新 parser.cpp 时间戳后构建 termen 1.526 s，编译一个对象、归档、链接，已恢复时间戳。89 个可执行或静态库链接目标，175 条测试注册。build/converge/base 保存 EXE 8167869 字节及摘要、帮助头、手册，两份文档与 ref09 逐字节相同。

统计口径为物理行。src + apps 的 C/CPP/H 共 38710 行，tests 同口径 28453 行。tests/scripts 分别 25/4 个 ps1，2840/532 行，6 个脚本含 Add-Type 或 DllImport。根 CMake 1511 行，tests 下 8 个 cmake 共 695 行。Windows CTest 直接调用 hosted_io、server_ready、windows_contract，hosted_io 动态加载分场景脚本。hosted_spawn/controller/links 未直接注册，保留待阶段 4 核查。CLI 生成 cli_ids.h、cli_specs.inc、termen_help.h、termen.1。Request → cli_request → cli_options，client 经入口和 validate_window、服务端经 validate_window 和窗口入口，最多四次。

实机通过。build/converge 的 baseline.xml 清单校验 52/52，contract.json 43 次，life.log 五项各三次。times30.csv 交替采样 30 次，中位/P95 毫秒 help 13.62/18.03、检查 14.14/17.99、管道 171.68/265.15。EXE SHA256 9d4d3bfd1f55c9a48a8ae5aef8539f17b90fbf42dc6863a752f4908d516a262d。

## 1 · CLI 契约

- [x] 先加回归。核对本地、client、JS 的帮助和版本，有无服务器均本地返回 0，不加载、不连接、不创建窗口。保留 -T 必需值、--、-e 和脚本参数边界。
- [x] 纯语法先于连接。实测错误值、范围、主题提示、中文重定向。连接错误 stderr 和 1，用法错误 2，子进程 2 不附加提示。核对 -C 描述和配置错误。

Windows 通过。red.log 复现 client JS 帮助、连接静默、尺寸诊断及旧窗口值缺失。复用 config_assign 和 CLI_SYSTEM。s1.log 8/8，s1.xml 14/14，s1.json 制品 49 次，包括文件名 ./--help、子进程状态、重定向和缺失服务器。hosted_wire 使用真实服务器。保留 --version 原有合法位置。

## 2 · 选项定义

- [x] 用简单 constexpr 表显式描述名称、别名、元数、模式、平台与展示信息。查重和有效性检查，删除反向解析和可替代的 cli_ids.h、cli_specs.inc。
- [x] 生成器只呈现帮助与手册。核对解析、帮助导航和手册，普通参数语义维护一处。实测独立解析构建及仅改手册不重编解析器。

Windows 通过。build/c2 干净构建 cli_parser_test 仅四步，无文档目标。options.hpp 显式别名、上下文与参数形式，编译期查重。移除两份语义生成物，保留独立 tests/cli/topics.txt。直接引用完整表使 EXE 包含手册正文，改为编译期提取语法，8181264 → 8169433 字节。s2.log 8/8，s2.json 制品 49 次。与 docs1 的头和手册字节一致，man2.log 只重新运行呈现工具。

## 3 · 解析与所有权

- [x] 分离纯解析和环境、连接、窗口副作用。合并重复请求、校验及转换，明确拥有对象和 C 借用视图。消除 choice 混用、枚举顺序依赖及 usage 对 IPC 的不必要依赖。
- [x] 验证本地一次、client 和 server 各一次独立解析，协议不变。实测空参数、引号、Unicode、环境、目录、并发、重载、生命周期及 512 次资源循环。

Windows 通过。s3.xml 52/52，收拢借用对象释放后 s3last.xml 16/16（含 512 次资源循环、并发、重载及 11 个 hosted），s3.json 49 次。源码核对外部请求仅 cli_parse 和接收端 parse_client 各一次，内部 spawn 单独校验。保留协议与原始索引，传输选项由窗口忽略。移除重复 PID 扫描、choice 和长期保留的第二份 Request。usage 单独链接现有系统诊断依赖，独立解析器无需 IPC。

## 4 · Windows 测试原生化

- [x] 复用 hosted_window 和 test_runner，统一窗口等待、进程、超时、管道字节和资源回收。逐项核对 hosted_io/spawn/controller/links、tui、shell-paste、windows_contract。保留真实 Shell、沙箱和短报告检查。
- [x] 比较新增 C++ 和删除脚本的总成本。迁移路径移除动态 C#。11 个 hosted、CMD、PS 5.1/7、Clink、fzf、ConPTY 连跑三轮，无残留。保持桌面和剪贴板隔离。

Windows 通过。s4final.log 中 28 项各通过三轮，唯一失败的 hosted_geometry 改用与产品一致的 PerMonitorV2 后 geo.log 三轮通过。覆盖 11 个 hosted、真实 Shell、Clink、fzf、ConPTY。修复测试循环覆盖 PID。私有桌面清理成功，未动剪贴板测试。脚本总量 3372 → 3339 行（含阶段 1 新增回归），原生探针 +51 行，消除活跃 hosted 路径动态 C# 与跨进程轮询。保留现有进程树与异步字节捕获，未另建框架。spawn/controller/links、tui、shell-paste 有独有输入、像素、链接或剪贴板断言，未注册在本批，不删除或声称已实测。

## 5 · 构建

- [x] 限根 CMake 定义构建。清理生成步骤、传递依赖、重复注册和无效重写，移出大段测试数据。审查 QuickJS 补丁和许可证，保留哈希、适用性与完整性校验。
- [x] 全新、无修改、单 CPP、选项、手册、测试资源、关闭测试、安装和打包分别验证。无空重建和无关生产重编，核对依赖、许可证和文档。

Windows 通过。根 CMake 1511 → 1429 行，19 个单测共用注册，9 份 legacy 资源独立，去除 file(WRITE) 和过时包含目录。保留 QuickJS 固定归档、补丁锚点和许可证字节嵌入。175 条注册除构建路径和源码行号无差异。build/c5 冷构建 105.74 s、无修改 0.141 s，parser.cpp 三步，options.hpp 六步，手册仅生成，资源仅配置。buildtests.xml 29/29。安装版、build/p5 关闭测试版、分发版各 49 次。Windows 延续单 EXE，Unix 安装未实测。

## 6 · 测试与 CI

- [x] 区分单元、契约、集成、分发，合并重复场景。保留独立清单，统一标签、超时、报告。快速检查只构建所需目标。审查历史文件、目录、循环依赖和所有权注释。按实际收益评估框架。
- [x] 干净目录复现本地 CI，验证故意失败、缺失、跳过、空集均被发现，完整覆盖不降。远端另行授权。

Windows 通过。build/c6 干净构建先验证 14 项，再构建探针并验证 20 项及 49 次制品调用。改用 cli 标签并核对独立清单后再过 14 项，build/c5 的 unit 标签 19/19。模拟 failure、skipped、漏项、重复、多项、空报告和空选择均返回非零。保留 CTest 和原生测试，不另加框架。按职责保留 tests/cli、hosted、legacy 及原有隔离运行器。远端 Actions 未运行。

## 7 · 最终验收

- [x] 对照 GNU 工具复核分层帮助、单一 termen(1)、版本、诊断、退出状态、安装和随包分发。清理临时层、无效注释，解释关键取舍。
- [x] 真实分发包重跑阶段 0 全部及新增回归，核对 Windows 交互、资源、启动分布、构建耗时和复杂度，明确未测范围。

Windows x64 Release 0.3.2 本地通过。对照本机 GNU env、timeout，补齐顶层退出状态、client 脚本形式和手册的帮助例外。build/c5/final.xml 清单 52/52，life.log 五项各三轮，final.json 分发包 49 次。构建、安装、分发 EXE 同一 SHA256 809b5a715d7894bcb85d33ff0c127b16e243d31a7816e8c556d8f5a64230c985。未执行非 Windows 实机、groff 渲染、远端 Actions 或发布。

## 规模与性能对照

最终默认构建 280 步，基准 278 步。独立的 usage 静态库和测试调整没有带来构建步数下降。两次冷构建和无修改构建均处于相近量级。根 CMake 1511 → 1433 行，含 tests 下 cmake 共 2206 → 2130 行。PowerShell 3372 → 3344 行，含动态 C# 的文件 6 → 5。均未达到下方观察值。现有隔离脚本、真实 Shell 和独有历史场景仍有价值，未强行移植。src 和 apps 的 C、C++、头文件及原选项文本合计约 38793 → 38981 行。EXE 8167869 → 8170192 字节。收敛集中在解析次数、语义来源和生成依赖，整体代码量没有下降。

build/c5/times30.csv 与阶段 0 冻结 EXE 轮换各 30 次，单位 ms。

|调用|基准中位 / P95|最终中位 / P95|
|---|---:|---:|
|--help|12.98 / 14.10|13.22 / 14.89|
|-C|13.43 / 15.05|14.31 / 15.68|
|--pipe -- cmd.exe /d /c exit 0|170.60 / 249.44|170.59 / 252.44|

repeat30.csv 再测检查中位 13.69 → 13.77，帮助 13.31 → 13.69。两轮帮助和检查 P95 均略高，未得出提速结论。上述是 CLI 启动与退出开销，不衡量交互延迟。52 项是选定清单，不代表全部注册测试或剪贴板专项。

观察值为根 CMake 800–1000 行、CMake 总量下降 25%–40%、PowerShell 下降 35%–55%、动态 C# 脚本 0–1 个。禁止以搬移、压行或削减覆盖换取指标。
