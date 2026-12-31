# 本地验证

Windows 和 Linux 配置后先执行 `cmake --build <构建目录> --target termen_check --parallel 1`，再用 `<构建目录>/termen_check --build` 构建。入口在同一工作区串行调度测试、构建和基准。Linux 需要 xvfb-run 和 xauth。独立工具用 `<构建目录>/termen_check -- <程序> <参数...>`，不要嵌套调度或直接调用 CTest。隔离失败时保留待验。

按受影响平台验证。注明 Windows、Linux 和 macOS 各自的实测范围。

Linux 配置时若能找到 Xvfb、dbus-run-session、/usr/bin/python3、fcitx5、fcitx5-remote、xdotool 和 Fcitx 5 的 pinyin.conf，可运行 `<构建目录>/termen_check -R '^x11_pinyin$' --no-tests=error --output-on-failure`。需要 Fcitx 的 XIM、经典界面和拼音词库。测试在独立显示器、会话总线和临时用户目录中启动输入法，先选词，再移动光标、取消组词并按回车，检查两次候选窗位置及 PTY 原始字节。

Windows 配置时若 PATH 中有 Clink，运行 `<构建目录>/termen_check -R "^(windows_clink|control_keys|keyboard)$" --repeat until-fail:5 --output-on-failure`。检查输出中确有 `windows_clink`。它在独立桌面用 CMD /d、临时 Clink 配置和历史启动，向 C 视图发送按键，检查两次反向搜索提示及匹配命令。第一次按 Ctrl+G 取消后执行新命令，第二次按回车后再执行结束标记，核对文件内容严格按 hit、cancel、hit、done 排列。此用例不读取用户的 CMD 启动脚本。

Windows 批量验证使用构建目录内的 `termen_check.exe`。例如在单配置 Release 构建中执行以下命令。

```powershell
build\termen_check.exe
```

启动器调用配置时使用的 CTest，强制串行执行，保留各项的时限、断言和退出状态。CTest 和子进程都在私有桌面运行。启动器保持一个隐藏窗口，避免逐项启动和销毁 Windows 文本服务，最后等待窗口销毁并报告耗时。私有桌面不隔离剪贴板。

Windows 上用 `termen_check -R "^windows_private_clipboard$" -V` 检查延迟渲染和授权撤销。探针仅访问新建的不可见窗口站。创建被拒绝时退出 77，记录为未验。私有桌面共享宿主剪贴板，禁止回退。不要自动提权。

用 `termen_check -R "^(paste|confirmation|tui)$"` 检查粘贴字节和确认逻辑。真实 Shell 粘贴、键盘布局切换、前台输入法、可见呈现与恢复须另行记录人工结果。每次前台操作须先明确范围、时间并取得批准。

### Windows 可见桌面人工验收

以下四项读取实际屏幕或检查可见交换链，只供已获批准的人工验收。私有桌面无法证明窗口在显示器上可见。默认 CTest 继续运行 `gdi_render`、`windows_recovery_offscreen` 和 `windows_opacity`。

| 原用例 | 探针及参数 | 核对内容 |
|---|---|---|
| `windows_font_desktop` | `gdi_render_test.exe desktop-fonts` | 字体屏幕像素与参考帧一致，局部更新范围正确 |
| `windows_recovery_warp` | `presentation_test.exe warp` | WARP 可见呈现、调整大小及故障恢复 |
| `windows_recovery_hardware` | `presentation_test.exe hardware` | 硬件驱动可见呈现、调整大小及故障恢复 |
| `windows_composition` | `windows_opacity.exe <termen.exe> <tests/window.toml> desktop` | 屏幕合成像素、透明度和模糊效果 |

使用同一构建的程序，将占位符替换为绝对路径。在已解锁且窗口无遮挡的桌面上逐项记录构建、驱动、退出码和诊断。退出码 0 表示通过，77 表示未验，其他值表示失败。

Windows 上用 `termen_check -R "^(c_session|session_contract|script_abi|windows_render)$"` 验证当前调用方。`windows_plugins` 用隔离的剪贴板和确定的菜单选择验证右键、菜单键、复制结果、取消与异常回滚。`windows_plugin_popup` 在独立桌面运行当前 GUI，确认拖选和右键后目标线程进入原生菜单，再取消。独立桌面仍共享系统剪贴板，弹窗测试不执行复制。仓库自带的 windows_render 按进程 ID 查找窗口并检查客户区像素。

1. 修复缺陷前尽量复现。行为变化用现有测试框架补充正常、边界和失败路径。
2. 最后一次修改后检查格式、构建受影响目标并运行相关测试。按 [README](../../README.md) 使用 CMake 构建和 CTest 验证。
3. CLI 测试走公开入口。涉及管道会话时核对并发读写、原始字节、诊断分流、EOF、调用方退出、窗口关闭和进程退出状态。涉及 Server 时检查不同窗口和调用方之间的隔离。
4. 窗口、渲染、输入和选区的可见性结论必须有截图或像素证据。区分离线回放和真实桌面验收。无法访问桌面时明确标记未验。
5. 涉及配置和脚本时，检查加载失败能否保留有效环境、重复重载是否残留监听和定时器，以及现有会话是否保持。
6. 内存或并发风险在工具支持时使用 sanitizer。性能改动记录相同环境和工作负载下的基线与结果。
7. 文档或打包变更检查相对链接、锚点、安装清单及相关测试。检查最终 diff 中的无关修改、敏感信息、生成物和兼容性变化。

Windows 工作区带低完整性标签时，先用 `icacls` 检查生成的程序。若仅通过终端启动 WSL 或 winget 失败，在用户临时目录新建独立 CMake 构建树，对照同一探针。工作区内的编辑器夹具也可能只能写入工作区，将测试进程的 TEMP 和 TMP 指向夹具可写目录。不要修改系统完整性标签。记录构建路径和实际跳过项。

先报告结果，再列出实际执行的检查及未验证事项。验收证据齐全后才能声明相应功能通过。

## Windows 托管与粘贴回归

在同一构建目录，用 `termen_check --build --target termen hosted_process login_probe process_reload_test windows_pty_contract` 构建，再用 `termen_check -R "^(hosted_.*|spawn_.*|server_ready|windows_tui)$" --output-on-failure`。测试通过真实窗口、子进程和控制台观察结果，PowerShell 仅作为被测 Shell。

## Windows 本地 CI

新建 Ninja Release 目录，使用 x64 MinGW-w64 GCC 15 或更新版本。只引导构建 termen_check 后，在仓库根用 PowerShell 7.3 以上运行 `./tests/windows_ci.ps1 -Build build/ci`。该入口负责依次调用调度器，不能再套一层调度。先单独构建和验证解析器，再做默认构建、CLI、集成与分发检查。核对 parser.xml、fast.xml、integration.xml、contract.json、build.log 与 dist/termen.exe.sha256。CTest 标签决定测试范围。关键用例缺失、报告为空、名称重复、跳过或失败均不通过。

截图工具按需用 `build/ci/termen_check.exe --build --target termen_capture` 构建。脚本从 TERMOLE_CHECK_RUNNER 所在目录查找工具。
