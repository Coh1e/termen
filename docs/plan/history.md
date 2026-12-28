# 历史测试映射

[对齐计划](README.md) · 以 Git 标签固定来源。位置列为标签内的文件及行号。原版通过不能替代当前版的行为验证。待映射用例必须逐条核对输入、边界和预期，再登记对应测试及结果。测试入口与单项有重叠，不合并计数。

## v0.1.1

Windows 条件分支中重复的 Helix 注册分别保留，延迟参数按两种模式展开。另列 POSIX、SDL 与原型测试。macOS 暂免验收。

| 位置 | 用例 | 原版 | 新版测试 | 新版 |
|---|---|---|---|---|
| spikes/core/minimal/CMakeLists.txt:38 | core_probe | Ubuntu 通过，缺 MSVC | vt_adapter minimal_probe | 两端通过。Ubuntu GCC 15.2 去除 /utf-8 /bigobj 并调整缓存目录，保留原 main.cpp 和五项依赖提交。原 Contour 探针 1/1，见 build/history/contour-adapter/probe.xml |
| spikes/native-view/CMakeLists.txt:21 | native_primitives | 缺 MSVC | cview_test、t22_sdk_consumer、windows_recovery_hardware | 子窗口销毁重建、独立宿主与硬件绘制通过。MinGW 资源适配后原探针通过 WIC 快照及 620×220 断言，见 build/history/spike-compat/evidence2/native.png |
| spikes/picker/CMakeLists.txt:25 | picker_channels | 缺 MSVC | t06_fzf、visual_fzf_interaction、visual_fzf_standalone | 实际 fzf 交互通过。MinGW 资源适配后原探针 8/8。Workspace 路径包含就绪词 space，初跑 nul 提前发送回车失败。更换路径后通过，见 build/history/spike-compat/picker2.log |
| tests/CMakeLists.txt:58 | t25_pipe_runner | 通过 | pipe_job | Windows 显式通过 cmd /c call 启动，双端逐字节检查 UTF-8、CRLF、NUL、无末尾换行、空输入和 EOF。Windows 缺失接收程序返回启动诊断。 |
| tests/CMakeLists.txt:65 | t25_pipe_e2e | 通过 | t25_pipe_e2e、windows_reload、x11_wheel_reload、pipe_job | 原版源码链接当前实现通过，原 v0.1.1 测试二进制对 Windows 发布包也通过（build/history/t25-pack.log）。rc426soft-win.log 发现旧档案误用现代全屏快照，已恢复仅历史，rc427 原 C 断言与 rc428 原 Zig 现代绑定同时通过。可见区 149、选区 809、历史 299 字节，输入仅 Z。 |
| tests/CMakeLists.txt:92 | release_preview_residue_control | 通过 | release_preview_residue_control | 原脚本及四张历史裁图重放通过，识别 1379 个残留像素及遮挡、合帧等不确定情况。当前窗口另测 visual_preview_redraw。 |
| tests/CMakeLists.txt:100 | t01_host_api | 通过 | host_api_test、cview_test | 旧源码链接当前库通过，已安装 pwsh，跳过 PATH 模拟分支 |
| tests/CMakeLists.txt:106 | t02_host_args | 通过 | t02_host_args | Windows 两个并发会话的 argv、cwd、环境隔离、控制台句柄、尾帧和无效参数通过 |
| tests/CMakeLists.txt:112 | t03_t05_session | 通过 | t03_t05_test、cview_test | 旧源码链接当前库通过，剪贴板进程内隔离 |
| tests/CMakeLists.txt:122 | t22_sdk_consumer | 通过 | t22_sdk_consumer、t22_original_headers | 两套独立静态消费者各 90 项通过，示例可编译。测试包沿用旧 C++ 包装器，分别使用当前与原版 C 头，进程内隔离剪贴板。两套测试包均校验静态库 SHA256、头文件、示例、历史文档清单和 18 份 Markdown 链接，含失效锚点反例。排除 Ghostty 和 Zig 库文件。现版 LegacySdk 测试组件实际安装并导出 11 个目标，迁移目录后精确匹配 0.3.0、拒绝 999.0.0。历史 Ghostty 导入不保留，未发布 SDK。 |
| tests/CMakeLists.txt:144 | t19_lazygit | 通过 | editor_lazygit_direct | 双端临时仓库差异、缩放、退出码通过 |
| tests/CMakeLists.txt:147 | t19_lazygit_shell | 通过 | editor_lazygit_shell | 双端临时仓库差异、缩放、返回 shell 和后续命令通过 |
| tests/CMakeLists.txt:156 | t18_nvim | 通过 | editor_nvim_direct | 双端中文输入、缩放、UTF-8 与 CRLF 逐字节核对、退出码通过 |
| tests/CMakeLists.txt:161 | t18_nvim_shell | 通过 | editor_nvim_shell | 双端中文输入、缩放、UTF-8 与 CRLF 逐字节核对、返回 shell 和后续命令通过 |
| tests/CMakeLists.txt:166 | t18_helix | 通过 | editor_helix_direct | 双端中文输入、缩放、UTF-8 与 CRLF 逐字节核对、退出码通过 |
| tests/CMakeLists.txt:170 | t18_helix_shell | 通过 | editor_helix_shell | 双端中文输入、缩放、UTF-8 与 CRLF 逐字节核对、返回 shell 和后续命令通过 |
| tests/CMakeLists.txt:176 | t18_helix_shell | 通过 | editor_helix_shell | 双端中文输入、缩放、UTF-8 与 CRLF 逐字节核对、返回 shell 和后续命令通过，旧版仅启用 Helix 分支单独复跑 |
| tests/CMakeLists.txt:185 | t17_wsl | 通过 | t17_wsl | 独立构建通过，中文往返、调整尺寸与退出 7 均通过 |
| tests/CMakeLists.txt:195 | t06_fzf | 通过 | t06_fzf | Windows 真实 fzf 0.75.0，80×20 候选、ban、Enter、banana、后续输入与退出码通过 |
| tests/CMakeLists.txt:227 | visual_t21_latency | 通过 | visual_t21_latency | Windows 嵌入 20 帧、截图和工作集通过 |
| tests/CMakeLists.txt:227 | visual_t21_latency-standalone | 通过 | visual_t21_latency-standalone | Windows 独立 20 帧、截图和工作集通过，另复跑原版子进程 |
| tests/CMakeLists.txt:238 | visual_preview_redraw | 首轮失败，单独复跑通过 | visual_preview_redraw、cview_test | 原包装层直接链接当前库 34/34 通过，未含 Direct2D 故障注入 |
| tests/CMakeLists.txt:244 | visual_alt_screen | 通过 | visual_test --mode alt-screen | 原始源码链接当前库通过，标记行 1286 个墨迹像素 |
| tests/CMakeLists.txt:258 | visual_input_interaction | 通过（独立沙箱） | windows_legacy_input、windows_host_mouse_wire、control_keys、mouse | 适配覆盖，公开 ABI 3 接入真实 ConPTY，按像素度量验证 80×24 到 93×27 的九阶段输入、标记及报告字形，九帧与独立窗口逐文件一致。另有隐藏 View 注入测试剪贴板核对 Shift+Insert、Unicode 括号粘贴与选区。旧 C 宿主使用原始 ABI 3 头文件链接现版库，未适配时从 Shift+Insert 起失败 13 条。沙箱内保留 Shift+Insert 主选区，Ctrl+V 走系统剪贴板，确认前后检查完整字节。适配后 104 条通过，27 帧。原始日志与适配结果见 build/history/host-input4/。 |
| tests/CMakeLists.txt:272 | visual_input_standalone | 通过（独立沙箱） | windows_legacy_input、windows_mouse_wire | 适配覆盖，独立程序经 Win32 消息与 ConPTY 核对 SGR 拖动、双向滚轮、1000 抑制拖动、1003 无按键移动、X10 按下释放、应用和普通方向键。93×27 后验证第 4 列第 2 行和右下角最后一个像素的点击与重绘。九阶段截图对照当前嵌入窗口一致。旧 C 原探针直跑迁移版时 10 条失败，从 Shift+Insert 和多行确认开始。修复投递的 Shift 键状态后，按 tests/legacy-input.patch 适配当前启动参数、显式绑定系统剪贴板、确认步骤和换行编码，初测 99 条通过，增加两项无额外字节检查后 101 条通过，保存 27 张截图。原版无确认直发 CRLF 的行为仍不同。 |
| tests/CMakeLists.txt:287 | visual_fzf | 通过 | visual_fzf_interaction | Windows 实测候选行和 U+258C 指针像素，方向键移动高亮通过 |
| tests/CMakeLists.txt:304 | visual_fzf_interaction | 通过 | visual_fzf_interaction | Windows 上下键、Esc 130、筛选、Enter 0、回传、主屏恢复和光标像素通过 |
| tests/CMakeLists.txt:321 | visual_fzf_standalone | 通过 | visual_fzf_standalone | Windows 独立窗口 81×25，方向键高亮、Esc 130、筛选、Enter 0、回传字节、主屏、光标和后续输入通过 |
| tests/CMakeLists.txt:340 | t17_cmd_target | 通过 | t17_cmd_target | Windows 80×24 的 CMD 回显结果行、Enter 和退出码 0 通过 |
| tests/CMakeLists.txt:346 | t17_wrap | 通过 | t17_wrap | Windows 80×10 的物理行按 80、80、40 分布，后续回显与退出通过 |
| tests/CMakeLists.txt:352 | t01_app_window | 通过 | termole_app_window_test | 旧探针通过，仅检查与工作区相交 |
| tests/CMakeLists.txt:359 | t20_soak | 通过 | soak_test | 独立构建，旧源码链接当前库通过，含 winget --version 返回 0 |
| tests/CMakeLists.txt:365 | t21_idle_paint | 通过 | t21_idle_paint | 旧版 idle_paint_test 链接当前库及当前探针均通过，Windows 5 秒空闲零重绘，输出唤醒通过 |
| tests/CMakeLists.txt:369 | t02_cli_args | 通过 | run_cli_args.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:378 | t02_cli_help | 通过 | run_cli_help.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:385 | t02_cli_error | 通过 | run_cli_error.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:393 | t02_cli_cmd | 通过 | run_cli_cmd.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:403 | t02_cli_powershell | 通过 | run_cli_ps.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:413 | t03_cli_exit | 通过 | run_cli_exit.cmake | Windows 旧脚本运行当前程序通过 |
| tests/CMakeLists.txt:423 | t13_cli_applet | 通过 | t13_cli_applet | Windows 原脚本和报告程序通过，40×12 及五组非法参数退出码。有效参数另测见 build/history/applet-rc3。--center 两版均返回 0 并写入报告。--icon src/termole.ico 和 --x 90 --y 120 旧 C 均成功启动 40×12，3b29a71 均返回 2 和 unknown option。2f53352 恢复参数，rc358.log 的 hosted_geometry 验证 Unicode 图标路径、WM_GETICON 大小图标、90×120 位置、负坐标、单轴及九组无效值。原 t13、t14 同轮通过 |
| tests/CMakeLists.txt:432 | t14_cli_config | 通过 | t14_cli_config、legacy_window | Windows 原脚本通过，档案 44×9、CLI 50×10、坏配置回退、跳过配置与管道诊断。另测中文与空参数、命令绑定和错误回滚 |
| tests/CMakeLists.txt:445 | t26_launcher | 通过 | t26_launcher_streams | 原语义对照 81 条通过、3 条失败（默认等待的两条和控制台拒绝），保留 build/history/t26-compare.log。按已确认契约覆盖全部 15 组，13 组复用原探针，另验独立 -- PROGRAM 等待期间窗口像素、退出清理、--pipe 接受控制台和 --stdio 返回 2。候选安装副本 3 轮各 90 项通过。 |
| tests/CMakeLists.txt:452 | t26_cli_pipelines | 通过 | run_cli_pipelines.cmake（入口适配） | Windows 当前 Release 通过 CMD、PowerShell 和 fzf，临时副本将 --stdio 换为 --pipe -e |
| tests/CMakeLists.txt:463 | t26_cli_parallel | 通过 | v0.1.1 run_cli_parallel.cmake | 原脚本直接验证 61d0ec4 Windows 制品通过，两个实例各自的环境、参数、目录与退出码一致 |
| tests/CMakeLists.txt:472 | t02_cli_no_console | 通过 | v0.1.1 termole_cli_no_console_test.exe | 原程序直接验证 61d0ec4 Windows 制品通过，无控制台启动、带空格参数、目录、环境与 ConPTY 三路句柄 |
| tests/CMakeLists.txt:481 | t01_standalone_smoke | 通过 | t01_standalone_smoke | 当前 --gui 经 JS 输入旧版拆分标记命令，原 run_smoke.cmake 核对屏幕快照通过 |
| tests/CMakeLists.txt:490 | t01_host_smoke | 通过 | t01_host_smoke | 用原头文件及原 C++ 宿主链接当前实现，原 run_smoke.cmake 屏幕标记通过 |
| tests/CMakeLists.txt:534 | c_abi_characterization | 通过 | c_session | v0.1.1 原始 c_abi_characterization_test.c 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:564 | ghostty_vt_smoke | 通过 | vt_adapter | 原库链接检查随依赖移除。双端使用 Termole 静态库重放相同 20×4 输入，遍历首行所有格并验证 UTF-8 恰为 HiX、X 为粗体且有显式前景。 |
| tests/CMakeLists.txt:580 | vt_adapter_contract | 通过 | vt_adapter | v0.1.1 原始 vt_adapter_test.c 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:587 | conventions_no_ninja | 通过 | v0.1.1 CheckNoNinja.cmake | 对 78e7835 唯一构建入口的副本运行原检查通过，根 CMake 不指定生成器 |
| tests/CMakeLists.txt:591 | conventions_static_deps | 通过 | v0.1.1 CheckDeps.cmake | Windows Release 通过，无 MinGW 运行时和 termole.dll 导入 |
| tests/CMakeLists.txt:598 | conventions_release_size | 通过 | v0.1.1 CheckSize.cmake | 78e7835 干净构建 Windows Release 6529426 字节，低于 7340032 字节 |
| tests/CMakeLists.txt:605 | conventions_c_core | 通过 | 原 CheckBoundary.cmake 指向当前根目录 | 原检查失败，src/vt 无 C 文件，src/core 包含 C 和 C++，见 current-boundary.log。现版按已确认的 C ABI、C 调用方及依赖验收。593811b Windows c_session、T22 两组通过，双端生成的构建清单未发现 Zig 或 libghostty |
| tests/CMakeLists.txt:615 | t14_window_config | 通过 | legacy_window、windows_plugins、windows_plugin_popup | 当前 C 接口复测宽高、行列、标题、居中、边框、透明度、CLI 优先级和越界拒绝。根表插件默认关闭，拒绝档案、非 JS 和 UNC 路径。真实窗口右键菜单及隔离剪贴板回滚通过 |
| tests/CMakeLists.txt:628 | gdi_render_contract | 通过 | gdi_render | v0.1.1 原始 gdi_render_test.c 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:635 | cview_contract | 通过 | cview_test | v0.1.1 原始 cview_test.cpp 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:638 | cgui_smoke | 通过 | cgui_smoke | 原 apps/cgui/main.c 和 ABI 1 头文件链接当前实现，计时关闭通过 |
| tests/CMakeLists.txt:639 | cgui_product_smoke | 通过 | cgui_product_smoke | Windows 原命令和打包后启动均通过 |
| tests/CMakeLists.txt:640 | cgui_product_options | 通过 | cgui_product_options、legacy_window | 原命令通过，外框尺寸、字体与主题参数解析及浅色像素另测 |
| tests/CMakeLists.txt:644 | cgui_product_program | 通过 | cgui_product_program | 原 cmd.exe 参数与退出码通过 |
| tests/CMakeLists.txt:652 | cgui_visual | 通过 | legacy_window、原 termole_cgui_visual_test | Windows 打包程序通过原 CLI 外框、绘制与关闭检查 |
| tests/CMakeLists.txt:657 | cgui_config_visual | 通过 | legacy_window、原 termole_cgui_visual_test | Windows [window] 原配置、外框、像素及关闭通过，另测客户区深色文字和白底 |
| tests/CMakeLists.txt:665 | script_abi_stub | 通过 | script_abi_stub、script_abi | Windows 使用原头文件、用例和 Markdown 示例通过，含超时恢复、异常诊断、选区和失败回滚。另由 windows_plugins 和 windows_plugin_popup 验证菜单与隔离剪贴板 |
| tests/CMakeLists.txt:671 | conventions_quickjs_size | 通过 | conventions_quickjs_size | 原 CheckSize.cmake 验证 Windows Release legacy_script.exe 为 1478956 字节，限额 8388608 字节 |
| tests/CMakeLists.txt:685 | windows_pty_contract | 通过 | windows_pty_contract | v0.1.1 原始 windows_pty_test.cpp 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:691 | pty_contract_windows | 通过 | pty_contract | v0.1.1 原始 pty_contract_test.cpp 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:697 | session_contract_windows | 通过 | session_contract | v0.1.1 原始 session_contract_test.cpp 以 TERMOLE_STATIC 直接链接 3b29a71 候选库，退出 0（build/history/compat-static） |
| tests/CMakeLists.txt:703 | session_ipc_windows | 通过 | hosted_io（部分） | 帧头往返与超长拒绝、真实服务器拒绝错误版本后继续服务、子进程确认 80×24 → 100×30、输入及退出 7 通过。用户确认保留多窗口契约。错误版本断开连接并继续服务，旧 IPC_ERROR 仅保留原版结果。旧命名会话断线重连和内容恢复只在原版验证，现版不提供该接口。 |
| tests/CMakeLists.txt:718 | visual_session_ipc_windows | 通过 | hosted_io（部分） | Windows 托管窗口实测三点蓝底，调整尺寸并输入 a 后三点红底，q 退出 7。用户确认关窗后 Server 继续接收客户端。旧单会话服务器结束语义保留原版结果。 |
| cmake/TermolePosix.cmake:96 | vt_adapter_linux | 通过 | vt_adapter | v0.1.1 原始 vt_adapter_test.c 直接链接 3b29a71 Linux 候选库，退出 0（build/history/compat-linux） |
| cmake/TermolePosix.cmake:96 | vt_adapter_macos | 未测 | 待映射 | 未测 |
| cmake/TermolePosix.cmake:97 | pty_contract_linux | 通过 | pty_contract | v0.1.1 原始 pty_contract_test.cpp 直接链接 3b29a71 Linux 候选库，退出 0（build/history/compat-linux） |
| cmake/TermolePosix.cmake:97 | pty_contract_macos | 未测 | 待映射 | 未测 |
| cmake/TermolePosix.cmake:98 | posix_session_linux | 通过 | posix_session_contract | 旧 PTY 头与当前 C 接口不兼容。原 posix_session_test.cpp 经 compat-linux/bridge.cpp 连接现版 spawn 和系统 read/waitpid/close，原断言全过（bridged.log）。现版 Pty::spawn 版本另由 rc3-linux.xml 验证 |
| cmake/TermolePosix.cmake:98 | posix_session_macos | 未测 | 待映射 | 未测 |
| cmake/TermolePosix.cmake:99 | posix_interactive_linux | 通过 | posix_interactive_contract | v0.1.1 原始 posix_interactive_test.cpp 直接链接 3b29a71 Linux 候选库，退出 0（build/history/compat-linux） |
| cmake/TermolePosix.cmake:99 | posix_interactive_macos | 未测 | 待映射 | 未测 |
| cmake/TermolePosix.cmake:100 | session_contract_linux | 通过 | session_contract | v0.1.1 原始 session_contract_test.cpp 直接链接 3b29a71 Linux 候选库，退出 0（build/history/compat-linux） |
| cmake/TermolePosix.cmake:100 | session_contract_macos | 未测 | 待映射 | 未测 |
| cmake/TermolePosix.cmake:101 | session_ipc_linux | 通过 | hosted_io（部分） | 帧头往返与超长拒绝、真实服务器拒绝错误版本后继续服务、子进程确认 80×24 → 100×30、输入及退出 7 通过。用户确认保留多窗口契约。错误版本断开连接并继续服务，旧 IPC_ERROR 仅保留原版结果。旧命名会话断线重连和内容恢复只在原版验证，现版不提供该接口。 |
| cmake/TermolePosix.cmake:101 | session_ipc_macos | 未测 | 待映射 | 未测 |
| cmake/TermoleSDL.cmake:45 | sdl_render_linux | 通过（legacy-sdl.xml） | x11_legacy_render | 通过，原序列及阈值，BMP 红底 2816、亮字 596 |
| cmake/TermoleSDL.cmake:45 | sdl_render_macos | 未测 | 待映射 | 未测 |

## v0.2.9 构建入口

| 位置 | 入口 | 原版 | 新版测试 | 新版 |
|---|---|---|---|---|
| build.zig:45 | test | 通过，108/108 步、246/246 用例（orig-zig-all.log） | 下列分项及 Windows / Linux CTest | 部分，见各用例及独立入口 |
| build.zig:46 | test-vt | 通过 | vt.zig 的 221 条映射及 windows_pty_contract（部分） | 原版 hosted --check-modes 在 settings 第 232 字节遇到 0.2.9 与 0.3.0 的版本差异。保留 tests/hosted.zig 源码，仅把 metadata 设为 0.3.0、000300，使用原 modes.js、modes.toml 和启动参数，通过真实 ConPTY 全部阶段。Sixel 等单项差异保留在各行。 |
| build.zig:66 | test-session | 通过 | session.zig 的 30 条映射 | 对应双端 PTY、托管、Pipe 和进程退出测试。985、1010 以进程句柄和实际退出行为核对启动与回收，1806 在可保留长度的脚本入口核对内嵌 NUL 和失败重试。 |
| build.zig:161 | test-desktop | 通过（独立沙箱） | windows_composition、原 desktop.zig 按 tests/legacy-desktop.patch 适配 TermoleCGui 和子视图命中 | 通过，字符与滚轮发往命中的视图。透明 127/127、模糊 0/30、不透明 0/0，背景类型 1/3/1，同机默认单元格均为 11×24，拖动 48×14 到 60×18（首次 SnapMismatch，重跑通过），指针显隐、空闲 CPU 通过 |
| build.zig:367 | test-hosted | 通过 | server_ready、share_metadata、hosted_io | checkPidFile 覆盖 PID 精确输出、中文文件名、独占创建、清理。Windows 直接传入磁盘句柄，服务器存活时在两秒内独占重开并核对原始字节；Linux 检查 stdout 和 stderr 重定向文件均无残留描述符。两端在读到 PID 后立即启动首个客户端，命令返回 19 且服务器继续运行。另验工作目录、-E 环境隔离及 TOML、脚本、命令行覆盖、-N 脱离后运行、缺失程序和 --pipe 冲突。外部程序管道实测双向原始字节、默认及独立 stderr、客户端终止回收和 Windows 嵌套控制台。原 hosted-test.exe 的 --env-stream 两组、--argv-probe 独立及托管各十组通过（build/history/zig-overrides-probes.log）。checkExitCodes 旧 --exit-probe 8/8 及管道改用 0xffffffff 的扩展 8/8 通过，见 rc10-limited.log 和 rc10-sentinel.log。原始 --eof-probe 四种组合的二进制、诊断、按键、重载和退出码见 rc12-eof，使用现版窗口类和 F6 触发失败重载；未复刻 Zig 专用捕获接口。efd7089 另复用 --blocked-caller 验证普通、菜单、移动、URL 确认的调用方退出 8/8 及相邻窗口断连，正常退出 43 两组通过。WM_CLOSE 和诊断积压共 10 组回收成功。用户确认运行中关窗返回 130，子进程已退出则保留真实退出码。旧 Zig 断言 1 与现版不一致，保留原结果。rc53 双端验证 checkClientDirectory 的即时、保留、切回客户端目录，checkScriptDirectory 的相对模块及重载用脚本内请求验证。hosted_io 新增 reload PID 混合窗口、双向校验失败及修复后共同提交。Windows 另验参数及独立脚本替换。另验 hosted.zig:2459–2518 中的模块名 NUL、异步写入、监听器超限、Promise 超时和旧回调继续工作。旧版第 137、1463、2462–2499 行所列拒绝原因现由两端 hosted_io 按行核对，含 UnknownSetting、InvalidCommand、FontMetrics、ScriptEvaluation 和 ScriptTimeout。第 2501 行的回调超时由 timer_script 和 hosted_io F7 实测，F8 与 F9 核对原窗口及已退出同伴留下的共享值。rc254-links.log 使用旧版源与接收程序验证九组 URL 和正则交互，覆盖默认取消、明确确认、中文参数和非零退出诊断。3d75111 的 rc350 两份包各自通过 hosted_geometry，含 checkWindowKeys 九步及四步绕过主循环的按键。rc352 用 v0.2.9 hosted-test.exe 的 --spawn-source 和 --spawn-child 对照 checkSpawnKeys，F6 验证新窗口、Server 归属、OSC 7 与工作目录回退，F8 验证子窗关闭不影响父窗，父窗运行中关闭按已确认行为返回 130。rc347 Linux hosted_io 对照相同归属。checkDiscovery 删除及恢复自动发现配置已在 rc365.log、rc366-audit-linux.log 双端补验，失败与成功均保持原窗口标识。checkKeyQueue 旧标题会包含搜索词，用户确认保留窗口内搜索。rc367.log Windows 四组实测进入、无匹配与 Esc 恢复，核对颜色、窗口、线程及锁定标题。rc368-audit-linux.log 对照 X11 WM_NAME 与 _NET_WM_NAME，含取消、命中与无匹配。rc374.log 复用 --sixel-probe、--pipe-sink，按第 390 行采样蓝、红及 DEC 5 绿色背景。保留窗口重载前后同一 HWND、-T 标题和像素，F7、F9、BTN_EXTRA 单双击均精确写入 tests|END 并报告退出 23，BTN_SIDE 关闭后返回 57。rc373、rc375 双端复核命令行标题及应用标识。rc396 对照原 --keypad-probe，通知查询、三段滚轮、按键别名、侧键、捕获丢失和 Kitty 释放逐字节通过，退出 43。独立和托管各四种管道快照逐字节通过。完整 hosted.zig 仍待验证。2229–2234 原 notice.js 和 hosted-test.exe 在 rc468 隐藏 Sandbox 通知探针退出 46，托盘探针退出 0。rc469、rc470 并发保留同伴 stderr，验证原 callback-error.js、计时首行在 EOF 前送达、二进制字节与退出 41/39/33。回调报错按现版 timer_script 使用 ScriptEvaluation: peer 失败，保留旧版带 script callback failed 外层的差异。2335–2392 原 --resize-probe 在 rc471 初始化失败，rc472–474 重载超时，rc474 进度 5a050b00 表示已收到主题变化却未收到新脚本回传首字节。完整重载改在应用宽度策略、重置脚本事件队列后发布主题，避免丢失子进程立即发送的 OSC 133。rc476 下一步 F8 发给顶层窗口超时，改向视图发送按压与释放，rc477、rc480 通过最小化、恢复、失败重载、成功重载、四行选区 new1:42ABCD、颜色查询及 ConPTY 尺寸，退出 42。rc481 Server 未就绪，rc482 哈希一致的 a91a770 解包程序以同一 tests/hosted_spawn.ps1 复现 theme-toggle-ready 超时。rc478、rc479 双端各 4/4。rc484 另验禁用标题栏双击最大化，向同一 Server 所有的窗口发送 WM_NCLBUTTONDBLCLK 后仍未最大化，随后完整缩放探针退出 42。旧版私有 stageReload 消息未复用。2393–2525 中的窗口外观与调用方退出场景见 rc485、rc486 和 tests/hosted_spawn.ps1 的 rc487.log。最大化时隐藏标题栏，恢复后重新显示。无边框窗口通过绑定 F11 进出全屏，核对系统菜单位，未发送 Zig 私有 0x130。rc486 使用原 hosted.js，rc487 以同等计数脚本在 750 ms 校验期间观察窗口线程 CPU 时间增加 109.375 ms，投递 F8 后终止 reload 客户端。原窗口执行旧回调并读到共享值 2，另一窗口启动后计数 3。非法配置拒绝后仍无边框，成功重载后标题栏恢复，两个原句柄对应 reload-1 和 reload-2。未将此结果计作旧消息的 ReloadBusy 字符串断言通过。rc483 原 concurrent-input.js（SHA256 D21D358C6D124DA8F3D6D5E2BCB5C10AF6E1056FFB2E560E07927581DE044236）与原 slow-input、fast-input 验证共享状态、32 次往返、1 MiB 顺序和阻塞关窗，返回 52、51、130，保留旧关窗断言 1 的差异。原 2193–2225 行的 15 组非法参数、9 组日志与配置诊断见 rc463-432soft.jsonl、rc463-433gpu.jsonl 和修复后 rc467-win.jsonl。非法参数均返回 2、标准输出为空，现版用 Usage: termole 前缀，未知选项另写原因。客户端缺程序及 -N 配合管道已补提示。三组非法覆写返回 230，诊断按覆写序号，未区分旧版三种错误名。-D 指向文件时现版返回 2，旧 Zig 为 1，foot 1.28.0 client.c:152、267–271 走客户端失败 -36，均拒绝启动。彩色和静默日志分支保留。末段 controller 对两个无脚本窗口执行跨会话发送、读取、选区、派生和关闭，rc399-audit-linux.log、rc400.log 在两个无脚本会话与一个控制窗口下验证三份快照、管道身份、定向最大化、管道先退 37、普通窗口退 39 和两组失效 ID 拒绝。rc419–421 Windows 原 control.js（SHA-256 98DFD4F514BE56912DBBF19EDB9CF957137527FA2E7E1EFFF67877F4DF444534）连续三轮 controller-ok 且无控制脚本错误。核对普通和矩形选区、选区所有者、二进制切片、进程回调、继承环境、OSC 7 本地目录和远端回退、失效 ID 拒绝、退出码 43。原断言关闭运行中管道为 1，按已确认约定返回 130，见 tests/hosted_controller.ps1。 |
| build.zig:378 | test-shell | 通过 | hosted_io、旧 hosted-test --isolated --shell-driver | 原驱动通过管道后查找 Termole.Zig 失败。仅替换窗口类名为 TermoleCGui 后原 shell-pipe.js、退出 42、无额外控制台与关闭断言通过 |
| build.zig:392 | test-tui | 通过（原入口 10 项） | 原 tests/tui.ps1、windows_mouse_wire | 当前 Windows C 版通过未修改的原脚本全部十项，包括托管、CMD 和 PowerShell（build/history/tui-hosted-release.log）。 |
| build.zig:398 | test-tui-paste | 原等待 180 ms 时 CMD 预览差异为 0，等待 1300 ms 后通过 | tests/shell-paste.ps1 -Scripted（子视图命中、物理坐标、PS5 模块隔离） | 通过（180 ms），含无效脚本回退、错误拒绝、长文本与翻页 |
| build.zig:399 | test-shell-paste | 通过（隔离 PS5 模块目录后） | tests/shell-paste.ps1 | 通过，翻页 105 个采样点变化 |
| build.zig:437 | test-script | 通过 | script.zig 的 44 条映射 | 原入口过滤 script.test.。对照双端 stream-final-full 的 JUnit，15 个对应 CTest 均有通过记录，含 QuickJS 模块、回调、热重载和 HTTP。 |
| build.zig:439 | test-render | 通过 | 下列 40 项渲染用例 | Windows 联合闪烁通过，局部提交已验，透明度差异见 5733 |
| build.zig:449 | test-clipboard | 通过（沙箱本地执行原探针） | windows_private_clipboard、windows_osc52、windows_osc52_dialog | 通过，禁用重定向的独立沙箱内原生窗口站及延迟渲染（station-ctest.xml） |
| build.zig:450 | test-input | 通过 | 下列 65 项输入用例 | 原版及现版私有剪贴板已在禁用重定向的 Windows Sandbox 通过，脚本接口差异见逐项结果 |
| build.zig:461 | test-notification | 普通用户目录原程序与探针通过，低完整性工作区失败 | Windows tray_update、windows_reload、原 hosted-test --tray-probe | 普通用户目录打包版通过，低完整性工作区失败 |
| build.zig:567 | test-pipe-reload | 通过 | process_reload、process_reload_shell、hosted_io | Windows 复用旧版双 PowerShell 命令，校验原始输入和 CMD 退出 43。Linux 用二进制回显进程和 /bin/sh。双端含托管跨两次重载 |

## v0.2.9 源码用例

包含 main.zig 的匿名导入测试。具名测试单独计数。

| 位置 | 用例 | 原版 | 新版测试 | 新版 |
|---|---|---|---|---|
| src/bindings.zig:453 | XKB quote and function bank names share binding identities | 通过 | config、control_keys | 两端验证引号别名、L1 至 L10、R1 至 R4、非法键及重复绑定，Windows 注入 F24 |
| src/bindings.zig:472 | OEM aliases normalize shift and keypad keys have separate binding identities | 通过 | config、control_keys、x11_target_clipboard | 两端按键别名、小键盘身份及别名冲突通过。config_test.c 的搜索绑定验证 Control+ISO_Left_Tab 映射及 Shift+Control+Tab 重复拒绝 |
| src/bitmap_filter.zig:132 | offscreen Direct2D bitmap filters preserve alpha and distinguish area from nearest | 通过 | bitmap | 2×2 到 1×1，十种滤镜逐一验证最近邻与面积采样的 alpha 和红色通道 |
| src/config.zig:345 | padding syntax | 通过 | config | 双端 8x6 和 8 个非法输入通过，失败不修改旧边距。四边、居中模式及越界检查通过 |
| src/config.zig:497 | login shell defaults off and accepts only booleans | 通过 | config、login_shell | 默认关闭、布尔值开启、拒绝字符串和整数通过 |
| src/config.zig:668 | native frame colors and caption double click | 通过 | config_include、software、windows_caption、windows_custom_caption | config_include、windows_maximized、windows_caption 已测原生颜色转换、类型拒绝及双击开关。windows_hidden、windows_undecorated、x11_window_manager 已验装饰模式与还原。software 已验边框宽度和非法值。config_include、gdi_render 和 windows_custom_caption 已验尺寸、字体与按钮。原生 DWM 颜色回读不可用 |
| src/config.zig:781 | app-id uses the Windows UTF-16 limit | 通过 | config、config_cli_app_id、config_cli_invalid_id、windows_reload、x11_reload_window | 64 个补充平面字符通过，再加一个 ASCII 字符拒绝。验证默认空值、类型、控制字符、截断 UTF-8、窗口属性重载与清除。 |
| src/config.zig:869 | light and dark settings are independent and legacy colors configure dark | 通过 | config | 双端通过 |
| src/config.zig:897 | TOML data survives parser cleanup and invalid settings are rejected | 通过 | config | 双端 BOM、解析器释放后数据、八字体上限和无效设置回滚通过 |
| src/config.zig:1361 | text bindings decode literal UTF-8 and arbitrary bytes before validating shortcuts | 通过 | config、windows_reload、x11_target_primary | 双端解码、冲突和删除通过，ConPTY 读回中文、NUL、ESC [ A，Linux 另验 FF |
| src/config.zig:1384 | named regex bindings resolve after the tables have loaded | 通过 | regex_config | 先绑定后声明、缺少命令、未知规则、Alt+左键和清除绑定 |
| src/config.zig:1403 | environment preserves empty values, embedded equals and explicit TERM | 通过 | config、child_directory | 空值、中文等号、TERM、非法键和值及子进程覆盖顺序双端通过 |
| src/config.zig:1415 | URL shortcuts and search overrides are independent of normal keys | 通过 | config、links | 双端通过独立覆盖、保留默认值和冲突检测 |
| src/config.zig:1431 | search shortcuts are scoped and validate after overrides | 通过 | config | 双端通过模式隔离、禁用与冲突检测，覆盖普通动作 maximize 与搜索快捷键共用按键 |
| src/config.zig:1444 | mouse keys and pipe commands stay independent of keyboard bindings | 通过 | config、config_include、windows_reload、x11_wheel_reload | 键鼠命令隔离、非法键盘动作、脚本和 CLI 覆盖及真实窗口侧键分派通过 |
| src/config.zig:1461 | cursor and jump color pairs are scoped to the active theme | 通过 | config、control_keys、x11_wheel_reload | 搜索框配色用于码点输入，跳转标签主题解析、离屏及两端窗口像素通过 |
| src/config.zig:1479 | zoom adjustment units and validation are shared by configuration setters | 通过 | config、window.js | TOML 和 QuickJS 步长单位、非法输入和回滚通过 |
| src/config.zig:1492 | render workers default to automatic and accept nonnegative integers | 通过 | config、software | 默认自动、0/4/UINT32_MAX、越界、负数、小数和布尔值，另验 damage-whole-window |
| src/config.zig:1506 | interactive resizing accepts only integer delays and boolean switches | 通过 | config、windows_grid_resize、x11_padding | 严格类型、零延迟和延迟提交 |
| src/config.zig:1520 | mouse defaults and strict boolean settings | 通过 | config、windows_reload、x11_wheel_reload | 两个鼠标选项默认值与严格布尔通过，Xvfb 指针图像和 Windows 模拟指针通过，双端 config 覆盖触摸延迟默认 400、零、上限和非法值 |
| src/config.zig:1535 | OSC 52 requires explicit permissions | 通过 | config | 双端配置解析通过 |
| src/config.zig:1544 | selection targets and Shift Insert respect explicit bindings | 通过 | config、control_keys、x11_target_* | 默认主选区、非法目标、显式改绑与禁用后 PTY 收到 Shift+Insert 通过 |
| src/config.zig:1560 | word separators retain whitespace with empty or Unicode punctuation | 通过 | config、reflow、windows_reload、x11_selection | 空串、Unicode、类型错误与窗口选词通过 |
| src/config.zig:1572 | history indicator validates position, single line text and color pair | 通过 | config | 双端通过 |
| src/config.zig:1585 | history capacity accepts only unsigned whole line counts | 通过 | config | 双端通过 |
| src/config.zig:1596 | include limits apply across siblings but repeated imports are not cycles | 通过 | config_include | 同一文件两次加载生效，根加 127 个同级导入成功，再加一个失败。16 层成功，17 层拒绝，后续独立加载正常 |
| src/config.zig:1622 | nested TOML imports merge in order before local settings, scripts and CLI | 通过 | config_include | 嵌套和同级导入、局部颜色、脚本重载和错误回滚、700×500 像素被 CLI 44×12 字符覆盖、循环导入后保持原值及恢复。核对环境变量完整有序列表 |
| src/config.zig:1663 | bindings validate after script overrides and preserve active keys on failed reload | 通过 | config | 剪贴板 TOML 与脚本交换、失败保留、主题和重载冲突通过，文本绑定跨表冲突及脚本解除冲突通过，已验证 maximize 和 minimize 绑定 |
| src/config.zig:1700 | initial dimensions reject ambiguous or malformed sizes and permit layered overrides | 通过 | config、windows_client_size、x11_client_size | 尺寸格式、同文件冲突、脚本和 CLI 覆盖及 PTY 初始网格，config 核对启动模式、无效值和重绑，windows_fullscreen、windows_maximized、x11_fullscreen、x11_maximized 验证模式或请求，x11_window_manager 验证 Fluxbox 实际切换、还原和 PTY 尺寸 |
| src/config.zig:1720 | working directory resolves after TOML, JavaScript and CLI overrides | 通过 | config_include、child_directory、invalid_directory | 双端覆盖优先级、Unicode 目录及普通文件拒绝通过 |
| src/config.zig:1748 | offscreen Direct2D fontfeatures validate tags, values and reload differences | 通过 | config | 双端标签、覆盖、16 项限制、重读差异和非法值保持原配置通过 |
| src/config.zig:1778 | font pixel units survive family replacement and trigger remeasurement | 通过 | config | 替换字体保留单位，dpi-aware 严格布尔，TOML 与 JS 验证粗体变体 18.5px、无效设置回滚。 |
| src/config.zig:1796 | font geometry accepts signed points and pixels and rejects invalid lengths | 通过 | software | 四边距、七项字体长度、负偏移、单位换算及十种非法设置保留旧值 |
| src/config.zig:1829 | bell options and notification focus policy validate before replacement | 通过 | config | 双端通过，默认值、响铃选项、通知焦点策略、闪屏颜色与透明度、错误配置回滚 |
| src/config.zig:1860 | URL labels launch template validates before replacing active settings | 通过 | config、control_keys、x11_wheel_reload | 双端非法模板回滚、UTF-16 长度和确认后启动通过 |
| src/config.zig:1872 | URL labels validate BMP characters, underline policy and color | 通过 | links | 字符集、失败保留原值、config 策略与颜色、software 像素已测，config 双端拒绝缺捕获、未知字符类、非法排序元素和等价类范围 |
| src/config.zig:1896 | cursor defaults and blink settings are validated before reload | 通过 | config、software、x11_wheel_reload | 双端配置和单位通过，QuickJS 覆盖在 Linux 实测 |
| src/config.zig:1919 | render delays allow disabling either bound and validate the merged pair | 通过 | config、config_include | 上下界、分数、负数、合并后相等拒绝、失败保留旧配置、任一端为零关闭 |
| src/config.zig:1937 | theme opacity checks bounds and keeps flash alpha separate | 通过 | config、config_include、software | 通过。深色 0.25 matching + blur，浅色 0 all，闪屏默认 0.5。拒绝错误类型、未知模式、越界、NaN、Inf，检查回滚与跨主题覆盖。 |
| src/config.zig:1955 | frame timer rejects unrecognized sinks | 通过 | software、gdi_render、ft_font、hosted_io | 四种模式、拒绝 stdout 和布尔值、右上角文字与底色、日志隔离和关闭后恢复局部绘制 |
| src/config.zig:1963 | offscreen Direct2D bitmap scaling filter configuration | 通过 | config | 默认 lanczos3，十一种名称和错误类型、未知名称 |
| src/config.zig:1976 | offscreen Direct2D surface depth configuration | 通过 | config | auto、8-bit、10-bit、16-bit 均通过，拒绝 12-bit 和数值 8 |
| src/config.zig:1988 | sixel palette and decoder toggle validate independently | 通过 | config | 开关和 sixel15 独立，拒绝整数开关、越界及缺失色号，分主题保留显式黑色 |
| src/config.zig:1999 | grapheme and overflow toggles default on and require boolean values | 通过 | config | 字素开关、宽度方法和 overflowing-glyphs 布尔值及错误类型通过 |
| src/config.zig:2018 | box drawing options support font fallback, patterned shades and fractional strokes | 通过 | software、config、gdi_render、ft_font | 字体切换、0.08 线宽系数、点阵、非法类型和负数、混色布尔值。Arial 与 DejaVu Sans 实测等宽警告及关闭选项 |
| src/config.zig:2034 | bold and dim intensity settings follow theme boundaries | 通过 | config、software | 双端通过 |
| src/config.zig:2047 | color aliases and numeric palette slots share validation | 通过 | config | 通过 |
| src/config.zig:2062 | pipe action owns the command and requires a valid binding | 通过 | config、config_include、windows_reload、x11_wheel_reload | 两端通过，含嵌套方括号、空命令、缺失按键、数组目标替换与第二条命令分派 |
| src/conpty.zig:146 | embedded console pair loads without the install directory | 通过 | windows_pty_contract | 通过。仅复制测试程序到空目录并隔离 LOCALAPPDATA，释放 conpty.dll 和 OpenConsole.exe，确认创建、调整、关闭均使用内嵌实现，子进程输出和退出正常。 |
| src/main.zig:12 | 匿名导入测试 | 通过 | server_ready、windows_regex、x11_regex、regex_config、regex、command_script | 原测试仅导入 server、window、config、regex、script，两端全量构建和测试均覆盖这五个模块。各模块的具体行为另计 |
| src/mouse_bindings.zig:131 | mouse defaults, overrides, counts and conflict handling | 通过 | config | 默认绑定、连击回退、保留修饰键、别名与冲突拒绝通过 |
| src/notify.zig:61 | notification IDs, actions, oversized records and incomplete final lines | 通过 | notice_command、notice_helper | 双端分块、溢出、超长行、无换行结尾和动作回传通过 |
| src/notify.zig:75 | notification templates reject executable interpolation and keep metadata literal | 通过 | notice_command、notice_helper | 双端拒绝程序名插值、元数据原样传参和关闭命令通过，助手读取 PNG 并验证关闭后文件已删除 |
| src/regex.zig:475 | URL labels choose longest alternatives without inventing end anchors | 通过 | regex | Windows、Linux 已验最长分支、行末锚点、转义美元、代理对、边界与前瞻 |
| src/regex.zig:497 | URL labels avoid repartitioning nested character runs on rejected suffixes | 通过 | regex | Windows、Linux 已验嵌套字符运行的拒绝后缀及三种禁止改写的模式 |
| src/regex.zig:514 | GNU ERE backreferences require participating closed groups | 通过 | regex | Windows、Linux 已验已闭合且参与的反向引用、分支可见性、数字转义及非法引用 |
| src/regex.zig:553 | POSIX single character collating elements and equivalence classes are literals | 通过 | regex | Windows、Linux 已验单码点排序元素、等价类、范围与非法组合 |
| src/regex.zig:582 | foot restarts anchored POSIX matches after the whole match, keeping UTF-16 capture offsets | 通过 | regex | Windows、Linux 已验连续锚定匹配重启、UTF-16 绝对位置和扩展断言 |
| src/regex.zig:598 | POSIX dot includes line separators but QuickJS extensions keep their own flags | 通过 | regex | Windows、Linux 已验换行和 Unicode 分隔符的点号语义、扩展模式对照 |
| src/regex.zig:612 | POSIX literal closing brackets and escaped punctuation coexist with Unicode escapes and intervals | 通过 | regex | Windows、Linux 已验字面闭括号、转义标点、Unicode 属性和非法区间 |
| src/regex.zig:635 | glibc ERE capture one on tied whole matches | 通过 | regex | Windows、Linux 已验同长匹配的首捕获位置、空捕获及整段游标 |
| src/regex.zig:722 | POSIX repetitions maximize the whole match before returning capture one | 通过 | regex | Windows、Linux 已验重复和可空分组的最长整段、首捕获及游标 |
| src/regex.zig:750 | ERE intervals with an omitted lower bound and escaped literal braces | 通过 | regex | Windows、Linux 已验缺省下界、连续命中、字面花括号和非法上界 |
| src/regex.zig:765 | POSIX independent greedy runs avoid suffix probes | 通过 | regex | Windows、Linux 已验独立贪婪段不探测后缀，连续三次匹配位置 |
| src/regex.zig:774 | POSIX named classes and leftmost longest alternation | 通过 | regex | Windows、Linux 已验Unicode 命名类、左端最长、未知类拒绝 |
| src/regex.zig:784 | named classes in negated and mixed sets, escaped literals and Unicode | 通过 | regex | Windows、Linux 已验混合与否定集合、字面右括号和转义命名类 |
| src/regex.zig:807 | Unicode capture offsets, missing groups and empty matches | 通过 | regex | Windows、Linux 已验缺失捕获、空匹配跳过代理对及两次捕获绝对位置 |
| src/regex.zig:819 | launcher keeps match in one Windows argument | 通过 | config、control_keys | 通用参数展开、Windows 命令行反解和双端子进程单参数通过，命名规则另验 |
| src/script.zig:1825 | script diagnostics preserve Unicode and avoid invoking accessors or retaining stale messages | 通过 | script_diagnostics、timer_script | 控制符替换、UTF-8 边界、拒绝 getter、连续回调清空旧消息和单条诊断通过 |
| src/script.zig:1842 | script write paths count UTF-16 units and preserve extended UNC names | 通过 | script_files | Windows 259/260 单元、代理对、UNC 和扩展名称、超长路径拒绝均通过，UNC 只测转换 |
| src/script.zig:1864 | trusted scripts replace files in long entry-relative directories | 通过 | script_files | 两端 13 级子目录、回调替换与临时文件清理通过，Windows 锁定替换失败保留原文 |
| src/script.zig:1920 | trusted files resolve against the entry across callbacks and preserve binary views | 通过 | script_files | 两端脚本环境、二进制子视图、大小限制、非法输入、回调读取及 7 字节含 NUL 文本通过。Windows 包复用旧 JS 启动段 |
| src/script.zig:1957 | QuickJS evaluates modules in isolated contexts and rejects invalid updates | 通过 | shared_script | 双端独立全局对象、语法错误、无效配置回滚通过 |
| src/script.zig:1980 | shared plugin data survives realm disposal, rejects failed candidates and resets | 通过 | shared_script、windows_script_timer、x11_script_timer | 双端 JSON 快照、上下文释放、失败候选及重载清空通过。session_script、hosted_io 另验 Server 跨窗口读写、写入者退出、单窗口按最后写入者清理和进程重载清空 |
| src/script.zig:2025 | app id and notification templates outlive repeated callback arena replacements | 通过 | session_script | 双端三轮回调配置独立副本通过 |
| src/script.zig:2065 | include arrays share ordering and rollback across script callbacks and CLI overrides | 通过 | config_include | 两端脚本顺序、四类无效数组回滚、环境变量和滚动倍率保持、命令行反序覆盖通过 |
| src/script.zig:2105 | multi-target regex bindings validate every rule and replace atomically | 通过 | regex_config | 多目标回调引用缺失规则保留原设置，重复按键和鼠标拒绝，none 清空 |
| src/script.zig:2133 | caught invalid regex edits leave no partial rule in a callback | 通过 | regex_config | 回调捕获非法规则、错误替换和未知键后原规则唯一，标题更新成功 |
| src/script.zig:2158 | unrelated callback edits survive removal of the session startup directory | 通过 | config_include | 删除启动目录后更新标题、拒绝失效目录及切换有效目录通过 |
| src/script.zig:2198 | caption font survives script callback arena replacement | 通过 | config_include | QuickJS 回调修改高度为 31，后续回调和关闭脚本后仍保留内联字体列表及字重，两端通过 |
| src/script.zig:2218 | HTTP script callback receives binary error response and cancellation removes handler | 通过 | http_script | 双端回环 404、二进制正文、无片段查询、取消及任务类型隔离 |
| src/script.zig:2222 | HTTP transport failure wakes the pending callback with no partial body | 通过 | http_script | 双端非法状态行、截断及超限返回错误，状态 0、空正文 |
| src/script.zig:2226 | HTTP worker completes independently after script replacement | 通过 | http_script | 重载回调生效后关闭服务端发送方向，Windows 等待旧完成事件，Linux 验证连接关闭 |
| src/script.zig:2230 | failed script evaluation and validation preserve a pending HTTP callback and live shortcut | 通过 | http_script | 双端拒绝求值失败和快捷键冲突的候选，旧 F7 连续计数、原请求完成 |
| src/script.zig:2365 | external callbacks collect binary streams independently and respect cancellation | 通过 | process_script | 双端验证环境覆盖、独立 192 KiB 二进制流、退出 37、定时器和取消 |
| src/script.zig:2419 | external stdin snapshots typed views and drains stderr before the child reads | 通过 | process_script | 双端覆盖先写 128 KiB stderr、视图快照、字符串内嵌 NUL、空输入、非法输入和提前退出 |
| src/script.zig:2480 | discarding a script context terminates its unfinished external process | 通过 | process_script | 双端关闭脚本前核实进程存活，关闭后核实进程及后代退出 |
| src/script.zig:2507 | invalid cancellation IDs cannot alias live listeners or timers | 通过 | timer_script | 双端非法编号不误取消监听器和定时器，使用 focus 触发监听器 |
| src/script.zig:2530 | reload listeners fit as a group and see commit-time grid dimensions | 通过 | command_script、windows_reload、x11_wheel_reload | 双端通过，1024 个监听器整组入队并读取重载尺寸，窗口另测单监听器 |
| src/script.zig:2558 | event bursts preserve whole listener groups and refresh pending resize at capacity | 通过 | command_script | 双端通过，事件整组入队、队满更新尺寸及按键限流 |
| src/script.zig:2589 | named commands survive failed replacement and are local to each script context | 通过 | command_script | 双端通过，命令替换失败、注销后重建、异步结果和上下文隔离 |
| src/script.zig:2637 | script shortcuts match exact modifiers and can unregister queued repeats | 通过 | command_script | 双端通过，精确修饰键及注销后清除重复按键 |
| src/script.zig:2670 | script shortcuts reject duplicates, system keys and conflicting changes | 通过 | command_script | 双端通过，重复按键、系统保留键及配置冲突 |
| src/script.zig:2698 | script setting names reject isolated surrogates without restricting explicit byte bindings | 通过 | command_script | 双端通过，孤立代理项拒绝、显式字节和有效代理对保留 |
| src/script.zig:2719 | failed callback cannot remove a live text binding or reuse its chord | 通过 | command_script | 双端通过，回调失败保留 F7 文本并拒绝复用 |
| src/script.zig:2742 | session callbacks expose VT snapshots, selection and length-delimited UTF-8 input | 通过 | session_script、hosted_io、windows_reload、x11_wheel_reload | 双端验证会话枚举和快照自有字段、元数据变化与查询失败、文本、反向与矩形选区、二进制输入及拒收后恢复、独立窗口隔离、远端命令队列满和旧 ID 失效。rc202/203 真实托管双窗口各三轮，Windows 验证最大化，独立 Xvfb 验证 EWMH 请求及目标 |
| src/script.zig:2868 | reload requests are deferred, coalesced and discarded on callback error | 通过 | timer_script、windows_script_timer、x11_script_timer | 双端通过 |
| src/script.zig:2899 | events coalesce dimensions, isolate errors and allow cancellation while dispatching | 通过 | command_script | 双端通过，尺寸合并、异常隔离和派发中注销 |
| src/script.zig:2936 | shell events own their data until dispatch, cancellation or teardown | 通过 | session_script | 双端通过，覆盖源缓冲清空、派发中注销、缺省退出码、关闭时仍有事件排队 |
| src/script.zig:2966 | notification snapshots survive OSC replacement and are released on context teardown | 通过 | session_script | 双端通过，原缓冲覆盖、上下文隔离、声音与分类字段、待处理通知随上下文释放 |
| src/script.zig:3007 | notification click handlers receive window dimensions and can unsubscribe | 通过 | session_script | 双端通过，点击尺寸、第二个 Unicode 按钮、原型 setter 隔离、注销取消重复回调。另由 x11_notification 经独立 D-Bus 验证第二个按钮及 PTY 回报 |
| src/script.zig:3045 | event registrations and queued callbacks belong only to the originating context | 通过 | command_script | 双端通过，候选失败保留原队列，关闭后新上下文独立收取事件 |
| src/script.zig:3069 | timer cancellation, nested callbacks and atomic changes survive arena replacement | 通过 | timer_script | 双端验证取消、嵌套异步提交，以及 Shell、环境、字分隔符、指示器、字体、正则、URL、含 NUL 文本、搜索和键鼠管道绑定在更新后保留。非法数组不覆盖有效配置。 |
| src/script.zig:3134 | a queued rejection from another realm cannot invalidate a healthy window | 通过 | shared_script | 双端同一运行时另一上下文任务保留至所属上下文释放 |
| src/script.zig:3160 | a synchronous timeout discards queued jobs before they can change a peer's shared state | 通过 | timer_script | 双端超时前写入 7，排队的 99 未执行，另一上下文读到 7 |
| src/script.zig:3187 | a timed out Promise loop cannot resume on the next timer | 通过 | timer_script | 双端通过 |
| src/script.zig:3208 | handled returned promises preserve peer state and allow settings and reload | 通过 | timer_script | 双端已处理拒绝后跨上下文取值 17，设置和重载通过 |
| src/script.zig:3248 | unhandled microtask failures reject a candidate and cancel only the failed turn | 通过 | timer_script | 双端候选拒绝、失败回调取消和后续定时器通过 |
| src/script.zig:3283 | timer failures discard pending settings and failed reloads discard timers | 通过 | timer_script | 双端失败回调放弃标题与倍率，失败候选释放定时器。失败回调写入 main.term=discard 后保持 TERM=original 和原有中文环境变量，后续回调继续读取相同设置，双端各三轮通过 |
| src/script.zig:3306 | module specifiers with embedded NUL cannot load a valid path prefix | 通过 | script_diagnostics | 两种动态导入均抛 ReferenceError 且未执行有效前缀，随后正常导入通过。静态导入返回 230 和原诊断 |
| src/script.zig:3333 | module URLs round trip and reject malformed paths before file access | 通过 | module_imports | 双端 URL 编解码、非法转义和 UTF-8 拒绝通过，Windows 另测驱动器、UNC 与扩展路径，不访问网络 |
| src/script.zig:3348 | local imports resolve from each module and refresh on reload | 通过 | module_imports | 嵌套导入、import.meta、路径别名、资源、三类失败后重新加载及旧上下文保持通过。Windows 包另测原始入口脚本 |
| src/server.zig:166 | client environment validates the full Windows block before decoding | 通过 | terminal_environment、hosted_io | 六组非法块均拒绝，空块接受，ConPTY 子进程按大小写不敏感名称读取中文含等号值、空值和盘符变量。当前协议从分隔字段确定范围，未复用 Zig 线格式 |
| src/session.zig:322 | login command resolves the image before prefixing only argv zero | 通过 | login_shell | 双端真实子进程逐字检查登录程序名、中文、空参数、引号与尾反斜杠，管道例外和错误命令通过。Windows 另测带和不带扩展名的命令，Linux 另测 SHELL |
| src/session.zig:552 | a broken input pipe rejects further sends and still joins | 通过 | windows_log_pipe | Windows 输入模式关闭读端后第一次入队，等写线程报告断管，再次发送失败并回收线程 |
| src/session.zig:565 | diagnostic shutdown preserves a stream while its reader keeps making progress | 通过 | windows_log_pipe | 4096 字节管道，每 40 ms 读一次，关闭期间逐字节核对 12 块，另测五次 70001 字节环形回绕 |
| src/session.zig:599 | diagnostic writer drains complete records in order and bounds a stalled pipe | 通过 | windows_log_pipe | app_log 两条记录顺序一致，256 KiB 在途拒收后续记录，队列和日志入口均验停读取消与退出，另测断管后拒收 |
| src/session.zig:625 | input writer owns bytes, preserves order and cancels a stalled pipe | 通过 | windows_log_pipe、windows_queued_input | 二进制快照、空写、FIFO、16 MiB 在途满队列、读一字节后停读并在一秒内取消，独立窗口另经 ConPTY 验证键盘顺序及退出后拒收 |
| src/session.zig:685 | ConPTY passes OSC 52 primary selection data to the VT queue | 通过 | session_contract | Windows ConPTY 和 Linux PTY 通过 |
| src/session.zig:703 | ConPTY preserves OSC 52 target order and query terminators | 通过 | session_contract | Windows ConPTY 和 Linux PTY 通过 |
| src/session.zig:747 | ConPTY initial focus report precedes DEC 1042 and BEL in the same session | 通过 | vt_adapter、control_keys | 内嵌版 windows_pty_contract 用原四组 cmd 输入逐字节比较首条 DA ?62;4;22;28c、初始焦点及 1042 应答，另核对 BEL。rc5-win.log 第 173 项通过 |
| src/session.zig:768 | terminal identity is isolated from the outer console | 通过 | terminal_environment、pipe_job | 两端检查外层标识清理、TERM 保留、PWD、真彩色和重定向继承 |
| src/session.zig:785 | concurrent sessions receive independent inherited Unicode environments | 通过 | terminal_environment | 两端独立 PTY 子进程核对中文、等号、空值、当前目录和宿主环境，Windows 另测大小写覆盖和 SystemRoot |
| src/session.zig:834 | interactive ConPTY input, output and process status | 通过 | windows_interactive_conpty | 通过。C ABI 用运行中且退出码暂不可用对应 wait(0) 超时。CMD 80×24 拒绝 0×10，等待 number: 后调至 81×24，送入 123 和 CR，5 秒内退出 37，退出后仍有 56088 和 stderr diagnostic。 |
| src/session.zig:858 | invalid and missing commands | 通过 | pty_contract、windows_pty_contract、windows_launch_retry、posix_pty_c | 通过。两端在启动前拒绝程序、参数、目录及环境项中的内嵌 NUL，Windows 另覆盖原始命令行和重定向路径。缺失程序启动失败，Windows 区分 INVALID_ARGUMENT 和 NOT_FOUND。 |
| src/session.zig:883 | pipe streams preserve binary output before EOF and separate diagnostics | 通过 | pipe_stream | Windows、Linux 真实窗口，逐字节二进制输出、终端快照、诊断分流、EOF 尾字节与退出码 23 |
| src/session.zig:959 | failed Terminal and Pipe launches release readers and preserve caller streams | 通过 | windows_launch_retry、posix_pty_c | 通过。同一缺失程序在普通和重定向模式下均失败。用原管道写入 42 后重试，验证退出 42 和完整回显（Windows CRLF、Linux LF）。关闭自有写端后 Windows 返回 ERROR_BROKEN_PIPE，Linux 读到 EOF 且无残留子进程。 |
| src/session.zig:985 | startup rejects either exited owner before resuming the command | 通过 | windows_pty_contract、windows_system_console、hosted_io | Windows 在 ResumeThread 前检查存活回调，拒绝后活客户端仍可启动并返回 7。真实客户端在脚本加载时断开，旧 Windows 包产生文件，新版未执行。X11 在 posix_open 前检查，旧包同样未产生文件。存活回调另用真实 caller/client 进程句柄覆盖四种退出组合与仅 client 存活对照，核对命令事件和返回码。产品托管入口仍使用连接与服务停止状态。 |
| src/session.zig:1010 | caller exit wakes owner and closing the task kills only its process tree | 通过 | hosted_io | Windows 和 Linux 的独立与托管 --pipe 均通过。独立调用方正常返回 12 后，5 秒内客户端、空闲根任务和后代全部停止，两个无关窗口继续读写并保留各自退出码。另测强制中断托管客户端。以实际进程状态验证旧 waitWithCaller 语义。 |
| src/session.zig:1044 | a completed root preserves its status and leaves no detached child | 通过 | hosted_io | Windows 通过句柄确认独立无窗口后代原本存活，根进程和客户端都返回 19，后代退出。Linux 同组后代忽略 SIGHUP 并持有终端，客户端仍返回 19，后代停止。两端原先均会阻塞。Windows 在根进程退出后清理作业，再排空终端，未要求后代等到显式 close 才停止。 |
| src/session.zig:1450 | silent external stream waits for data then drains both streams through exit | 通过 | process_stream | 静默时无结果，输入后读完独立 out/err，退出 29。Windows 另验事件未唤醒 |
| src/session.zig:1469 | stream writes wake the caller without child output and release backpressure exactly once | 通过 | process_stream | 256 KiB、空写、256 KiB 各一次通知，忙时拒绝，最终 524288 字节及退出 31 |
| src/session.zig:1493 | stream completion observed with exit is delivered once with final status | 通过 | process_stream | 等待真实退出后先发布 done 文本，再且仅一次通知写入与退出 39 |
| src/session.zig:1517 | stream rejects input after client exit even before the first poll | 通过 | process_stream | 退出 23 后首次轮询前拒绝空写与非空写 |
| src/session.zig:1526 | stream input applies backpressure and cancellation releases blocked writers | 通过 | process_stream | 超 4 MiB 拒绝、满额写阻塞、重复 EOF、后续写拒绝与取消 |
| src/session.zig:1540 | failed external launch releases a prestarted writer larger than the pipe | 通过 | pipe_job | Windows 通过，1 MiB 写入前启动失败与空命令分别报告，限时退出 |
| src/session.zig:1548 | external poll returns before a delayed reader starts its final drain | 通过 | process_drain | 新实现无读线程等待。退出 17 后宿主持有两个写端，首次非阻塞轮询即可返回最终状态与空输出 |
| src/session.zig:1589 | external exit drains buffered bytes without waiting for unrelated output writers | 通过 | process_drain | 双端宿主保留两个写端，验证退出 43、二进制尾部、空 stderr 及无 EOF 时返回 |
| src/session.zig:1625 | external exit does not wait on a stalled input reader outside the job | 通过 | process_drain | 双端宿主保留读端，交互式和普通模式核对输出、写取消、退出 41 和 WriteFailed。交互式最终通知仅一次 |
| src/session.zig:1676 | early external process exit unblocks input and retains its exit status | 通过 | process_script | 双端 1 MiB 输入未完成时退出 27 并返回 WriteFailed |
| src/session.zig:1691 | external tasks bound output and cancel descendants with the job | 通过 | process_script | 双端验证输出超限终止及脚本销毁清理进程树 |
| src/session.zig:1806 | Pipe launch failure keeps the snapshot for retry and reports receiver status | 通过 | pipe_job、process_script、config | Windows 复用原始 cmd.exe 接收脚本，Linux 检查找不到命令时 shell 返回 127。双端在空命令与缺失接收器后核对原始四字节，用同一快照重试，清空调用方缓冲后仍写入成功并返回 42。C 字符串接口无法表示内嵌 NUL。termole.run 对原始 invalid\0command 和有效程序名加 NUL 均抛 TypeError，缺失接收器抛 InternalError。三次均无回调且保留输入，重试后仅一次回调返回 42。键盘及鼠标管道配置均拒绝转义 NUL，双端 --check-config 返回 230。 |
| src/session.zig:1836 | closing Pipe cancels a blocked write while the reader remains open | 通过 | pipe_job | 1 MiB 快照，接收程序读四字节后停读 1.8 秒，写线程取消在 500 ms 内返回，退出码 9。 |
| src/sixel.zig:206 | sixel transparent layers, repeats, RGB and DEC hue | 通过 | sixel | 双端通过透明叠印、重复列、RGB 和 DEC 蓝色起点 |
| src/sixel.zig:214 | opaque fill follows register zero at allocation and shared palette changes across images | 通过 | sixel | 双端通过零号寄存器填充、跨图共享及显式黑底，失败不提交色表 |
| src/sixel.zig:224 | transparent trim respects scaled bands, overprinting and explicit line endings | 通过 | sixel | 双端通过缩放、叠印、显式行尾、空图及透明末带裁切 |
| src/sixel.zig:241 | raster attributes scale each axis independently and bound both factors | 通过 | sixel | 双端通过逐像素核对双轴缩放、倍率上限及放大后越界 |
| src/sixel.zig:260 | sixel aspect, opaque background and invalid dimensions | 通过 | sixel | 双端通过宽高比、背景、非法重复、溢出、色号钳制及非图像 DCS |
| src/user_paths.zig:27 | XDG roots are independent of the working directory and current drive | 通过 | config | 双端核对路径判定，Windows 覆盖驱动器相对路径、单斜线、UNC 和 Unicode |
| src/vt.zig:6 | growing a scrolled ConPTY grid keeps the prompt at its active row | 通过 | reflow_test | 双端通过，网格回放保留第 24 行提示符与 26 行历史 |
| src/vt.zig:23 | XTSMGRAPHICS reports and enforces per-terminal limits across read boundaries | 通过 | sixel_frame | 逐字节核对色数、图像尺寸、上限、重置、越界丢弃及禁用时无回复 |
| src/vt.zig:43 | disabling Sixel at every DCS split preserves queries and synchronized output | 通过 | sixel_frame | 逐切分点切换开关，DECRQSS、XTGETTCAP、2026 保持，半截图像丢弃 |
| src/vt.zig:71 | RIS releases Sixel storage and preserves configured colors and background | 通过 | sixel_frame | RIS 后配置调色板与背景保留，旧像素释放按共享引用验证 |
| src/vt.zig:84 | DEC 1070 defaults private and shared Sixel colors survive temporary private mode | 通过 | sixel_frame | 默认私有、切换保存还原、错误图像不提交共享色，按叠印后可见颜色核对 |
| src/vt.zig:104 | Sixel cursor accounts for scaled repeats and trailing graphical newlines | 通过 | sixel_frame | 3×2 缩放、重复、两个图形换行与回车后的光标 |
| src/vt.zig:114 | Sixel scrolling, display mode and cursor-right work across split ST | 通过 | sixel_frame | 逐字节含 ST、80/8452 保存恢复、越界滚动与最右列 |
| src/vt.zig:139 | transparent Sixel trims the final band before scrolling at the bottom margin | 通过 | sixel_frame | 透明末行裁剪与不透明图像滚动和光标差异 |
| src/vt.zig:152 | Sixel stays inside scrolling margins and returns to the last drawn row | 通过 | sixel_frame | 顶底文本、区域内滚动、显式高度与末行位置 |
| src/vt.zig:173 | Sixel snapshots across repeated cursor frames | 通过 | sixel_frame | 1024² 图像连续 128 帧按块共享，共 1048576 像素，释放后无额外引用 |
| src/vt.zig:190 | Sixel frame stays readable across writer erase, reset and terminal teardown | 通过 | sixel_frame | 右侧裁剪、并发擦除和重置，终端销毁后持有块像素及引用数，按块存储无原图步长 |
| src/vt.zig:215 | sixel follows erase cells, screen switches, scrollback and reset | 通过 | sixel_frame | 覆盖擦除、主备屏、裁剪、历史、重置和保留帧，用不可变图块身份检查未变区域 |
| src/vt.zig:271 | resize inside a Sixel string resets tabs only after the terminator | 通过 | sixel_frame | 双端核对 1 MiB 分片中途连续缩放时制表位等待重置，ST 后恢复并保留 24 像素。另验 CAN、SUB、异常转义丢弃图片并释放大缓冲 |
| src/vt.zig:287 | resize during OSC, cancellation and UTF-8 preserves subsequent control dispatch | 通过 | vt_adapter_test、sixel_frame | 双端核对通知、取消、UTF-8、应答和中断后零像素 |
| src/vt.zig:307 | sixel DCS split across reads, cancellation and disabled capture | 通过 | sixel_frame | 逐字节、打印 B 后保留 24 像素、CAN 后查询、禁用丢弃及 DA 通过 |
| src/vt.zig:323 | SGR drag switches to the next held button including side keys | 通过 | mouse | 双端通过 |
| src/vt.zig:344 | legacy mouse limits and modified releases follow the active wire format | 通过 | mouse | 双端通过 |
| src/vt.zig:373 | mouse mode queries and events agree after switching tracking and encoding | 通过 | mouse | 双端通过 |
| src/vt.zig:401 | mouse tracking switches between selection, SGR drag, wheel and motion | 通过 | mouse | 双端通过 |
| src/vt.zig:757 | Kitty disambiguation leaves unmodified keypad text to Windows | 通过 | keyboard、windows_layout | 美式与俄语键盘布局下，消歧模式交由 TranslateMessage 输出句点、逗号。完整模式按下、重复携带 46 或 44，释放不附文本，ConPTY 子进程逐字核对。 |
| src/vt.zig:777 | Kitty report-all keypad identities, locks and release events | 通过 | keyboard、control_keys、x11_keys | 双平台逐键编码通过，PTY 实测 NumLock 数字区 3 |
| src/vt.zig:794 | Super survives legacy navigation in normal and application cursor modes | 通过 | keyboard | 编码通过，模式切换另测 |
| src/vt.zig:811 | F13 through F24 use shifted legacy functions and distinct Kitty codes | 通过 | keyboard | rc361.log Windows control_keys、rc363-audit-linux.log x11_keys 经 ConPTY 与 PTY 逐字节核对 F13–24 各一次按下、一次重复、释放无输出及后续键。rc362 的 Xvfb 默认键位未能完成，rc363 在专用 Xvfb 启动窗口前映射 12 个扩展功能键。两端 keyboard 保留 Shift+F1–12 等价及 Kitty 独立按下和释放断言 |
| src/vt.zig:839 | Kitty report-all distinguishes modifier sides and tracks locks | 通过 | keyboard、control_keys、x11_keys | 双平台编码及左 Shift 事件通过 |
| src/vt.zig:857 | Kitty system keys report press repeat release and restore Windows handling | 通过 | keyboard、windows_system_keys | 十个系统键在 Kitty 11 下经 ConPTY 核对 Ctrl 修饰的按下、重复、释放，弹栈后窗口过滤器放行且无额外字节。另在沙盒前台对照七个媒体键的原生窗口消息。 |
| src/vt.zig:886 | Kitty associated text excludes shortcuts and releases but preserves shifted alternates | 通过 | keyboard、control_keys、x11_keys | 双平台编码通过，PTY 核验 Ctrl+B 与 Shift+B |
| src/vt.zig:901 | Kitty alternate keys distinguish active and base layouts | 通过 | keyboard、x11_layout、windows_layout | 双平台编码含补充平面字符。Xvfb 和 Windows Sandbox 实测俄语 ф、Ф 对应美式 a 基础键位，切回美式后 PTY 收到 a。 |
| src/vt.zig:914 | Kitty printable events and reset before navigation | 通过 | keyboard、control_keys、x11_keys、terminal_modes | 编码及双端 PTY 退出后上箭头通过，双层出栈另测 |
| src/vt.zig:932 | keyboard follows cursor mode and modifiers without intercepting text | 通过 | keyboard、control_keys、x11_keys | 两端 PTY 核对应用模式 Home、End、上箭头重复、Ctrl+Alt+Shift+小键盘除号重复，释放除号、上箭头及 F12 无额外字节。Windows 另核对退出应用模式后上箭头恢复 CSI。 |
| src/vt.zig:5598 | long OSC 8 preserves groups across wrapping and rectangle edits without sharing terminals | 通过 | terminal_modes | 3000 字节 ID 与长 URI 经换行和 DECCARA 保留，双会话隔离，超过 1 Mi 码点后终止旧链接并可重试。直接存储，无 Zig 内部名称表 |
| src/vt.zig:5630 | OSC 8 growth failure preserves the buffered prefix and allows retry | 通过 | osc_storage | 双端单字节输入触发链接扩容分配失败，返回内存错误后重试该字节，逐字核对完整 URI |
| src/vt.zig:5647 | OSC 8 accepts over 2048 unique fields totaling over 8 MiB and clears on RIS | 通过 | rectangle | 双端保留 2049 个 4 KiB 路径链接，逐格核对历史与当前链接，RIS 后弱引用全部失效。当前实现按单元格持有，不维护旧版名称表 |
| src/vt.zig:5667 | OSC 8 grows beyond the inline and former 16 KiB limits and frees cancelled packets | 通过 | rectangle | 两端 36 组各按 997 字节分片，BEL、ST 和 CAN 后立即核对缓冲容量恢复到空串，再验链接内容与取消后恢复。Linux ASan/UBSan 含泄漏检测三轮通过 |
| src/vt.zig:5703 | OSC 8 counts UTF-8 bytes across split writes and resumes within the same write | 通过 | rectangle | 双端逐字节 UTF-8 通过 |
| src/vt.zig:5724 | OSC 8 explicit ID and URI survive styled and long links | 通过 | rectangle | 双端通过 |
| src/vt.zig:5747 | links use OSC 8 targets, include wide tails and end with the closing marker | 通过 | rectangle | 双端核心宽尾和结束标记通过，links 验证重复 ID 宽尾，X11 窗口命中 OSC 8 |
| src/vt.zig:5765 | plain link hit testing follows compressed and expanded OSC 66 spans | 通过 | sized_text | 双端逐格验证压缩、扩展、软换行、标点及混入中文 |
| src/vt.zig:5784 | plain link copy recognizes schemes and balanced delimiters across soft wraps | 通过 | links、x11_wheel_reload | 双端 15 种协议和成对符号，Linux 复制两种目标，Windows control_keys 右击普通地址 |
| src/vt.zig:5817 | plain links cannot borrow visible text from an OSC 8 target | 通过 | links | 双端验证排除伪前缀、显式和普通地址列范围，link_pick 以 9×17 像素网格在 (0,0)、(1,1)、(7,1) 三处分别未命中、命中 real 和 ok |
| src/vt.zig:5829 | plain links join soft wraps only and trim unbalanced punctuation | 通过 | links | 双端验证软硬换行、括号范围、混合字符、非法目标和逐格命中 |
| src/vt.zig:5845 | grid applies foot and foot-direct terminfo setaf and setab sequences | 通过 | software | 逐个切分位置核对索引 123 与直彩 123456 的前景和背景 |
| src/vt.zig:5864 | grid preserves truecolor, inverse, wide cells and combining marks | 通过 | sized_text | 双端通过样式、真彩色、反色像素、宽字尾格及重音原文 |
| src/vt.zig:5884 | SGR blink follows viewport, reset and concealment | 通过 | reflow、software、x11_wheel_reload | 双端回归通过，X11 像素通过 |
| src/vt.zig:5913 | faint and bold use live RGB matches and re-render existing cells | 通过 | software | 同帧重绘八个单元格，覆盖反色、真彩匹配、OSC 4 动态调色板和 OSC 104 重置 |
| src/vt.zig:5945 | selection reveals only the concealed glyphs it copies | 通过 | software、sized_text | 双端验证隐藏文字矩形复制、宽尾和五列组合的显示、下划线、上划线及清除 |
| src/vt.zig:5976 | rectangular selection preserves intensity across all columns of an OSC 66 glyph | 通过 | sized_text | 双端逐格选中五列组合，检查两行强度 60/187、选区背景和相邻格 |
| src/vt.zig:6001 | decorations span wide and explicitly sized glyphs before and after selection | 通过 | sized_text | 双端像素验证宽字、Emoji 和四列组合的波浪线颜色、删除线、上划线及选中背景 |
| src/vt.zig:6025 | SGR decoration styles, palette references, resets and concealment | 通过 | reflow、software、x11_wheel_reload | 双端核心和像素通过，X11 动态改色通过 |
| src/vt.zig:6047 | OSC 11 alpha is local, preserves RGB queries and resets on plain colors | 通过 | terminal_modes | RGB、透明度解析和复位通过，x11_opacity 另验匹配背景半透明、OSC 11 设零及 OSC 111 恢复。Windows 沙盒另验最终桌面合成（rc13-anchor） |
| src/vt.zig:6093 | palette stack restores indexed and dynamic colors | 通过 | terminal_modes | 双端通过 |
| src/vt.zig:6102 | palette pop after reload restores the snapshot without replacing new theme defaults | 通过 | terminal_modes | 双端 RGB 和默认透明度快照通过，failed_transfer 从 TOML 读取 0.75，恢复后 OSC 111 回到新默认值 |
| src/vt.zig:6126 | indexed palette stack fills gaps, overwrites in place, bounds slots and isolates sessions | 通过 | terminal_modes | 128 槽、补位、覆盖、会话隔离和复位通过，索引 3 恢复显式 25%，索引 2 重新使用默认值 |
| src/vt.zig:6155 | selection OSC overrides survive default changes and reset independently | 通过 | terminal_modes | 双端默认颜色、应用覆盖及单项复位通过 |
| src/vt.zig:6179 | all 256 palette queries fit before the next window dispatch | 通过 | terminal_modes、windows_reload、x11_wheel_reload | 双端真实 PTY 连续 256 项应答通过 |
| src/vt.zig:6197 | OSC color queries return current RGB values | 通过 | terminal_modes、windows_reload、x11_wheel_reload | 双端逐字节检查调色板 5/255、前背景色、光标复位及回退，四条非法应答输入无回送。现版自行生成应答，无旧引擎回调注入接口 |
| src/vt.zig:6216 | palette reload recolors existing cells and preserves OSC overrides until reset | 通过 | windows_reload、x11_wheel_reload | 双端重载，X11 应用改色跨主题保留与复位通过 |
| src/vt.zig:6251 | clearing theme colors restores the original default foreground and background | 通过 | software | 双端复用原帧切换前背景色再恢复，完整像素缓冲一致 |
| src/vt.zig:6272 | grid preserves explicit matching background even on erased cells | 通过 | software | 双端检查显式背景与默认同色，EL 后至行尾保留显式背景，换色不变 |
| src/vt.zig:6288 | fragmented emoji selectors and skin tone ZWJ sequences retain their cell boundaries | 通过 | vt_adapter、x11_keys、sized_text | 双端通过逐字节输入及各簇原文、起始列与宽度 |
| src/vt.zig:6305 | grid retains a split joined emoji in one wide glyph | 通过 | vt_adapter、terminal_modes、sized_text | 双端通过逐字节连字、宽尾定位、DEC 2027、默认值及复位 |
| src/vt.zig:6334 | tab movement stops at the last configured stop in either direction | 通过 | terminal_modes | 双端通过自定义制表位、HT 和双向移动、重置、跨 CSI 与 ESC 调整大小 |
| src/vt.zig:6363 | foot 1.28 control characters, charsets, cursor motion and editing across input boundaries | 通过 | terminal_modes | 双端通过 39 组整段和逐字节的可见文本及光标位置 |
| src/vt.zig:6433 | ED 3 clears history without erasing visible rows or moving the cursor | 通过 | reflow | 双端整包及拆分通过 |
| src/vt.zig:6453 | primary DA reflects rectangular editing, graphics and clipboard copy permissions | 通过 | sixel_frame、vt_adapter、windows_pty_contract | Sixel 两种状态与 OSC 52 四策略的 DA，CSI c 与 CSI 0 c 逐字节，另测默认整包及 ConPTY |
| src/vt.zig:6476 | device status and cursor position follow origin and margins | 通过 | terminal_modes | 通过 |
| src/vt.zig:6485 | size replies are ordered, bounded and follow the committed grid | 通过 | vt_adapter、session_contract、x11_keys | 双端尺寸、顺序、重复上报和按图形开关声明 Sixel 通过。分片 1100 次 CSI 16 t 时，测试接收端在第 1024 条完整应答填满 8192 字节，清空后可接收新应答。现版真实会话没有 Zig 的 8192 字节告警缓冲截断，两端 PTY 子进程收到全部 1100 条及末尾网格报告，共 8810 字节。 |
| src/vt.zig:6521 | rectangle edits preserve pending wrap, edited edge style and saved cursor | 通过 | rectangle | 双端边缘字符、样式及保存光标通过 |
| src/vt.zig:6543 | pending wrap uses the edited edge across all rectangle operations | 通过 | rectangle | 双端逐格、光标和软换行文本通过 |
| src/vt.zig:6560 | rectangle outside a linked edge preserves the original OSC 8 target | 通过 | rectangle | 双端通过 |
| src/vt.zig:6569 | rectangle attribute edits preserve adjacent OSC 8 ids with the same URI | 通过 | rectangle | 双端通过 |
| src/vt.zig:6582 | rectangle attributes preserve links, protection and wrap across pen changes | 通过 | rectangle | 双端通过 |
| src/vt.zig:6599 | oversized unrelated OSC cannot disable rectangle editing | 通过 | rectangle | 双端通过 |
| src/vt.zig:6609 | DECCRA isolates copied text from active OSC 8 and DECSCA pens | 通过 | rectangle | 双端通过 |
| src/vt.zig:6628 | DECCRA copies overlapping rows and clips wide glyphs without changing cursor style | 通过 | rectangle | 双端通过 |
| src/vt.zig:6645 | DECCRA horizontal overlap, clipped target and unsupported page | 通过 | rectangle | 双端通过 |
| src/vt.zig:6654 | DECCARA and DECRARA style unwritten cells without overwriting wide halves | 通过 | rectangle | 双端通过 |
| src/vt.zig:6669 | DECCARA and DECRARA change only requested attributes within bounds | 通过 | rectangle | 双端核心样式通过 |
| src/vt.zig:6685 | DECFRA and DECERA cross read boundaries and preserve cursor and saved position | 通过 | rectangle | 双端通过 |
| src/vt.zig:6697 | rectangles respect origin margins, insertion, invalid requests and Sixel clipping | 通过 | rectangle、sixel_frame | 双端文本、边距、非法参数通过，Sixel 逐格验证矩形擦除、填充及整屏清除 |
| src/vt.zig:6716 | DEC 737769 IME mode survives split parameters, save and restore and resets on RIS | 通过 | vt_adapter | 模式与应答通过。windows_ime 实测 HIMC 解绑与原上下文恢复，rc16-xime 实测 X11 XIC 重置和焦点变化，均覆盖七阶段。现版窗口读取模式，不提供 Zig 内部提醒队列 |
| src/vt.zig:6739 | XTSAVE 1048 saves the cursor in the DECSC slot alongside other modes | 通过 | terminal_modes | 通过 |
| src/vt.zig:6757 | DECRQM tracks additional X10, DECBKM and UTF-8 mouse modes | 通过 | mouse | 双端通过 |
| src/vt.zig:6767 | highlight tracking stays permanently reset without disturbing normal mouse tracking | 通过 | terminal_modes | 通过 |
| src/vt.zig:6778 | DECRQM keeps ANSI, private, unknown and host mode reports ordered across splits | 通过 | terminal_modes | 通过 |
| src/vt.zig:6785 | reverse wrap and NumLock are enabled at startup and after both resets | 通过 | terminal_modes | 双端通过启动、DECSTR、RIS、反向换行及禁用 |
| src/vt.zig:6799 | DEC 1042 gates BEL in stream order across input boundaries | 通过 | vt_adapter | 双端通过，DEC 1042 分片、查询和静音时仍接收 OSC 777 |
| src/vt.zig:6825 | OSC 9 and 777 split only the first semicolon and ignore Windows commands | 通过 | vt_adapter | 双端通过，逐字节解析、首分号、纯数字标题和 Windows 子命令过滤 |
| src/vt.zig:6844 | BEL and OSC notifications are owned, coalesced and scoped to one terminal | 通过 | vt_adapter | 双端通过，双 VT 隔离、BEL 合并、分片、Emoji 截断和 RIS 清除 |
| src/vt.zig:6865 | OSC 99 metadata follows the message across packets and ignores malformed fields | 通过 | vt_adapter | 双端通过，跨包元数据、无效字段、255 字节边界和完成后清空 |
| src/vt.zig:6885 | OSC 99 joins split title and base64 body only on the final packet | 通过 | vt_adapter、windows_reload、x11_wheel_reload | 双端通过，逐字节标题及 Base64 正文、窗口脚本读取中文 |
| src/vt.zig:6899 | OSC 99 queries preserve pending content and isolate identifiers and terminals | 通过 | vt_adapter | 双端查询不破坏分包、标识与终端隔离通过，默认能力列表含图标、动作、声音，允许聚焦通知时追加 always，terminal_modes 覆盖重置，x11_notification 和 windows_reload 验证实际应答 |
| src/vt.zig:6921 | OSC 99 full display queue leaves room for close and alive controls | 通过 | vt_adapter | 双端通过，8 个显示槽、128 个控制槽、8192 字节标识上限分别验证 |
| src/vt.zig:6946 | OSC 99 control replies interleave with immediate query replies across input chunks | 通过 | vt_adapter | 双端通过，跨分片交错查询按字节核对，直接回写 PTY |
| src/vt.zig:6962 | OSC 99 orders controls, carries actions across parts and reports activation before closure | 通过 | vt_adapter | 双端核心通过，活动标识由测试后端确认，匹配关闭、点击先于关闭、分包动作与取消均验证 |
| src/vt.zig:6986 | OSC 99 button chunks preserve Unicode labels and one-based replies | 通过 | vt_adapter | 双端核心通过，Unicode 按钮、从 1 开始编号、无效标签及数量与长度上限 |
| src/vt.zig:7012 | OSC 99 display options survive chunks but not a completed message | 通过 | vt_adapter | 双端紧急程度、显示条件、声音、超时和焦点判断通过，默认及允许聚焦时的 always 能力应答通过，见 terminal_modes、x11_notification、windows_reload 和 windows_overlay_palette |
| src/vt.zig:7041 | OSC 99 preserves reset boundaries between queued requests | 通过 | vt_adapter | 双端通过，两次软重置分别位于两个控制请求之间及末尾，取出后清空 |
| src/vt.zig:7053 | OSC 99 rejects corrupt requests, resets and recovers after overflow | 通过 | vt_adapter | 双端通过，取消、错误编码、非法标识、硬重置和超限后恢复 |
| src/vt.zig:7074 | OSC 66 accepts a full split packet and rejects overflow without losing following text | 通过 | sized_text | 双端逐字节验证 4096 字节上限、超长丢弃和后继文本 |
| src/vt.zig:7087 | OSC 66 full composition storage still resolves old entries and prints new text | 通过 | osc_storage | 新版按单元存储，无固定表。双端强制第三次存储失败，核对已有两格、普通文本回退及光标列 28 |
| src/vt.zig:7103 | long OSC 66 compositions survive reflow and a reset between frame phases | 通过 | session_contract、sized_text、reflow、osc_storage | 双端重排、重置及释放后快照和复制通过，搜索 xyz! 命中完整组合。不同宽度共享不可变后缀，命中不分配，重置清空索引，300 个不同后缀覆盖槽位冲突 |
| src/vt.zig:7135 | natural OSC 66 text follows the width method while explicit spans override it | 通过 | sized_text | 双端核对 wcswidth、max、显式覆盖、文本和后续 OSC 2 标题 |
| src/vt.zig:7152 | summed width in insert mode shifts the suffix only once | 通过 | sized_text | 插入模式下合并 👩‍💻，保留 left 和 Right，后缀无重复移动 |
| src/vt.zig:7162 | summed width spans more than seven cells and wraps as a unit | 通过 | sized_text | 12 列下家庭表情占 8 列，整簇换行、尾格复制、单次绘制及改用 max 后光标和全文 |
| src/vt.zig:7182 | DECRQM 2027 reflects width policy without changing saved grapheme shaping | 通过 | terminal_modes | 通过 |
| src/vt.zig:7195 | width methods use codepoint widths across split emoji and respect VT state | 通过 | terminal_modes、sized_text | 双端通过三种宽度、OSC 2 标题、可见文本、复位和 DEC 2027 |
| src/vt.zig:7215 | REP repeats the last composed character with its entire cell width | 通过 | sized_text | 双端通过单字、中文、组合重音、OSC 66、连字及变体选择符 |
| src/vt.zig:7228 | REP caps ordinary and wide characters to the current grid across split parameters | 通过 | sized_text | 双端通过重设为 6×3 后逐字节超长参数，含历史共 19 个原字形及一个感叹号 |
| src/vt.zig:7243 | REP keeps a full-width composition at pending wrap and limits excessive repeats | 通过 | sized_text | 双端通过待折行、26 字符载荷、缺省与零次数、过大次数及 65535 上限 |
| src/vt.zig:7259 | OSC 66 compresses Unicode into one grid cell and preserves text | 通过 | sized_text | 单列多字、长文本提取、实时及冻结帧第九码点通过，control_keys 和 x11_wheel_reload 验证真实字体边界，25/26 字节、肤色、ZWJ 家庭及组合音标逐字节切分通过 |
| src/vt.zig:7283 | rectangular copy includes only the intersecting composition on each row | 通过 | sized_text | 逆向矩形跨显式五列组合、数字与双宽字，逐行复制和首行高亮边界 |
| src/vt.zig:7302 | OSC 66 selection resolves a spacer to its intact span even across reflow | 通过 | sized_text | 五列逐格选择、完整复制及整段重排通过。原坐标重排后反选不同，14 列缩为 6 列后第 2 行第 3 列至第 2 列得到“组合”，Zig 为“组合!”。保留 build/history/osc66-reverse.c。foot 1.28.0 selection.c:1299–1303 反选终点回退至首格，起点只向后覆盖延续格。rc447-win.log、rc448-audit-linux.log 验证同段内十种反选的文本、逐格高亮和从感叹号起选的边界，按 foot 规则通过。 |
| src/vt.zig:7326 | OSC 66 padding is transparent to selection and search across reflow | 通过 | sized_text | 双端通过，DEC 2027 两种模式下保留空格和 NBSP，重排后搜索忽略占位 |
| src/vt.zig:7348 | OSC 66 soft wrap respects scroll margins and exact fits | 通过 | sized_text | 双端滚动区域、恰好填满和后续换行通过 |
| src/vt.zig:7362 | OSC 66 reserves a whole span across soft wraps and bottom scroll | 通过 | sized_text | 双端整段换行、底部滚动及关闭自动换行通过 |
| src/vt.zig:7379 | OSC 66 natural and explicit widths advance the cursor | 通过 | sized_text | 双端逐字节验证自然宽度、显式宽度、无效参数与非法输入 |
| src/vt.zig:7397 | ESC interrupts unfinished CSI parameters and intermediates across every split | 通过 | vt_adapter | 六种未结束前缀逐个切分位置验证 1036 模式回复 |
| src/vt.zig:7411 | unobserved tails end at their own final byte and leave strings to Ghostty | 通过 | vt_adapter | 逐字节验证最终字节后可继续查询，OSC 和 DCS 正文不触发模式切换 |
| src/vt.zig:7423 | reload splits pending script alerts without dropping native replies or a later bell | 通过 | vt_adapter | 双端通过，重载隔离原生与脚本通知、保留两次应答及后续 BEL |
| src/vt.zig:7440 | DEL inside ESC and CSI preserves title, mode and query parsing across splits | 通过 | vt_adapter | 每个切分位置验证标题栈、两个查询回复、CAN 和 SUB 取消后标题不被恢复 |
| src/vt.zig:7455 | window title stack isolates nested programs and clears on RIS | 通过 | terminal_modes | 通过 |
| src/vt.zig:7471 | title stack preserves all 128 entries and ignores overflow and underflow | 通过 | terminal_modes | 通过 |
| src/vt.zig:7492 | split OSC titles are session local and remain owned across writes | 通过 | terminal_modes、command_output | 按字节送入项目一，核对完整终止后通知、旧标题副本、另一会话零通知、空标题、复位清除标题和命令输出。双端各三轮通过 |
| src/vt.zig:7519 | DEC 12 controls blinking independently of the selected cursor style | 通过 | terminal_modes | 双端通过 |
| src/vt.zig:7547 | cursor defaults, application override and DECSCUSR reset | 通过 | terminal_modes | 双端通过 |
| src/vt.zig:7571 | focus reports are opt-in and do not move the viewport | 通过 | vt_adapter、control_keys、x11_layout | 双端通过，逐格核对历史视口和焦点字节 |
| src/vt.zig:7593 | OSC 176 updates only the requesting terminal and never answers queries | 通过 | vt_adapter、windows_reload、x11_reload_window | 逐字节输入、隔离、查询静默、非法值、取消、显式清空和复位。两端从真实窗口读取临时标识与恢复值。 |
| src/vt.zig:7615 | OSC 22 pointer and OSC 555 flash are independent of BEL and other sessions | 通过 | vt_adapter、config、windows_reload、x11_wheel_reload | 双端核心通过，Xvfb 已验证闪烁和指针恢复 |
| src/vt.zig:7642 | OSC 7 supplies a directory for new terminals | 通过 | vt_adapter、windows_reload、x11_wheel_reload | 双端 URI 和传参通过，Linux 验证第二窗口 Shell 目录 |
| src/vt.zig:7653 | theme reports follow committed changes and reset clears only subscriptions | 通过 | terminal_modes、windows_reload、x11_wheel_reload | 双端通过 |
| src/vt.zig:7677 | visibility queries do not subscribe and reports track only changes | 通过 | terminal_modes、windows_reload、x11_wheel_reload | 双端通过查询、重复状态、关闭订阅及复位，Windows 隐藏窗口、X11 隐藏再显示回报通过 |
| src/vt.zig:7704 | live search retains matching content and drops overwritten results | 通过 | search | 双端通过，新增输出保留旧命中，覆盖后清空 |
| src/vt.zig:7728 | dense smart search rotates through cached ranges and wraps both ways | 通过 | search | 双端通过 14 万命中、缓存上限和双向循环。逐步核对 65536 个槽位的首尾偏移、索引 1 与 139998 的保留和淘汰，以及 70030 两侧的命中与往返定位 |
| src/vt.zig:7764 | smart search offsets expire on overwrite, reflow, screen switch and reset | 通过 | search | 双端通过覆盖、重排、主备屏及重置 |
| src/vt.zig:7797 | search extension preserves typed case across different UTF-8 lengths | 通过 | search | 双端通过，输入 ß 命中 ẞ，保持查询大小写和复制原文 |
| src/vt.zig:7819 | smart search follows case across soft wraps, wide cells and history | 通过 | search | 双端通过，宽字扩展、软换行、大小写和循环导航 |
| src/vt.zig:7850 | Unicode smart search folds lowercase queries and keeps original text | 通过 | search | 双端通过重音、希腊末尾 sigma 和保留原文 |
| src/vt.zig:7869 | search word extension consumes separators directionally | 通过 | search | 双端通过，向左选择分隔符，向右包含后续单词 |
| src/vt.zig:7885 | search word and token extension classify OSC 66 text and cross wide wrap gaps | 通过 | search | 双端通过，OSC 66、宽字折行空隙、词及非空白串 |
| src/vt.zig:7914 | character search extension skips unused cells but retains real spaces and hard breaks | 通过 | search | 双端通过，保留实空格与空行，跳过未写入的格子 |
| src/vt.zig:7938 | search line expansion across hard breaks | 通过 | search | 双端通过，跨硬换行上下扩展 |
| src/vt.zig:7956 | search extension keeps an older match across wide cells and soft wraps | 通过 | search | 双端通过，保留旧命中序号，超出字节上限时不变 |
| src/vt.zig:7981 | search cancellation follows history content through reflow and eviction | 通过 | search | 双端通过，重排恢复原内容及一万行淘汰，用固定 2500 行容量代替动态改为 3 行 |
| src/vt.zig:8010 | search cancellation follows matches onto a different screen and restores its viewport | 通过 | search | 双端通过，主备屏切换后重新定位并恢复 |
| src/vt.zig:8035 | search after reset ignores old viewport anchors even on the same screen | 通过 | search | 双端通过，重置后保留新选区，重新搜索恢复到底部 |
| src/vt.zig:8055 | an alternate-screen search does not move the primary viewport on cancellation | 通过 | search | 双端通过，退出备屏后取消不改变主屏视口和选区 |
| src/vt.zig:8071 | search cancellation follows new output if started at the bottom | 通过 | search | 双端通过，底部开始时跟随新输出 |
| src/vt.zig:8085 | search wraps through soft-wrapped history, clears misses and restores viewport | 通过 | search | 双端通过循环、未命中清选区和恢复滚动位置 |
| src/vt.zig:8116 | prompt navigation follows OSC 133 markers | 通过 | command_output | 双端通过，从底部反向和顶部正向导航后核对完整视口 |
| src/vt.zig:8132 | prompt navigation skips continuation lines and clamps at the active screen | 通过 | command_output | 双端通过，六次跳转跳过续行并在两端停止 |
| src/vt.zig:8148 | shell markers preserve ordering, decoded commands and optional signed status | 通过 | command_output、windows_reload、x11_wheel_reload | 双端通过，分片输入、中文解码、缺省及负退出码、32 条上限、禁用和重置 |
| src/vt.zig:8173 | secondary and right prompt markers do not end command output | 通过 | command_output | 双端通过，五条事件和连续输出均已核对 |
| src/vt.zig:8186 | duplicate command end after prompt redraw retains completed output | 通过 | command_output | 双端通过 |
| src/vt.zig:8196 | command output starting at pending wrap excludes preceding cell | 通过 | command_output | 双端通过 |
| src/vt.zig:8208 | command boundary at right margin preserves hard breaks and follows reflow | 通过 | command_output | 双端通过 |
| src/vt.zig:8230 | restoring a saved alternate screen mode switches grids and retires Sixel | 通过 | sixel_frame | 逐字节恢复 1049，释放备屏像素，主屏文字和光标第 5 列保留 |
| src/vt.zig:8242 | repeated DECSET 1049 preserves the active alternate screen | 通过 | terminal_modes、sixel_frame | 重复进入 1049 后保留备屏文本、2004 和未覆盖的图块 |
| src/vt.zig:8254 | screen switches cancel active selections on both grids, repeated entry preserves them | 通过 | reflow | 双端通过 |
| src/vt.zig:8280 | DECRQM reports the active screen through all three switch aliases | 通过 | terminal_modes | 通过 |
| src/vt.zig:8293 | 47 and 1047 carry cursor coordinates both ways without borrowing DECSC | 通过 | terminal_modes | 通过 |
| src/vt.zig:8306 | alternate switches retire only alternate Sixel images | 通过 | sixel_frame | 47、1047、1049 各测重复进入及离开后的图块存储量与主屏像素 |
| src/vt.zig:8323 | 47 retires alternate images on exit and 1047 starts clean | 通过 | sixel_frame | 退出 47 后图块释放，1047 清除旧文字与命令记录，重复进入保留新内容 |
| src/vt.zig:8347 | DEC 47 shares the saved screen with 1047 and 1049 and reenters a clean grid | 通过 | terminal_modes | 通过 |
| src/vt.zig:8361 | XTRESTORE 1048 saves the current cursor in parameter order | 通过 | terminal_modes | 通过 |
| src/vt.zig:8377 | 1047 and 1049 share saved screen state and ignore oversized switch lists | 通过 | terminal_modes | 通过 |
| src/vt.zig:8392 | DEC 47 keeps live command output only until leaving the alternate screen | 通过 | command_output | 双端通过 |
| src/vt.zig:8410 | command snapshots and in-progress ranges belong to their screen | 通过 | command_output | 双端通过 |
| src/vt.zig:8437 | command output excludes prompt and prior command | 通过 | command_output | 双端通过 |
| src/vt.zig:8451 | command output preserves hard line endings but not soft wraps | 通过 | command_output | 双端通过 |
| src/vt.zig:8474 | completed output survives prompt redraw, split markers and scroll | 通过 | command_output | 双端通过 |
| src/vt.zig:8495 | output at right margin includes the pending wrap cell | 通过 | command_output | 双端通过 |
| src/vt.zig:8504 | history limits isolate sessions and preserve the active screen | 通过 | reflow、windows_reload、x11_wheel_reload | 双端通过 |
| src/vt.zig:8538 | scrollback clamps at both ends and keeps selections attached to history | 通过 | reflow | 双端通过 |
| src/vt.zig:8564 | OSC 52 reset discards older writes and queries but accepts the next request | 通过 | terminal_modes | 双端 VT 队列通过 |
| src/vt.zig:8579 | OSC 52 multiple targets | 通过 | terminal_modes | 双端 VT 队列通过 |
| src/vt.zig:8613 | OSC 52 cannot span a focus or permission change | 通过 | terminal_modes | 双端 VT 队列通过 |
| src/vt.zig:8640 | OSC 52 split writes and queries obey per-terminal permissions | 通过 | terminal_modes | 双端 VT 队列通过 |
| src/vt.zig:8674 | paste honors DECSET 2004, normalizes Windows lines and strips escape injection | 通过 | paste、control_keys、x11_keys | 双平台原断言通过，Windows 快照和 Xvfb 选择区已检查 PTY 字节 |
| src/vt.zig:8707 | double click and drag use displayed OSC 66 word boundaries | 通过 | sized_text | 双端逐格验证词与空白分隔模式、正反拖选和标点边界 |
| src/vt.zig:8733 | word selection respects punctuation and whitespace modes | 通过 | reflow、x11_selection | 普通和 Ctrl 双击路径、跨行及宽字通过 |
| src/vt.zig:8749 | triple click excludes every column of sized quotes across soft wraps | 通过 | sized_text、windows_reload、x11_selection | 双端检查软换行两侧每格、选区起止和三击引号回退整行，窗口读回选区 |
| src/vt.zig:8772 | a quote within indivisible OSC 66 text cannot split the selection | 通过 | sized_text、windows_reload、x11_selection | 双端验证组合载荷开头的引号不拆分正文，真实窗口三击读回 |
| src/vt.zig:8783 | triple click uses nested quotes across wraps and falls back to a logical row | 通过 | reflow、x11_selection、windows_reload | 六项文本预期通过，X11 读回，Windows 检查行高亮 |
| src/vt.zig:8806 | drag anchor survives leaving the viewport and reversing | 通过 | reflow、windows_reload、x11_selection | 双端普通和矩形分别反向通过。rc9-anchor-switch 内部探针在原锚点 21 上切换形状，前后复制 9/5 字节，与原例相同。窗口仍按开始拖动时的模式选择。 |
| src/vt.zig:8827 | extension keeps the farther endpoint across direction changes and scrolling | 通过 | reflow | 双端选词起点、按词扩展、强制字符、跨行反向、结束通过 |
| src/vt.zig:8858 | extension through a wide pivot keeps the whole glyph | 通过 | reflow | 双端跨过宽字后保留文c |
| src/vt.zig:8870 | right drag adjusts the nearest block corner and ignores forced character mode | 通过 | reflow、windows_reload、x11_selection | 双端矩形调整、拒绝强制字符模式、RIS 取消通过 |
| src/vt.zig:8887 | block selection normalizes all corners, preserves wrapped rows and includes wide glyphs | 通过 | reflow、windows_reload、x11_selection | 双端四角、11 格、软换行、宽字与越界保留通过 |
| src/vt.zig:8917 | whole word dragging spans rows in either direction with wide cells | 通过 | reflow | 自定义斜杠、双向跨行及宽字符通过 |
| src/vt.zig:8936 | tracked selection normalizes reverse drag and both halves of a wide cell | 通过 | reflow、x11_selection | 双端宽字符、越界拖选通过，X11 实测反向复制 |
| src/vt.zig:8954 | split UTF-8, SGR, carriage return and erase | 通过 | software | 逐字节擦除旧文本并写入中文，验证光标第 4 列和隐藏状态 |
| src/vt.zig:8966 | invalid geometry leaves session intact | 通过 | vt_adapter | 旧版见 zig-vt-runs.log:295。C 接口像素宽高为 uint16_t，无法传入旧版 0xffffffff。双端验证零列及单边零像素被拒、无尺寸事件、网格和光标不变，最大宽度 65535 的十列报告 655350 像素，恢复 20×4 后完整文档仍为 ok。见 build/history/invalid-geometry.xml 和 build/invalid-geometry-linux.xml。 |
| src/vt.zig:8978 | viewport excludes history and selection uses viewport coordinates | 通过 | reflow | 双端原始 8×2 样本核对完整文档、可见两行、反查 irs 和越界列 8。直接链接 3b29a71 两端库通过 |
| src/vt.zig:9001 | XTGETTCAP recognizes foot 1.28.0 capability names | 通过 | terminal_modes | 逐项比对 v0.2.9 实测的 276 个响应，系统名随平台变化。另测嵌入 NUL、非法修饰键与功能键编号。 |
| src/vt.zig:9035 | XTGETTCAP capability classes | 通过 | terminal_modes | 逐字节检查布尔、数字、字符串、重复键和未知项，系统名按当前平台返回。 |
| src/vt.zig:9049 | XTGETTCAP returns raw controls, bounds names and preserves session isolation | 通过 | terminal_modes | 验证 128 字节上限、双会话隔离、cup、cr、ind 和 Ms 原始模板。查询不执行剪贴板操作。 |
| src/vt.zig:9067 | XTGETTCAP returns the session name, colors, RGB support and unknown entries | 通过 | terminal_modes | 取消、非法十六进制、跨段切换 Sixel、大小写、TN、Co、RGB、kcuu1 和未知项逐字节核对。 |
| src/vt.zig:9081 | DECSTR resets input, title and Sixel state while preserving text and colors | 通过 | terminal_modes、sixel_frame | 双端通过输入模式、标题栈、响铃、IME 状态、文本、调色板及 Sixel 存储释放。windows_ime 用 ConPTY 关闭 737769，实际检查 HIMC 解除绑定及逐字节 DECSTR 后恢复同一 HIMC。现版由窗口读取模式同步，无独立 Zig 告警对象 |
| src/vt.zig:9102 | DECSTR preserves a pending wrap and closes the active link | 通过 | terminal_modes | 双端通过待折行与旧链接保留、新输出无链接 |
| src/vt.zig:9118 | DECSTR from alternate screen returns to normal and honors configured graphemes | 通过 | terminal_modes | 双端通过取消序列、主屏文本、指针、Kitty 键盘、边距、光标及配置字素默认值，2033 单独验证 |
| src/vt.zig:9139 | DECRQSS reports margins, style, cursor and unsupported requests | 通过 | terminal_modes | 双端逐字节核对四种应答，另测四条错误应答输入不被回送。未将输入端测试计为旧引擎内部回调测试 |
| src/vt.zig:9148 | legacy Return Escape and Backspace retain modifiers and yield to Kitty | 通过 | keyboard | 七组修饰键在两个 modifyOtherKeys 等级的编码、无事件报告时释放静默及 Kitty Super+Tab |
| src/vt.zig:9173 | modified Tab distinguishes backtab, Control and Super at both modifyOtherKeys levels | 通过 | keyboard | 通过 |
| src/vt.zig:9190 | XTMODKEYS keeps modifyOtherKeys independent of other keyboard resources | 通过 | terminal_modes | 通过 |
| src/vt.zig:9207 | modifyOtherKeys level two encodes modified printable keys and yields to Kitty | 通过（zig-vt-runs.log 第 205/227 项） | keyboard、terminal_modes、control_keys、x11_keys、x11_modified_compose | 双端验证二级编码、短缓冲区、Kitty 优先及复位。空串、aa、abcde、FF、C3 直接传入 UTF-8 编码器，拒绝且不改写输入。X11 真实 PTY 核对 XIM 同时返回键符和 aa、🙂 或 Z 时按实际提交发送。 |
| src/vt.zig:9235 | Meta mode precedence, combined parameters, save and reset are session local | 通过 | terminal_modes、x11_keys | 通过 |
| src/vt.zig:9254 | keyboard protocol query replies | 通过 | terminal_modes | Windows、Linux 逐字节应答通过，版本号取当前构建 |
| src/vt.zig:9261 | legacy synchronized output interoperates with mode 2026 | 通过 | session_contract | 双端通过，逐字节 DCS、取消、非法序列、与 DEC 2026 互通及超时查询 |
| src/vt.zig:9282 | synchronized output ends on reset, resize, explicit release or timeout | 通过 | session_contract、posix_interactive_contract | 双端通过显式解除、RIS、调整网格和超时，Linux PTY 验证静默后重新出帧 |
| src/vt.zig:9303 | window reports distinguish client grid and monitor across splits, moves and RIS | 通过 | vt_adapter、x11_keys | 双端通过整段与逐字节查询、切换显示器尺寸、RIS 和非法参数，Linux Xvfb 子进程实测显示器尺寸 |
| src/vt.zig:9326 | alternate scroll configuration sets the initial and reset mode without locking it | 通过 | terminal_modes | 双端通过 |
| src/vt.zig:9339 | alternate scrolling obeys mode 1007 and application cursor keys | 通过 | terminal_modes、control_keys、x11_keys | 双端核心通过，X11 实测应用光标滚轮，Windows 实测普通滚轮 |
| src/vt.zig:9361 | alternate screen and independent sessions preserve primary text | 通过 | vt_adapter | 两个实例并存，验证备用屏、恢复主屏和独立文本 |
| src/vt.zig:9381 | bottom scroll is idle until the viewport leaves the active screen | 通过 | search | 双端从顶部返回底部后再滚 64 次，输出序号、代际、历史和视口稳定，后续输出跟随。当前无压缩活动计数器 |
| src/vt.zig:9394 | submitting the same native query advances the existing search | 通过 | search | 双端通过 find_apply 重复触发搜索，位置 1→2，向新结果返回 1。底层 UPDATE 保留指定锚点的语义 |
| src/vt.zig:9408 | RIS preserves session terminfo name for native and local queries | 通过 | terminal_modes | RIS 后 TN 和 name 都返回设置的会话名。 |
| src/vt.zig:9416 | OSC 66 longest inline glyph expands selection on a middle row | 通过 | sized_text | 双端检查 25 字节组合所在中间行的五列高亮及三行复制 |
| src/vt.zig:9433 | mouse reports before layout have valid default geometry | 通过 | mouse | 双端通过 |
| src/vt.zig:9444 | printable runs and simple SGR match Ghostty across chunk boundaries | 通过 | vt_chunks | 双端七种分块与 v0.2.9 固定画面比对，含文本、光标、宽度、粗体、索引色和真彩色 |
| src/vt.zig:9472 | blank row runs preserve wide cells, graphemes, right margin and CR | 通过 | vt_chunks | 双端 8 组输入、18 与 64 列、全部字节切点对照旧版，修复左右滚动边界、非 emoji 变体选择符。追加 25 个旧版边界画面。待换行用后续输入间接检查 |
| src/vt.zig:9514 | large ConPTY batches preserve SGR resets split at read boundaries | 通过 | vt_chunks | 双端 800 行按 16 KiB、32 KiB 及整段读取，逐行检查 INFO、普通文本、索引色与两种复位，并核对旧版末屏逐格输出 |
| src/window.zig:56 | taskbar identities can change independently and return to shell defaults | 通过 | windows_reload | 两个 HWND 分别设置，修改和清空第一个，验证第二个不变，连续三轮通过。 |
| src/window.zig:310 | resize snaps only dragged edges with DPI and asymmetric padding | 通过 | config、windows_reload | 144 DPI 四边不等，验证仅移动拖动边 |
| src/window.zig:331 | asymmetric padding remains stable through resize and fullscreen | 通过 | config、windows_default_grid、x11_padding | 验证余量、模式切换与 X11 实际像素，windows_fullscreen、windows_maximized 和 x11_window_manager 以四边 1x3x6x8 验证同一窗口两轮往返、首末格像素与 PTY 恢复 |
| src/window.zig:352 | zoom increments retain their units across DPI, step changes and reset | 通过 | config | 96、144、192 DPI 混合步长、7.5% 反向恢复、重置及 4px 增量在基础字号 20/24 上得到 24/28 均通过。旧例要求极端减小后保持正数，现版额外核对 6 至 96 像素边界及重复增减不再生效。 |
| src/window.zig:370 | fractional DPI and zoom round trip the initial grid | 通过 | gdi_render、windows_oversize_grid | 6 档 DPI × 5 档缩放，核对基线、109×31 和 80×24 往返、640×480 换算、零空间下限与超限拒绝。当前字号上限 96px。 |
| src/window.zig:393 | DirectWrite chooses installed faces and keeps one grid across fallback styles | 通过 | gdi_render、ft_font | 四种样式、网格及回退已测。Windows 显式字体链和缺失首选字体两种情况下，改变前景色均只改变 VS15 版权字符，VS16 与肤色 ZWJ 字形保留彩色图层。 |
| src/window.zig:417 | grid spacing and decoration geometry follow zoom and preserve cell boundaries | 通过 | software、gdi_render、ft_font | 32px 行高缩放至 48px、字距最小 1px、下划线位置、过大行高拒绝及相邻格像素 |
| src/window.zig:450 | DirectWrite keeps requested weight and slant per face across automatic and explicit variants | 通过 | config、gdi_render | 验证四种样式的主字体、回退字体请求及 HFONT 字重与倾斜标记。GDI 对 oblique 与 italic 都使用倾斜标记。 |
| src/window.zig:477 | per-family points and pixels follow configured positions across missing faces | 通过 | config、gdi_render、ft_font | 缺失首选字体时按原位置取字号，Windows 192 DPI 下四组回退字号为 24、15、24、24px。 |
| src/window.zig:500 | raw monitor DPI sizes points independently of shell scaling and pixel variants | 通过 | config、gdi_render、ft_font、windows_physical_reload、x11_physical_reload | 磅值与像素、混合步长、边距和热重载。Windows 192 DPI 下四种样式验证 16、32、18、16px。 |
| src/window.zig:524 | font overrides preserve the base grid and allow a regular face in bold cells | 通过 | gdi_render、ft_font | 四组样式共用网格。显式常规字重在粗体单元逐像素相同，缺失粗斜体时自动回退。 |
| src/window.zig:815 | scrollback indicator uses the first visible row and disappears at bottom | 通过 | software | 双端通过 |
| src/window.zig:897 | output coalescing respects idle gaps and the first write's upper bound | 通过 | config、x11_latency、visual_t21_latency-standalone | 100ns 向上取整、连续写入、过期不延长、下一批重新起算。两平台打包程序另测 0 和 12ms |
| src/window.zig:914 | render timer is one-shot and disabling a pending batch restores immediate updates | 通过 | config | Windows 等待一次后再次等待超时，取消定时器、清除挂起批次、禁用后写入不排期 |
| src/window.zig:1288 | box stroke follows DPI with room for both rails at extreme settings | 通过 | software | 96/192 DPI、超大系数、1×2 单元原四组断言及相邻双线无缝、奇数半格、三级点阵逐像素核对 |
| src/window.zig:1549 | offscreen Direct2D gamma backdrop respects Sixel grid offsets, right overflow and cursor priority | 通过 | sixel_frame | 双端在 (3,2) 处验跨列字形、相邻图块逐行底色、透明采样、块光标优先和异行隔离 |
| src/window.zig:1567 | linear light glyph coverage blends in sRGB | 通过 | software | 双端覆盖 188/187、端点、全透明背景和半透明背景。直接验证合成像素，白压黑为 160，同灰度为 96（64 加背景余量 32） |
| src/window.zig:2823 | offscreen Direct2D large bitmap resampling matches serial premultiplied output | 通过 | bitmap | 513×517 到 257×259，十种滤镜 0/4 线程输出逐像素相同，检查预乘通道和每行两个填充像素 |
| src/window.zig:2843 | render workers bound simultaneous callbacks and process each row exactly once | 通过 | bitmap | 128 行、8 块，串行、2、4、自动、UINT32_MAX 逐行一次，峰值不超过线程限制，返回无活动回调 |
| src/window.zig:2873 | offscreen Direct2D ten-bit worker batches preserve pixels and row padding | 通过 | bitmap | 1919×1081 非对齐 FP16 输入，1920 像素行距，五组线程数逐字节一致，填充不变，另独立核对全部 65536 种半精度编码 |
| src/window.zig:2897 | offscreen Direct2D OpenType features affect pixels and stay per face | 通过 | gdi_render、ft_font | Windows Calibri onum 两种抗锯齿状态和 Linux DejaVu Sans salt 像素变化、四种样式独立备用字体通过 |
| src/window.zig:2937 | offscreen Direct2D reduces a Calibri bitmap strike onto a transparent glyph layer | 通过 | gdi_render | Calibri 10px 最近邻和 Lanczos3 区分、蓝底保留、换色及重绘像素通过。缓存仅存覆盖率，原按前景色轮换的内部槽位断言不适用 |
| src/window.zig:3010 | offscreen Direct2D caption font inherits the primary list independently of grid zoom | 通过 | gdi_render | Windows GDI 回退到两种主字体，网格字号 24、48 时标题字体均为 13 像素，144 DPI 显式列表选中 Segoe UI 粗体 15 像素 |
| src/window.zig:3027 | offscreen Direct2D caption pixels and Win32 button commands share scaled bounds | 通过 | windows_custom_caption、gdi_render、software、windows_ime | 实窗检查文字、按钮颜色、边界、捕获、移出取消、最大化还原、最小化和关闭。144 DPI 画面按标题栏与画布分区验证搜索栏上下避让、边框和极窄高度无残留光标，IME 候选位置跟随搜索光标 |
| src/window.zig:3108 | offscreen Direct2D scaled client border follows window state and padding | 通过 | software、windows_hidden、x11_border | 共享软件渲染器按 144 DPI 验证 96×72 全图、局部重绘、全屏和最大化往返、无装饰及溢出拒绝。Windows 实窗验证还原后的四边颜色及网格，X11 验证边框、居中、调整大小和 PTY |
| src/window.zig:3144 | offscreen Direct2D point spacing, offsets and decorations scale across DPI | 通过 | gdi_render、ft_font | GDI 和 FreeType 在 96、144、192 DPI 实测 I 字形左上角及每个装饰线像素，字距增加 4、6、8px |
| src/window.zig:3208 | offscreen Direct2D overlay defaults follow OSC palette changes and explicit theme colors win | 通过 | software、windows_overlay_palette、x11_overlay_palette、windows_reload、x11_wheel_reload | 原版见 build/history/zig-overlay-names.log。双端逐像素检查链接标签、搜索框命中与未命中、滚动指示器的 OSC 4 动态色、主题显式覆盖及 OSC 104 单槽复位。另用 Windows 隐藏窗口和 Xvfb 核对动态色与显式色，X11 同时验证链接确认框。 |
| src/window.zig:3269 | offscreen Direct2D URL labels draw BMP suffixes after prefix filtering | 通过 | gdi_render、software | GDI 逐像素比较 ä、é 和筛选 äé 后的 é，未命中标签无红色墨迹。双端检查中文双宽后缀、邻格和最终 URI。 |
| src/window.zig:3304 | offscreen Direct2D hollow block survives DECSCUSR, RIS and cursor configuration changes | 通过 | terminal_modes、software | 12×24 单元依次验证 7、6、4、8、2 号光标，比较中心、左缘和底边像素。 |
| src/window.zig:3346 | offscreen Direct2D DEC 5 swaps defaults but preserves explicit backgrounds | 通过 | terminal_modes、software | 整段与逐字节切换默认红蓝，显式绿色背景不变。另测 OSC 10、模式查询、保存恢复和 RIS。 |
| src/window.zig:3389 | offscreen Direct2D pixels preserve compressed text, selection and Sixel bounds | 通过 | gdi_render、software | Windows 两种伽马设置下按实际 Consolas 网格验证 OSC 66、REP、矩形选区完整顶线、URL 下划线、Sixel 颜色范围与输入框避让。两端检查 U+0041 和 U+D800 标签与光标。 |
| src/window.zig:3916 | unavailable Pipe sources never start a receiver | 通过 | windows_reload、x11_wheel_reload | 两端主备屏无选区和命令输出时不启动，备用屏历史键传给 PTY，Ctrl+BTN_EXTRA 不启动接收程序。回到主屏后同一组合与 F2 各自送出两行历史，核对五份内容及进程总数。 |
| src/window.zig:3939 | multi-button mouse capture follows the oldest held button until release or cancellation | 通过 | control_keys、windows_ime、x11_selection | 双端 PTY 逐字节核对左右键两种松开顺序，Windows 另验失焦 Ctrl 点击与中键加侧键取消 |
| src/window.zig:4134 | clipboard application commands never extend a drag across screen changes | 通过 | reflow、control_keys | 两端验证 1049、47 往返、1047 后 DECSTR、RIS 清除拖选及重复进入保留 keep。Windows 切屏时验证捕获释放 |
| src/window.zig:4175 | clipboard application commands honor focus, defaults and remapping | 通过 | control_keys | 内存提供者验证 WM_APPCOMMAND 焦点、默认复制粘贴及修饰键，媒体键重映射通过。c18a0a0 在 Sandbox 验证系统剪贴板，旧宿主默认键与独立 EXE 显式 XF86Paste 均通过，见 rc9-appcmd-both |
| src/window.zig:4336 | IME follows a hidden insertion cell and leaves composition keys to Windows | 通过 | windows_ime、x11_search_ime、x11_pinyin | Windows 核对隐藏光标、组字框、候选框及回车，禁用后搜索临时恢复上下文，链接、正则提示与 Unicode 输入切换后按终端状态恢复。Linux 核对 XIM 组字和 Fcitx 拼音。 |
| src/window.zig:4417 | offscreen Direct2D reload changes surface precision without replacing fonts or terminal | 通过 | visual_preview_redraw、timer_script | 保留渲染器、网格与文本，检查 WARP 8/10/16 位、伽马和边框往返。脚本接受 10 位、拒绝 12 位并保留原值。 |
| src/window.zig:4421 | offscreen Direct2D failed Pipe transfer keeps Sixel and old callbacks | 通过 | failed_transfer | 真实 Pipe 活跃时拒绝无上下文重载，旧 bell 回调可写入并设倍率 17。C 按单元格合成图像，使用 8452 右移分开验证已有和未完成 Sixel。 |
| src/window.zig:4425 | offscreen Direct2D reload isolates pending bell, notification and shell events | 通过 | pending_alerts | 真实 VT 批次与脚本上下文切换，重载前事件仍触发桌面过滤和限速，模拟点击不进入新上下文。重载后四种回调各一次。 |
| src/window.zig:4429 | offscreen Direct2D floating window snaps, defers reflow and preserves the grid on zoom | 通过 | windows_grid_resize、windows_reload | 拖动延迟、缩放与字体重载，使用 GDI，未逐帧比对 Direct2D |
| src/window.zig:4498 | offscreen Direct2D theme and bold settings recolor existing indexed and RGB cells | 通过 | software | 同一 VT 帧按旧版顺序重载 TOML 和触发 F6/F7/F8，检查 10 组共 40 个色块中心像素。使用实心字形掩码，字体栅格化另测。 |
| src/window.zig:4516 | offscreen Direct2D URL styles follow OSC 8 policy and URL mode | 通过 | software | Windows、Linux 离屏验证六种线型的原版 6×3 点阵、1/2 px 笔宽、两种策略、进入与退出模式，覆盖 OSC 8 和明文链接 |
| src/window.zig:4606 | offscreen Direct2D scrollback indicator tracks history and hides at bottom | 通过 | software、windows_reload、x11_wheel_reload | 双端共享渲染和窗口位置、隐藏通过，旧 Direct2D 见 build/history/zig-recolor-names.log |
| src/window.zig:4823 | fixed window reload updates the primary font and preserves temporary taskbar identity | 通过 | windows_font_reload、gdi_render | 缺失首选字体时按 Consolas 的 18、20、16、14px 核对固定窗口内 PTY 行列，跨重载保留临时标识并恢复新值。 |
| src/window.zig:4871 | automatic log color follows the child's real ConPTY stderr mode | 通过 | windows_log_color、hosted_io | Windows 真实 ConPTY 六组模式与 NO_COLOR 组合通过，保留提示符且后续行不串色。缺失程序报告 program not found 和文件名，区别于旧版 SpawnFailed。Linux PTY 和两端托管重定向通过 |
| src/window.zig:4911 | modified printable keys accept one Unicode scalar from Windows | 通过 | keyboard | ToUnicodeEx 返回值解析，中文、代理对、孤立代理项、两个字符、死键和异常长度 |
| src/window.zig:4922 | modified printable keys reach ConPTY through the window keyboard handler | 通过 | control_keys | Windows ConPTY 子进程切换高位、普通和 ESC 前缀模式并用 ReadConsoleW 核对中英文及适用的代理对，rc4-ctrl/control.xml 连过三次。原用例附带的闪窗、指针和 AppID 断言未在同一进程复现 |
| src/window.zig:5079 | window disarms the text timer when blinking content leaves the viewport | 通过 | reflow、software、windows_reload、x11_wheel_reload | 双端滚出再滚回重启亮相位通过 |
| src/window.zig:5083 | live search coalesces output and rechecks the selection on commit | 通过 | search、windows_hint、x11_search_ime | 旧版用 150 ms 定时器，现版按绘制刷新。两次输出合并刷新，重复刷新无工作，提交后不再刷新。Windows 在重绘前提交，X11 检查命中、失效与退出像素。双端无命中保留原主选区，大小写变化时提交最新文本。 |
| src/window.zig:5087 | offscreen Direct2D cursor blink restarts on output only | 通过 | software、windows_reload、windows_overlay_palette、x11_wheel_reload | 双端光标计时及输出重启通过。Windows 真实 ConPTY 下同时显示闪烁文字和光标，光标隐藏、文字变暗后仅输出 CSI D，光标恢复而文字保持暗相。 |
| src/window.zig:5091 | offscreen Direct2D restores the application cursor after Win32 focus changes | 通过 | windows_reload、x11_wheel_reload | 双端默认、unchanged、hollow、none 失焦与恢复像素通过 |
| src/window.zig:5235 | acrylic requires a translucent theme and system transparency effects | 通过 | software、windows_opacity | 通过。四组开关组合验证模糊条件，窗口检查 DWM 属性和预乘背景。6f9e94a 在独立 Windows 沙盒通过 windows_composition，透明模式两组细/粗对比 127/127，不透明模式 0/0。 |
| src/window.zig:5242 | configured weight, per-face antialiasing and color emoji reach the window | 通过 | gdi_render、ft_font、windows_font_desktop | 原版见 build/history/zig-antialias-names.log。新版检查常规与粗体的中间灰度、GDI 字重和表情色彩。Windows gdi_render 用独立 Direct2D 目标核对笑脸、心形与 VS16、背景切换及还原，另测私用区缺字在不同底色上的像素。按旧配置组合回读软件 DIB 与 WARP 交换链，覆盖 gamma 开关、H 字形平滑边缘、常规与粗体笑脸、蓝底 VS15 与 VS16 心形，三轮通过。windows_font_desktop 在可见沙盒三轮 36 帧逐像素核对 GDI、WARP 与软件参考图。修正线性覆盖后，32px Consolas 常规和粗体 H 的绿色通道总和分别为 37329、50224，与旧 Zig GammaInk 单通道逐点比对 1368 点全部一致，桌面 12 帧通过（rc24-confirm）。 |
| src/window.zig:5400 | offscreen Direct2D cursor thickness and underline position follow font metrics | 通过 | software、gdi_render、ft_font | 40px 行高独立验证默认、3px、20px 下划线光标和 3px 竖线。两端实际字体在 96、144、192 DPI 逐像素检查 3px 光标和正文装饰线 |
| src/window.zig:5445 | offscreen Direct2D short rows contain decorations and cursor through partial erasure | 通过 | software | Windows 和 Linux 共享软件渲染。1、2、3px 行高分别检查双线、波浪线、URL、下划线与空心光标，擦除与还原仅重绘目标行，逐像素对照整帧，另测跨行移动、背景切换 |
| src/window.zig:5511 | offscreen Direct2D scRGB color glyph edges preserve linear premultiplication | 通过 | software | 双端检验预乘色 (128,64,0,128) 在黑底得到 (188,93,0)，不透明原色不变、透明颜色清零。验证合成结果，当前实现不使用旧版中间纹理 |
| src/window.zig:5519 | offscreen Direct2D scRGB white glyph coverage is independent of black background opacity | 通过 | gdi_render | Windows 32px 白 H 在实黑、半透明黑与蓝、Sixel 蓝底和普通不透明输出对照。当前透明路径为预乘 sRGB DIB，转为线性贡献后容差 2/255，未直接读旧版 scRGB 浮点缓冲。 |
| src/window.zig:5573 | offscreen Direct2D linear blending lightens glyph edges on both backgrounds | 通过 | gdi_render、ft_font、software | 双端实测黑白互换的 A，边缘绿色通道总值增加，端点不变。另测灰阶、LCD 和预乘彩色像素 |
| src/window.zig:5616 | offscreen Direct2D font weight and system emoji fallback reach WARP pixels | 通过 | gdi_render、windows_font_desktop、sized_text、ft_font | 原版见 zig-emoji-blink-names.log。Windows 两种伽马下验证字重、彩色字形和闪烁暗相绿色下划线。旧 GammaInk 掩码路径已移除，现版注入 600×600 无效帧，检查旧帧不可重放，重建空白 WARP 目标后核对整帧 RGB 与桌面。Windows 和 Linux 验证 OSC 66 两种顺序和两种宽度。 |
| src/window.zig:5733 | offscreen Direct2D WARP swap chain depth and resize | 通过 | gdi_render、timer_script、software（部分） | 回读 WARP 8/10/16/自动色深，逐像素核对缩放、光标、文字增删、彩色 emoji、选区和 Sixel，脚本 1px→4px 与无效值回滚。当前透明路径为 ARGB，选区保持不透明，纯 Sixel 扩展按变化行重绘，混合长字簇或动态调色板仍走全帧。四档色深复测图像从第三行移入第二行选区，透明像素露出选区，旧行及移除后全帧恢复。三行图像已验证隐藏光标与擦除中间色带后其余行不变，sixel_frame 验证增删、替换及跨行移动与全帧像素一致，删除中间行只重画该行。四档 WARP 验证删除图像的 Present1 范围及重定向后完整恢复，8 位硬件和 WARP 桌面核对相邻行。WARP 四档各测五种透明度与局部更新，完整核对预乘颜色及 Alpha，桌面验证 FP16 和 10 位 A2 量化。旧 Zig 在 all 模式下改变选区透明度，现版 software 测试要求选区不透明。 |
| src/window.zig:5984 | offscreen Direct2D retained buffers do not downgrade high precision on resize | 通过 | gdi_render | WARP 保留旧纹理从 160×84 调整至 180×96，10/16 位新交换链格式、首末像素读回通过 |
| src/window.zig:6008 | offscreen Direct2D forced DXGI resize failure releases damage state and survives software resizes | 通过 | gdi_render | 持有 WARP 后缓冲触发缩放失败，检查资源释放与新帧边角。修复透明度切换清空回退标志后，三次软件缩放及闪屏通过。 |
| src/window.zig:6050 | DXGI presentation and resize recover through a software target | 通过 | windows_recovery_warp | 可见窗口先正常缩放再持有后缓冲强制回退，实测 OSC 背景及选区重置、Sixel、四种光标、闪屏和透明度。 |
| src/window.zig:6054 | hardware DXGI resize failure retains window pixels through software recovery | 通过 | windows_recovery_hardware | 确认实际驱动为 HARDWARE，同一窗口检查正常缩放、失败回退和重新绘制。若驱动自动降级则跳过。 |
| src/window.zig:6415 | search editing moves and deletes whole extended grapheme clusters | 通过 | search、grapheme、software | 双端通过组合重音、肤色、ZWJ、国旗及删除后重分组，Unicode 18 分段 853 条通过，检查字形参数及光标像素 |
| src/window.zig:6442 | search editing counts normalized paste bytes and preserves deliberate spaces | 通过 | search | 双端通过 CRLF 归一、连续空格及 4096 字节容量 |
| src/window.zig:6455 | search editing respects Unicode scalar boundaries, whitespace and capacity | 通过 | search | 双端通过中文空格、表情、按词移动及容量边界 |
| src/window.zig:6524 | Unicode entry edits six hex digits, rejects non-scalars and cancels | 通过 | software、control_keys、x11_wheel_reload | 双端编辑、非法值、取消和窗口配色通过，Windows 另测零字节与小键盘 |
| src/window.zig:6570 | OSC 7 local file URI and Windows path arguments | 通过 | config、windows_reload | 本地主机、路径解码、拒绝非法 URI 和盘符根目录引号通过，配置文件名带空格逐字回读通过 |
| src/window.zig:6608 | high resolution wheel retains fractions only for the same target | 通过 | keyboard | 双端 12 步通过 |
| src/window.zig:9319 | multi-click uses the system timeout and locality across message clock wrap | 通过 | reflow、windows_reload | 计时回绕、位置和超时通过，窗口消息注入通过 |
| src/window.zig:9333 | notification helper IDs cannot cross backend changes during TOML reload | 通过 | windows_reload、notice_command | 同配置保留 ID，关闭命令、环境变更和清除丢弃旧 ID 通过 |
| src/window.zig:9366 | OSC 99 split PNG upload produces a red Windows icon and session-local cache | 通过 | vt_adapter、windows_reload、notice_helper | 双端分包、替换、淘汰、会话隔离、重置、助手读取和清理通过。Windows 模拟托盘收到同一 HICON，实际绘制中心为红色。指定缺失助手时，Windows 文件事件和 Linux inotify 均确认同一临时 PNG 创建后在会话退出前删除（rc25-notice-failure） |
| src/window.zig:9455 | OSC 99 sound fields select one Windows cue or delegate to the helper | 通过 | windows_reload | 核对八种名称、无效字段、助手映射和 Windows 提示音类型，未实际播放 |
| src/window.zig:9480 | system cursor resources load for every terminal pointer shape | 通过 | windows_reload | 13 种系统指针资源加载通过，隐藏窗口模拟指针位置和显示接口 |
| src/window.zig:9485 | only active notification clicks request activation | 通过 | windows_reload | Windows 注入托盘接口验证过期编号、超时、隐藏、菜单转义、标题、静音和点击应答，独立沙箱 tray-click 实测系统通知显示、点击回调及前台恢复。tray-focus 覆盖四种激活事件，过期、超时、无焦点和重复事件均不恢复窗口 |
| src/window.zig:9537 | URL labels filter without ambiguous prefixes at alphabet boundaries | 通过 | links | 双端核心通过，六组字符集和八种数量边界逐对验证 |
| src/window.zig:9561 | URL labels and named regex copy only paste with Shift on the final key | 通过 | windows_hint、links、x11_wheel_reload | 两类标签各五组输入，核对剪贴板、括号粘贴字节、十个标记、主选区、重绑和子进程退出码 42。Linux 验证数字与标点选择及 URL 末键插入 |
| src/window.zig:9651 | URL labels route named regex copy bindings to distinct captures | 通过 | windows_regex、x11_regex | 原始两行文本、12 标签和 F6/F8/F7/F8 四次独立剪贴板断言 |
| src/window.zig:9681 | URL labels filter and copy from the frozen viewport | 通过 | links | links 核对冻结、筛选、重复地址、OSC 8 分组与换行。x11_wheel_reload 验证复制后粘贴，windows_hint 用 F6 命名正则与 F8 普通链接分别核对字母、数字、分号和 Shift 组合的隔离剪贴板，windows_regex 核对独立捕获。见 rc3-win.xml 与 rc3-linux.xml |
| src/window.zig:9918 | OSC 52 keeps primary and isolated clipboard replies separate | 通过 | windows_osc52 | 隔离剪贴板、双目标回退、中文和 BEL/ST 回复通过 |
| src/window.zig:10017 | OSC 52 delayed owner message invalidates a pending grant without publishing clipboard data | 通过 | windows_osc52 | 隔离 WM_RENDERFORMAT 保留与撤销授权通过 |
| src/window.zig:10092 | OSC 52 clipboard limits precede allocation and failed writes preserve primary selection | 通过 | windows_osc52 | 64 KiB UTF-8 边界、超限拒绝和双写失败保留主选区通过 |
| src/window.zig:10133 | script and selection copy share Unicode clipboard blocks without publishing | 通过 | control_keys | 隔离剪贴板验证选择与右击链接复制。146b8cb 补齐脚本读写。按用户确认，写入同步，读取改用 Promise，每次确认，旧同步调用不兼容。rc359.log、rc360-audit-linux.log 的 timer_script 复核中文、emoji、CRLF、空字符串、NUL 和类型错误。windows_osc52 用进程内提供器检查权限、失焦、重置、剪贴板变化及确认前零读取。x11_script_clipboard 在独立 Xvfb 经真实脚本和选区核对允许、取消、失焦和重置。 |
| src/window.zig:10365 | multi-button mouse capture copies to the configured targets on release in either direction | 通过 | control_keys、windows_ime、x11_target_* | 四目标双向拖选通过，Windows 模拟系统剪贴板并读回 PTY，X11 私有显示服务独立读取 |
| src/window.zig:10369 | multi-button mouse capture and search share configured word boundaries | 通过 | windows_words、search | 隔离桌面首次绘制前后双击、Ctrl 双击与搜索扩展共用四组分隔符。两端核对查询文本 |
| src/window.zig:10373 | multi-button mouse capture preserves quote, row and rectangle extension modes | 通过 | windows_reload、x11_selection | 两端 12 组及未闭合引号扩展通过，Windows 共 17 组逐次核对当前选区和内部主选区、松键后拖动和捕获释放，X11 读 PRIMARY |
| src/window.zig:10431 | high resolution wheel scrolls the viewport and respects mouse tracking | 通过 | control_keys、x11_wheel_reload | 主屏窗口、备屏倍率、余量及跟踪滚轮通过。windows_wheel_axes 配置左右滚轮映射，交替注入两轴半格事件。3b29a71 第 2–4 步丢失余量，分轴累计后偏移 0、0、1、2、1、0 连续五轮通过（wheel-repeat.log） |
| src/window.zig:10487 | multi-button mouse capture routes middle paste and remapped zoom | 通过 | windows_words、windows_reload、x11_wheel_reload、x11_overlay_palette | Windows 验主选区粘贴、冲突拒绝、改键后中键放大消息和 Ctrl+中键粘贴、Ctrl 滚轮放大还原。X11 验主选区进入查询后匹配状态变化 |
| src/window.zig:10531 | search editing and scrollback bindings preserve query and viewport boundaries | 通过 | search、vt_adapter、config、windows_reload、x11_selection | 普通模式和搜索模式的 11 步首行序列、主备屏查询与光标保留、20 步组合字符编辑、两种向前删词绑定均已核对。搜索逐步断言走共享绑定和 VT，窗口翻页另测。 |
| src/window.zig:10616 | search editing extends matches, pastes, enters codepoints and recalls the last query | 通过 | search、windows_hint、windows_ime、x11_search_ime、x11_wheel_reload | 两端窗口从多行剪贴板、主选区和 U+1F980 构造查询，取消再召回。Windows 逐步核对字符、单词、空白、跨行扩展和大小写双向循环，提交后主选区与剪贴板独立。X11 独立选择所有者应答，核对提交后的 PRIMARY 和 PTY 无额外字节。 |
| src/window.zig:10702 | URL labels yield to cancel and toggle bindings until rebound | 通过 | links、windows_regex | OSC 8 别名的 T 标签与详情逐字符核对，Esc、Ctrl+C/G/D 取消，改绑 F9 切换和 T 取消，再改回 Escape 后 T 复制地址 |
| src/window.zig:10749 | prompt navigation keys respect scrollback boundaries | 通过 | vt_adapter、config、windows_reload、control_keys、x11_selection、x11_wheel_reload | 两端首行序列、主屏跳转、备用屏按键放行通过。Windows 验证 Z/X 未被快捷键拦截，Linux 另验 PTY 字节 |
| src/window.zig:10775 | font zoom keys increase decrease and reset with main and keypad keys | 通过 | config、windows_reload、x11_wheel_reload | 主键区和小键盘映射、窗口尺寸往返及固定窗口时 PTY 列数通过，逐键窗口组合未穷尽 |
| src/window.zig:10804 | bell actions respect focus and independent command and notification limits | 通过 | config、software、windows_reload、x11_wheel_reload | 双端配置测试通过焦点条件、200 毫秒响铃和各 1 秒的命令与通知限制。真实窗口验证命令执行、闪屏、通知抑制和恢复。旧 Zig window.zig:10816 将 notification_command 置空以避免系统横幅。rc432soft-win.log 和 rc430.log 已核对派发与限流，Windows a91a770 软件包 rc434-432soft 经隐藏 Sandbox（禁用剪贴板重定向）实测。rc449 脚本未运行，rc450–453 UI Automation 未识别正文，rc453 截图已有横幅。rc454-desktop/out-*/banner.log 中 Shell_NotifyIconGetRect 第 9–22 次采样（从 0 起）返回成功，前后均无图标。已核对 before.png、shown.png、dismissed.png，响铃后出现 Termole / Terminal bell 横幅并在窗口关闭前消失。Linux rc430 解包程序与构建产物逐字节一致。独立 Xvfb、私有 dbus-run-session 和临时 Dunst 1.12.2 下，rc460.png 显示正文，默认环境缺 utilities-terminal，手动关闭后已查到通知历史。rc462-task.sh 使用临时 GNOME 图标主题，rc462.png 核对图标和正文，rc462-daemon.log 记录超时 10000 ms，通知数量从 0 到 1 再自动归零，终端仍运行，rc462-history.json 保留正文。未安装系统包 |
| src/window.zig:10966 | multi-button mouse capture loss releases a long-press touch for the next contact | 通过 | windows_touch | 隔离 Windows 窗口合成主触点，核对 400/401 ms、选中 touch、捕获丢失、过期抬起和捕获变更 |
| src/window.zig:11020 | touch retains fractional cells and locks scrolling or dragging across timer wrap | 通过 | mouse | 双端核对余量、方向、手势锁定和 UINT32_MAX 回绕 |
| src/window.zig:11744 | offscreen Direct2D confirmation prompts use the grid without changing terminal history | 通过 | software、windows_osc52、x11_osc52 | 56×12 软件渲染核对底行授权栏、居中预览边缘和文字、选中项换色、历史逐字节不变。Windows GDI 和 X11 实测授权栏像素，未复用旧 Direct2D 后端 |
| src/window.zig:11807 | clipboard application commands and preview confirmations capture keyboard and mouse | 通过 | paste、control_keys、x11_osc52 | 验证默认拒绝、方向键后 Esc、Tab 回车、上下翻页和按下松开同一按钮。OSC 52 键盘授权、单行授权栏和调整大小时取消按下状态已验 |
| src/window.zig:11854 | clipboard application commands delegate sanitized confirmations to independent TUI contexts | 通过 | confirmation、windows_regex、x11_regex | confirmation、tui 两端已验独立上下文、六类净化请求、显式退出、超时异常拒绝及示例交互。config_include、confirmation 已验 TOML 声明文件路径及脚本加载，windows_dialog、windows_dialog_app 已验 Windows 真实粘贴与父窗口关闭，x11_dialog 系列已验 Linux 实际粘贴、异常、回退和关闭，windows_osc52_dialog 和 x11_osc52_dialog 已验剪贴板及主选区读授权、失焦及延迟返回。links 已验原生展开命令逐字符预览与持久模式清理。control_keys 已验普通链接取消、启动器参数快照和子进程，x11_wheel_reload、x11_overlay_palette 已验原生和脚本的键盘及鼠标选择。windows_regex、x11_regex 验证命名命令预览、取消与允许，使用隔离探针接收首捕获参数。 |
| src/window.zig:11911 | clipboard application commands size prompts by the widest display line | 通过 | paste | 共享布局对 short 和 10 个汉字验证 120×30 → 16×5 → 120×30，宽 24/16/24，行数 2/3/2。另用 links 直接验证链接确认。当前实现逐字节显示转义后的目标，120×30 可完整显示并允许 Enter，16×5 显示 URL too long. Esc 并拒绝 Enter，恢复尺寸后允许打开。与旧 Zig 按显示列宽换行不同 |
| src/window.zig:11926 | clipboard application commands show safe preview controls and wrap narrow grids | 通过 | paste | 两端验证 7–89 列的中文、CRLF、CR、ESC、双向控制符、双格 emoji、按钮边界和 10×2 禁用确认 |
| tests/clipboard.zig:1 | isolated delayed clipboard invalidates a pending grant during rendering | 通过（沙箱本地执行原探针） | windows_private_clipboard、windows_osc52、windows_osc52_dialog | 通过，禁用重定向的独立沙箱内原生窗口站及延迟渲染（station-ctest.xml） |
