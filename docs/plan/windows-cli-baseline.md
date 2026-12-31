# Windows CLI 基准 · 阶段 01

## 复建与证据

Windows x64，main 60c7fc1 加未提交的上轮 CLI 整改。HEAD 单独不足以复建。在空白副本应用本地 build/ref01/base.patch 并解开 extra.tar 即得登记新 CTest 前的源码。未纳入用户的图标草稿。该目录只留作本机证据，后续使用独立构建树。CMake 4.4.4、Ninja、MinGW UCRT GCC 16.2.0。以下为单次墙钟观测，不能作为性能阈值。

```powershell
cmake -S . -B build/ref01 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/ref01 --target termen_check --parallel 1
$b = 'build/ref01'
$env:TERMOLE_CHECK_RUNNER = (Resolve-Path "$b/termen_check.exe").Path
& $env:TERMOLE_CHECK_RUNNER --build --target release_artifact
& $env:TERMOLE_CHECK_RUNNER --build --target termen
& $env:TERMOLE_CHECK_RUNNER --build --target share_test hosted_window login_probe process_reload_test windows_pty_contract legacy_window_test
& $env:TERMOLE_CHECK_RUNNER -R '^(cli_help|version|licenses|share_metadata|config_cli.*|hosted_io|hosted_geometry|legacy_window)$'
& $env:TERMOLE_CHECK_RUNNER -- pwsh -NoProfile -File tests/cli/windows_contract.ps1 -Exe "$b/dist/termen.exe" -Report "$b/observations.json"
```

配置 7.33 s，调度器 4.80 s，制品 102 步 57.33 s，无改动 0.12 s，探针 5.39 s。dist/termen.exe 0.3.2 共 8137674 字节，SHA-256 为 fac30f5ed115179e80bc9655a43f6d449cabe888dc3fbca77e53158321e25221。clean、noop、probes、suite 的日志在同目录。私有桌面原有 15/15 通过，CTest 29.96 s。制品 35 次调用分别保存 argv、状态、两路输出和 stderr 十六进制。登记后单跑 windows_cli_contract 通过，1.68 s。该测试独立于生成表，检查帮助未发布 PID、脚本与子进程实际收到的参数和退出码。原有 hosted_io 另验重载、空串、引号、尾反斜杠、中文、环境与托管窗口。

## 调用清单

依据 apps/cgui/cli.h 的 parse_cli，按入口顺序列出。除标明外为普通窗口路径。下表 = 表示长名也接受等号形式，短名默认分词。客户端子集以 src/ipc/hosted.cpp 的 validate_window 为准，不能假定本地全部可转发。

|入口或选项|值、边界与作用|
|---|---|
|Windows --c-gui|首位兼容入口。legacy_window.c 的 parse_legacy_window 两遍读取 --config、--no-config 与命令行，--program、--font、--font-size、--theme、--width、--height、--title、--columns、--rows、--opacity 接值，--smoke、--center、--borderless 为开关，-- 后交程序。|
|-s --server、-p --print-pid=、-S --log-no-syslog|前缀组，服务与目标不可重复，目标或兼容开关要求服务。server.cpp 负责就绪通知，目标可为文件或描述符。|
|--client PID、-N --no-wait、-E --client-environment|允许前置日志选项。hosted.cpp 校验并发送，macOS 不托管。等待默认开启，-E 发送客户端环境，--env 显式赋值优先。服务端须独立验证。|
|reload PID、cli list、cli info|help.h、share.c。--server PID 限定查询，info 的 --current 和 --id ID 互斥，当前会话用 TERMOLE_SESSION_ID。--share 公开独立会话，托管窗口私有。重载用进程号，无需公开。|
|-m --maximized、-F --fullscreen、--borderless|前两者末次胜出。无边框独立。|
|Windows --gui、--close-on-exit、--icon=、--center、--x=、--y=|--gui 和关闭策略也适用于普通跨平台入口。失败保留排除管道与 JS。图标、带符号坐标不可重复，居中排斥坐标。|
|Windows --columns、--rows、--opacity、--profile、--no-config|行列 1–1000，透明度 10–100，值型不可重复。非管道行列隐式选窗口配置，与网格互斥。配置名要求路径且排斥禁用配置。窗口专用项排斥检查和 JS。--gui 下长 --config 可走旧配置，-c 不能简单等同。|
|-t --term=、-L --login-shell、-D --working-directory=、--cwd|终端类型非空，最后追加为覆盖，登录标志在配置后应用。目录只一次，兼容 --cwd 与 -D 配置失败分别返回 1、2。|
|-l --log-colorize、-d --log-level=|颜色可省略或附着 auto/always/never，长名用等号。级别 info/warning/error/none，短名也可附着。顺序生效。|
|-o --override=、--env、-c --config=、--script|覆盖按序，环境 NAME=VALUE 可重复并允许空值，排斥 JS 和检查。路径和启动脚本后值生效。原地重排 argv，config.c 重载借用覆盖数组及 term_override，必须跨越窗口生命周期。|
|-T --title、-a --app-id= --class=、-W --window-size-chars=、-w --window-size-pixels=|标题与标识后值生效。两种尺寸合计一次，宽x高。|
|-C --check-config|不可重复，排斥程序、管道、JS、共享、环境、保留。仍执行启动脚本。准备失败 230，语法失败 2，默认成功静默。|
|--pipe、--stderr、-H --hold|前两者不可重复，stderr 要求 pipe，管道要求程序或 JS。保留排斥管道、JS、检查和关闭策略。|
|-e、--、首个程序、--js FILE|程序后停止解释。JS 传参要求 --。独立 --js --help 有专页。子程序返回 2 也不追加用法。|
|--help、--version、--licenses|按入口和扫描位置处理，输出到 stdout。必需值可以消费 --help。内部 hosted_mode 为线程局部上下文，无公开开关。|

## 缺陷和待决语义

- unicodeName、unicodeValue 的 stderr 分别在双连字符后、左引号后截断，缺中文和右引号。阶段 02 检查完整字节。
- checkHelp 漏掉 check、aliases 已接受的终端类型、尺寸及身份。区分可校验与仅被消费的选项，不凭检查成功推断窗口效果。
- invalidLevel 为 2，clientOrder 同样的非法级别遇帮助却为 0。后者只记录，阶段 03 统一语法顺序。旧 --c-gui --theme bad 返回 2 但只报笼统错误。
- 保留兼容路径、--js --help 特例及检查模式已接受的调用。是否进一步收紧无实际效果的选项、统一旧配置行为需另决。本阶段未更改程序行为，验收通过。
