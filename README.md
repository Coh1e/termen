# <img src="docs/termen.png" width="48" alt="門"> Termen

Termen 是一个使用原生窗口的终端模拟器。当前实现以 C 为主入口，复用项目历史中的 C++ 终端状态机和会话管理代码。三个平台共用 C 软件渲染器。Windows x64 优先使用内嵌的 Microsoft ConPTY 1.25.261109001，Linux 和 macOS 使用 POSIX PTY。Windows 首次启动会话时将运行库释放到 `%LOCALAPPDATA%\Termen\conpty-1.25.261109001`，加载前核对两个文件的内容。缓存不可用或内容不符时回退到系统 ConPTY，部分系统版本会自行应答或丢弃终端查询。实测 Windows 11 的系统 ConPTY 未转发 XTGETTCAP 查询（DCS +q5846），等待应答的程序会超时。遇到这种情况，请检查上述缓存目录是否可写、运行库文件是否完整。

[朱砂红方印](docs/icons/red.svg) · [墨黑方印](docs/icons/black.svg)。Windows 默认使用朱砂红方印。

## 下载与启动

[v0.3.1](https://github.com/Coh1e/termen/releases/tag/v0.3.1) 的文件名仍为 `termole.exe` 和 `termole-linux-x86_64.tar.gz`，命令名为 `termole`。从 v0.3.2 起，命令名改为 `termen`。从 v0.4.0 起，不再自动查找旧版配置。请将兼容的文件复制到新位置，或用 `--config FILE` 指定旧文件。QuickJS 保留 `termole` 作为 `termen` 的别名。

[v0.4.0](https://github.com/Coh1e/termen/releases/tag/v0.4.0) 提供 Windows x64 程序和 SHA256 校验文件。下载后直接运行 `termen.exe`。其他平台可从源码构建。对于提供 Linux x86-64 软件包的版本，解压 `termen-linux-x86_64.tar.gz` 后在 X11 或 XWayland 桌面运行 `./termen`，需要 Xlib、libxkbcommon、FreeType、Fontconfig、HarfBuzz 和匹配的系统运行库。构建时启用了 XRandR 的版本还需要 libXrandr。各版本的运行库要求见发布说明。运行 `termen --version` 查看版本。

## 命令行帮助与手册

运行 `termen --help` 查看总览。在模式或子命令后加 `--help` 查看对应选项，例如 `termen --server --help`、`termen --client --help`、`termen cli info --help` 和 `termen reload --help`。查询帮助不需要服务器 PID，也不会打开窗口。用 `termen --client 1 -N --help` 也能查看客户端说明，不会连接该进程。`termen -- PROGRAM --help` 则将 `--help` 传给子程序。

需要值的选项会消费下一个参数。例如 `-T --help` 会把 `--help` 用作标题。检查配置可用 `termen -C --help` 查看支持的选项。`--js FILE -- --help` 把 `--help` 传给脚本。

用法错误写入标准错误并返回 2。前面的非法日志级别会先报错。Windows 重定向的用法诊断使用 UTF-8，文件属性中的版本号与命令行一致。脚本如需提取版本号，请读取 `termen --version` 的第一行，后续行包含版权和许可信息。

在 Linux 上，从当前源码构建后可运行 `cmake --install build/native --prefix "$HOME/.local"`。将安装前缀的 `bin` 加入 PATH 后，运行 `man termen` 查阅手册。若系统未自动识别该前缀，可用 `man -M "$HOME/.local/share/man" termen`。

## 构建与测试

使用 CMake、C17 编译器和支持 C++23 的工具链。Windows x64 使用 MinGW-w64 和 Ninja，Linux 使用 X11、libxkbcommon、FreeType、Fontconfig 和 HarfBuzz 开发包。Ubuntu 可安装 `build-essential cmake ninja-build pkg-config libx11-dev libxkbcommon-dev libfreetype-dev libfontconfig-dev libharfbuzz-dev libcurl4-openssl-dev`。可选安装 `libxrandr-dev`，在支持 RandR 1.5 的 X11 服务上按窗口与显示器的重叠面积选择显示器，否则使用整个 X11 屏幕的尺寸。Linux 统一构建和测试入口需要 `xvfb xauth`，键盘布局测试还需 `x11-xkb-utils`。安装 `fluxbox` 后重新配置 CMake 可启用 `x11_window_manager`，在独立的 Xvfb 会话中验证全屏、最大化及还原后的窗口尺寸、PTY 行列数与首格像素位置。Linux 通知集成测试 `x11_notification` 还需 `dbus-daemon libsystemd0 python3-dbus python3-gi`，配置 CMake 时检查系统 Python 的模块。测试使用独立的会话总线和模拟通知服务。

~~~sh
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --target termen_check --parallel 1
build/native/termen_check --build
build/native/termen_check
~~~

以上命令适用于 Windows 和 Linux。Windows 可使用 `build\native\termen_check.exe`。入口串行调度同一工作区的任务，在 Windows 私有桌面或 Linux 独立 Xvfb 运行。需要剪贴板和可见桌面的测试见[本地验证](docs/agents/testing.md)。

Windows 下可用 `build/native/termen_check -R '^cli_parser$'` 单独验证解析规则，用 `build/native/termen_check -L hosted` 运行托管场景。后者需要 PowerShell 7 和相应的测试程序。

Windows x64 和 Linux x86-64 完成 Release 构建后，用 `build/native/termen_check --build --config Release --target release_artifact` 在 `build/native/dist` 生成本机制品和同名 `.sha256` 文件。Windows 生成 `termen.exe`，用 `Get-FileHash .\termen.exe` 对照校验值。Linux 生成包含 `termen` 和 `termen.1` 的压缩包，在制品目录运行 `sha256sum -c termen-linux-x86_64.tar.gz.sha256`，通过后用 `tar -xzf termen-linux-x86_64.tar.gz` 解压，运行 `man ./termen.1` 可直接阅读手册。该目标只生成本地文件。

Windows 和 Linux 配置时，CMake 为找到的 `nvim`、`hx`、`lazygit` 分别注册直接启动和 shell 启动测试。可通过 `-DTERMOLE_EDITOR_nvim=路径`、`-DTERMOLE_EDITOR_helix=路径`、`-DTERMOLE_EDITOR_lazygit=路径` 指定可执行文件。lazygit 测试还需要 Git，会在临时目录创建仓库。

Linux 配置时，CMake 为找到的 `tmux`、`fzf`、`htop` 和 `btop` 分别注册真实 PTY 测试。可用 `build/native/termen_check -L application` 单独运行。若程序放在独立目录，配置时追加 `-DCMAKE_PROGRAM_PATH=/path/to/bin`。缺少的程序不会注册测试，验收时请核对测试名称。Windows 找到 `fzf.exe` 后会注册 Session、嵌入窗口和独立窗口三项测试。

macOS 入口使用 AppKit 和 CoreText，需 Apple 开发工具及 macOS SDK，尚未实机验证。在不同系统上使用不同构建目录。Linux 已有 Make 时可以省略 `-G Ninja`。构建不需要额外脚本。Windows 生成 `build/native/termen.exe`，Linux 生成 `build/native/termen`。

## 运行

默认普通模式下 Ctrl+R 交给当前 Shell。Windows 上使用 Clink 时，按 Ctrl+R 后输入历史命令的一部分，回车执行，Ctrl+G 取消。纯 CMD 的历史功能与 Clink 不同。终端自身的回滚搜索默认使用 Ctrl+Shift+R。搜索词只显示在窗口内，不会写入窗口标题。

Windows 已移除旧启动入口 `--c-gui`。例如，使用 `termen.exe --gui --config=window.toml -- cmd.exe /d` 启动窗口。将原来的 `--program` 移到 `--` 之后，只保留程序名和参数。旧 `[window]` 已移除。请在 `[main]` 中用 `initial-window-size-chars` 或 `initial-window-size-pixels` 指定网格或客户区尺寸，用 `font` 和 `initial-color-theme` 设置字体和主题。Windows 支持 `center=true` 和 `opacity=70`。无边框可在 `[csd]` 中设置 `preferred="none"`。自动关窗参数 `--smoke` 已移除。

Windows 的 `--columns` 和 `--rows` 可独立设置普通窗口尺寸。普通窗口可直接指定位置、图标和透明度，不改变退出策略。与 `--pipe` 同用时须指定 `--gui`，不适用于 `--js` 和 `--check-config`。`--no-config` 跳过配置文件，保留脚本和命令行覆盖，不能与 `--config` 同用。旧版 `TERMOLE_CGUI_*` 窗口环境变量已移除，请改用正式配置或命令行选项。

Windows 可用 `termen.exe --gui --columns 40 --rows 12 --center --opacity 80 --borderless -- cmd.exe` 启动居中的无边框窗口。透明度参数表示不透明度百分比，范围见 `termen --gui --help`。`--icon FILE.ico` 设置窗口图标。`--x 90 --y 120` 用屏幕像素指定窗口左上角，可只指定一个坐标，支持负值，不能与 `--center` 同用。

`-c` 和 `--config` 的含义相同。`--cwd` 与 `-D` 使用相同的目录和错误处理规则。服务端已移除原本无操作的 `-S` 和 `--log-no-syslog`，请从启动命令中删去。

Windows 已移除 `--profile` 和 `[profiles.NAME]`。用 `termen.exe --config work.toml -- pwsh` 选择配置和程序，在 `[main]` 中通过 `include` 复用设置，在 `[environment]` 中设置环境。使用 `termen.exe -C -c work.toml` 检查配置。重载失败时保留原设置。

旧 `[pipe.*]` 已移除。请使用 `[key-bindings]` 中的 `pipe-visible`、`pipe-selected`、`pipe-scrollback` 和 `pipe-command-output`。`pipe-scrollback` 包含历史和当前屏幕。需要 Shell 解释时显式调用 Shell。

不带参数启动默认 Shell。可直接传入命令，也可以用 `-e` 或 `--` 标明命令起点。子进程结束后窗口关闭，Termen 返回子进程退出码。

~~~powershell
.\build\native\termen.exe -e cmd.exe
"hello" | .\build\native\termen.exe --pipe -e more.com
~~~

~~~sh
./build/native/termen -- /bin/sh
printf 'hello\n' | ./build/native/termen --pipe -e cat
~~~

用 `termen -L -- bash` 或 `--login-shell` 启动登录 Shell。也可以在 TOML 的 `[main]` 下设置 `login-shell = true`，默认关闭。Termen 给程序收到的 `argv[0]` 加上 `-`，由程序决定是否进入登录模式。此选项也作用于 `-e` 指定的命令，管道任务和内置 TUI 不受影响。

在 Linux 上，开启这一选项后，配置的 `shell` 按直接执行的命令和参数解析，支持引号和反斜杠转义。需要变量展开或管道时请显式调用 Shell，例如 `shell = "bash -c 'echo $HOME'"`。

给普通终端加 `-H` 或 `--hold`，例如 `termen --hold -- cmd.exe /d /c dir`，子进程结束后窗口继续显示输出，仍可搜索和使用快捷键。关闭窗口后返回子进程退出码。Server 托管窗口也支持这个选项。

Linux 普通终端在程序仍运行时关窗，会先向前台任务和终端进程组发送 `SIGHUP`，30 秒后仍未退出则发送 `SIGTERM`，再等 30 秒后强制结束。关窗时程序自行退出就返回其退出码，被信号终止则返回信号编号。Windows 主动关闭仍在运行的普通终端返回 130。`--hold` 不能与 `--pipe`、`--js`、`--check-config` 或 `--close-on-exit` 同用。

`--pipe` 要求提供命令。子进程的标准输入和输出连接调用方，标准错误默认在窗口中显示。添加 `--stderr` 可将标准错误也交给调用方。Windows 下，关闭标准输入后仍可通过窗口交互。启动 `--pipe` 的调用进程退出时，Termen 会结束对应任务。Linux 需要可用的 X11 显示器。

## 在 C 宿主中执行脚本

CMake 宿主可链接 `termole_script` 并包含 `<termole/script.h>`。使用 `TERMOLE_SCRIPT_OPTIONS_INIT` 初始化 ABI 1 选项，调用 `termole_script_create`、`termole_script_eval` 和 `termole_script_destroy`。每个上下文在同一线程串行使用，错误字符串用 `termole_free` 释放。每次求值的源码上限为 1 MiB，运行时内存上限为 16 MiB，执行约一秒后触发中断检查。该接口不提供宿主文件或进程 API。

Windows 选区菜单支持[Markdown 引用示例](examples/markdown-quote.js)。将示例放到可信的 `work.toml` 旁，在首个表头之前写入 `plugins = ["markdown-quote.js"]`，用 `termen.exe --gui --config work.toml` 启动。选中文字后右键、按菜单键或 Shift+F10，选择“复制为 Markdown 引用”。程序接管鼠标时优先向程序发送鼠标事件。

默认不加载插件。仅根表接受本地 `.js` 文件列表，每个文件最多 1 MiB，相对路径以 TOML 所在目录为准。命令同步返回后才提交剪贴板文本。异步命令或抛出异常的命令会丢弃暂存内容。

## 用内置 QuickJS 运行 TUI

`--js FILE` 在当前进程中运行单个可信 UTF-8 脚本，脚本参数放在 `--` 后。它与外部命令互斥。可用 `--borderless` 隐藏窗口边框，`-T` 指定标题，`-W` 指定初始网格尺寸。

~~~powershell
.\build\native\termen.exe --js examples/tui/hello.js
.\build\native\termen.exe --pipe --borderless -W 40x6 --js examples/tui/confirm.js
~~~

~~~sh
printf 'one\n中文\n' | ./build/native/termen --pipe -W 60x15 --js examples/tui/select.js
~~~

[hello.js](examples/tui/hello.js) 显示终端尺寸，按 Esc 退出。[confirm.js](examples/tui/confirm.js) 用 Tab 切换，按 Enter 确认。[select.js](examples/tui/select.js) 按行读取输入，用方向键选择并通过标准输出返回结果。

- `tty.write(text)` 只更新终端画面。`tty.size()` 返回列数和行数，`tty.width(text)` 估算文本列宽。
- `tty.onKey(fn)`、`tty.onMouse(fn)`、`tty.onResize(fn)` 分别接收键名或字符、鼠标事件和网格尺寸。
- `stdin.onData(fn)` 接收 UTF-8 文本块，`stdin.onEnd(fn)` 接收输入结束通知。`--pipe` 将 `stdout.write(text)` 交给调用方，加上 `--stderr` 后也会转发 `stderr.write(text)`。其余输出显示在终端。当前结果写入是同步的，调用方应及时读取。
- `args` 和 `env` 提供参数和环境快照。可用 `setTimeout`、`setInterval` 及对应清理函数，最多同时登记 64 个定时器。`exit(code)` 结束程序并返回退出码。

TUI 与启动配置使用独立的 JavaScript 环境。TUI 不提供宿主 `termen` 对象，也不加载其他模块。脚本可以读取进程环境，勿运行来源不明的脚本。

## Sixel 图像

Windows 和 Linux 默认解码终端程序发送的 Sixel 图像。可在 `[tweak]` 设置 `sixel = false` 关闭显示，在 `[colors]`、`[colors-dark]` 或 `[colors-light]` 设置 `sixel0` 到 `sixel15`，例如 `sixel15 = "ab1256"`。调色板修改用于后续图像。

单个图像的 DCS 负载上限为 4 MiB，宽高各不超过 10000 像素，总面积不超过 16777216 像素。按单元格保存图像，擦除和滚动会带走对应的图块。更改字体或窗口大小时，已有图像可能按新网格裁剪或分开。

## 启动配置

Windows 原生窗口支持在 `[csd]` 中设置 `double-click-to-maximize = false`，禁用双击标题栏最大化或还原。Windows 11 上可用 `color`、`button-color`、`border-color` 分别请求标题栏背景、文字和边框颜色，值为六位 RGB 字符串（如 `"123456"`）。Linux 由窗口管理器控制原生装饰。

在 `[csd]` 中设置 `preferred = "none"` 可请求无装饰窗口。未指定自绘设置时，`"server"`（默认）和 `"client"` 都使用原生装饰。设置 `hide-when-maximized = true` 可在最大化时隐藏标题栏，还原时恢复。X11 上这些请求由窗口管理器执行。

Windows 在 `[csd]` 中指定 `font`、`size`、`button-width` 或单个按钮背景色时启用自绘标题栏。高度和按钮宽度默认均为 26，按 DPI 缩放。`size = 0` 隐藏标题栏。标题字体按高度的一半取整，忽略字体描述中的字号和终端缩放。可分别用 `button-minimize-color`、`button-maximize-color` 和 `button-close-color` 设置按钮背景色。X11 仍使用窗口管理器的标题栏。

`[csd]` 下的 `border-width = 3` 会在内边距外绘制三单位宽的边框，Windows 按 DPI 缩放。颜色依次取 `border-color`、`color`、终端前景色。全屏、无装饰以及配置了 `hide-when-maximized` 的最大化窗口不绘制这圈边框。

在 `[main]` 中可以单独调整字符网格和字形位置。裸数字按点计算，带 `px` 的字符串使用设备像素。下例将每行设为 32 像素，字距增加 3 像素，文字左移 1.5 点并下移 3 像素。

```toml
[main]
line-height = "32px"
letter-spacing = "3px"
horizontal-letter-offset = -1.5
vertical-letter-offset = "3px"
underline-offset = 1.5
underline-thickness = "2px"
strikeout-thickness = 1.5
```

行高随字体缩放，间距和偏移保留指定单位。下划线偏移从基线向下计算。行高和线宽必须为正，字距和偏移可为负。网格宽度至少为 1 像素。单列字形默认可以向右伸入同背景的相邻一格，邻格的文字、选区和光标优先显示。在 `[tweak]` 中设置 `overflowing-glyphs = false` 可将字形裁剪到自身列宽。双列字符仍占两格，最右列的字形不会画到窗口边距。

在 `[main]` 中用 `workers` 限制位图缩小和闪屏混色的并发数。省略时按可用处理器数和工作量自动选择，`0` 或 `1` 只用调用线程，较大的值包含调用线程。小图像仍串行处理。

`[tweak]` 的 `scaling-filter` 默认是 `"lanczos3"`，用于 Windows 单码点字形的内嵌位图缩小和 Linux 彩色位图字形缩小。可选 `none`、`nearest`、`bilinear`、`impulse`、`box`、`linear`、`cubic`、`gaussian`、`lanczos2`、`lanczos3` 和 `lanczos3-stretched`。`none` 让 Windows 使用常规字形路径，Linux 按原来的像素取样方式适配单元格。

在 `[tweak]` 设置 `render-timer = "osd"` 可在右上角查看每帧绘制耗时（微秒）。`"log"` 只写警告日志，`"both"` 同时显示和记录，默认 `"none"` 关闭。计时不含绘制计时标签和窗口提交的时间。计时期间会重画整帧。关闭计时后也可以用 `damage-whole-window = true` 强制整帧重绘，默认值为 `false`。

独立窗口可以在 `[tweak]` 中调整 PTY 连续输出的重绘时机。以下为默认值，单位为纳秒。

```toml
[tweak]
delayed-render-lower = 500000
delayed-render-upper = 8333333
```

每次输出后等待约 0.5 毫秒空闲，再刷新画面。持续输出时，从这一批首次写入算起，最多等待约 8.33 毫秒再请求重绘。两项均接受 0 至 16666666 的整数，任一为零时关闭合并。启用时下限必须小于上限。窗口调度、同步输出模式和绘制耗时会影响最终可见时间。

可以临时覆盖配置，例如 `termen -C -d info -o locked-title=true --override=scrollback.lines=5000` 会检查配置并把成功消息写到标准错误。去掉 `-C` 即可启动。独立窗口和托管窗口都支持 `-o`、`--override` 和 `--override=`。重载时仍保留 `-T` / `--title` 和 `-a` / `--app-id` / `--class` 指定的值，未指定的字段随配置更新。参数形式是 `[表名.]键=值`，省略表名时使用 `main`。含空格的参数请在 Shell 中整体加引号。

覆盖项在 TOML 和启动脚本之后按顺序应用。专用的尺寸、启动模式和工作目录参数优先。重新加载配置时会再次应用覆盖项，`spawn-terminal` 也会将它们传给新窗口。字符串按字面值读取，包含等号的值只在第一个等号处分隔。四种 `pipe-*` 键盘动作可用 `--override` 传入完整 TOML 字符串数组。

使用 `-d` 或 `--log-level` 控制窗口日志。默认 `warning` 显示警告和错误，`error` 只显示错误，`none` 关闭窗口日志，`info` 还报告配置校验成功和会话启动。参数用法错误仍会显示诊断和相应的帮助命令。子进程的标准错误独立于该设置。`-l` 或 `--log-colorize=auto` 默认仅在标准错误连接终端且 `NO_COLOR` 为空或未设置时为 `termen:` 前缀着色。Windows 还要求控制台启用 VT 输出。`-lalways` 强制着色，`-lnever` 禁用着色。托管窗口按客户端的标准错误和环境判断。

用 `-c FILE`、`--config FILE` 或 `--config=FILE` 指定 TOML 文件。省略时优先查找 `$XDG_CONFIG_HOME/termen/termen.toml`，没有绝对路径的 XDG 配置根时使用 `~/.config/termen/termen.toml`。Windows 在该文件不存在时还会查找 `%APPDATA%\Termen\termen.toml`。这些文件均不存在时使用内置设置。显式文件缺失、语法错误和未知键会阻止启动。可先用 `termen --check-config -c FILE` 检查配置。

~~~toml
[main]
title = "开发窗口"
initial-window-size-chars = "100x30"
font = "Consolas:pixelsize=18"

[colors]
foreground = "daeeff"
background = "123456"
~~~

Windows 和 Linux 下，双击按词选择，Ctrl 加双击只按空白分词。三击选择成对引号内的内容，没有匹配时选择逻辑行。四击直接选择逻辑行。Ctrl 加左键拖动可框选，右键拖动可调整选区。拖选时把指针停在文本区域上方或下方可自动滚动，离边缘越远滚动越快。

Ctrl+Shift+N 打开新终端，可在 `[key-bindings]` 中重设 `spawn-terminal`。托管窗口打开的新终端仍由同一 Server 管理，独立窗口则启动独立进程。新窗口沿用显式配置文件、启动脚本和 `-W` 网格参数，启动默认 Shell。若 Shell 通过 OSC 7 报告了仍可用的本机 `file://` 目录，新窗口优先使用它。缺失、远程或无效的报告回退到启动目录设置。原窗口的 `-e` 命令不会重放。

新 PTY 会话默认设置 `COLORTERM=truecolor`，将 `PWD` 设为启动目录，并移除外层终端的窗口标识和控制地址，例如 `WT_SESSION`、`TERM_PROGRAM` 和 `KITTY_LISTEN_ON`。显式环境设置优先。Termen 默认保留继承的 `TERM` 和 `NO_COLOR`。`-t xterm`、`--term xterm` 和 `--term=xterm` 可显式指定子进程的 `TERM`，优先于 `-o term=...`，并用于 VT 的终端名称查询。如果 fastfetch 只显示灰白文字，可先在同一个 Shell 里检查 `NO_COLOR`。

在 `[main]` 用 `term = "xterm-256color"` 设置 TERM。在 `[environment]` 中设置其他 PTY 子进程变量，例如 `PROJECT_LABEL = "中文=1"` 或 `EMPTY = ""`。启动脚本可用 `termen.set("environment.PROJECT_LABEL", "项目 B")` 覆盖配置。启动命令中的 `--env NAME=VALUE` 可重复使用，最后一次赋值优先。配置与启动脚本的环境条目合计最多 8192 个 UTF-8 字节，包含等号和每条的结束符。重载不会修改已运行的 Shell 环境。

用 `-a ID`、`--app-id ID` 或 `--class ID` 设置窗口的应用标识，也可以在 TOML 的 `[main]` 中写 `app-id = "Termen.Work"`，或在启动脚本里调用 `termen.set("main.app-id", "Termen.Work")`。Windows 将它写入窗口的 AppUserModelID，Linux X11 将它写入 WM_CLASS 的类名。标识不能为空，最多 128 个 UTF-16 代码单元，不能包含 ASCII 空格、C0/C1 控制字符或 DEL。窗口会随配置重载更新标识。终端程序可用 OSC 176 临时覆盖当前窗口的标识，覆盖期间重载不会替换临时值。发送空值或复位终端会恢复最新配置，未配置时清除标识。查询不会收到回复。

用 `-D DIR`、`--working-directory DIR` 或 `--working-directory=DIR` 设置 PTY 子进程的启动目录。也可以在 `[main]` 中设置 `working-directory`。命令行优先于启动脚本的 `termen.set("main.working-directory", path)`，脚本优先于 TOML。相对路径从启动 Termen 时的工作目录解析。最终目录必须存在，不能是普通文件。重载不会切换已运行 Shell 的目录。

Windows 和 Linux X11 可以在 `[url]` 中用 `launch = 'firefox --new-tab ${url}'` 指定打开地址的程序。含空格的程序路径用双引号括起。模板最多 4095 个 UTF-8 字节，`${url}` 必须独占一个参数，不能放在程序名中。Termen 在确认后直接启动程序，把完整地址作为一个参数传入。未配置时沿用系统默认处理方式。

按住 Ctrl+Shift 左击 HTTP(S) 链接可查看打开确认，右击链接可复制目标地址。Ctrl+Shift+O 为当前视口中的 HTTP(S) 链接显示标签。输入标签后核对完整地址。默认选中取消，按 Tab 切换，或用左右方向键选择取消和打开。Enter 确认当前选择，Esc 取消。T 切换地址详情，退格撤销前一个字符。复制模式还识别 `www.`、`mailto:`、`file:`、`ssh:` 等前缀。复制本机 `file://` 地址时会取出路径，解码 `%20` 等转义并去掉查询和片段。例如 `file://localhost/tmp/a%20b` 会复制为 `/tmp/a b`。远程文件地址、解码后含控制字符或无效 UTF-8 的地址保留原文。普通文本按软换行拼接，保留成对括号。混入非 ASCII 字符或 OSC 8 链接文字的普通网址不会按截断的前缀打开。`[key-bindings]` 可绑定 `show-urls-copy` 和 `show-urls-persistent`。复制时按住 Shift 输入最后一个字符会同时粘贴，可在 `[main]` 设置 `uppercase-regex-insert = false` 关闭。

Windows 和 Linux X11 可以按命名正则给终端文本加标签。例如，在已有的 TOML 表中合并以下设置，按 F6 或 F7 选择工单号，按 F8 选择提交哈希。对于 `id:AB-42 rev:deadbeef`，两类标签分别复制 `AB-42` 和 `deadbeef`。

```toml
[key-bindings]
regex-copy = ['[issue] F6 F7', '[hash] F8']

[mouse-bindings]
regex-copy = '[issue] Alt+BTN_LEFT'

['regex:issue']
regex = 'id:([A-Z]+-[0-9]+)'

['regex:hash']
regex = 'rev:([0-9a-f]+)'
```

每次匹配取第一捕获组，跳过空结果，按整个匹配的结束位置继续搜索。可在 `[url]` 设置 `regex` 替换普通网址检测。显式 OSC 8 链接优先，普通网址的打开操作限 HTTP(S)。

要从标签启动程序，在规则表中设置 `launch = 'viewer.exe "${match}"'`，再在 `[key-bindings]` 绑定 `regex-launch = '[issue] F9'`。将 `viewer.exe` 换成本机程序。`${match}` 必须独占一个参数。网址启动器在 `[url]` 使用 `launch` 和 `${url}`。原生确认栏展示展开后的命令，默认选中取消。按 Tab 或右方向键选中执行，再按 Enter。Esc 取消。

`[tui]` 的 `paste`、`url`、`launcher`、`command`、`clipboard` 和 `primary` 可分别指定确认脚本。相对路径以声明它的 TOML 所在目录为准。脚本可参考 [paste.js](examples/tui/paste.js)。只配置可信脚本，脚本正常调用 `exit(0)` 即可授权。剪贴板和主选区读取请求的预览始终为空。

终端程序可用 `CSI ? 5 h` 交换默认前景色与背景色，用 `CSI ? 5 l` 恢复。显式设置的单元格背景色保持不变。

在 `[colors-dark]` 和 `[colors-light]` 中可以单独设置背景不透明度。比如 `alpha = 0.8` 表示 80% 不透明，范围为 0 到 1，默认值为 1。`alpha-mode = "default"` 只影响默认背景，`"matching"` 还包括显式指定为同色的背景，`"all"` 扩展到其他单元格背景。反显单元格的背景保持不透明。文字、光标和选区单独绘制。`blur = true` 请求桌面模糊，实际效果取决于合成器和系统设置。Windows 远程桌面会话会关闭 Acrylic 模糊，以保留配置的背景透明度。

X11 需要启动时已有合成器和受支持的 32 位 ARGB 视觉格式。Windows 独立窗口使用 DWM，透明时走 8 位预乘颜色通道。macOS 暂未接入背景透明度。

独立窗口的默认 16 色沿用 v0.2.9 的配色。可在 `[colors-dark]` 和 `[colors-light]` 中分别用 `regular0` 至 `regular7`、`bright0` 至 `bright7` 覆盖单个颜色。应用程序用 OSC 4 修改调色板后，淡色和按调色板提亮的粗体会按当前 RGB 重新匹配，已显示的文字也会更新。OSC 104 重置后恢复当前主题的配色。嵌入式 C 接口未指定调色板时仍使用原有默认值。

`[url]` 支持 `label-letters`、`style` 和 `osc8-underline`。默认仅在标签模式下画点线，设置 `osc8-underline = "always"` 可常显 OSC 8 链接下划线。主题颜色中的 `urls` 设置线条颜色，`jump-labels = "282c34 f6c982"` 依次设置标签前景和背景。

终端程序可用 OSC 22 更改指针形状，例如 `ESC ] 22 ; pointer BEL` 请求手形，空名称恢复文本指针。OSC 555 请求 50 毫秒视觉闪烁，使用当前主题的闪烁颜色和透明度，不会触发响铃声音、命令或通知。

在 `[mouse]` 设置 `hide-when-typing = true` 后，输入时隐藏终端内的鼠标指针，移动鼠标或切换焦点时恢复。默认关闭。这个选项不影响文本光标的闪烁。

在 `[main]` 设置 `selection-target` 可指定松开鼠标时的复制目标。默认值 `"primary"` 使用主选区，Windows 将它保存在当前视图中，Linux 使用 X11 PRIMARY。中键和 Shift+Insert 粘贴主选区，Ctrl+Shift+V 粘贴系统剪贴板。设为 `"clipboard"` 只更新系统剪贴板，`"both"` 同时更新两者，`"none"` 关闭自动复制。手动按 Ctrl+Shift+C 仍可复制选中文本。

Windows 和 Linux X11 终端默认禁用 OSC 52。可在 `[security]` 设置 `osc52 = "copy-enabled"`，允许前台终端中的程序写入主选区或系统剪贴板。`"paste-enabled"` 仅允许请求读取，`"enabled"` 开放两个方向，`"disabled"` 关闭。写入无需确认。每次读取都要确认，默认取消，按 Tab 选择 Allow 后按 Enter 才会发送，最多返回 64 KiB 的 UTF-8 文本。失焦或终端重置会撤销请求。X11 在等待选区数据时会检查所有者，所有者已更换则不发送回复。

Windows 和 Linux X11 的窗口脚本也受上述权限限制。在前台窗口事件回调里，`termen.clipboardWrite(text)` 同步写入系统剪贴板，拒绝非字符串、内嵌 NUL 和超过 64 KiB 的 UTF-8 文本。`await termen.clipboardRead()` 每次请求确认，用户允许后才返回系统剪贴板文本。取消、失焦、终端重置、无权限或已有请求时 Promise 被拒绝。脚本应使用 `try/catch` 处理。旧 Zig 脚本的同步读取需要改为异步调用。

Windows 和 Linux 的 `[key-bindings]` 支持剪贴板操作 `clipboard-copy`、`clipboard-paste`、`primary-paste`，主题操作 `color-theme-toggle`、`color-theme-switch-dark`、`color-theme-switch-light`，以及 `reload-config`、`quit` 和 `noop`。用 `noop` 可以拦截指定按键，防止它传给终端中的程序。每项替换该操作的原有快捷键，多个组合用空格隔开，`"none"` 禁用该操作的快捷键。这些操作支持字母、数字、F1 至 F24、导航键、标点键、小键盘和媒体键，可组合 Control、Shift、Alt、Super。`question` 与 `Shift+slash` 等价。`KP_Enter` 可单独设置，未设置时沿用 `Return` 的绑定。以下设置让 Shift+Insert 粘贴系统剪贴板，F9 粘贴主选区。

```toml
[key-bindings]
clipboard-paste = "Control+Shift+v Shift+Insert"
primary-paste = "F9"
```

在 `[key-bindings]` 中可设置 `maximize = "F7"` 切换最大化与还原，或设置 `minimize = "F8"` 最小化窗口。两项默认均未绑定，搜索模式使用独立的快捷键。

在 `[key-bindings]` 中设置 `pipe-visible = '[my-filter] Control+F7'`，按 Ctrl+F7 会启动你指定的程序，把当前可见文本以 UTF-8 写入它的标准输入。将 `my-filter` 换成实际命令。Windows 直接启动程序，使用重定向时需显式调用 `cmd.exe /d /c`。Linux 通过 `/bin/sh -c` 执行。接收程序的输出不会写回终端。

同一动作可以按快捷键选择不同的接收程序。以下示例使用两个自备的命令。请只绑定可信程序。

~~~toml
[key-bindings]
pipe-selected = [
  '[save-selection] Control+Shift+F8',
  '[review-selection] Control+Shift+F9',
]
~~~

TOML、`termen.set("key-bindings.pipe-selected", ["[save-selection] F8", "[review-selection] F9"])` 和 `-o "key-bindings.pipe-selected=['[save-selection] F8','[review-selection] F9']"` 都会替换该动作的全部按键。每组支持 1 到 1024 项。当前每种文本来源的命令共用 16 KiB，按 UTF-8 字节计，每条命令另占一个结束字节。重复按键、空数组和数组中的 `none` 会导致校验失败。

Windows 和 Linux X11 下，鼠标和键盘可以为同一个动作设置不同命令。例如下面的配置让 Ctrl 加侧键双击发送选区，水平滚轮向左回到历史开头。

~~~toml
[mouse-bindings]
selection-override-modifiers = "Shift"
pipe-selected = "[review-selection] Control+BTN_SIDE-2"
scrollback-home = "BTN_WHEEL_LEFT"
~~~

应用开启鼠标跟踪时，按住默认的 Shift 可临时使用本地操作。设为 `"none"` 可关闭这个功能。保留的修饰键不能同时用于鼠标绑定。连击按不超过实际次数的最高匹配项触发，滚轮只支持单次。鼠标表最多容纳 1088 项，包含默认绑定。每种文本来源的鼠标命令另有 16 KiB 空间。

同样的写法也适用于 `pipe-scrollback`（全部保留的历史和当前屏幕）、`pipe-selected`（选区）和 `pipe-command-output`（由 OSC 133 标记的命令输出）。设为 `"none"` 可取消绑定。接收程序优先使用 Shell 通过 OSC 7 报告的有效本机目录，否则使用配置的工作目录或继承 Termen 的工作目录。`[environment]` 中的变量会覆盖接收程序继承的同名变量。

按 Ctrl+Shift+U 输入 Unicode 码点。输入最多六位十六进制数字，按退格修改，按 Enter 或空格发送，按 Esc、Q、Ctrl+C、Ctrl+D 或 Ctrl+G 取消。例如输入 `4E08` 后按 Enter 会发送“丈”。空值、代理项和超出 U+10FFFF 的值不会发送。`0000` 会发送一个零字节。

可在 `[key-bindings]` 中重设 `unicode-input`。输入框使用主题中的 `search-box-match` 和 `search-box-no-match` 表示有效和无效码点，值为用空格分隔的前景色和背景色，如 `"282c34 ff8495"`。历史搜索界面仍待实现。

Ctrl+=、Ctrl++ 放大，Ctrl+- 缩小，Ctrl+0 恢复原字号。数字键盘的加、减和 0 也可配合 Ctrl 使用。可在 `[key-bindings]` 中重设 `font-increase`、`font-decrease` 和 `font-reset`。

在 `[main]` 中，可用 `initial-window-size-pixels = "720x400"` 指定包含内边距的客户区大小。Windows 按 96 DPI 换算，125% 缩放时对应 900×500 物理像素。X11 直接使用 720×400 像素。行列数按扣除边距后能容纳的整格计算，最少一行一列，窗口尺寸还受系统限制。

同一 TOML 文件只能指定 `initial-window-size-chars` 或 `initial-window-size-pixels` 之一。启动脚本可以改用另一种单位。命令行优先，可选 `-W 80x24`（`--window-size-chars`）或 `-w 720x400`（`--window-size-pixels`），只能指定一次。

在 `[main]` 中，`initial-window-mode` 可设为 `"windowed"`（默认）、`"maximized"` 或 `"fullscreen"`。命令行 `-m`（`--maximized`）和 `-F`（`--fullscreen`）可覆盖启动模式。按 `Ctrl+Shift+F11` 切换全屏，也可在 `[key-bindings]` 中用 `fullscreen = "F9"` 改键。X11 通过窗口管理器处理这些请求。重载配置不会切换当前窗口模式。

Windows 会在启动子进程前检查换算后的客户区大小，宽和高都必须在 1 至 32767 物理像素之间。Windows 普通窗口启动时会保留 `initial-window-size-chars` 或 `-W` 指定的行列数。如果窗口大于显示器工作区，窗口会靠左或靠上，右侧或底部可能超出屏幕。可用 `-W 80x24` 临时缩小网格，无需修改 TOML。

`[main]` 默认使用 `pad = "8x6"`，左右各 8、上下各 6，随 DPI 缩放。设置 `pad = "0x0"` 可取消边距。Windows 旧版配置档沿用零边距。也可按左、上、右、下指定四边，例如 `pad = "1x3x6x8 center"`。后缀 `center` 将放不下整格的余量分到两侧，也可用 `center-when-fullscreen` 或 `center-when-maximized-and-fullscreen` 限定居中时机。Windows 按 DPI 缩放边距。

默认 `resize-by-cells = true`。Windows 拖动边框时按整格调整，Linux X11 向窗口管理器提供尺寸步长，实际吸附取决于窗口管理器。`resize-delay-ms` 默认 100，设为 0 可立即重排。Windows 松开边框时立即提交最后的尺寸，X11 按最后一次尺寸变化计时。

在 `[main]` 中，`font-size-adjustment = 0.5` 表示每次调整半磅，这是默认值。也可填 `"3px"` 或 `"7.5%"`。百分比缩小时除以放大倍率。Windows 和 Linux 当前将字号限制在 6 到 96 像素之间，连续调整会累积小数。浮动窗口缩放或重载字体、边距导致网格尺寸变化时，默认调整窗口大小以保留行列数。设置 `resize-keep-grid = false` 可保持窗口大小，让终端重新计算行列数。

Shift+PageUp 和 Shift+PageDown 默认上下翻一页。可在 `[key-bindings]` 里用 `scrollback-up-page` 和 `scrollback-down-page` 改键。半页用 `scrollback-up-half-page` 和 `scrollback-down-half-page`，单行用 `scrollback-up-line` 和 `scrollback-down-line`，历史顶部和底部用 `scrollback-home` 和 `scrollback-end`。这六项默认没有快捷键。

Windows 和 Linux 上，如果 Shell 用 OSC 133 A 标记提示符，Ctrl+Shift+Z 跳到上一个提示符，Ctrl+Shift+X 跳到下一个。可在 `[key-bindings]` 中设置 `prompt-prev` 和 `prompt-next`。使用备用屏的程序会直接收到这些按键和翻页键。

在 `[text-bindings]` 中，左侧是发给子进程的文本，右侧是快捷键。用 TOML 单引号保留反斜杠，`\xHH` 表示一个十六进制字节。下面的两个快捷键都发送中文和向上方向键序列。当前每份配置最多容纳 256 个文本快捷键，不同文本解码后合计最多 8192 字节。

```toml
[text-bindings]
'中文\x1b[A' = 'F7 Alt+K'
```

在 `[main]` 设置 `word-delimiters = "/:"` 会用斜杠和冒号替换默认分隔标点。例如双击 `dir/file` 中的 `dir` 只会选中 `dir`。设为 `""` 时只按空白分词，删除该项会恢复默认标点。此项支持热重载，最多接受 4095 个 UTF-8 字节。

还可以在 `[main]` 中指定 `shell` 作为默认命令。Windows 按 Windows 命令行拆分，Linux 和 macOS 通过 `/bin/sh -c` 执行。显式指定的命令优先。请仅使用可信配置。`initial-color-theme` 可选 `dark` 或 `light`，分别从 `[colors-dark]` 或 `[colors-light]` 读取前景和背景色。字体列表只在末尾写 `:size=15` 或 `:pixelsize=18` 时共用字号。Windows 和 Linux 也支持分别设置最多八个字体的字号，支持小数，例如 `font = "Missing:pixelsize=16, Consolas:pixelsize=18, DejaVu Sans Mono:size=12"`。缺失的字体不会占用下一个字体的字号。颜色使用六位十六进制字符串，可带 `#`。

在 Windows 和 Linux 上，`[main]` 中的 `font-bold`、`font-italic` 和 `font-bold-italic` 可分别指定粗体、斜体和粗斜体字体列表。网格尺寸由常规字体决定。未配置某种样式或该列表中的字体都不可用时，Termen 从常规字体自动派生该样式。显式指定字体时默认使用常规字重和直立字形。例如，`font-bold = "Consolas"` 会让粗体单元使用常规字重，而 `font-bold = "Consolas:pixelsize=18.5:weight=bold"` 会请求粗体。可用 `:slant=roman`、`:slant=italic` 或 `:slant=oblique` 指定倾斜方式。用 `:fontfeatures=onum` 选择字体提供的旧式数字，或用 `:fontfeatures=onum=0` 关闭。每种字体可重复指定最多 16 个不同的四位字母数字标签，同名标签取最后的值。当前支持单个字符的替代字形，不跨单元格连字。用 `:antialias=false` 可关闭指定字体的文字抗锯齿，默认值为 `true`。Windows 在系统启用 ClearType 时保留文字边缘的 RGB 子像素覆盖率，缩放文字使用灰度覆盖率。例如 `font = "Consolas:antialias=false, Segoe UI Emoji:antialias=true"`。Windows 上的私用区图标需要在字体列表中指定含对应字形的字体。例如，已安装 JetBrainsMono Nerd Font 时，可用 `font = "Cascadia Mono, JetBrainsMono Nerd Font, Microsoft YaHei, Segoe UI Emoji:size=16"`。缺字时显示所选字体的缺字符号。实际效果受已安装字体和系统渲染器限制，Windows 对字体可覆盖的单码点抗锯齿文本使用 DirectWrite 选择字形，由 Direct2D 按实际字号和单元格颜色绘制。私用区图标缺失时，Direct2D 绘制所选字体的缺字符号。默认设置下，常见彩色 Emoji 使用 Direct2D 原生彩色文字绘制。启用线性混色、关闭抗锯齿或使用闪烁属性时，Emoji 仍使用逐层合成。Direct2D 绘制目标不可用时，普通文字回退到 DirectWrite 位图目标。多码点文本及禁用抗锯齿的字形仍可走 GDI，GDI 对 `italic` 和 `oblique` 使用同一个倾斜标记。

默认按单元格绘制框线、色块、盲文和部分传统计算符号。在 `[main]` 设置 `box-drawings-uses-font-glyphs = true` 可改用字体字形。在 `[tweak]` 中，`box-drawing-base-thickness` 默认为 `0.04`，线宽随网格对角线和 DPI 换算，最细为一个像素。`box-drawing-solid-shades = false` 将浅、中、深色块改为点阵。Windows 和 Linux 检测到主字体的字母宽度不一致时会发出警告，可用 `font-monospace-warn = false` 关闭。

在 `[main]` 设置 `gamma-correct-blending = true` 可在线性光空间混合字形边缘，黑底白字和白底黑字的边缘都会变亮。默认关闭。软件渲染器目前仍按每通道 8 位合成画面。

`[tweak]` 的 `surface-bit-depth` 可设为 `"auto"`（默认）、`"8-bit"`、`"10-bit"` 或 `"16-bit"`。Windows 在自动模式下通常使用 GDI，开启线性混色时请求 16 位浮点交换链。显式指定位深时使用 DXGI，提交失败可退回 GDI。Linux X11 使用服务器默认的 24 位或 30 位 TrueColor 格式。更高的输出位深不会恢复合成时已经舍入的颜色。

Windows 的 10 位交换链只有 2 位 Alpha，不透明度会取整到 0、1/3、2/3 或 1。例如 `alpha = 0.5` 显示为约 2/3 不透明。需要精细调整背景透明度时，可选择 8 位或 16 位。

`[main]` 的 `dpi-aware` 默认为 `false`。Windows 默认按系统缩放换算 `size`（磅）和 `pixelsize`（像素），X11 默认按 96 DPI 换算。设为 `true` 后，`pixelsize` 固定为物理像素，`size` 和磅值缩放步长使用 Windows 当前显示器或 X11 屏幕报告的物理 DPI。报告值无效时回退到默认 DPI。此选项不改变窗口和边距的缩放规则。例如，Windows 在 125% 缩放下，`pixelsize=16` 默认显示为 20px，开启后为 16px。

显式传入 `--script FILE` 可加载启动配置脚本。请只加载可信脚本。启动脚本在 TOML 之后执行，可用 `termen.set` 覆盖上述选项。脚本最大 1 MiB，运行时内存上限 16 MiB，执行预算约一秒。

~~~js
termen.set("main.title", "Night");
termen.set("colors.background", "101820");
~~~

可用 `termen -c termen.toml --script init.js -e PROGRAM` 组合两种配置。用 `termen --licenses` 查看随程序分发的许可。

### 当前窗口的脚本回调

在启动脚本中用 `termen.on(name, callback)` 监听 `ready`、`reload`、`focus`、`blur` 或 `resize`。用 `termen.off(id)` 注销返回的监听器编号。回调参数有 `type`、`cols`、`rows`。成功重载后，新脚本接收 `reload`。会话读写要放在回调里。

- `termen.sessions()` 在回调中列出会话，每项包含 `id`、`current` 和 `pipe`。独立窗口只能看到自身，托管窗口可以看到同一 Server 中的其他会话。ID 只在所属进程内有效，窗口关闭后失效。
- `termen.sessionInfo()` 返回当前会话的 `id`、`cols`、`rows`、`visible`、`alternateScreen`、`title` 和 `directoryUri`。没有标题或目录时对应值为 `null`。`termen.sessionInfo(id)` 可以读取目标窗口最近一次发布的快照。
- `termen.setWindowMode(mode, id?)` 请求目标窗口切换到 `"windowed"`、`"maximized"` 或 `"fullscreen"`，省略 ID 时操作当前窗口。请求由目标窗口异步处理，返回时窗口管理器可能尚未完成切换。每个窗口最多排队 16 个请求。无效模式、过期 ID、队列满或在回调外调用都会抛出异常。
- `termen.openTerminal(command?, id?)` 请求从目标窗口派生普通终端。命令省略或为 `null` 时沿用配置的 Shell。显式命令按 `main.shell` 处理，最多 4095 个 UTF-8 字节，不能为空白或包含 NUL。优先使用目标窗口通过 OSC 7 报告的有效本机目录，无法使用时回到配置目录。派生窗口不重复加载命令行指定的控制脚本。一次可挂起一个派生请求，返回只代表请求已排队。
- `termen.closeSession(id)` 请求关闭指定窗口。仅对可信脚本启用这些能力。同一 Server 内的脚本可以读取其他会话的文本、发送输入、改变选区和关闭窗口。需要相互隔离的终端请使用独立进程。
- `termen.text()` 或 `termen.text("visible")` 读当前视口。`"scrollback"` 包括保留的历史和屏幕，`"selected"` 读选区，`"command-output"` 读 Shell 通过 OSC 133 标记的最近一次已完成的命令输出。无选区或没有可用的命令输出时返回 `null`。
- `termen.select(x1, y1, x2, y2)` 和 `termen.selectBlock(x1, y1, x2, y2)` 分别选择普通文本和矩形区域。坐标从当前视口左上角的 0 开始，包含两个端点。用 `termen.select()` 清除选区。
- 托管脚本可在末尾传入会话 ID，例如 `termen.text("visible", id)`、`termen.send(data, id)`、`termen.select(0, 0, 5, 0, id)`、`termen.selectBlock(0, 0, 5, 1, id)` 和 `termen.select(id)`。最后一项清除目标选区。每次向其他会话发送的数据最多 1 MiB。Windows 读取其他会话的可见文本时使用目标窗口最近发布的滚动位置。需要窗口线程执行的读写或选区操作一次只能有一个待处理请求。目标失效、队列占用或 250 毫秒内未开始处理时抛出异常。
- `termen.httpGet(url, callback)` 异步请求 HTTP 或 HTTPS 地址，返回请求编号。回调收到 `{status, error, body}`，其中 `body` 是 ArrayBuffer。HTTP 404 等有效响应保留状态码和正文。传输失败或正文超过 4 MiB 时，`status` 为 0，`error` 给出原因，正文为空。地址中不能携带用户名或密码。每个脚本最多同时等待 16 个请求。
- `termen.cancelHttp(id)` 取消回调，成功返回 `true`。脚本替换后旧请求不会调用新脚本。已发送的请求仍可能到达服务器。
- `termen.run(command, callback)` 在后台启动进程，返回任务编号。也可以用 `termen.run(command, input, callback)` 传入字符串、ArrayBuffer 或 TypedArray，启动时复制输入，写完关闭标准输入。命令需要显式指定可执行程序。需要 Shell 语法时请显式调用 Shell。
- 进程结束后，回调收到 `{done, code, error, stdout, stderr}`。输出是两个独立的 ArrayBuffer。正常传输时 `error` 为 `null`，退出状态看 `code`。单个脚本最多同时运行 16 个任务，输入、标准输出和标准错误各限 4 MiB。输出超限会终止任务并报告 `OutputTooLarge`。子进程提前退出可能同时返回 `WriteFailed` 和退出码。
- `termen.cancelProcess(id)` 终止尚在运行的任务及其子进程，取消成功返回 `true`，不再调用回调。普通后台任务在脚本被替换或关闭时终止。
- 在活动会话的回调中，用 `termen.run(command, {pipe: true, stderr: true}, callback)` 启动交互式管道。默认不重定向标准错误。回调分批收到输出，`done` 为 `false` 时 `code` 为 `null`，最后一次回调带退出码。
- `termen.writeTask(id, data, true)` 复制并提交最多 4 MiB 的输入。若返回 `false`，说明上一次写入尚未处理完，本次数据没有入队。第三个参数为 `true` 时，回调会收到一次 `writeComplete` 通知。用 `termen.endTask(id)` 在已接受的写入完成后关闭输入。
- 交互式管道任务未结束时拒绝重载，原任务和回调继续运行。任务结束后可再次请求重载。
- `termen.send(data)` 向当前程序写入字符串、ArrayBuffer 或 TypedArray。字符串按 UTF-8 编码，保留内嵌的空字节。二进制视图只发送视图范围内的数据。

下面的脚本在窗口失焦时保存一份视口文本，回到窗口时注销监听器。

~~~js
let snapshot;
const id = termen.on("blur", () => { snapshot = termen.text(); });
termen.on("focus", () => { if (snapshot !== undefined) termen.off(id); });
~~~

如果 Shell 输出 OSC 133 标记，脚本还可监听 `promptStart`、`inputStart`、`commandStart` 和 `commandEnd`。`commandStart` 的 `e.command` 是 Shell 提供的命令文本。`commandEnd` 的 `e.exitCode` 和 `e.error` 分别是有符号退出码和错误信息。缺失字段为 `null`。每批最多保留 32 个标记，命令和错误信息共用 4096 字节。超出剩余容量的文本会被省略。终端程序也能输出这些标记，请勿把收到的文本直接作为命令执行。

下面的 TOML 示例关闭系统响铃，改用短暂的橙色闪屏。窗口失焦时还会请求系统提醒。

```toml
[bell]
system = false
visual = true
urgent = true

[colors]
flash = "ff8800"
flash-alpha = 0.25
```

默认开启系统响铃，关闭闪屏和失焦提醒。闪屏持续约 150 毫秒，颜色和透明度可以分别在深浅主题中设置。`flash-alpha` 取 0 到 1，默认 0.5。可在 `[bell]` 中设置 `command`。默认仅在窗口失焦时执行，设置 `command-focused = true` 后聚焦时也会执行。每个窗口每秒最多启动一次，标准输入为空，输出丢弃。Windows 直接启动配置的命令行，Linux 和 macOS 通过 `/bin/sh -c` 执行。任何能向终端输出 BEL 的程序都能触发这条命令，请只使用可信配置。

设置 `bell.notify = true` 后，若同批没有显式通知，响铃会产生正文为 `Terminal bell` 的通知。脚本通知默认开启，聚焦时抑制。可在 `[desktop-notifications]` 中设置 `enabled = false` 关闭，或设置 `inhibit-when-focused = false` 允许聚焦时送达。每个窗口每秒最多送达一条通知，独立于响铃命令的计时。默认情况下 Windows 使用系统托盘。Linux 按需加载 `libsystemd.so.0`，通过会话 D-Bus 调用 `org.freedesktop.Notifications`。没有该库或通知服务时仍可收到脚本事件。macOS 目前只向脚本派发通知。

Windows 和 Linux X11 可以在 `[desktop-notifications]` 中指定外部通知程序。以下示例需要自行提供对应的程序，三个模板各限 4095 个 UTF-8 字节。

```toml
[desktop-notifications]
command = 'my-notify --title "${title}" --body "${body}" --replace ${replace-id} ${action-argument}'
command-action-argument = '--button "${action-name}:${action-label}"'
close = 'my-notify --close ${id}'
```

程序名必须固定，`${action-argument}` 必须独占一个参数。Termen 按默认动作和各按钮依次展开参数，原样传入标题、正文和标签。程序可在标准输出逐行写入 `id=31`、`action=default` 或 `action=2`。按钮编号从 1 开始。超过 128 字节的行会被丢弃。更换命令、工作目录或环境时会撤销旧通知。外部通知的 `${icon}` 会展开为符号名或临时 PNG 的绝对路径，无可用图标或临时目录不可写时为空。通知关闭或被替换后临时文件会删除，助手需在通知有效期间读取。OSC 99 支持用 `g` 复用最近缓存的图标，每个会话保留 8 个槽位，单张 PNG 上限 256 KiB，宽高各不超过 512 像素。

脚本还可监听 `bell` 和 `notification`。同批事件先派发 Shell 标记，再派发响铃和通知。每个脚本上下文在 200 毫秒内最多收到一次响铃。DEC 1042 静音不影响通知。

```js
termen.on("notification", e => {
    termen.set("main.title", e.title);
});
```

这个回调接收 OSC 9、OSC 777 和 OSC 99 的文本通知，标题和正文分别在 `e.title` 与 `e.body`。每批最多 8 条。标题最多 63 个 UTF-16 代码单元，正文最多 255 个，截断时保留完整字符。OSC 99 的标题、正文和按钮可以分包发送。脚本在最后一包到达后收到完整通知。`e.appName`、`e.category`、`e.soundName` 和 `e.buttons` 提供应用名、分类、声音名和按钮标签。`e.muted` 表示没有指定声音或指定了 silent。损坏的元数据字段会被忽略。OSC 99 能力查询会列出当前支持的文本、按钮和控制请求。只有桌面后端确认显示后，存活查询才会返回活动通知的标识。Windows 以系统托盘接口接受通知为准，右键单击托盘图标可打开通知按钮菜单。Linux 收到通知服务返回的编号后才标记为活动通知。弹窗和按钮的实际显示受桌面环境及系统设置影响。`termen.on("notificationClick", callback)` 读取点击时的窗口尺寸和通知内容，`e.button` 为 0 表示点击正文，按钮从 1 开始编号。Windows 已用模拟托盘回调验证协议和脚本，Linux 已用独立 D-Bus 服务验证按钮和关闭回报。两端实际桌面弹窗和人工点击尚未验收。

### 脚本命令和快捷键

在配置脚本中注册命令，然后绑定按键。例如按 Ctrl+Shift+J 将窗口标题改为“工作区”。

```js
const command = termen.registerCommand("workspace.title", title =>
    termen.set("main.title", title));
const shortcut = termen.bind("Control+Shift+j", () =>
    termen.executeCommand("workspace.title", "工作区"));
```

命令只在当前脚本上下文有效。名称不能为空或包含 ASCII 空格及控制字符。重复注册会抛出异常。`executeCommand` 把其余参数传给回调并返回其结果，包括 Promise。快捷键精确匹配修饰键。用 `termen.off(shortcut)` 取消绑定和已排队的重复按键，用 `termen.off(command)` 注销命令。

窗口事件和快捷键共用 1024 个待执行回调的位置。一次事件的监听器整组入队。连续调整窗口大小时，待处理的 `resize` 回调读取最新的 `e.cols` 和 `e.rows`。定时器单独计数。

### 脚本共享数据

在回调里用 `termen.sharedSet(key, value)` 保存 JSON 快照，用 `termen.sharedGet(key)` 读取。键必须是字符串。不存在的键返回 `undefined`。读取对象时得到独立副本，修改副本不会修改已保存的数据。写入循环引用等无法序列化的值会抛出异常并保留旧值。

同一 Server 的托管窗口共享 JSON 数据，写入窗口退出后仍能读取。Server 的共享存储上限为 16 MiB，含键和记录开销。独立窗口之间互相隔离。`termen reload PID` 成功时，在新脚本的第一个 `reload` 回调前统一清空一次共享数据。单窗口重载只清除该窗口最后写入的键。加载失败时旧脚本和数据继续生效。回调里的共享写入立即生效，后续超时或异常不会撤回写入。

### 定时器和脚本重载

`setTimeout`、`setInterval` 接收回调和毫秒数，返回可传给 `clearTimeout` 或 `clearInterval` 的编号。省略延迟时按 0 处理，重复定时器最短间隔为 1 毫秒。窗口每轮处理一个到期定时器，实际时间受系统调度和其他回调影响。

回调中可用 `termen.set` 更新标题、颜色、字体、快捷键和 `scrollback.multiplier` 等设置。回调抛错、存在未处理的 Promise 拒绝或执行超时时，放弃这次配置修改和重载请求。已经发给程序的输入无法撤回。

在启动脚本顶层和 `reload` 监听器以外的回调中，可以调用 `termen.reload()`。同一回调的多次请求合并成一次，在回调完成后重新读取文件，取代该回调的配置修改。成功后旧脚本的定时器自动释放。

~~~js
termen.on("ready", () => {
    setTimeout(() => termen.set("main.title", "Ready"), 250);
});
~~~

启动脚本抛出异常或有未处理的 Promise 拒绝时，`--check-config` 返回 230。错误写入标准错误流，以 `termen: ScriptEvaluation` 开头。消息中的控制字符和换行会替换为空格，过长的消息按完整 Unicode 字符截断。

### 本地模块和手动重载

启动脚本可通过 `import "./theme.js"` 或 `await import("../theme.js")` 加载可信本地模块。相对路径以发起导入的文件为基准，也可使用绝对路径或 `file://` URL。每个文件上限 1 MiB。每次启动或重载都会创建新的脚本环境，同一次加载中的相同模块只执行一次。

宿主脚本可用 `import.meta.main` 判断当前模块是否为入口，`import.meta.filename`、`import.meta.dirname` 和 `import.meta.url` 分别提供文件名的完整路径、所在目录和文件 URL。读取模块旁的 UTF-8 文件可用 `termen.readTextFile(import.meta.dirname + "/配色.txt")`。读取二进制文件可用 `termen.readFile("data.bin")`，返回 `ArrayBuffer`。这两个读取函数的相对路径以**入口脚本**所在目录为基准，回调中也一样，单次读取上限 1 MiB。请只加载可信脚本。宿主脚本以当前用户权限读写文件并读取环境变量。

`termen.writeFile("状态.bin", data)` 支持字符串、`ArrayBuffer` 和类型化数组视图，写入上限为 1 MiB。相对路径以入口脚本所在目录为基准，父目录须已存在。写入时先在同目录创建临时文件，写完并关闭后再替换目标。为避免路径歧义，两端都拒绝以点或空格结尾的文件名。`termen.getenv("NAME")` 读取宿主进程环境，变量不存在时返回 `null`。**`--check-config` 也会执行启动脚本，已完成的文件写入不会因后续校验失败而撤销。**

`termen.set("main.include", ["~/base.toml", "~/theme.toml"])` 按顺序加载 TOML 文件。也可用 `-o "main.include=['~/base.toml','~/theme.toml']"`。同一组最多加载 128 个文件，包含嵌套引用。任一文件失败时，整组设置不生效。

默认按 `Ctrl+Shift+F5` 重新读取 TOML、显式指定的启动脚本和依赖文件。成功后更新标题、字体和配色，继续使用原有窗口与子进程。字符和像素两种初始尺寸只在启动时设置窗口大小。解析或脚本执行失败时保留上一次生效的配置，诊断写入标准错误。Windows 和 Linux 已通过窗口消息和 X11 事件注入验证默认重载键及重绑，macOS 暂未验证。

## 迁移范围

同一用户可执行 `termen reload PID`，PID 取独立窗口或 Server 的进程号。这个命令无需 `--share`。目标进程内读取了 TOML、指定了脚本或带配置覆盖项的常规窗口一起重载。所有候选配置和脚本均通过校验后才替换，任一校验失败时保留各窗口的原配置和脚本。没有配置来源的窗口不参与。脚本已产生的文件写入等外部副作用无法撤销。

成功返回 0，参数错误返回 2。没有目标窗口（`WindowNotFound`）、所有窗口均无配置来源（`NoConfigSource`）或重载失败（`ReloadFailed`）返回 1。

独立窗口默认不共享。启动时加 `--share` 后，同一用户可用 `termen cli list --server PID` 查询该窗口的会话编号和管道模式，再用 `termen cli info --server PID --id ID` 核对。PID 是 Termen 窗口进程号。窗口内的子进程也可运行 `termen cli info --current`，它会用环境变量 `TERMOLE_SESSION_ID` 定位并向宿主核实。窗口关闭后查询失效。

Windows 和 Linux 可用 `termen --server --print-pid ready.pid` 启动监听进程。监听就绪后它独占创建 PID 文件，已有文件会让启动失败。把文件名换成 `1` 或 `2` 可将 PID 写到标准输出或标准错误。用另一个终端执行 `termen cli list --server PID` 可检查连接，Server 即使有托管窗口也返回 `[]`，因为这些会话不公开元数据。要取得可用于 `cli info` 的会话 ID，请查询用 `--share` 启动的独立窗口。Windows 在进程退出时清理 PID 文件，Linux 在收到 SIGINT 或 SIGTERM 后清理，强制终止可能留下文件。

在仓库根目录运行 `termen --client PID --js examples/tui/hello.js`，将 PID 换成上一步的数字。Windows 和 Linux 的 Server 可以同时运行多个脚本窗口。需要标准流时，在 `--js` 前加 `--pipe`，再加 `--stderr` 可单独接收诊断。脚本参数写在文件名后的 `--` 之后。客户端等待脚本结束并返回退出码，断开客户端会关闭对应窗口。

外部程序用 `termen --client PID -- PROGRAM ARG`。例如 Windows 使用 `termen --client PID -- cmd.exe /d`，Linux 使用 `termen --client PID -- /bin/bash`。客户端等待程序退出并返回其退出码。

未指定工作目录时，程序从客户端所在目录启动。TOML、脚本和命令行里的相对工作目录也从这里解析。例如 `termen --client PID --config=dev.toml --working-directory=src --term=xterm -- PROGRAM` 会读取客户端当前目录的 `dev.toml`，在其 `src` 子目录启动程序。升级后请用新版可执行文件重新启动 Server，以便接收客户端目录。

外部程序默认继承 Server 的环境。加 `-E` 或 `--client-environment` 后，客户端会把完整环境快照发送给指定的 Server，可能包含凭据等敏感值，请只对可信的 Server 使用。仅 Server 设置的变量不会传给该程序。终端环境清理规则仍然生效。TOML、脚本和 `--env NAME=VALUE` 可依次覆盖基础环境。可与 `-N` 同时使用。

如需在外部程序启动后立即返回，用 `termen --client PID -N -- PROGRAM ARG`。`-N` 与 `--no-wait` 等价。窗口和程序启动成功后客户端返回 0，窗口由 Server 继续管理。程序启动失败时客户端返回非零。此选项不能与 `--pipe` 或 `--js` 一起使用。

在 `--client PID` 后加 `--pipe`，可以用客户端的标准输入和输出与外部程序交换字节。例如 Linux 可运行 `printf 'hello\n' | termen --client PID --pipe -- cat`。标准错误默认留在托管终端，加 `--stderr` 后单独传回客户端。Windows 调用方使用控制台句柄时，客户端通过匿名管道转发。输入结束后仍可接收输出。强制结束客户端会终止相应的管道任务。

托管窗口默认私有，不出现在会话列表中。请以普通用户启动 Server，同一账户的本地程序可请求它运行脚本和外部程序。尚未接入屏幕读取、附加会话或远程输入。macOS 尚未验证。[v0.2.9 使用说明](https://github.com/Coh1e/termen/blob/v0.2.9/README.md) 仅适用于旧版。

[设计索引](docs/design/README.md) · [开发与验证规则](AGENTS.md) · [项目许可](LICENSE) · [第三方声明](THIRD_PARTY_NOTICES.md)
