# 本地验证

Windows 和 Linux 配置后先执行 `cmake --build <构建目录> --target termole_check --parallel 1`，再用 `<构建目录>/termole_check --build` 构建。入口在同一工作区串行调度测试、构建和基准。Linux 需要 xvfb-run 和 xauth。独立工具用 `<构建目录>/termole_check -- <程序> <参数...>`，不要嵌套调度或直接调用 CTest。隔离失败时保留待验。

按受影响平台验证。注明 Windows、Linux 和 macOS 各自的实测范围。

Linux 配置时若能找到 Xvfb、dbus-run-session、/usr/bin/python3、fcitx5、fcitx5-remote、xdotool 和 Fcitx 5 的 pinyin.conf，可运行 `<构建目录>/termole_check -R '^x11_pinyin$' --no-tests=error --output-on-failure`。需要 Fcitx 的 XIM、经典界面和拼音词库。测试在独立显示器、会话总线和临时用户目录中启动输入法，先选词，再移动光标、取消组词并按回车，检查两次候选窗位置及 PTY 原始字节。

Windows 配置时若 PATH 中有 Clink，运行 `<构建目录>/termole_check -R "^(windows_clink|control_keys|keyboard)$" --repeat until-fail:5 --output-on-failure`。检查输出中确有 `windows_clink`。它在独立桌面用 CMD /d、临时 Clink 配置和历史启动，向 C 视图发送按键，检查两次反向搜索提示及匹配命令。第一次按 Ctrl+G 取消后执行新命令，第二次按回车后再执行结束标记，核对文件内容严格按 hit、cancel、hit、done 排列。此用例不读取用户的 CMD 启动脚本。

Windows 批量验证使用构建目录内的 `termole_check.exe`。例如在单配置 Release 构建中执行以下命令。

```powershell
build\termole_check.exe
```

启动器调用配置时使用的 CTest，强制串行执行，保留各项的时限、断言和退出状态。CTest 和子进程都在私有桌面运行。启动器保持一个隐藏窗口，避免逐项启动和销毁 Windows 文本服务，最后等待窗口销毁并报告耗时。私有桌面不隔离剪贴板。

Windows 原生延迟剪贴板测试 windows_private_clipboard 只访问新建的不可见窗口站。当宿主拒绝创建窗口站时，可在装有 Windows Sandbox CLI 和 pwsh 的机器上配置 -DTERMOLE_TEST_WINDOWS_SANDBOX=ON。此时测试只读映射探针，在禁网、关闭剪贴板重定向的临时沙箱中以普通用户身份复制到来宾本地再执行，检查来宾退出码并关闭该实例。退出码 77 在沙箱模式下也算失败。

若私有桌面上的输入和对话框测试集中超时，尤其是历史搜索已通过而关闭窗口失败，可用 Windows Sandbox 对照复测。先完整构建包含 Clink、两代 PowerShell 和输入探针的 Windows 测试套件。使用 PowerShell 7.3 或更高版本，传入包含 `clink_x64.exe` 的目录。省略 `-Package` 时使用构建目录中的程序。

```powershell
build\termole_check.exe -- pwsh -NoProfile -File tests/sandbox_text_services.ps1 -Build build -ClinkDir C:\Tools\clink -Package build\dist\termole.exe
```

脚本从 CTest 读取 12 项的命令和时限，只读映射测试夹具与当前 PowerShell 安装目录，在禁网且关闭剪贴板重定向的来宾中运行。来宾进程自然退出后核对耗时，超过原时限即使返回 0 也判失败。保留宿主结果并单列来宾结果。私有桌面的 `DestroyWindow` 曾在 Windows 文本服务清理期间阻塞，应用输入断言通过不能证明正常退出。

MinGW 同时指定 `-DTERMOLE_LEGACY_TEST_ROOT=<v0.1.1 源码绝对路径>` 和 `-DTERMOLE_TEST_WINDOWS_SANDBOX=ON` 后，全量构建并运行 `<构建目录>/termole_check -R "^windows_legacy_input$" -V`。配置阶段用 Git 在构建目录应用 `tests/legacy-input.patch`，原始源码保持不变。原宿主使用 ABI 3 头文件链接当前库，独立窗口通过 CLI 绑定 Shift+Insert 到系统剪贴板。宿主保留 Shift+Insert 的主选区绑定，另用 Ctrl+V 触发系统粘贴。两种入口都必须确认多行粘贴，检查括号模式 LF、普通模式 CR 及完整输入边界。测试禁用沙箱网络和剪贴板重定向，仅新建的结果目录允许写回。按日志中的 artifacts 路径查找两个入口各自的 27 张截图、断言报告及 ConPTY 输入记录。该测试记录适配后的行为，旧版无确认直发 CRLF 的结果另见历史测试映射。

Windows 可在配置 CMake 时传入 `-DTERMOLE_LEGACY_TEST_ROOT=<v0.1.1 源码绝对路径>`，再构建并运行 `<构建目录>/termole_check -R "^(cgui_smoke|t01_host_smoke|t01_standalone_smoke|t13_cli_applet|t14_cli_config|script_abi_stub|conventions_quickjs_size|legacy_window|cgui_product_.*)$" --output-on-failure`。前两个目标用旧头文件和宿主源码链接当前实现。`t13_cli_applet` 和 `t14_cli_config` 编译旧版 `cli_report_helper.cpp` 并用原 CMake 脚本检查当前程序，分别覆盖窗口参数与档案优先级、管道绑定诊断和错误回退。独立程序通过测试脚本向默认 Shell 输入拆分的标记，使用旧版 run_smoke.cmake 检查屏幕快照。`script_abi_stub` 使用原头文件、示例和 C 测试并启用 QuickJS，Release 下 `conventions_quickjs_size` 用原脚本检查该测试程序的 8 MiB 上限。常规 `script_abi` 使用当前头文件在 Windows 和 Linux 运行。`windows_plugins` 用隔离的剪贴板和确定的菜单选择验证右键、菜单键、复制结果、取消与异常回滚。`windows_plugin_popup` 在独立桌面运行当前 GUI，确认拖选和右键后目标线程进入原生菜单，再取消。独立桌面仍共享系统剪贴板，弹窗测试不执行复制。旧驱动按标题查找窗口，手工复跑该驱动时应先排除同名窗口。仓库自带的 legacy_window 按进程 ID 查找窗口并检查客户区像素。

1. 修复缺陷前尽量复现。行为变化用现有测试框架补充正常、边界和失败路径。
2. 最后一次修改后检查格式、构建受影响目标并运行相关测试。按 [README](../../README.md) 使用 CMake 构建和 CTest 验证。
3. CLI 测试走公开入口。涉及管道会话时核对并发读写、原始字节、诊断分流、EOF、调用方退出、窗口关闭和进程退出状态。涉及 Server 时检查不同窗口和调用方之间的隔离。
4. 窗口、渲染、输入和选区的可见性结论必须有截图或像素证据。区分离线回放和真实桌面验收。无法访问桌面时明确标记未验。
5. 涉及配置和脚本时，检查加载失败能否保留有效环境、重复重载是否残留监听和定时器，以及现有会话是否保持。
6. 内存或并发风险在工具支持时使用 sanitizer。性能改动记录相同环境和工作负载下的基线与结果。
7. 文档或打包变更检查相对链接、锚点、安装清单及相关测试。检查最终 diff 中的无关修改、敏感信息、生成物和兼容性变化。

Windows 工作区带低完整性标签时，先用 `icacls` 检查生成的程序。若仅通过终端启动 WSL 或 winget 失败，在用户临时目录新建独立 CMake 构建树，对照同一探针。工作区内的编辑器夹具也可能只能写入工作区，将测试进程的 TEMP 和 TMP 指向夹具可写目录。不要修改系统完整性标签。记录构建路径和实际跳过项。

先报告结果，再列出实际执行的检查及未验证事项。验收证据齐全后才能声明相应功能通过。
