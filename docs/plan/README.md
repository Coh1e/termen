# Termole C 版本对齐计划

当前阶段按 [设计索引](../design/README.md) 和用户确认的对齐计划验收。历史版本用于复现行为。Windows 和 Linux 必须实测，macOS 保留实现，暂免验收。C 为主，保留必要的现代 C++，只用根 CMakeLists.txt 构建。当前产品不引入 Zig、Ghostty 或 foot 代码。修复期间只跑受影响的定向回归，冻结后集中验收。

目标补充：在保留全部对齐和发布要求的基础上，完成 [SIMD、GPU 渲染与软件降级](render-acceleration.md)。先测量并优化现有路径，再验证 Windows 和 Linux 的硬件渲染及故障恢复。新后端通过验收前保留现有默认行为。

## 执行顺序与判定

1. 固定 v0.1.1、v0.2.9 和候选提交。记录系统、构建选项、字体、DPI、Shell 和依赖版本，保存原始输出。环境故障与产品失败分别追踪，修复测试环境后复跑原用例。
2. 优先复现用户现场。使用相同 TOML、启动目录、Shell 初始化和 fastfetch 配置。先对比 PTY 原始字节，再查 VT 单元格、字体选择和最终窗口。Ctrl+R 要能找回并执行唯一历史命令，同时验证取消后正常输入。视觉比较分别保留原窗口尺寸和完整可见窗口，记录失焦与聚焦、滚动和缩放前后差异。
3. 以最新版 foot 的可比终端行为核对实际功能，保留 Termole 的设计与架构。以 1.28.0 为基线，已补核 1.29.0 发布说明的可比增量。每项先保存失败输入和预期，再修复并加入回归。键盘和显示依赖 VT 与 PTY，发现底层偏差时先修对应契约，再回到窗口复验。Session 与 Pipe 通过后验证 TUI、Server 和真实应用。
4. 每次验收关联提交、复现命令、预期与实际结果、日志或截图。分开登记原版结果、新版单测、真实交互及两端差异。无法复现、部分覆盖、跳过和环境阻塞均保留未完成状态。两版预期冲突时以已确认设计为准，未决行为单列。
5. 候选包从干净工作树生成，在无开发工具路径的环境中解压运行，复查字体、配置发现、PTY 依赖和退出清理。记录制品校验值，下载后核对并重跑启动、输入和显示冒烟测试。出现回归时保留上一稳定版，修复后重新生成候选包。

## Release 阻塞盘点

- [x] [v0.3.1 正式版](https://github.com/Coh1e/termole/releases/tag/v0.3.1) 已发布为 Latest，标签指向 20d946a。按用户决定，Windows 性能采用 rc749 七方实机三组及合并门槛，两版 24/24。原探针缺组、客户区超时、物理显示及其他专项继续跟踪，不阻塞本次发布。
  - 两端默认软件版与三个校验文件回下载到 build/Termole-0.3.1-20d946a/downloaded，与 verified 下五个文件逐一核对 SHA-256 一致。build/history/rc757、761 验证许可、版本、帮助、配置和管道返回 43。rc758、760 分别在独立目录回滚至 Linux 0.3.0 预发布和 Windows 0.2.9，配置未变。Windows 早期脚本缺入口路径被拒，rc759 私有桌面从工作区运行复现 0xc0000142，同哈希程序在系统临时目录通过。

以实际退化、稳定性、已确认测试和性能门槛判定。旧 C/Zig 测试、原始失败及差异继续保留，复刻旧实现特有行为和清空历史映射不作为发布条件。Linux GPU 保持实验状态，rc179 超限未通过，待授权实机。以下历史条目按此范围解读。

- [ ] 先核实软件版万行超限和并发窗口内存，再冻结候选。rc711 计时版、rc712 探针编译失败、rc713 修正后 24 批最终 GDI 提交最晚 27.5 ms，观察最长 179 ms，未复现正式超限。rc714 交错诊断 63 条记录，候选 40 批末次 GDI 最晚 27.7 ms、观察最长 180.5 ms。调度器连接中断，缺 bench.json，原始数据仅作诊断。确认进程退出和采样结束后保留遗留锁，统一入口关闭本轮沙箱，列表已空。
- rc715、rc718 同一 Linux 发布包各 80 轮，每轮并发 8 窗、每窗 5000 行，640 次均返回 43，每次采样恢复 5 个文件描述符、2 个线程。默认 RSS 第 16–78 轮约 73.8 MB，末两轮升至 77,258,752 字节。rc717 脚本重复关键字未执行，rc718 仅测试进程 MALLOC_ARENA_MAX=2 后结尾 43,130,880 字节。分配器影响明显，未改默认值。
  - rc739、740 从相同 rc642 Linux 对象链接计数副本，额外一条线程和一个文件描述符，每 100 ms 记录 mallinfo2。各 80 轮共 1280 个窗口均退出 43。rc739 后 40 个采样点在用堆仅波动 768 字节，最终 578,000 字节，空闲 55,537,200 字节。rc740 第 20 至 80 轮 RSS 端点均为 73,703,424，结束后仅在诊断副本调用一次 malloc_trim，RSS 降到 67,915,776，在用堆维持 577,184。该负载未见持续增长，不代表所有映射均无泄漏。未加产品回收策略。
- [ ] Windows 原生桌面限时 60 分钟，北京时间 2026-12-29 07:00–08:00 本轮已收尾，晚间授权取消。已重新授权 2026-12-29 北京时间 10:00–11:00 一次，10:55 停止测量，11:00 前清理。必须本地会话解锁且输入桌面正确。限测试窗口，不接触个人剪贴板或更改设置。冻结候选和统一入口限时保护验证均为前提。依次核对显示环境 5 分、按键 10 分、双后端 15 分、启动和输出及恢复 10 分、日常交互 10 分、多屏 5 分、恢复现场 5 分。区分像素读取、显示事件和需专用设备的按键至发光。到点结束，缺项保留。
  - 07:00 rc720/native-display-1.log 仅确认本地单屏 Radeon 780M、1920×1200、75 Hz、120 DPI。输入桌面名称通过但 WTS 报锁定，rc729-appointment.log 从 07:01:10 至 07:54:39 的 109 次检查均为 console=1 state=0 lockFlag=0。未打开前台窗口，07:55 核实无本轮测试进程、无调度锁。按键、约 94 ms 和 16 ms 归因、原生呈现与恢复、实机交互均待验，多屏缺设备。不可用私有桌面或沙箱替代。
  - 追加七方实机同场对照，原四版探针另保留。rc742 便携 Windows Terminal 1.25.3551.0、WezTerm 20240203-110809-5046fc22、Alacritty 0.17.0 均按官方校验值核对。rc743–748 从沙箱账户、缺 VC 运行库、WM_CHAR 未送达及目标颜色未出现的失败中核实通用路径。rc749 每次只认本轮作业内窗口和子进程，80×24、Consolas 12 pt（旧 C 16 DIP）、投递 WM_KEYDOWN、确认子进程收到的序列和桌面三点颜色；非实体键盘至发光。rc741 使用原 T21。固定文件 09:45 均无漂移。
  - 用户取消后续 Windows 沙箱测试，实机为主。已启动 rc750-anchor 第三组自然收尾，09:44 确认无沙箱和调度锁。comparison-sandbox/latency.csv 及 failures.csv 保留参考数据，144 DPI，441 次启动，Alacritty 59 次收到第 21 个输入后未观察到首批目标色，保留有效按键和启动样本，万行不可比。Termole 两版合并均达标，D3D11 第二组按键超限。原门槛及失败不变。
  - 12 月 29 日 10:20:48 解锁，用户同意调整顺序，优先完成七方三组。10:55 限时回收，10:55:08 确认测试进程和锁已清理。20d946a 实机 144 DPI、144 Hz。build/history/native-results.md 与 comparison-native、comparison-original、comparison-client 下的 latency.csv、failures.csv 保存分组、合并和缺项。
  - rc749 七方 441 次启动。按启动、按键、万行顺序，软件合并 P95 为 293.250、83.587、88.487 ms，D3D11 为 435.931、76.350、76.354 ms，上限 514.620、90.8292、104.8896 ms。两版三组及合并均过。Alacritty 第二组一次未观察到批次颜色，万行 118/120，第三组预热关闭超时。rc741 原探针第一组 84 次完成，候选两版均过，第二、三组和合并待验。
  - rc738/native-live-* 两版实际配置 fastfetch、中文 WM_CHAR、Ctrl+R 搜索取消与单次执行、最小化、遮挡更新、单屏缩放、退出 130 均过。多屏 DPI、输入法候选窗、实际显示事件及物理发光未证实。计时副本 AMD 1002:1900，恢复前 264 次 glyph_present1 成功，未见 GDI 回退。不能据此证明每个未插桩进程的后端。
  - rc738/key-analysis.csv 每路径每探针 100 键。桌面三点读数耗时 P95 软件 81.186、GPU 85.190 ms，整体 81.684、85.773 ms。客户区整体 16.669、16.365 ms，未复现固定 GPU 多 16 ms。计时软件一次按键后退出，缺万行。未插桩客户区软件三次首次读色超时，末次到点回收，未完整，保留待归因。不能把读屏时间等同显示时间。发布判定见本节首项。
  - rc749/observation.csv 逐键复核七方 8400 条非预热记录。软件与 D3D11 从投递至子进程读取 P95 分别为 0.701、0.675 ms，逐键 GetPixel 用时占观察总时长的中位数为 98.918%、98.879%，包含等待呈现。rc738 软件三次超时在窗口移动后、投递按键前，rc161.c 的窗口归属与颜色判断共用失败路径，日志无法区分。
  - 10 点专用 rc738/frozen.csv 固定 13 个文件。入口增加 WTS 会话解锁校验及分段时限，越时显示检查、变色、日常和恢复均拒绝 125，私有桌面三类子任务超时回收均为 124。
  - rc716 预约专用 termole_check 仅接受固定探针和候选路径，共享原锁。校验本机活动会话和 Default 输入桌面，07:55 截止，单次最多 45 秒。时段外拒绝 125，私有桌面限时回收 124。初次临时目录错误返回 2，指定工作区临时目录后，客户区三点软件、D3D11 和旧 C 通过，旧 Zig 首帧超时。私有桌面屏幕三点含纯色对照五项均超时，保留 screen-*.log。仅为准备验证。
  - 本次实测冻结 20d946a 两个发行文件。rc720/frozen.csv 固定软件、D3D11、旧 C/Zig、rc711 和 rc719 计时版及调度器和探针。私有桌面客户区对照、双包和计时版均通过，tracegpu 31 次 Present 均返回遮挡且回放 GDI，不计硬件验收。rc723 首次未清 NO_COLOR，按真实启动命令仅清测试进程后，两版实际配置副本、fastfetch、中文 WM_CHAR 和 Clink 搜索取消、单次执行通过。非输入法候选窗证据。
  - rc724–728 私有桌面遮挡探针改用有命中区域的自有窗口后，两版最小化恢复、遮挡更新、缩放成功，退出仍超过 15 秒。不操作窗口也复现，rc720 同探针之前成功，后续也超时。rc729 本机 WTS 锁定，rc730 三次显示 UI 等待同进程线程。rc731 独立 Win32 窗口激活后 DestroyWindow 超过 15 秒，rc732 仅取消对照窗口激活，3 次耗时 203、203、204 ms。产品焦点行为未改。锁屏条件下私有桌面失败保留，不外推到原生。

发布前 GitHub 最新稳定版为 v0.2.9，仅提供 Windows；v0.3.0 为预发布，保留原资产。新候选改用 0.3.1 区分同名版本。rc511-win.log 和 rc512-audit-linux.log 的 version、terminal_modes 各 2/2。正式版 20d946a 包含 adbc640 的 D3D11 字形修复和 Windows 截图原点修复，发布附件只含软件版。build/Termole-0.3.1-20d946a/REVISION.txt 对应 Git 完整提交，verified 和 experimental-d3d11 分别提供 SHA256SUMS.txt。以下证据位于 build/history。

- rc641–649 从干净归档构建、解包核验、配置和管道退出码 43、旧资产回滚。Linux 解包程序与 adbc640 逐字节一致，复用 rc597 的 128/128 和 rc598 的 15/15，压缩包哈希不同。Windows 两版 rc662 实际 TOML、fastfetch 和 Clink 搜索取消及单次执行通过。rc692–693 在 120 DPI、112×26 完整可见窗口的 24 份截图组内差异和边缘异常均为零。保留此前超出桌面范围及原点偏移失败。
- rc694、697 两端完成连续开关、突发、八窗并发、双窗持续输出和退出码 43 检查。rc694–696 私有桌面第二窗后句柄超限，rc698 独立 Win32 对照也增加 132，rc699 仅对照取消激活后不增长。rc700 沙箱脚本策略阻止执行，rc701 隐藏沙箱原生探针两版第 24 轮均增加 2 个句柄，第 48 轮均增加 3，工作集增长均小于 32 MiB。保留私有桌面异常。rc702 Linux 连续 12 轮八窗关闭后均为 5 个文件描述符和 2 个线程，RSS 从单窗预热 20,197,376 字节到首轮 70,631,424、末轮 77,254,656，后续 80 轮结果见 rc715、718、739、740。
- rc703、704 两版哈希匹配。私有桌面 174/175、176/177，均仅 windows_recovery_offscreen 失败，隐藏沙箱分别补验通过，编辑器各 6/6。rc705 包测试各 19/19，rc706–708 旧 Zig 链接、派生和托管控制通过。
- **阻塞发布**。rc709-anchor/p95.csv 默认版 11/12，第三组万行输出 388.570 ms 超 353.3244 ms，合并 347.028 ms 低于 359.8032 ms。traces.csv 该组最慢四次均为首批，P95 对应第 20 轮写入 23.811 ms，写完到观察 363.967 ms。保留原失败，写后等待分段见下。rc710-anchor/p95.csv D3D11 版 12/12。两版合并按键分别 94.756、94.853 ms，仅代表隐藏沙箱。
  - rc733 核对探针重建见 render-acceleration.md。rc734-anchor 同沙箱发行与计时构建 × 原始与逐点探针交错 48 轮，各组合首批万行中位数 281–285 ms。trace-diag-2 观察 375.325 ms，VT 在 20.58 ms 完成，首帧 compose 8.40–214.59 ms，最终 GDI 217.21 ms，首个采样点仍是旧颜色，共读六点。组帧与 VT 并行，不能相加。
  - rc735 仅在归档副本增加字形计时。rc736-anchor/durations.csv 首批即时采样 12 次中 3 次在字符 T 的 Direct2D BeginDraw 到 DrawGlyphRun 返回之间等待 182–191 ms。另 12 次首次取像素推迟 250 ms，字形生成均不到 1 ms，但 6 次 GDI 超过 170 ms。rc737-anchor/paired.csv 纯色窗口和候选各 12 对，首批前等待 0/1000 ms，候选观察中位数 163.306/161.779 ms，未稳定复现。暂不能把等待归因于缓存、固定空闲或单一 API。上述诊断不替代原三组和合并验收，不改变 8.33 ms 合帧上限。

- rc620–624 调整纯色对照窗口的构建环境和最大宽度。rc625 独立 Win32 纯色子窗口无 Termole 代码，PrintWindow 标志 3 有 9/48 次右侧 29×950 全白，标志 1 的 48 次均正常。rc626 改变位置，超出屏幕 29、69、109 列时白边分别同宽，标志 3 各 2、5、3 次，标志 1 的 90 次均正常。保留 rc613 原失败，超出桌面的完整内容截图不能单独证明渲染错误。
- rc627–632 对照确认首图偏移与白边分开处理。rc629 混用旧版坐标参数返回 2，rc630–631 仅用 -W 112x26，窗口未超出隔离桌面仍复现首图偏移。rc634/fetch-1.log 子窗口屏幕原点 (99,262)，重定向 DC 原点 (108,300)，裁剪框 (-9,-38,1803,788)。仅当整帧、子窗口、位图尺寸、裁剪范围和原点偏移相符时校正。rc636/fetch-3.log 记录实际命中，12 组首图和重复捕获哈希相同。rc637–638 默认 6/6、实验 8/8，rc639–640 无诊断代码的实际 TOML、120 DPI、112×26 窗口均在私有桌面范围内，软件显式、自动发现和 D3D11 三组各测 fastfetch 和色卡，24 份捕获组内 RGB 差与边缘杂色均为 0，末格 496 像素。仅验证隔离截图，原生显示仍待验。
- rc588–594 归档文件与 Git 逐一核对 505/505，Windows 默认、D3D11 和 Linux 解包哈希、精简路径、许可、配置、管道退出 43 均通过。rc595–596 在临时目录替换并恢复 Linux v0.3.0 预发布和 Windows v0.2.9，配置未变。0.3.1 回下载验证见本节首项。
- rc597 Linux 主套件 128/128，rc598 解包 15/15。rc601–604 Windows 两包交互各 19/19，旧 Zig 链接各 9/9，托管派生、重载取消和控制脚本通过。rc605–606 私有桌面软件 174/175、D3D11 176/177，仅 windows_recovery_offscreen 失败，隐藏沙箱同程序分别补验通过。两包编辑器各 6/6，D3D11 硬件回读通过。
- rc608 缺 presentation_test，未启动采样。rc615 补建，rc607-anchor 软件和 rc616-anchor D3D11 各三组 63 条，按较快旧版 P95 × 1.2 分组及合并均 12/12。合并启动、按键、万行软件 378.851、94.775、312.132 ms，D3D11 674.976、94.727、296.877 ms。仅为隐藏沙箱观察，保留原生实机待验，Linux GPU rc179 超限仍未核销。
- rc609 实际配置与隔离 CMD 下两包 Clink 搜索、取消、正常输入、召回一次通过。rc613–615 同窗 120 DPI，D3D11 色卡与 fastfetch 的客户区、整窗、完整内容及重复捕获 RGB 差为 0，三份普通色卡哈希同为 E884F878…ABE43。rc617 软件显式 fastfetch 首图偏移 9×38，重叠区与重复捕获完全一致，重复捕获和整窗相符。rc618 自动发现色卡的完整内容捕获右侧 29 列白色，另三种捕获相符。rc619 移动同一测试窗口使右侧超出 29、69 或 0 列，八次均未复现白边。保留两张异常图，无法仅凭超出屏幕断定原因，未核销真实显示验收。

D3D11 字形颜色差异已修复。rc584 用 a408cbe 源码和新增的 win_glyph_hardware 测试，rc586-win.log 在 Radeon 780M 回读像素 (48,4) 为 639374，软件参考为 5f856c。白字黑底覆盖率推算忽略 DirectWrite 对实际配色的调整，也绕开原生彩色字形。改为复用最终配色字形，简单单元直接写入图集，越界笔画和非零高字节仍做局部合成。rc579-win.log 5/5，rc587-win.log 同款显卡逐像素对照独立软件绘制及回放，含改色、清行、反显。rc580–581 复测同一配置，fastfetch、色卡各截图路径和软件参考色卡最大通道差均为 0。rc582 误用链接筛选，rc583-audit-linux.log 的 software、draw_list 2/2。该证据限于硬件纹理回读和隔离截图，原生桌面呈现、性能及最终包仍待核验。

此前候选 a408cbe 包含 POSIX 关窗和本机文件链接复制修复，未发布。制品位于 build/Termole-0.3.1-a408cbe，release 和 experimental-d3d11 各含独立的 SHA256SUMS.txt。以下证据位于 build/history。

- rc547–553 核对 Git 归档 505/505，两个 Windows 包和 Linux 包在精简 PATH 下通过版本、许可、配置、依赖和管道退出 43 检查。rc554–555 本地替换和恢复通过，Windows 恢复 v0.2.9，Linux 恢复 v0.3.0 预发布，配置哈希不变。
- rc556 Linux 128/128，rc557 解包 15/15，含独立和托管关窗、选区与正则。rc558–563 两份 Windows 包核对程序哈希，链接和正则各 4/4、解包交互各 19/19、旧 Zig 链接各 9/9，托管派生、取消重载后共享值、双窗口恢复及控制脚本通过。rc564–565 私有桌面软件 174/175、D3D11 176/177，仅 windows_recovery_offscreen 失败，分别在隐藏沙箱补验通过。编辑器各 6/6。
- rc566-anchor 和 rc567-anchor 各三组 63 条，分组及合并较快旧版 P95 × 1.2 各 12/12。软件启动、按键、万行合并 387.127、94.803、319.773 ms，D3D11 包 691.819、94.797、310.954 ms。仅隐藏沙箱观察值，原生显示和硬件无回退仍待验，Linux GPU 保留 rc179 超限。
- rc568 以实际配置和隔离 CMD 验证两包 Ctrl+R 搜索、取消、恢复和一次执行。rc569–570 的显式配置 fastfetch 首图黑边，偏移 9×38 与 rc571 实测非客户区一致，按偏移核对重叠区仅 Memory 行 216 像素变化，裁掉的区域不能判定。rc571 跨进程直接 WM_PRINTCLIENT 空白，舍弃该观察方式。rc572–574 以 PrintWindow 对照同窗 120 DPI 整窗、客户区、完整内容和重复捕获，默认版显式与自动发现各自逐像素一致，四边无杂色。实验 D3D11 包完整内容与整窗一致，但普通客户区对完整内容的 fastfetch 最大通道差 15、色卡 193，后续硬件回读复现见上文，旧包不能计为硬件像素一致。原异常截图和失败均保留。

上一候选 31acfc7 的记录如下。

- rc517–523 从 Git 导出的 504 个文件逐一核对，Windows 软件、实验 D3D11 与 Linux 构建、解包哈希和精简 PATH 下的版本、许可、配置和管道退出 43 验证通过。制品与校验清单在 build/Termole-0.3.1-31acfc7/{release,experimental-d3d11}。Linux 记录的依赖符号含 GLIBC_2.38、GLIBCXX_3.4.31。rc524–525 仅在本地演练两端替换和恢复，Linux 回退目标为预发布版。
- rc526–527 Linux 主套件 128/128，解包 12/12。rc528–529 Windows 私有桌面软件 174/175、D3D11 176/177，均仅 windows_recovery_offscreen 失败，同版隐藏沙箱分别补验通过，编辑器各 6/6。rc530–533 两份解包程序交互各 19/19，链接各 9/9，旧 Zig 探针覆盖托管派生、主题重载、取消重载和双窗口恢复，控制脚本返回 shell 43、pipe 130、controller 130，Server 继续工作。
- rc534-anchor、rc535-anchor 各 189 条，三个分组及合并的较快旧版 P95 × 1.2 均 12/12。启动、按键、万行合并 P95 软件为 367.609、94.896、326.970 ms，D3D11 包为 671.479、94.880、296.634 ms。只证明隐藏沙箱观察值，仍须核实原生显示与硬件无回退。Linux GPU 保留 rc179 超限和实机待验。
- rc536–538 实际 TOML 和 fastfetch 配置哈希一致，隔离 CMD 启动脚本下两包 Clink 搜索、取消、恢复及仅执行一次通过。120 DPI 下软件显式配置、自动发现和 D3D11 包的 PrintWindow 色卡哈希相同。fastfetch 三图金色像素均为 1773，四边无杂色，差异限于 Memory 行动态数值区域。未加载个人启动脚本。历史部分覆盖、实机、正式发布和回下载仍按下表跟踪。

本地恢复演练使用独立目录和同一份测试配置。rc505 保留版本大小写差异，rc506、rc514 验证 Windows 从已核对线上 SHA256 的 v0.2.9 安装、替换、恢复。rc507–509 保留 Linux 旧包包含文档与示例、无 -C 及不支持 locked-title 时的警告。rc510、rc516 核对原预发布包和候选各自的版本和错误流，恢复后程序与备份逐字节相同。两端各阶段均完成管道输入回显、退出 43 和配置哈希不变。Linux 只演练恢复 v0.3.0 预发布程序，没有先前稳定包。没有更改用户安装和远程状态。

上一轮完整候选为 50b6477，含客户端参数诊断和重载事件顺序修复，替代 a91a770。以下为 build/history 下的同版验收证据。rc488 首次核验 Git 中文文件名解码失败，改用 UTF-8 后 504 个文件逐一比对通过。该轮补验只改测试等待条件，未改 50b6477 二进制。

- Linux rc489 主套件 128/128，包含 x11_modified_compose。rc490 干净解包 12/12。build/rc489-linux/dist/termole-linux-x86_64.tar.gz 校验通过。
- Windows rc491soft、rc492gpu 主套件分别 174/175、176/177。各自唯一失败 windows_recovery_offscreen 在隐藏 Sandbox 同程序通过，编辑器各 6/6。rc493-491soft 和 rc493-492gpu 下的 termole.exe 与各自构建产物哈希一致。rc494 解包 18/19、19/19。软件版 hosted_io 初始身份查询失败，原日志缺返回码。rc498 同包 12 次有 4 次标题出现时子视图未创建（返回 6），等待可见后全部成功。改用同一时限检查 Server、标题与可见视图，保留所有身份断言，rc499 两份原包定向通过。rc495 链接各 9/9，rc496 两包均通过缩放、按键、挂起窗口、管道及重载中断，rc497 原控制脚本通过。
- rc500-anchor、rc501-anchor 隐藏沙箱各 189 次，三组及合并 P95 各 12/12。合并启动、按键、万行输出分别为软件 391.796、94.888、322.260 ms 和 D3D11 构建 672.526、94.946、319.439 ms。该探针不能证明原生显示延迟或逐帧无回退。rc502 两包实际配置副本及隔离 Clink 均通过搜索、取消、恢复及仅执行一次。rc503 120 DPI 显式、发现、GPU 三张色卡哈希一致，rc504 三张 fastfetch 各 1773 个金色像素，绿色数字可见，四边 10 px 无杂色。
- 保留原生桌面、Linux GPU 超限、历史未核销、发布与回滚等下表待验项。当前制品仅供本地验收。

以下汇总已有验收项，按日常使用影响排序。证据相对 build/history，rc255–257 为 d8430cc 加链接确认及隔离入口工作区改动。rc262–293 对应 034ad44，rc313–325 对应 2775588，rc344–354 对应 3d75111。冻结新增功能和优化探索，先按下表集中处理已知问题。修复期间只做定向回归，冻结最终候选后按同一提交、产物哈希及测试条件复用已有验收，集中补齐缺项。隔离入口和产品改动均已纳入 Git。最终签收仍按各节原条件逐项核对。

| 优先级与用户影响 | 平台、状态及证据 | 下一步与清零条件 |
|---|---|---|
| P0 重载后可能丢失退出码 | 20d946a 两个包 rc705 hosted_io 均通过，保留早期异常。rc247.log 返回 1，预期 43，错误流空。rc250 同构建各五轮及 rc256soft-win.log 通过。rc261.log 独立持有子进程句柄。rc291 两包各八次同服双客户端通过。rc293-263soft.log 和 rc293-277gpu.log 各保留单窗口验证并增加确定重叠的管道客户端，后者退出 37，重载子进程与客户端均退出 43，Server 存活。关闭 Server 后两棵活动进程树均已回收。原时限 35 秒，分别用时 19.78 和 21.77 秒，未捕获首个异常的失败路径。3d75111 的 rc345soft、rc346gpu 和 rc350 两份包均通过含并发断言的 hosted_io。保留 rc247 未归因，复现时须关联子进程与客户端状态 | 区分客户端、托管通道与子进程退出路径，复核并发重载、退出码及进程回收，保留首次失败 |
| P0 F7 退出全屏偶发失效 | 20d946a 两包 rc705 hosted_geometry 通过。早期 034ad44 软件包已复现。rc270-263soft.log 托管普通窗口、rc272-263soft.log 独立管道窗口仍为 1920×1080，预期 1007×560。rc275 诊断版五轮均命中绑定，rc276 原包三轮通过。rc283.log 在 120 DPI 下独立与托管各含普通和管道窗口，每种 16 次。rc274-events.txt 追加的 64 次均进入过滤器并命中全屏动作，未捕获 144 DPI 下的失败路径。另有可复现的全屏转最大化缺陷，rc327.log 四种组合均在旧 Zig checkWindowKeys 第六步丢失边框。改由主窗口先恢复全屏前的样式再最大化，嵌入式视图保持原处理。rc328 首轮另有一次第一步未切换。rc329.xml 与 rc331.log 两版各 7/7，四种组合均完成九步。rc334-263soft.log 诊断副本在显示窗口时加入 140ms 嵌套消息循环，8/8 首键失败，rc332-events.txt 记录视图收到按键而未经过主循环。让独立及托管视图直接识别窗口功能键，由顶层窗口处理全屏及最大化后，rc335 同条件通过。rc336/337 两版各 7/7，rc338/339 各 12 种组合通过，普通窗口四组各追加四步直接分发。原偶发样本无逐键记录，不能确认唯一原因。rc350 两包的 hosted_geometry 已覆盖原 12 种组合及新增直接分发 | 受控复现已关闭，保留旧 144 DPI 环境归因缺口，按原 DPI 核对首键与还原尺寸 |
| P0 从 Git 重建候选 | 20d946a 的 rc641-check.log 505/505，rc642–649、rc703–708 构建、解包与回归见上。3d75111 由 Git 导出，rc344-check.log 核对 500 个文件。rc345soft、rc346gpu 主套件 174/175、176/177，编辑器各 6/6，仅离屏恢复在私有桌面失败，各自 -desktop/out-*/offscreen.json 同程序隐藏沙箱补验退出 0，保留原失败。rc347.xml Linux 127/127。逐名对照 rc314soft、rc315gpu、rc319 的 181、183、127 项，差集均为空。2775588 已从 Git 导出。rc313-recheck.log 核对 499 个文件。rc314soft、rc315gpu 的 -win.log 为 174/175、176/177，-editors.log 各 6/6，唯一失败的离屏恢复由各自 -desktop 下同程序隐藏沙箱补验通过。rc319.log 为 127/127。与前版逐名核对为 181、183、127 项，无缺项。此前 rc263soft-win.log 为 173/175，编辑器 6/6。离屏隐藏沙箱补验通过。Windows tar 解码错误导致主题.js 缺失，按 Git 文件内容恢复名称，rc262-check.log 核对 499 个文件，rc263-check.log 配置和脚本 2/2。rc277gpu-win.log 为 176/177，编辑器 6/6，离屏同程序隐藏沙箱补验通过。Linux rc264.log 为 127/127 | 保留两次原失败。最终修复后从同一干净提交复跑，核对测试名称及包哈希 |
| P0 历史搜索、字体和颜色影响日常输入与阅读 | 20d946a 两包 rc662、rc692–693、rc705–708 通过，rc738 实机 144 DPI 两版 fastfetch、中文字符和 Ctrl+R 通过，未覆盖真实输入法候选窗。3d75111 的 rc350 两份独立目录程序各 19/19，含 Clink、PowerShell、fastfetch、窗口还原和重载。rc351 旧 Zig URL 与正则各 9/9，rc352 两份包均验证托管和独立新窗口归属与关闭。rc348.log Linux 解包 12/12。2775588 两份 Windows 包 rc317 各 19/19，rc318 各 9/9，含 F7 窗口还原、重载退出与链接交互。Linux rc320.log 解包 12/12。rc323 两版通过隔离 CMD、fastfetch 与 Clink 搜索取消恢复。rc324 三张 125% 色卡与 rc287 哈希一致，rc325.log 三张 fastfetch 图各有 1773 个金色像素、绿色百分比，四边 10px 无杂色。此前 rc269 监测到 144 DPI，实际 TOML 自动发现与显式加载均为 120×30、2304×1164，测试图 SHA-256 一致，实际 fastfetch 显示彩色标签与中文。rc267 采到输入指示器的 70×70 图无效。rc270-263soft.log 18/19，Clink、两代 PowerShell、fastfetch 均过。rc273-263soft-links.log 9/9。D3D11 包 rc279-277gpu.log 19/19，rc280-277gpu-links.log 9/9。Linux 解包 rc271.log 12/12 | 125% 与隔离启动链见下文。继续核对旧版有效的三版 PTY、单元格与截图，保留私人脚本未覆盖部分 |
| P0 离屏恢复 | 20d946a 的 rc703、704 私有桌面离屏失败，同版各自独立补验 offscreen.json 退出 0。私有桌面 174/175、176/177，rc256soft-desktop 和 rc257gpu-desktop 内 out-*/offscreen.json 同程序隐藏沙箱均退出 0 | 保留失败与补验，最终包仍复核恢复和回退 |
| P1 托管、脚本和历史兼容 | rc326 托管新窗口错误脱离 Server。改用同进程内部请求，保留公开 CLI 参数限制。rc340.log 旧 Zig 探针经 F6 验证独立与托管 PID、OSC 7 与启动目录、F8 单独关闭及 130。Linux rc341 读到中间 Shell 的 PID，探针以 exec 替换该 Shell 后保留 PID 断言，rc342-audit-linux.log hosted_io 通过。rc343.xml Windows config、hosted_geometry、hosted_io 3/3，默认 Ctrl+Shift+N 由配置断言覆盖。 两端，缺完整证据。见 [历史映射](history.md)。三项 session_ipc 与旧 Zig 关窗差异已裁定，多窗口 Server 继续服务，错误版本断开，命名会话恢复仅保留原版结果。运行中关窗返回 130，已退出则保留子进程状态。test-hosted 仍需完整核对。rc463 两包各测 24 组 CLI，发现两组客户端参数错误无提示。补齐本地参数校验失败的用法提示，子程序退出 2 不附加提示。rc464 在窗口句柄探针失败，同步重建依赖后 rc466 Windows、rc465 Linux 的 hosted_io 均通过。rc467 对比 24 组仅第 6、12 组提示变化。a91a770 早于此修复，最终包须更新。rc474 与 rc482 复现主题重载后首个 commandEnd 丢失，修复后 rc477、rc480 旧 Zig 缩放探针退出 42。rc478 Linux、rc479 Windows 定向各 4/4。rc487 补验托管标题栏、无边框全屏、重载发起进程退出后处理排队 F8、保留旧共享值，以及随后跨窗重载恢复标题栏和两个原句柄，详见历史映射 | 对照旧 C、Zig 原用例逐项补证，包括保留窗口与链接启动，单列用户批准的差异 |
| 历史参考 · 旧 C 行为差异 | history.md 第 35、50、52、64、79、80、91 行。旧输入适配后 101 项，保留原始 10 项失败。已确认仅 --pipe、等待程序退出、C ABI 及多窗口契约，旧命名会话、断连和错误版本差异保留。2f53352 恢复 Windows 小程序 --icon、--x 和 --y，rc355/357/358 的 hosted_geometry、t13、t14 均通过，含真实大小图标、坐标和错误值 | 小程序定向已关闭。三项独立原型缺 MSVC，保留缺项，不要求复建 |
| 历史参考 · Zig 入口和单项缺证 | history.md 的 test-vt 版本差异及 test-hosted 整体未核销。原搜索标题按用户确认保留窗口内显示，rc367 四种 Windows 组合和 rc368 Linux 均验证搜索词不写入标题。rc12-eof/sib2.log 已核实堵塞同伴、确认窗口清理与退出 52，旧内联确认与搜索标题断言差异保留。rc365/366 补齐发现配置删除与恢复。rc369–372 暴露管道接收器诊断与旧版不一致，以及 -T 标题重载丢失。修复后 rc374 使用旧版探针验证保留窗口的 Sixel、DEC 5 背景、键鼠管道、目录、重载及退出 57。rc373、375 核对命令行标题与应用标识重载保持，rc376、377 重建直接链接配置和窗口的测试后 5/5、4/4。继续核对其余启动事件。vt.zig:811 传统 F13–24 重复与释放已由 rc361 和 rc363 经两端窗口逐字节核验。vt.zig:7302 的 OSC 66 反选按 foot 规则双端通过（rc447、rc448），保留旧 Zig 差异。window.zig:5733 选区透明度见 rc383、rc384，10133 脚本剪贴板见 rc359、rc360。旧 Zig 10804 显式禁用系统横幅，只断言焦点及限流。rc432soft-win 与 rc430 的 config、windows_reload 或 x11_wheel_reload 通过，Windows 软件包在隐藏 Sandbox 通过真实横幅显示和自动消失验证（rc454-desktop），Linux rc430 解包程序经私有 D-Bus 与 Dunst 实测显示、关闭及自动消失（rc460、rc462），图标依赖通知服务的主题。11911 验证剪贴板应用命令提示宽度，双端 paste 通过 24/16/24 列。搜索栏另由 software 核对边框、选区避让及零可用宽度，Windows gdi_render、windows_ime 通过。链接转义及窄窗拒绝仍按 history.md 单列差异 | 逐项保留原断言和现版结果，补定向证据或记录已裁定差异。运行中关闭按 130，已退出返回真实状态。146b8cb 脚本剪贴板定向已关闭，读取为每次确认的 Promise，写入同步。rc355 未画按钮，rc357 暴露 Windows 缓冲区缺结尾零，修复后 rc358 暴露测试数据残留。隔离提供器恢复空状态后 rc359 3/3，Linux rc360-audit-linux.log 4/4，新增 x11_script_clipboard |
| P1 真实环境和长稳 | 真实 IME、长组合字形、跨显示器 DPI、硬件恢复、长期资源占用和四款终端同负载对照按下文及渲染专项保留，既有 WSL 数据仅适用于对应环境 | 复用同一候选有效证据，缺授权实机、显示器或输入环境的项目单列，不以虚拟显示代签 |
| P1 输入与输出延迟 | 20d946a 实机 rc749 七方三组与合并两版均达标，rc741 原探针仅首组达标，rc738 客户区超时见上。保留软件 rc709 单组万行超限，D3D11 rc710 12/12，诊断见 rc734–737。3d75111 的 rc353-anchor、rc354-anchor 各 189/189 轮 80×24，三组程序哈希均与 rc349 相符，各 12/12。软件合并启动、按键、万行 P95 为 410.883、95.023、179.572 ms，D3D11 构建为 794.033、95.065、178.545 ms。仅限对应构建与隐藏沙箱，不推定物理显示或每帧硬件路径。Windows 2775588 的 rc321-anchor 和 rc322-anchor 三组及合并 p95.csv 各 12/12，各 189/189 轮 80×24，三个分组的 exe 哈希均与对应包相同。软件合并启动、按键、万行为 388.524、94.754、388.719 ms，万行上限 392.8428。D3D11 版为 673.947、94.722、356.928 ms，万行上限 391.3824。仅为隐藏沙箱观测，不能据此归因或认定物理显示达标。此前 034ad44 软件版超限。rc281-anchor、rc282-anchor 各 189/189，三组候选哈希均与包一致。p95.csv 软件 11/12，第二组万行 382.313 ms 超 357.4692，合并 382.313 低于 430.4448。traces.csv 该样本写入 15.440，写后到观察 366.428 ms，仍需区分呈现与读回。D3D11 版本 12/12。两版合并按键 94.987、94.956 ms 仅为隐藏沙箱观察值 | 最终版软件和真实硬件分别复核三组及合并较快旧版 P95 × 1.2。独立物理桌面核对真实显示延迟 |
| P1 GPU 输入和启动超限 | Linux，已确认超限，归因受环境限制。rc179-iso/p95.csv 按键 8.923 ms 超 3.2256，第二组启动 82.361 超 76.7124 | 等授权实机对照原生 Xorg 与 Xvfb，暂停重复虚拟基准。保留上一版 X11 基线三组及合并 P95 × 1.2 |
| P1 用户下载后的可用性 | 20d946a 发布使用 build/Termole-0.3.1-20d946a/verified/，见 build/history/verified-artifacts.csv。rc754 从 Linux 临时目录用同一 make-asset.cmake 重包，归档权限由 0777 改为 0755，原包仅留证。新包 SHA-256 为 45cc65a5ddee494a957593298957e904b74aa3649085c8dccdf72025db9099bb。rc755、756 解包程序与原版逐字节一致，许可、配置、退出码 43 和回滚均过。Windows 程序与 rc738、741、749 一致。回下载和回滚已通过。3d75111 的 rc349-345soft、rc349-346gpu 内 termole.exe SHA-256 分别为 af22336866754f6157ca9facec65112676c7bc78b59c29a0fb7a985effa5d9ac、7bcff78f707223d8369c50b41110912f08c23096f44efac483cbd46a62aa26b3。build/rc347-linux/dist/termole-linux-x86_64.tar.gz 为 44e73d7aa577479fdf49294dfd78b79ff94b849700a3ab3aac6e722fa3b4e101。2775588 的 rc316-314soft、rc316-315gpu 内 termole.exe SHA-256 分别为 4a6fa94139fd3ca961980a49a7548b7df47505dd63c2970032739a8f4d985ca4、d0f131138d0c8bb7d412d5e47924a703654d80c9b92b8d1044f78608c12f5afd，build/rc319-linux/dist/termole-linux-x86_64.tar.gz 为 b28d2e23b05414f3e06ad49d2ec6b2fb2d2fba568d194472d1ae7daba6d07936。此前 034ad44 的 rc266-263soft/termole.exe SHA-256 为 5ea7c3f75d565f2294d7f12ef1955a58666dd9574a9954e6241b83a990f1e606，rc278-277gpu/termole.exe 为 921afd8a8347ccc798ee419ecdba7d0cf95a37f44a816fe6c6096fabb88e17db，build/rc264-linux/dist/termole-linux-x86_64.tar.gz 为 1790beaa67ad51c026d5ea9d165475c4abe3d02eceab1053372d74016ca653fa | 干净环境安装、启动和实际交互通过后按发布流程核验下载哈希、冒烟及回滚 |

034ad44 的 125% 复验使用同哈希 TOML 与 fastfetch 配置。rc284 顶层截图部分越过屏幕，旧 Zig 网格 119×30，截图全白，不算通过。rc287/status.log 直接截取终端子窗口，软件显式、软件自动发现与 D3D11 包均为 120×30、1940×950。三份 chart PNG 的 SHA-256 都是 E884F878A28E4258231E5656B0D4E3401855F6C58567385C783912C1FC6ABE43，末格 16×31 完整。该对照验证截图路径，不能代替硬件呈现证据。rc289.log 中三份 fastfetch 截图均有 1773 个金色像素和绿色百分比，四边 10px 无杂色。rc290 复用 windows_clink 的原输入和文件断言，两份包均由 TOML 自动发现，经 CMD 清除 NO_COLOR、运行 fastfetch 后进入 Clink，搜索唯一命令、取消、恢复、召回一次通过。使用临时用户目录和精简 start.cmd，排除了个人脚本、凭据与历史。

Windows 托管窗口启动和输入补验（历史项 test-hosted）。rc385 原键盘探针等不到鼠标松开，超时 90。捕获丢失按按下顺序报告释放后，rc386 到达 Kitty 阶段，退出 102。修复 IME 组合时漏掉修饰键释放后返回 43。rc388 的 windows_ime 仍期待捕获丢失后静默，退出 166049。按原 Zig 的释放顺序检查中键和侧键，追加物理松键不得重复。rc390 五项通过。

rc387、389、392 先运行键盘探针再开保留窗口会丢失 Sixel，rc391 交换顺序通过。rc393-grid.txt 在解码 100×6 图像时记录到 0×0 的单元格。将 GDI 已测得的尺寸在启动子进程前交给 VT 后，rc394-grid.txt 为 11×24。移除临时诊断后 rc395.log 15/15，rc396.log 按原失败顺序验证键盘 43、Sixel 三色、退出 57 和八份完整快照。rc397-audit-linux.log 的 Sixel、帧和 X11 重载 3/3。

rc399-audit-linux.log、rc400.log 的 hosted_io 均通过。控制脚本检查同一 Server 下自身、无脚本终端和无脚本管道的三份元数据，定向最大化普通窗口。管道退出 37 不影响另两窗，终端退出 39 后两个 ID 的查询和操作均被拒。该轮仅覆盖元数据、模式切换和失效 ID。rc398 在配置发现阶段未取得窗口句柄，原日志未记返回码。rc400 实测标题早于可见子视图，现按原 4 秒上限等目标 PID 的可见终端子视图，再核对配置删除、恢复前后 HWND。该轮单窗和并发重载的子进程及客户端均返回 43，不据此推断 rc247 根因。

同一 Server 的脚本控制。rc408、411、413 虽到达 controller-ok，仍有脚本报错。rc415–416 捕获到会话 6 的读取请求在 250 毫秒内未开始处理。Windows 读取可见区改用有锁的 VT 快照和已发布视口偏移，退出时先撤销注册再等待在途读取。选区、发送等由所属窗口处理，超时撤回未接手请求，互相调用时可处理对方请求。rc418 的 session_script、hosted_io 均过。rc419–421 原 control.js 三轮无错误，验证跨窗口输入、选择、读取、三次派生和关闭，普通终端退出 43，运行中关窗 130。详见 history.md。

Linux rc404 在进入控制脚本前等待 cat 管道退出超过 5 秒，原因未定。rc405 单独运行控制脚本通过，后续模式检查缺少前序共享数据，rc406 单独调试缺私有 Xvfb 标记，均未计入验收。按统一入口正常套件顺序 rc409、414、422 的 session_script 与 hosted_io 各 2/2，末两轮也要求控制脚本无错误输出。核对跨窗口选区、派生环境和目录、二进制输入、失效 ID 以及 shell 43、管道 130。rc423-audit-linux.log 控制两个线程的启动顺序，复现一个足以导致同类超时的缺陷。先打开管道会话的 PTY，再让另一个窗口先执行其程序。前者子进程已退出 37，后者却继承了前者的从端，500 毫秒内未收到挂断。Linux 改为打开两端时原子设置 O_CLOEXEC。rc424-audit-linux.log 相同顺序下 posix_pty_c 0.07 秒通过，另一窗口仍能正常输入并退出。含 hosted_io、pipe_stream、三项 POSIX 契约和四个应用共 10/10。原 rc404 缺少当时的描述符记录，不能唯一归因。

9af3eb5 干净导出 rc425-check.log 504 个文件一致。rc426soft-win.log 主套件 173/175，含 WSL、Clink、PowerShell 历史和 fastfetch 两种输出。rc426soft-editors.log 6/6。离屏恢复在私有桌面失败，同一程序在隐藏 Sandbox 的 rc426soft-desktop 通过。另一项 t25_pipe_e2e 使用旧 C 档案 [pipe.scrollback]，误收历史及屏幕共 30 行，预期仅前 20 行。已按旧档案与现代绑定分流，保留两套原断言。修复工作区 rc427.log 3/3，rc428.log 旧 Zig 独立与托管八份快照逐字节通过。9af3eb5 不能作为最终候选。

a91a770 干净导出 rc429-check.log 504 个文件一致。Linux rc430.log 127/128，rc431 解包 12/12，包 SHA256 为 302478d81b84e52b53581348c8bf10bab6d274e50e5ed9a59f350861690b9b27。rc438 复现 x11_modified_compose 的 BadWindow。rc439-orig.log 证实独立 Xvfb 未映射 F13–F24，第 103 字节不符导致子进程先退出。组合键夹具改用与 x11_keys 相同的私有键位映射，全部字节断言保留。rc440.log 在同一候选程序上两种模式各过 5 轮。保留原失败及定向补验结果。

同一 a91a770 Windows 软件版 rc432soft 174/175、D3D11 版 rc433gpu 176/177，编辑器各 6/6。唯一失败 windows_recovery_offscreen 在各自隐藏 Sandbox 同程序补验均退出 0。硬件及 WARP 字形测试各自通过。rc434 包哈希核对后 rc435 各 19/19、rc436 链接各 9/9，rc437 派生与管道快照通过，rc441 原 control.js 两版均返回 shell 43、pipe 与 controller 130，Server 存活。

rc442-anchor、rc443-anchor 的 p95.csv 三组和合并各 12/12，软件与 D3D11 构建合并启动、按键、万行 P95 分别为 389.992、94.797、347.566 ms 和 671.024、94.914、313.793 ms。隐藏沙箱的像素观察不能证明原生显示延迟或逐帧无回退。rc444 两包用实际配置副本与隔离 Clink 验证历史命中、取消、恢复和仅执行一次。rc445 120 DPI 下显式配置、自动发现和 GPU 构建三张色卡哈希一致，rc446.log 三张 fastfetch 均有 1773 个金色像素及绿色数字，四边 10 px 无杂色，差异限于 x154–536、y140–158。保留实际私人脚本、旧版三方对照和物理桌面缺项。

### 本轮选择复核

以本地 foot 1.28.0 源码核对可对应行为，只参考设计。保留原测试和失败记录，优先级不改变隔离、授权与发布门槛。

- [x] [foot 1.29.0 发布变更](https://newreleases.io/project/codeberg/dnkl/foot/release/1.29.0) 只核对可比增量，不移植。20d946a 的 Terminal::resize 已保留非默认背景。rc721 Linux、rc722 Windows 用原候选库和补充断言验证光标下整行擦除、缩窄、恢复及加宽，原正反向按词拖选一并通过。notification.cpp 在查询前限制标识符 128 字节，超长输入不进入响应拼接。
- Termole 保留 TOML、权限和派生规则。spawn.c 明确传配置、脚本、目录、网格、模式及覆盖项，托管归属沿用 rc707。OSC 52 经确认可编码空文本，无数据源、读取失败与空字符串不同，缺失源的跨端响应未证实一致。原生路径含冒号、按鼠标后再次隐藏指针、边距刷新 CPU 和客户端同时退出竞态没有逐项同场证据，保留差异，不据此认定缺陷。未引入可选 include、Wayland 或多座席要求。范围冻结。

- [x] `input.c:234`、`terminal.c:4512` 按主屏缓冲区的最早有效行至末行导出，备用屏幕不截获。原 tests/pipe_probe.h 只期待第 3、4 行，rc379 的独立与托管各少了当前屏幕，6/8。改为第 3–28 行，rc380 Windows 1/1、rc382 X11 3/3，rc381 原 Zig 来源与接收程序逐字节 8/8。仅历史查询 API 不变。
- [x] `render.c:715–810` 选区和反显背景保持不透明。修复 matching 同色和 all 反显，rc383、rc384 两端 software、draw_list 各 2/2。保留 Zig 5733 的差异。
- [x] `config.c:3382`、`terminal.c:3816`、`server.c:393` 核对 Ctrl+Shift+N、独立与托管派生，rc381 核对 PID 和工作目录。最大化与最小化默认无绑定。搜索由窗口内呈现，未将搜索词写入标题。保留 rc365–368 证据。
- [x] foot terminal.c:1745–1769、2030–2033 的 POSIX 普通窗口关窗顺序和状态。原 X11 按键和窗口管理器关窗沿用初值 1，脚本关窗固定 130，PTY 直接强杀。rc539 构建目标名错误，修正后 rc540 5/5、rc541 8/8。独立与托管窗口分别验证 F9、WM_DELETE_WINDOW、挂断信号 1、自行退出 0、47、129 以及已退出保留窗口 0、47。rc542.log 忽略挂断后 30.093 秒捕获 SIGTERM 返回 67，忽略两者后 60.122 秒强制终止返回 9。管道和 TUI 关闭路径不变，macOS 仅同步实现。
- [x] 本机文件链接复制参照 foot url-mode.c:139–165、uri.c:169–216、263。键盘标签、Shift 插入和鼠标复制共用路径解码，保留原始标签快照。远程地址不转换，含嵌入 NUL、换行、Esc 或无效 UTF-8 时保留原文。rc543 缺 POSIX 特性声明，修复后 rc544-audit-linux.log 的 links、x11_regex、x11_selection、hosted_io 4/4。rc545 调度脚本生成失败，修复后 rc546-win.log 的 links、regex_config、windows_regex、windows_hint 4/4。两端 links 用 11 组 OSC 8 目标检查复制值和快照，未接触用户剪贴板。
- [ ] `url-mode.c:287` 标签匹配直接调用启动器，Termole 的外部命令授权另见设计约束，保留原取消和确认测试。Windows 主动关窗仍返回 130，ConPTY 没有对应的 POSIX 信号机制。脚本权限、原子重载、Windows 参数、ABI、IPC 版本和性能门槛无一一对应的 foot 契约。

## 分阶段验收

| 阶段 | 交付证据 | 进入下一阶段前的检查 |
| --- | --- | --- |
| 1 历史基线 | 两版原始日志、测试映射、失败复现 | 每条记录区分原版结果和迁移结果，受阻项保留复跑条件 |
| 2 用户现场 | 同配置三版截图、PTY 字节、历史命令执行记录 | Ctrl+R 搜索、取消和执行均正常，逐项解释 fastfetch 颜色、图标、边缘与光标差异 |
| 3 终端交互 | VT 分片测试、键鼠输入字节、字体与选区像素、配置重载前后记录 | 两平台逐项复跑，窗口行为与底层断言一致 |
| 4 进程和扩展 | CLI、PTY、Session、Pipe、QuickJS、TUI、Server、IPC 的成功和异常路径日志 | 进程退出码、数据完整性、授权隔离和资源回收符合设计 |
| 5 应用与稳定性 | 应用逐项操作记录、三版性能表、压力和泄漏报告 | 明确性能门槛，核销全部历史差异和未测项 |
| 6 发布 | 同一提交的两端安装包、校验值、解压运行和回下载记录 | 发布前在干净环境重做阶段 2，发布后核验下载包，失败则恢复上一稳定版 |

可并行排查后续阶段的独立缺陷。前序阶段未通过时，不把后续局部通过计为整体对齐。每轮记录标明平台、版本、命令、输入、预期、实测、证据路径和剩余差异。修复后先跑失败用例，再跑双端全套。

## 对齐验收操作表

补充 PTY 环境与旧版分发检查后，[历史测试映射](history.md) 中旧 C 的 84 条记录仅 7 条暂免验收的 macOS 用例待映射。三个独立实验工程未找到 Visual Studio 2022 或 2026（build/history/msvc*.log），其中最小 VT 序列已由当前 vt_adapter 双端复测。原 C 目录约束在当前树失败，未改写原判定。Zig 的 15 个构建入口和 473 个源码用例都有映射，仍有部分覆盖和未通过项。原版 zig build test 为 108/108 步、246/246 测试（build/history/orig-zig-all.log），不含独立入口。旧 C SDL 与 X11 同序列像素探针通过。宿主 CreateWindowStation 错误 5。关闭网络和剪贴板重定向后，将两版未修改的探针复制到 Windows Sandbox 本地，普通用户运行均通过（build/history/station-efbca911-3085-46a5-8d25-1fff67b2f849/out/summary.log）。CMake 开启 TERMOLE_TEST_WINDOWS_SANDBOX 后原生窗口站复测通过（build/history/station-ctest.xml）。独立桌面 156 通过、13 失败、1 跳过，不能提供完整 DWM 和 ConPTY 环境。将背景窗设为合成测试窗口的 owner 后，前台合成连续十次通过。恢复 Windows 默认 16.37 DIP 后同机默认网格与 Zig 均为 11×24。前台全量 169 通过、1 跳过（build/history/shift-full-win.xml），Linux 119/119（build/replay-full-linux.xml）。离线沙箱关闭剪贴板重定向，当前版两组 shell-paste 均通过，旧 Zig 脚本弹窗的固定等待需从 180 ms 延至 1300 ms 才通过。记录见 build/history/vm-b40c4230/results/{dpi-paste-status,slow-paste-status,fontgrid-new}.log。build/history/shift-preview 中本地 Release 包校验并比对二进制通过。旧 C 两套真实输入脚本在沙箱通过，按现行规则适配的独立窗口通过 99 条检查。原始失败和适配后的逐帧记录见同一沙箱 results 下的 current-input-standalone.log、contract-input-standalone.log 和 frames。历史补丁仅用于测试副本，分别针对 v0.1.1 与 v0.2.9，均已 git apply --check。真实桌面复测发现系统关闭透明特效时请求模糊会遮住背景。首次保留默认 backdrop 后细线和宽条对比度均从 0 恢复至 127。随后按原版先指定背景类型再启用逐像素透明，本机 5/5 通过（dwm-points-win.xml），来宾启用透明特效时旧版桌面测试也通过（vm-b40c4230/results/ordered-new.log），硬件及 WARP 恢复、离屏、透明和合成 6/6 通过（build/history/desktop-recovery-win.xml、dwm-osc-win.xml）。WARP 组合画面四种色深共 40 帧通过，5733 仍有部分差异。Windows 首轮 windows_depth_grid 出现选区色覆盖左上角和中部，原因未明，单测连续 5 次及整组 10/10 复跑通过（build/history/warp-final-win.xml、depth-repeat.xml、warp-repeat-win.xml）。Linux 9/9（build/warp-final-linux.xml）。压缩文字、选区、Sixel 组合及 Unicode 标签回归 Windows 9/9、Linux 8/8（build/history/composition-win.xml、build/composition-linux.xml）。白字边缘修复前 45 个采样点出现 114 次通道偏差，修复后 Windows 9/9、Linux 8/8（build/history/coverage-win.xml、build/coverage-linux.xml）。重载前后的响铃、通知、点击和提示符回调隔离以及 Pipe 测试双端各 4/4（build/history/alerts-win.xml、build/alerts-linux.xml）。Pipe 活跃时丢失脚本上下文曾被误接受。修复后两端 failed_transfer、process_reload、process_reload_shell 通过（build/history/transfer-win.xml、build/transfer-linux.xml）。9ede459 双端预览包在 build/history/prec-preview，SHA256 已核。Windows fastfetch 彩色及单色通过，工作区直接启动 Clink 探针失败，复制相同哈希程序到临时安装目录后 Clink、PowerShell 5/7 共五组历史搜索通过（build/history/prec-clink.log）。Linux 解压后 fastfetch 回放、Bash 和 Zsh 通过。色深重载原先替换字体，脚本也拒绝 tweak 分组。修复后 Windows 9/9、Linux 8/8（build/history/prec3-check-win.xml、build/prec3-linux.xml）。原 Zig `--check-modes` 暴露 `-t`、sessionInfo、XTGETTCAP 和默认边距差异。修复后只改探针 metadata 为 0.3.0 / 000300，原参数整轮通过，原二进制因版本差异仍失败。Linux 116/116，Windows 163 项通过、锁屏合成跳过，见 `build/pad2-full-linux.xml`、`build/history/pad3-full-win.xml`。Linux 解压包验证见 `build/mode-pack-test.log`。Windows 隐藏窗口 WARP 缩放失败后切换透明度，修复前 5 处断言失败，修复后通过（`build/history/recovery-before-check-win.log`、`build/history/recovery-check-win.xml`）。半透明字形与右溢出 Sixel 底色修复前两项均失败（`build/gamma-before-linux.log`），修复后 Windows 9/9、Linux 8/8 通过（`build/history/gamma-visual-check-win.xml`、`build/gamma-visual-linux.xml`）。HTTP 回环及后台进程测试双端连续五轮通过（`build/history/http-repeat-win.log`、`build/http-repeat-linux.log`）。Ubuntu 使用 `build/http-deps` 内解压的 libcurl 开发头文件和系统 libcurl.so.4。双端 process_script 与 process_drain 验证后台任务、取消、进程树和外部管道句柄（`build/history/drain-check-win.xml`、`build/drain-linux.xml`）。交互式管道双端九项连续三轮通过（`build/history/streamrepeat-check-win.log`、`build/streamrepeat-linux.log`），独立和托管会话均核对两次重载。托管端不接受独立窗口的 `--close-on-exit`，去掉该参数后双端通过（`build/history/hoststream-check-win.xml`、`build/hoststream-linux.xml`）。双端 config 的 XDG 用例见 `build/history/xdg-check-win.xml`、`build/xdg-linux.xml`。OSC 8/66 分配失败回归见 `build/history/osc-storage-check-win.xml` 和 `build/osc-storage-linux.xml`。触摸回归见 `build/history/touch-check-win.xml`（4/4，隔离窗口合成触点）与 `build/touch-full-linux.xml`（109/109）。入口会执行多个源码用例，三组分别统计。已填入测试名的行仍须检查断言、平台和实测结果。交互式管道合入时全量回归 Windows 164 项中 163 通过、windows_composition 因锁屏跳过，Linux 116/116 通过（build/history/stream-final-full-win.xml、build/stream-final-full-linux.xml）。words-check-preview 两端包已验哈希和托管会话，Windows 另验 fastfetch 彩色与单色、鼠标和自绘标题栏，Linux 另验 Bash、Zsh 和 ARGB。border-check-preview 两端包通过哈希、边框、透明背景、通知和托管客户端检查，Linux 另验 Sixel、Bash 和 Zsh。log-check-preview 已复验下述两端包检查及 Windows ConPTY 日志颜色。alpha-check-preview 两端校验哈希与托管窗口，Windows dist 原包验证预乘背景与通知，Linux 解压包验证合成器下的背景、OSC 复位、图像、通知、Bash 和 Zsh。两端 config_include 另复验新增的 QuickJS 设置断言。owner-check-preview 两端发布包均通过 SHA256 校验，Windows dist 原包与 Linux 解压版均通过 hosted_io 和三轮通知，Linux 另验图像、Bash 和 Zsh。Windows 加强写端释放断言后，windows_interactive_conpty 与 windows_launch_retry 各连续五轮通过（build/history/launch-drain.log）。launch-check-preview 两端包哈希通过，Linux 解压后验证 Sixel、通知、托管窗口、Bash 和 Zsh。Windows 低完整性工作区副本默认临时目录下通知返回 314，改用可写 TEMP 后通知通过但 IPC 探针返回 12。同哈希普通 dist 原包通过三轮通知与托管窗口（build/history/launch-package-win.log），不据此认定低完整性下可用。build/history/hosted-grid-preview 双端包通过 SHA256、图像和通知测试。托管窗口在两端均验证了协议版本拒绝后继续服务、三点蓝红像素、子进程网格 80×24 → 100×30、a/q 输入与退出 7。Windows 托管脚本调用 powershell.exe，首轮精简 PATH 缺少该目录导致计时断言失败，恢复系统 PowerShell 路径后通过。旧命名会话恢复不在范围内。build/history/launcher-preview/win64 和 build/history/legacy-pipe-preview/linux 双端校验与三轮通知助手通过。Windows 包在精简 PATH 下复测 TUI、ConPTY 的 Sixel 像素、管道和网格，Linux 解压版在 Xvfb 复测 PTY 图像。d2d-runs-preview 两端包哈希与三轮助手进程通过，Windows 另验管道与窗口网格。glyph-spill-preview 双端包校验与三轮助手通过，Windows 管道和网格通过。Windows 首轮 fresh-glyph-spill-full 中 hosted_io 外层退出 1，单项复跑通过。两种鼠标路径均可复现第 5 阶段比较失败，原参考字母表左邻字形不同。改用预期字节生成同上下文参考行，保留实际输入逐字节检查和整段像素比较，fresh-spill-context 3/3。修正后 Windows 全套 111/111、Linux 91/91，无跳过，见 build/history/fresh-spill-final.xml 和 build/glyph-spill-full-linux.xml。原生 Emoji 和缺字调整后重跑 Windows 111/111、Linux 91/91，无跳过，见 build/history/fresh-emoji-final.xml 和 build/emoji-final-linux.xml。build/history/emoji-native-preview 双端包哈希与三轮助手通过，Windows 另验管道和窗口网格。左右滚动边界专项追加模式与重置检查后两端复跑 5/5，见 build/history/grid-modes.xml 和 build/grid-modes-linux.xml。vt-grid-preview 两端包哈希与三轮通知助手通过，Windows 另验管道和窗口网格。Windows 增加托盘像素断言后复跑 6/6，见 build/history/notice-pixels.xml。两端 notice-icon-preview 包哈希和三轮 OSC 99 实际助手进程往返通过，覆盖环境、按钮、分段输出、PNG 及关闭清理。Windows 原始 dist 在默认临时目录通过，工作区副本继承低完整性标签，默认临时目录创建文件报错 5，icon 为空。指定可写 TEMP/TMP 后三轮通过且无残留。外部通知模板每项上限 4095 UTF-8 字节。两端 url-launch-preview 包哈希通过，Windows -C 校验 URL 模板和第九个字体，Linux 解包运行 x11_reload wheel 通过。config 验证 BOM、配置回滚和参数长度。control_keys 与 x11_wheel_reload 确认后启动本地 URL 处理程序，双端另验中文、引号、末尾反斜杠作为单参数交付。当前 launch 模板最多 4095 UTF-8 字节。两端 features-preview 包校验和 fontfeatures 覆盖参数通过。Windows Calibri onum 开关在单色与抗锯齿路径均改变数字像素（build/history/features-preview/win64/feature-pixels.log），Linux DejaVu Sans salt 哈希不同（build/font-features-linux.log）。支持单字符替代，未验证跨格连字。WSL 使用 build/hb-dev 解压的 Ubuntu libharfbuzz-dev 头文件与系统 libharfbuzz.so.0，解包后三轮 Xvfb 通过。OSC 52 默认关闭。terminal_modes 在两端复验分段、目标顺序、权限切换、重置及 16 项和 1 MiB 限额（build/history/clip-extra.xml、build/clip-extra-linux.xml）。config 和两端 -C -o 验证 security.osc52 四种策略，yes 退出 230。session_contract 在 Windows ConPTY 和 Linux PTY 逐字节回放真实输出，验证中文、cp/pc/sc 顺序和 BEL/ST，另从真实会话读取线程取出仅复制请求。Windows 已接入焦点、配置重载、逐次确认、系统剪贴板和主选区。windows_osc52 使用隔离 HGLOBAL 和真实 ConPTY 子进程核对回复、默认拒绝、失焦、重置、双写失败和 64 KiB UTF-8 边界。补充 WM_RENDERFORMAT 所有者回调后窗口、按键、插件、IME 复测 4/4（build/history/osc-owner.xml）。未访问桌面剪贴板，原 Zig 隔离窗口站仍未验证。Linux X11 已接入焦点和逐次授权，x11_osc52 在独立 Xvfb 验证双目标写入、中文、BEL/ST、默认取消、64 KiB INCR 完整回复、超限拒绝、所有者更换与失焦销毁请求窗口。build/history/osc52-preview/linux 发布包 SHA256 校验通过，解压后独立复验三轮。两端 depth-preview 包校验通过，Windows 托管三轮及原 Zig TUI 10/10。Windows WARP 回读 8/10/16 位交换链并验证缩放和重试，Linux Xvfb 30 位验证实际像素。Windows 移除 NO_COLOR 后按用户 TOML 运行 fastfetch，子画布 PW_CLIENTONLY 在 120 DPI、1300×764 三档都检出黄绿文字（build/history/desktop/depth-final.log）。父窗口 PW_RENDERFULLCONTENT 仍不可靠，不能据此确认桌面显示完全一致。两端 bitmap 在 128 行、8 块时对 0/1/2/4/自动/最大值测得峰值 1/1/2/4/8/8。Windows Calibri 10px 与 Linux 本地 NotoColorEmoji.ttf 实测最近邻和 Lanczos3 输出不同，后者见 build/workers-emoji.log。两端 build/history/workers-preview 发布包校验、配置覆盖和越界拒绝通过，Windows 托管三轮与旧 Zig TUI 10/10。10 位转换已覆盖全部半精度位型和非对齐行距，当前上游合成仍为 8 位。两端 build/history/frame-timer-preview 发布包校验通过，验证 render-timer、damage-whole-window 和非法 stdout。hosted_io 在 stdin 关闭前收到计时警告，二进制 stdout 原样返回，其他客户端 stderr 隔离。Windows 宿主三轮、原 Zig TUI 10/10（tui-frame-timer-release.log）。共享 C 绘制框线、色块、盲文与传统计算符号，支持改用字体。两端 build/history/boxes-preview 发布包校验并验证四个配置项和负线宽拒绝，Windows 宿主三轮及原 Zig TUI 10/10（tui-boxes-release.log）。Linux 新窗口用例在并发重新链接期间曾失败，分开构建和测试后全套通过，另连过三轮（build/boxes-overlay-repeat.log）。两端发布包验证 main.gamma-correct-blending 布尔值与整数拒绝。Windows 120 DPI 同一配置移除 NO_COLOR，80×24 fastfetch。build/history/desktop/natural-{default,on}.png 的 ASCII、中文、标签固定区域相对 color-zig.png 的 RGB 绝对误差和见 natural-zig.log。单码点用 DirectWrite 按前景背景色直接绘制后，默认从 58927/41476/33549 降至 14137/8128/15238。开启混色为 167828/127090/113133。以上是旧绘制路径的结果。当前 Direct2D 使用独立 DC 目标，按字体、码点和前背景缓存至多 256 个字形，像素预算 2 MiB。默认混色重测三处误差为 289/349/56，见 build/history/desktop/d2d-release-diff.log。移除了破坏黑白混色测试的实验灰度参数。gdi_render 用独立 Direct2D 目标核对 24、24.375px 的非黑白字形及换色、还原，两个字号可能因微调产生相同像素。Windows 与 X11 保留像素并重画首末变化行之间的区域，提交窗口仍用整帧。扩展文本、滚动历史和浮层等回退整帧绘制。build/history/short-rows-preview 下两端发布包校验通过，Windows 宿主三轮、原 Zig TUI 10/10（tui-short-rows-release.log），Linux 管道、Readline 和宿主通过，Xvfb 20 帧中位数 4.470 ms（short-rows-frames.log）。七项网格与装饰线长度在两端验证。Windows 打包程序 120 DPI、80×24，原配置及增加 3px 字距、32px 行高的截图见 build/history/desktop/geometry-{current,spaced}.png，客户区分别为 1300×764 和 1540×788。与上次当前版相比，原配置三个固定区域像素差为零。Linux 解包后使用 geometry.toml，20 帧全部可见，见 build/history/geometry-frames.log。打包程序的 PTY 延迟合并另测关闭与 12ms 下限、15ms 上限，各 20 帧全部可见。Windows 中位 15.713/31.231ms，Linux Xvfb 2.301/15.452ms，见 build/history/render-preview/win64/ 和 build/history/ 下 latency-{0,12000000}.log。数值包含系统调度及绘制。Zig 七项 VT 回归由 software 和 vt_adapter 验证。OSC 4 更新后淡色像素曾误为 32140a，改用当前帧调色板后为 2a1e0b，覆盖旧文本重绘、真彩匹配及 OSC 104 重置。独立脚本 ABI 1 恢复，原版脚本断言见 build/history/script-abi-original.log。Windows 旧配置根表插件可经选区菜单调用，隔离剪贴板验证成功、异常和取消，未改动用户桌面剪贴板。Windows 打包产物核对 SHA256 后通过原 t13_cli_applet 和 t14_cli_config，在独立桌面三次拖选、右键弹出并取消菜单通过，见 build/history/live-ansi-preview/win64/ 下 applet.log、config.log 和 popup.log。v0.1.1 原 C 和 C++ 宿主用原版头文件链接当前实现通过，独立窗口用测试脚本驱动原版 run_smoke.cmake。原窗口驱动在 120 DPI 下最初只读到 560×336，--c-gui 入口改用 96 DPI 逻辑外框后，原 CLI 和 TOML 视觉检查均通过，见 build/history/window-preview/win64/window-probes.log。legacy_window 另查按进程定位的客户区白底与深色文字。旧 [window] 字段覆盖见历史映射，插件仍待验。script_files 在 13 层目录下验证同目录替换、失败保护和回调读取，config_include 验证数组顺序与失败回滚。files-preview 两端包校验通过，Windows 执行 v0.2.9 src/script.zig:1930–1947 原脚本启动段，Linux 执行测试脚本启动段，均逐字节核验插件文件为 E4B8AD00E69687。回调由 CTest 驱动，--check-config 自身不触发定时器。module_imports 验证模块缓存、失败候选保留旧上下文、入口相对文件读取和 1 MiB 上限。module-preview 两端包校验通过，Windows 用 v0.2.9 src/script.zig:3363–3381 原入口，正常、语法错误、异常、修复依次返回 0、230、230、0，Linux 解包后通过嵌套导入、配置边界、Xvfb 键盘、Readline 和管道测试。script_diagnostics 覆盖原 Zig build.zig:589–614 中的抛错、脱离主链的 Promise 拒绝和合法脚本覆盖，逐字核对退出码、标准输出与标准错误。修复前的重复输出及截断见 build/history/diagnostics-before/before.log。login_shell 使用真实子进程核对 TOML、-L、--login-shell、-o、-e、-- 和管道例外，包含带空格路径、中文、空参数、引号、尾反斜杠和异常命令。此前 Linux -N 首轮 x11_wheel_reload 未读到预期的单次响铃结果（build/detach-linux.log），与 posix_pty_c、hosted_io 各独立复跑三次通过（build/detach-repeat.log），偶发原因未确定。首轮 windows_maximized 未采到有效画面（fresh-tab-input.log），独立复跑三次和全套复跑通过（max-tab-retest.log），偶发原因未确定。旧版 Direct2D 的 BMP 标签、空心光标、反色用例见 build/history/zig-bmpcursor-names.log。主题、URL 样式和滚动指示器用例见 build/history/zig-recolor-names.log。旧版 VT 的五项 XTGETTCAP 与 RIS 用例已逐名重跑通过，见 build/history/zig-caps-names.log。隔离的 v0.2.9 连续两次输出的 276 项 XTGETTCAP 值一致（build/history/cap-direct.log）。Windows 修复前有 258 项不符（build/history/caps-before.log），修复后双端 terminal_modes 按平台系统名和旧版字节逐项通过。查询结果不代表对应功能均已通过实机验收。

### 第一轮先复现用户现场

每个系统分别固定机器、显示缩放、终端行列、字体文件、工作目录、环境变量和 Shell 初始化脚本。以 v0.1.1、v0.2.9、候选提交为列逐项记录。保留原始 TOML 的脱敏副本和校验值。旧版不接受同一配置时，先记录原始诊断，再列明等效参数和无法表达的字段。原图和缩放预览分开保存。

| 操作 | 通过条件 | 失败时先查 |
| --- | --- | --- |
| 冷启动并检查配置发现，再显式指定同一文件 | 两条路径选中同一配置，逐项记录默认、覆盖和实际生效值。未知、无效、未实现的键都有明确诊断 | 配置路径、解析值、传给窗口的最终值 |
| Windows 在 125% 下按用户配置启动 120×30 窗口 | 对照本机记录的 1940×1070 客户区和四边各 10px，另核对同配置 Zig 的 16×31 单元格与 1940×950 客户区，测首末行列、背景填充、选区及失焦光标。Linux 按本机字体度量独立计算 | DPI、网格取整、字体回退、脏区 |
| 同一个 Shell 运行 fastfetch，再重放保存的彩色输出 | 对照字段颜色、图标、汉字宽度、粗体和换行。单击空白、拖选、取消、滚动和缩放后无残留。区分程序未输出颜色与渲染丢色 | NO_COLOR、TERM、原始 SGR、单元格、最终像素 |
| 按默认 Shell 配置执行带唯一标记的命令，再 Ctrl+R 搜索 | 逐个验证命中、取消、再次命中和回车只执行一次。记录按键、PTY 的 0x12、搜索界面和执行次数。显式绑定与默认绑定分列，纯 CMD 与 Clink 分列 | 系统快捷键、窗口拦截、PTY、行编辑器绑定 |
| 切换深浅主题，依次重载有效和损坏的配置 | 核对已有文本、新输出、选区、光标、搜索框和跳转标签。失败重载保留原值、会话及内容，修复后可再次加载 | 主题覆盖顺序、缓存失效、回滚 |

### 后续各轮的验收方法

1. 对每条历史记录核对标签中的输入、边界和断言。先复跑原版，再在候选版执行同一黑盒测试或等价契约。失败保留最小复现。环境阻塞记录缺少的条件和复跑命令，单独复跑成功后再跑完整套件。
2. 从 VT 到窗口逐层验证。每个分片输入与整段输入比较，随后在真实 PTY 核对应答与键鼠字节，最终在窗口核对显示、选择、复制和焦点。链接模式覆盖冻结视口、重复地址、标签前缀、取消和确认，避免测试中打开真实外部目标。
3. 进程、脚本和 IPC 用同一组带标记的输入串联验证。对正常退出、提前关闭、超时、拒绝授权和断开分别记录三路字节、退出码、残留进程及资源。多窗口交错操作时确认标记只到达目标会话。
4. 应用按平台分别登记。编辑器打开临时文件、输入中文、保存并逐字节核对，fzf 筛选并回传指定项，lazygit 在临时仓库查看差异，tmux 分屏切换，监视器刷新和缩放。退出后检查主屏、光标、鼠标和后续命令输入恢复。
5. 同机交替运行三版，冷暖启动分组，保留样本数、原始值、中位数和尾延迟。持续输出及反复开关前后采集内存与句柄趋势。先提交基线和门槛建议供确认，未定门槛时保留未验收状态。
6. 发布前逐行核销失败、跳过、待映射和差异。固定提交、依赖和构建命令，双端独立解包并重做第一轮。正式发布后比对下载包校验值、复跑冒烟并记录回退结果。任何必验项缺证据时保留预发布状态。

每条证据按以下字段登记，敏感路径和输入在共享前脱敏。

| 版本与提交 | 系统与环境 | 历史用例或现场操作 | 命令与输入 | 预期 | 实际与差异 | 日志或截图 | 结论与复跑条件 |
| --- | --- | --- | --- | --- | --- | --- | --- |

## 历史基线

v0.2.9 源码表原版 473/473 通过，其中 472 项在宿主通过，私有剪贴板在独立沙盒通过。补齐 43 项的逐名证据在 `build/history/zig-{input-recheck-names,remaining-window-names,sixel-direct,user_paths-direct,conpty-direct}.log`。输入 65/65、窗口 6/6（含硬件 DXGI）、独立模块 5/5、1/1、1/1，去掉此前已测项。嵌入控制台单独以 `src/conpty.zig` 为根运行，Session 过滤入口未收集此项。私有剪贴板宿主复核 `zig-private-recheck.log` 为 CreateWindowStation 错误 5，隔离复测见上文 station 日志。

另计构建入口 `test-notification` 在工作区失败。`zig-notification-check.log` 报 112，同一原版程序直接复测 `zig-tray-direct.log` 为 0x00076270。按 `tests/hosted.zig` 的 expectModeReply 编码，首条回复从零计偏移 7 期待 before 的 b，实得 p。该入口独立于上述源码测试。

Windows OSC 99 复核发现工作区打包文件继承 Low Mandatory Level。同一 SHA256 的发布文件在工作区返回 0x0016701B，在普通用户临时目录通过。保持原版 banner.toml 和 hosted-test.exe --tray-probe 不变，普通目录旧 Zig 与当前 C 均退出 0（tray-medium-check.log），前一版 C 在同条件下返回 0x0016701B，当前 C 退出 0（tray-medium-before-after.log）。Windows GUI 改由托盘按批内顺序回答 alive 和 close，避免同批显示还未处理就提前回复空 ID。windows_reload 新增同写入探针。嵌入 API 与 Linux 仍同步回复。Windows 81/81、Linux 78/78，见 build/history/fresh-tray.xml 和 build/tray-linux.xml。低完整性工作区不能作为系统通知通过证据。

OSC 99 能力查询按 `desktop-notifications.inhibit-when-focused` 决定是否声明 `always`。策略通过内部会话传递，公开 ABI 不变。Windows 与 Linux 的 `terminal_modes` 覆盖 RIS 和切回默认，Linux `x11_notification` 从 PTY 读取重置后应答，Windows `windows_reload`、`windows_overlay_palette` 校验实际配置重载前后完整字节。各连续通过三轮，见 `build/history/rc8-osc99` 和 `rc8-reload`。

Windows GUI 混合回复复核。修复前 windows_reload 一次写入 150 条 OSC 99 alive 并穿插 5 条 CSI ?996n 时退出 83（回复字节不符，build/history/mix-first.log）。改为会话私有队列按解析顺序处理通知和后续回复，保留公开批结构。短 ID 复跑通过（mix-next.log），再用 64 字节 ID 共 9600 字节、相同查询数量逐字节复验通过。单次子进程写入可被 ConPTY 拆读，不作为单批大小证明。队列达到 64 KiB 后，读取线程在下一次 PTY 读取完成时等待 GUI 消费。Windows 81/81、Linux 78/78（build/history/fresh-mix.xml、build/mix-linux.xml）。打包后 Pipe 和默认网格通过，同一文件在普通用户临时目录运行旧 Zig --tray-probe 返回 0（build/history/mix-tray-direct.log）。

Windows 的 windows_tray_pressure 使用真实 ConPTY 子进程，等到读取线程在 64 KiB 阈值处释放会话锁并进入等待，分两次启动验证消费与关闭。消费分支核对 8192 个编号的顺序、数量及退出码，关闭分支在未消费时调用 terminate 并核对线程结束。改用原子等待和通知后，`ctest -R ^windows_tray_pressure$ --repeat until-fail:30 -V` 连续通过 30 轮，关闭耗时 4 至 8 ms，见 build/history/pressure-atomic.log。该测试验证会话到托盘的事件流，系统横幅仍由独立探针验证。

v0.2.9 在隔离副本分三批复跑，`build/history/zig-emoji-blink-names.log`、`zig-render-batch-names.log`、`zig-render-extra-names.log` 分别为 2/2、20/20、26/26。去重后共 45 项具名测试和一个共同入口 `main.test_0`。第二批压缩文本与 Sixel 用例出现忽略 C0 0x18 的警告，具名结果 OK，进程退出码 0。仅更新原版结果，当前实现的覆盖另见 [逐项表](history.md)。

- [x] GitHub 恢复 v0.2.9 为最新稳定版，v0.3.0 标记为预发布，保留下载资产。
- [ ] 核对[历史测试映射](history.md)、旧验收文档和已知缺陷，分别构建 v0.1.1、v0.2.9 并保存原始测试、截图和性能证据。
- [ ] 直接复用可运行的 C/C++ 和外部黑盒测试，逐项把 Zig 用例的输入、断言及边界迁至当前测试。旧实现特有用例提取等价契约。确实不适用的逐项请用户确认，跳过、缺环境、未测均不记通过。

原版基线见映射表。v0.1.1 静态构建与默认构建在 Linux 均通过 6/6，Windows 已跑 64 个不同测试名，首轮通过 63 个，预览重绘单独复跑通过，见 `build/history/original-redraw-retest.log`。另两项输入测试会清空系统剪贴板，已在独立沙盒通过，见映射表 visual_input_interaction 和 visual_input_standalone。当前版本按 T12 拆分验证，control_keys 使用测试剪贴板。windows_mouse_wire 和 windows_host_mouse_wire 分别通过独立 termole -e 和公开 ABI 3 驱动真实 ConPTY。用 OSC 标题同步九个阶段，前七阶段逐次改变颜色并读回像素。调整 80×24 至 93×27 后，子进程确认新尺寸，逐字节核对内部格及右下角末像素的按下、释放报告，再验证两格变色。子进程在后续帧显示已收到的输入字节（ESC 显示为 ^），缩放握手保留上一份报告。标题与报告行各要求至少 40 个前景像素，报告逐格比对帧内参考字形并检查行尾无残留。两入口各连续 10 轮通过（build/history/wire-text-repeat.log），最后一轮 18 张完整客户区截图位于 build/history/wire-captures，wire-app 和 wire-host 按阶段逐对核对 SHA-256 全部一致，前七帧 880×576，后两帧 1023×648。此比较仅覆盖当前版本的两个入口，不证明原版 T12 文字截图一致。隐藏窗口缺初始绘制，共用桌面出现额外输入（host-pixels.log、wire-retry.log）。改为各自创建非活动桌面并显示测试窗口，两入口各连续通过 10 轮，见 build/history/wire-iso.log。首轮全量测试中 windows_reload 和 windows_font_reload 在共享桌面失败（fresh-wire-iso.log），重载测试也使用独立桌面后，五项专项与全量均通过（isolated-reload.log、fresh-input-desktop.xml）。独立桌面仍共享窗口站的系统剪贴板。两项原版测试仍标为未测。Windows 首轮 cview_test 超过 12 秒（fresh-mouse-wire.log），改为一次 BitBlt 后在内存中检查原 45000 个采样点，保留超时与像素阈值，另检查抓取是否成功。单独三轮 2.81 至 3.11 秒（cview-snapshot.log），完整复跑通过。旧版 t18/t19 六项见 `build/history/apps-original.xml`，仅启用 Helix 的重复注册分支见 `build/history/helix-only.xml`。隔离 XDG_STATE_HOME 后 Neovim 可写 ShaDa，避免首次失败的 E886 提示。v0.2.9 的 VT 和 Session 通过 258/258，脚本、渲染、输入、剪贴板和管道重载宿主合计通过 151/152，创建隔离窗口站被拒的剩余一项在沙盒通过。原 TUI 测试改用默认 Zig 缓存复跑通过（zig-tui-normal.log）。原始日志位于本地 build/history/。

## 终端与键盘

Ctrl+Shift+U 进入 Unicode 输入。`software` 按 v0.2.9 window.zig:6524 验证六位限制、退格、小键盘、取消、代理项、上限和零字节，并检查输入框字形、配色、选区避让和窄窗口裁剪。`control_keys` 通过 Windows ConPTY 回读中文、非 BMP、零字节和小键盘输入，`x11_wheel_reload` 在 Xvfb 中回读 UTF-8，验证取消后继续输入。两端采样有效、无效和退出三种背景色。macOS 未验证。

  - `c18a0a0` 在禁用主机剪贴板重定向的 Windows Sandbox 中，保留旧输入探针，另编译独立副本将首次 Ctrl+C/V 改为 WM_APPCOMMAND COPY/PASTE。原独立启动参数将粘贴替换为单一 Shift+Insert，故应用命令复制通过、粘贴断言失败（`build/history/rc9-appcmd`）。显式绑定 `clipboard-paste="Shift+Insert XF86Paste"` 后原宿主默认配置 104/104，独立 EXE 101/101，各 27 帧，系统剪贴板和括号粘贴字节逐项通过。源码、日志和图片见 `build/history/rc9-appcmd-both`。

  - rc27 Windows、Linux Release 的 keyboard、terminal_modes 各 2/2。补测旧 Zig vt.zig:9207 两种模式同时启用时 Ctrl+A 仅生成 Kitty 编码，并区分单码点和原始字节输入的测试范围，详见历史映射。

- [ ] 真实窗口和 PTY 覆盖 Ctrl+A–Z、Ctrl+R、复制与中断、三种粘贴、Ctrl+Space 和标点、Alt/Shift/Ctrl、编辑导航键、F1–F12、光标和键盘模式。
  - `efd7089` Linux 全套 120/120，但解包首次 5/6，Zsh Ctrl+R 少执行一次（`candidate-efd7089/linux/smoke-six.log`）。原样复跑 40/40。独立 PTY 绕开 Termole 向同一 Zsh 分块发送原序列，200 次中 10 次同样缺行，输出含 ^R 和 command not found: termole3308。仅在对照 PTY 禁用 VREPRINT 时 0/200 失败，见 build/history/rc13-zsh*.py 和日志。测试改由隔离的 zle-line-init 报告编辑器就绪再发 Ctrl+R，不改用户行规程，保留取消、命中、逐字节日志及退出 37 断言。同一包同步后 6/6，另连续 40/40（sync-six.log、sync-zsh-*.log）。

  - `rc16-ime-repeat.log` Windows 3/3，ConPTY 逐字节发送 737769 禁用、软复位、保存和多参数禁用、恢复、三种非法参数、再次禁用和 RIS，各阶段以 OSC 2 同步后核对模式和 HIMC。Linux `build/history/rc16-xime` 将 83550d4 的 Release 对象与记录器链接，独立 Xvfb 中调用真实 Xutf8ResetIC、XUnsetICFocus、XSetICFocus，分别记 R、U、S。最初假设初始 S，三次均实际 US，在初始条件处失败；计入起始焦点移出后 3/3 得到 USRUSRUSRUS。使用 XMODIFIERS=@im=none，不代表真实中文选词已验。

  - `build/history/rc17-xim` 以 Fcitx 5 拼音、独立 Xvfb 和 D-Bus 复现 Linux 83550d4 有候选框但 PTY 无输入（original/input.bin、negative.log）。事件过滤须在丢弃辅助窗口消息前交给 XIM，定位还需 XNFontSet。修复后真实选词、取消、回车五轮均只提交 e4bda0e5a5bd0d，光标从第 6 行第 12 列到第 12 行第 32 列，候选框从 (121,142) 跟随到 (341,274)，见 ctest-5.log。依赖仅解包到工作区。

  - rc28 Windows 隔离桌面 control_keys 和 Linux Xvfb x11_keys 各连续 3/3。直接向窗口发送按键事件，由 ConPTY 和 POSIX PTY 子进程逐字核对应用光标、组合小键盘重复及释放。首轮 Windows 测试残留 Alt、Shift 干扰后续 Ctrl+A，清理测试键盘状态后通过。

  - rc29 Windows Sandbox 独立布局探针 3/3，接入 TERMOLE_TEST_WINDOWS_SANDBOX 后 windows_layout、windows_private_clipboard、control_keys 3/3，Linux x11_layout 连续 3/3。访客系统最初因漏带 CMake 配套的 osc-decision.js 导致启动器弹窗检查失败，补齐脚本后完整 control_keys 连续 3/3。新增美式句点、俄语逗号的 Windows 原生字符分发和 Kitty 按下、重复、释放断言后，keyboard、windows_layout、control_keys 各连续 3/3。

  - rc30 Windows Release 的 windows_system_keys、keyboard、windows_layout、control_keys 各连续 3/3。修正等待函数把初始零误判为 Kitty 已关闭的问题。沙盒前台对照曾失焦，改为每组核对前台归属和焦点后连续 3/3（build/history/rc30-keys/out-d5802d06-00ab-4939-a550-0988b0488788）。七个键各两次按下、一次释放，原生与 Termole 的四个播放键各收到一次 WM_APPCOMMAND，三个音量键均未收到窗口命令。探针截获命令，未验证音量实际变化。常规回归只在隔离桌面分发消息。

- [ ] 验证中文 IME、候选框、组合字符、代理对、重复键、焦点及修饰键释放，排除重复回车和粘贴。覆盖 CMD、Clink、两代 PowerShell、WSL、Bash、Zsh。

  - rc33 复现应用禁用 IME 后本地搜索无法组字，Windows windows_ime 在阶段 0 失败。X11 的组合输入探针先在搜索选区失败（115），同步同批事件的输入上下文后又在恢复输入失败（118）。修复 XIM 零键码提交无释放导致的后续吞键。Windows 七项窗口回归各 3/3，Clink、control_keys、keyboard 各 5/5。Linux 八项窗口回归及 Fcitx 拼音各 3/3。后者初次缺动态库，补齐 rc17-xim/runtime/usr 的库、插件和数据路径后通过。见 build/history/rc33-{clink,x11,pinyin-env}.xml。Windows 用 IMM 上下文及候选框断言，未以此替代真人选词。

`http-check-preview` 双端预览包已验哈希。Windows 安装副本通过真实 fastfetch 彩色和单色、托管会话及独立 EXE 的五组 Ctrl+R（`build/history/pkg-history.log`）。再用独立进程、嵌入和排队写入共 15 项连续三轮通过（`build/history/exe-history-check-win.log`）。独立进程用私有桌面投递按键和配置脚本读取视口，核对搜索提示、唯一命中、取消和执行顺序。Linux 安装回归首次返回 1 未定位，两轮带日志重试均通过 Bash、Zsh、fastfetch 回放和 X11 检查（`build/http-pack-test.log`、`build/http-pack-repeat.log`）。

Windows 的 windows_clink 在独立桌面和临时历史目录中启动真实 Clink，通过 C 视图向 ConPTY 发送 Ctrl+R，确认两次出现反向搜索及命中唯一命令。首次 Ctrl+G 取消后可正常输入，第二次回车仅执行一次。与 control_keys、keyboard 连续五轮通过，见 build/history/clink-target.log。未加载个人启动脚本。

Windows 独立桌面 C 视图与 ConPTY 中，powershell.exe、pwsh.exe 的 PSReadLine 默认和显式 Ctrl+R 绑定均显示 bck-i-search，Clink 显示 reverse-i-search。验证唯一标记、取消（PSReadLine 用 Ctrl+C，Clink 用 Ctrl+G）、正常输入、再次命中和执行一次，五项连续三轮通过（build/history/ps-history.log）。Linux Xvfb 中 x11_readline 验证 Bash 的 Ctrl+G 取消、再次命中、逐行执行顺序和历史退出码，连续五轮通过（build/bash-history.log），另验 hosted-grid-preview/linux 解压包通过。x11_zsh_history 在检测到 Zsh 时执行。WSL Ubuntu 解包 Zsh 5.9 后，直接启动缺少系统目录下的 zle.so，单设 MODULE_PATH 无效。用 ZSH_PROGRAM 指向构建目录内启动器，在隔离的 ZDOTDIR 中用 .zshenv 设置 module_path 并加载 ZLE，选择 Emacs 键位。两种 Shell 连续五轮通过（build/zsh-history.xml），解压包另验 Zsh 通过。未修改系统默认 Shell，未覆盖个人启动脚本、Zsh vi 键位或纯 CMD 的 Ctrl+R。

Windows ConPTY 和 X11 PTY 实测 F1–F12、Ctrl+左箭头、Shift+Tab 和 Alt+X，X11 另测应用光标模式的 Home、End 和上箭头。传统 F13–F24 和 Super 导航已核对编码，双端子进程已验证应用小键盘数字、加号、两种回车及 modifyOtherKeys 第二级 Ctrl+A 和 Ctrl+Tab。X11 另测 Alt 前缀、高位和普通文本动态切换。terminal_modes 已逐字节复核 v0.2.9 的键盘协议查询与版本应答，并检查 Kitty 主备屏独立栈、模式增删、重置和光标隔离。Kitty 与 modifyOtherKeys 同时启用时，ConPTY 和 X11 PTY 已逐字节验证 Ctrl+B 按下、重复、释放和 Shift+B 文本。两端子进程另测左 Shift、F3、NumLock 下的数字区 3 按下与释放，以及退出协议后上箭头恢复。Xvfb 加载 us,ru 两组布局后，PTY 验证 ф、Ф 的按下与释放及切回 a。Windows 非英语布局和系统键桌面拦截待核实。双端 PTY 逐字节覆盖 Ctrl+A–Z（Windows 保留 Ctrl+V 本地粘贴另测）、Ctrl+Space 和左右方括号、反斜杠组合。Windows 的 TranslateMessage 曾将 Ctrl+Space 转为空格，已在普通模式预处理并验证 NUL。windows_ime 使用独立 IMM 上下文核对隐藏光标、边距、组字框、候选框和回车，真实选词另见下方沙盒结果。

Windows Sandbox 的微软拼音实测 b75f09e 独立 EXE。第一次取得焦点后仅收到 0d（start.log，退出 53），新沙盒复现时首个空格被微软拼音首次运行的必应建议弹框接收（rc18-ime/out-f5550e64-*/screen0.bmp）。Tab 已收起弹框，探针再多按空格会送出 20（out-f19fd750-*/cold.log）。在另一全新沙盒识别弹框后只按 Tab 收起，再用一个空格选词，取消第二次组字并回车，得到预期七字节，退出 0（out-d0e3490b-*/cold.log、screen0/4/5.bmp）。仅调整隔离探针，产品不代用户处理系统提示。随后带截图和无截图各连续五轮通过。前台 SendInput 输入 nihao，空格提交“你好”，移动后再次组字，Esc 取消，回车结束。ConPTY 子进程每轮只收到 e4bda0e5a5bd0d。20 张截图中候选标记从 (249,312) 移至 (469,456)，与 20 列、6 行位移一致，提交和取消后两处均恢复背景。证据在 build/history/rc18-ime/out-46b47024-6287-4fce-8beb-58a8c4612cd8 的 five.log、plain.log 和 r*-*.bmp。

paste 已移植 Zig v0.2.9 的 DECSET 2004、换行、控制符过滤、确认与容量断言。Windows 隐藏窗口经 UTF-8 快照入口和 ConPTY 验证默认取消、确认、重复回车与释放拦截，未访问用户剪贴板。Linux Xvfb 独立选择区经 Ctrl+Shift+V、Shift+Insert、中键实测取消及确认后的 PTY 字节。Xvfb 另测拒绝超限 INCR 后的 1 MiB 分块传输，按 65533 字节拆分 UTF-8，逐字节核对正文与首尾标记。X11 使用独立请求窗口、16 MiB 上限和 10 秒空闲取消。Windows control_keys 用隔离内存提供者和真实 HGLOBAL 验证 Ctrl+V、Ctrl+Shift+V、Shift+Insert、中键和 WM_APPCOMMAND 的中文与 Emoji 字节、焦点、拒绝访问、复制、重复输入及协议切换。objdump 确认测试程序未导入剪贴板 API，产品导入 5 项。桌面和沙箱 CreateWindowStationW 均返回 5，Windows 系统剪贴板、延迟提供、脚本确认及浮层视觉对照仍待验收。

DEC 1004 已由 vt_adapter 验证开启、恢复、查询与滚动位置，Windows ConPTY 和 Xvfb 实测初始失焦、获得与失去焦点。DEC 1042 在核心按全部切分点验证，四种焦点和响铃组合的核心顺序通过。系统 ConPTY 会自行回答 CSI ?1042;0$y。Windows x64 嵌入仓库的 Microsoft ConPTY 1.25.261109001 后，windows_pty_contract 已实测四组 cmd 输出的初始焦点、1042 查询和 BEL 顺序。首条 DA 已核对 ?62;4;22;28c，Sixel 开关和四种剪贴板策略的能力组合见 sixel_frame。缺失缓存目录及同大小错误文件均已验证系统回退。内嵌版 Clink、显式绑定 PSReadLine 的 Ctrl+R 各执行历史标记两次。OSC 777 通知仍未对齐。

## TOML 与重载

装饰模式和最大化还原已接入 Windows 和 X11。两端各 7 项定向测试连续三轮通过（build/history/frame-mode.log、build/frame-mode-linux.log）。Windows 检查标题栏和弹出窗口样式、首末格和网格恢复，区分占满屏幕的无装饰最大化窗口与全屏。Linux 另在 Fluxbox 验证四种窗口状态往返、装饰请求和 93×27 网格还原（build/csd-wm-linux.log）。

原生 `[csd]` 子集定向回归两端各 5 项通过（build/history/frame-color.xml、build/frame-color-linux.xml）。Windows 对同一标题栏双击消息分别验证禁用时维持最大化、显式启用时还原。已验证 RGB 转换，DWM 颜色回读返回 E_INVALIDARG，未验实际画面。Windows 自绘标题栏已由 `windows_custom_caption` 验证实际文字、按钮颜色、点击和移出取消，最小化还原和最大化还原后返回 93×27，关闭返回 130。`gdi_render` 验证字体回退和缩放，`config_include` 验证脚本回调修改高度后字体的生命周期。Windows 10 项、Linux 5 项定向通过（build/history/caption-final.xml、build/caption-final-linux.xml）。caption-check-preview 两端包复验哈希、边框和托管窗口，Windows 另验自绘标题栏。搜索栏按边框内可用区域绘制，覆盖内边距并避开末行选区。`software`、`gdi_render` 检查 180×84、180×36 和零可用宽度，`windows_ime` 核对搜索命中、未命中和退出时的组合文字位置、候选框与实际光标。

独立深浅主题支持 alpha、alpha-mode、blur，与 flash-alpha 分离。修复 colors-light 数值和布尔覆盖误写深色主题，验证 JS colors 设置和无效值回滚。software 检查三种背景模式、半透明字形、边距、选区、光标与缓存更新。x11_opacity 在 Xvfb + 解包 xcompmgr 上检查窗口像素。Windows 使用 DWM 和 8 位预乘表面，windows_opacity 读回 0x80091a2b 与不透明对照 0x123456。系统透明效果关闭时 blur 请求回退为无 Acrylic。windows_composition 的桌面条纹对照被 LockScreenBackstopFrame 遮挡，尚须解锁后验证。未验高精度透明混色、KDE 模糊和 macOS，未把半透明 scRGB 字形列为通过。

main.app-id 按 128 个 UTF-16 代码单元校验。Windows 用 IPropertyStore 读取窗口标识，Linux 用 XGetClassHint 检查 WM_CLASS，两端覆盖设置、重载和移除。OSC 176 使用独立的内部通道，保持公开事件结构布局。vt_adapter 验证会话隔离与复位，X11 在覆盖期间重载，清除后恢复新配置。Windows 在双窗口测试加入后单独复跑 windows_reload 三轮通过，见 build/history/osc176-repeat.log。旧 Zig 逐项日志 build/history/zig-id-names.log 确认 window.zig:56、4823 通过，第三项是 main.test_0。vt.zig:7593 从 VT 模块单独运行通过，见 build/history/zig-osc-names.log。

独立复制 v0.2.9 源码和本地依赖，复用 test-script 的模块和工作目录，仅将测试过滤器改为 config.test.，入口名 test-config-audit。build/history/zig-config-audit.log 和 zig-config-names.log 记录 46/46 通过，包括 main.test_0 与 45 条逐名匹配的 config.zig 测试。源码与历史副本哈希一致。原版结果和迁移结果分列。

Windows、Linux 的 config 核对 8x6、8 个无效边距与失败保留，以及环境变量非法键、NUL 和空值。child_directory 实测工作目录、中文等号、空变量、TERM、脚本覆盖配置与命令行覆盖。环境配置目前限启动的 PTY 子进程，未验脚本派生进程、铃声命令和 Server。

Windows 和 Linux 单独复跑 software 通过。使用真实 VT 帧验证主题恢复后全帧像素一致，显式背景 #164258 即使与默认背景同色，擦除到行尾后也不跟随默认背景变化。该用例使用固定字形掩码，未验证系统字体。

Windows Release 65/65（build/history/fresh-metrics.xml）。同机 120 DPI，实际 TOML SHA256 838AC017FC5BF6C2A66D34689C4BB69920888152787885EF55F415462A7FE74D。build/history/desktop/ 下 zig.png 与 current-fixed.png 使用 80×24 和隔离的 Clink 状态，客户区均 1300×764，背景 #282c34，左侧 120px 内标签主色 #e5c07b，前四个非背景像素带 y=16–34、46–65、76–102、109–127，右下角为背景色。旧版截图 current.png 记录修复前 1300×860。原尺寸 zig-full.png 为 1924×950，current-full.png 为 1940×950，超屏右下角均白。复测系统屏宽 1920、默认最大跟踪宽度 1942。Zig 外框 1942、PTY 119×30，当前版 WM_GETMINMAXINFO 放宽上限，外框 1958、PTY 120×30。保留明确指定的网格。使用相同 TOML 和独立 PTY 探针，窗口移到 (-150,-60) 后 current-corner.png 右下两方向距边 0–9px 均 #282c34、10px 起为末格 #01dd21。zig-corner.png 右下仍有白色区域，未据此判断实际显示。新增 windows_grid_edges 用 PrintWindow 直接检查视图首末格、四边边距和相邻背景，独立配置见 tests/windows_edges.toml。旧 C 只接受旧配置格式，old-fixed.png 采用 --gui、80×24、Cascadia Mono 21 DIP、CMD 直接运行同一 fastfetch 配置，1230×732 浅色窗口，不作同主题或 Clink 结论。未逐像素对齐抗锯齿。

旧 Zig 字体筛选测试 3/3（含入口，build/history/zig-font-audit.log）。当前 Windows gdi_render 和 Linux ft_font 分别复跑通过。单色字形优先选择覆盖单元格内全部可见码点的字体，连接符、变体选择符和标签不单独要求字形。普通 VT 帧和链接快照通过扩展表保留超出 8 个内联码点的文本，未改公开单元格布局。双端 sized_text 逐字节输入基字符和 16 个组合符号，验证普通帧和重置后的冻结帧均传递完整 17 个码点到绘制回调。全套后追加 session_contract 的选区原文断言，双端单独复跑通过，覆盖重排、重置和释放终端。尚未验证真实桌面长簇合成，Linux FreeType 仍逐码点叠画。

初始像素尺寸支持 TOML、脚本和 CLI 覆盖，重载不重设初始尺寸。windows_client_size 用 -w 覆盖字符网格并比较按 DPI 缩放的客户区和 ConPTY 启动列行数。x11_client_size 在 Xvfb 用脚本覆盖字符网格，核对 720×400、四边边距、字体步长与子进程初始 TIOCGWINSZ。config 验证十个错误输入和同文件冲突，config_cli_pixels、config_cli_chars、config_cli_size_conflict 核对 CLI。initial-window-mode 接入普通、最大化和全屏启动及命令行覆盖。windows_fullscreen、windows_maximized 验证真实窗口状态变化与还原后的 PTY 93×27，全屏通过重绑 F9 退出。x11_fullscreen、x11_maximized 在 Xvfb 检查映射时的 EWMH 属性和 F9 发给根窗口的切换请求。另以 Ubuntu Fluxbox 1.3.7 和独立 Xvfb 执行 x11_window_manager。首次探针超时，未确定原因。将子进程诊断改写到独立文件并限制各窗口等待时间后，含首格像素检查连续 10 轮通过（build/history/wm-repeat.log）。全屏 1280×1024、127×53、首格 (5,8)，最大化 1280×1003、127×52、首格 (2,4)，两者均还原到 934×521、93×27、首格 (2,4)。后续将 window-mode.toml 调为旧 Zig 用例的 1x3x6x8 四边边距。同一窗口全屏或最大化往返两轮，每次核对实际 PTY、首末格和邻接背景。Fluxbox 连续十轮通过（build/history/wm-asymmetric.log），全屏原点 (2,6)，最大化及还原原点 (1,3)，还原客户区 937×524、93×27。Windows 三项各连续三轮通过（build/history/asymmetric-win.log）。windows_grid_edges 压测复现两类失败。grid-capture.log 记录首末格通过后窗口进入 (-32000,-32000) 最小化位置，旧测试误用该矩形判定布局失败。grid-position.log 另有左边距和首格为黑色、右边距正常的记录，当时未记录最小化状态，不能确认同因。改为收到子进程就绪标题后采样，排除最小化矩形，主动最小化并还原，前后都须通过首末格与边距验证。子进程每 20ms 检查 PTY 120×30 共 100 次。两批分别 5/5、20/20 通过，见 build/history/grid-restore.log 和 grid-restore-long.log。未覆盖其他窗口管理器。macOS 保留启动 PTY 后按实际字体调整网格的路径，未实测。

旧 Zig 窗口筛选测试 5/5（含入口，build/history/zig-resize-names.log）。当前 config 覆盖四边边距和居中模式。windows_reload、windows_grid_resize 验证按拖动边吸附、延迟与即时重排、松手提交、重载字体时保留网格或固定窗口。x11_padding 在 Xvfb 验证尺寸提示、绘制原点和 PTY 从 93×27 到 94×28 的变化。尚未验证真实桌面全屏往返与跨渲染器视觉一致性。

Windows 45/45、WSL Ubuntu 50/50 通过。config 检查 [url] 的字符集、下划线策略、线型以及主题独立的 urls、jump-labels，非法字符集不覆盖旧值。software 在同一帧写入 OSC 8 和普通地址，按六种线型、两种策略、模式开关检查像素，另核对中文标签、宽尾和目标展开。实际 TOML 的 --check-config 退出码为 0。接入窗口后复查实际配置，退出码 0，无 inactive option 提示。

config_discovery 在中文带空格路径写入不同 TERM，实际 PTY 子进程核对 XDG、HOME、USERPROFILE 和 Windows AppData、显式路径及 -t 优先级。高优先级配置无效时 --check-config 必须返回 230 并点名 main.term。3b29a71 解包验证及集成回归 Windows 171/171、Linux 120/120 通过，见 build/history/discovery-win.xml 和 discovery-ctest-linux.xml。

  - `build/history/rc16-config` 双端候选包 83550d4 执行 --check-config -c FILE，有效正则与管道配置返回 0。旧 Zig 四条非法正则、键盘和鼠标管道命令嵌入转义 NUL 六项均返回 230，诊断定位到键。rc16-suite-{win,linux}.log 各 3/3，覆盖 config、links（OSC 8 三处坐标）、terminal_modes（颜色及 DECRQSS）。旧 Zig 直接调用引擎回调的非法应答只在现版测试了输入不回送，未等同为内部回调测试。

- [ ] 用实际配置和脱敏样本逐项检查路径优先级、历史键及别名、类型、默认值、包含、覆盖、诊断、--check-config 和失败回滚。
- [ ] 检查字体链、字号和 DPI、窗口尺寸与边距、标题、目录、光标、鼠标、滚动、选区、快捷键、深浅主题切换、16/256 色、搜索与滚动条。每项覆盖解析、传递和实际效果。

实际 TOML 已通过 --check-config。新增导入顺序、循环、资源限制、失败回滚、调色板和 CLI 测试后，加入字体回退测试后 Windows 24/24 和 Linux 27/27 通过。Windows ConPTY 和 X11 均实测程序动态标题与 main.locked-title，X11 另测标题回退。Windows 在 125% DPI 下已核对 fastfetch 配色、10 物理像素边距和 1px 竖线。Zig 已通过 PrintWindow 客户区捕获，三版完整对照仍未完成。

Windows 32/32、Linux 33/33。windows_reload 使用独立 TOML 和真实窗口消息循环，验证 Ctrl+Shift+F5 后标题、背景、已有索引色、字体网格、ConPTY 列数、滚轮和非法重载回滚。windows_cmd_quotes 复现 main.shell 拆分再拼接使 CMD 的 set "NO_COLOR=" 变成赋空格，子进程返回 41。保留原命令行后返回 37，显式 -e 仍按参数数组处理。实际配置复测 fastfetch 从纯白恢复黄色标签与绿色百分比，截图保存在本地 build/publish-030/toml-clink-{clear,fixed-clear}.png。

主题切换已验证 Windows 32/32、Linux 33/33。两端窗口测试经 F8 改色，初始主题未变时重载保留当前选择，子进程逐字节核对 CSI ?996n 查询和 DEC 2031 的切换通知。Windows windows_reload 另连续通过五轮。实际 TOML、Clink 与 fastfetch 在 80×24 下背景依次为 #282c34、#f7f4ed、#282c34，截图位于本地 build/publish-030/theme-clink-{dark,light,back}.png。主题快捷键当前支持无修饰的 F1–F12，其他组合尚待对齐。

Windows 41/41、Linux 46/46 通过。用户 TOML 中的 `font-size-adjustment = 0.5` 原先被兼容列表吞掉。现按磅、像素或百分比解析，QuickJS 复用相同的步长校验。`config` 覆盖跨 DPI 计算、反向调整、重置、改键和非法输入。`windows_reload` 与 `x11_wheel_reload` 检查默认缩放后窗口尺寸往返，并验证 `resize-keep-grid=false` 时窗口不变、子进程读到的列数减少。Windows 原先等到绘制才更新网格，隐藏窗口复现旧列数，改为应用字号时同步更新。当前两端栅格字号仍限 6 到 96 像素，小数字号、极值、跨屏及最大化窗口与 Zig 的完整对照仍未完成。

实际配置启用 `mouse.hide-when-typing`，旧兼容路径曾忽略它。TOML 和 QuickJS 现均要求布尔值。`windows_reload` 使用隐藏窗口及模拟的指针位置与显示接口，验证输入、同位置消息、移动和失焦，不移动桌面指针。`x11_wheel_reload` 在启用 Xfixes 的 Xvfb 中读取实际指针图像，检查输入后透明、移动和失焦后可见。Windows 可见窗口下的系统指针仍待实测。

Windows 44/44、Linux 49/49 通过。Windows 使用实际 TOML 执行 `--check-config`，退出码 0。接入码点输入框后未生效提示从六条降到两条，剩下深浅主题各自的 `jump-labels`。诊断回归见 `config_cli_inactive`。`search-box-match` 和 `search-box-no-match` 已用于码点输入，完整历史搜索仍待实现。

## 视觉与字体

`border-width` 已按旧版独立缩放边框和内边距，使用共享像素渲染器。`software` 覆盖 144 DPI 全图和局部重绘。`windows_hidden` 检查最大化隐藏、还原后四边颜色与 93×27 网格，`x11_border` 检查居中、尺寸提示和 PTY 变为 94×28（build/history/edge-border.xml、build/edge-border-linux.xml）。

Windows 彩色 Emoji 改用主网格基线和左起点，按常规、粗体、斜体和粗斜体各自的 Segoe UI Emoji 字号排版。120 DPI、80×24、实际 TOML 的三版对照见 build/history/desktop/emoji-release-chart/report.json。measure-emoji.ps1 按与背景 RGB 绝对差之和大于 35 测量，笑脸与火箭从 x=2..29、y=4..30 移至 x=5..31、y=2..28，和 Zig 的矩形边界一致。心形底边仍比 Zig 多 1 像素，图层覆盖未完全相同。原版 WARP 闪烁用例见 build/history/zig-emoji-blink-names.log。当前版初测两个字重暗相残留，见 emoji-off-first.log。修复后 gdi_render 读回绿色下划线且无红蓝残留，sized_text 检查双向次序的 Emoji 与文字在 2 列和 5 列中的位置。增量预览在 build/history/emoji-preview，已核对哈希和管道。

Windows GDI 在系统开启 ClearType 时保留 RGB 各通道覆盖率，普通网格与浮层逐通道混合，OSC 66 缩放前转换为灰度。software、sized_text 和 gdi_render 核对独立通道、缩放、关闭抗锯齿和 Emoji。最新打包程序用相同 TOML、pwsh -NoProfile、清除 NO_COLOR 后运行 fastfetch，见 build/history/desktop/history-current.png。Zig 本轮 PrintWindow 三次全白，舍弃这三次样本。与先前有效 color-zig.png 对比，三个区域误差保持不变，见 history-prior-errors.log。实测 120 DPI、80×24、相同 TOML 和 fastfetch，固定区域相对 Zig 的 RGB 绝对误差总和从 211049 降至 58927（Kernel 行）、280565 降至 41476（中文区域）、146152 降至 33549（字段标签），见 build/history/desktop/measure-lcd.log，区域定义见 measure-lcd.ps1。比较不含动态数字，分数只反映本机截图。scripts/compare-chart.ps1 对当前版直接抓取所属进程的 TermoleViewWindow 子画布。用 scripts/compare-chart-pixels.ps1 -Directory build/history/desktop/d2d-release -ReferenceDirectory build/history/desktop/explicit-icons 对照旧图，Zig 程序、输入、配置哈希及 DPI、尺寸、色板须相同。此次新抓 Zig 为全白，三版同轮验收失败。对照先前有效截图，ANSI 行零差异，英文含粗体、中文、真彩行最大单通道差均为 1，右下最后一格完整。Emoji、图标行最大差为 193、180。图标差异集中于私用区缺字和星号右侧覆盖，见 d2d-release/pixels-vs-explicit-icons.json。接入 `[tweak] overflowing-glyphs` 后，software、gdi_render、ft_font 验证偏移整列、关闭溢出、双列与末列。重新用 spill-release 对照 explicit-icons，Zig 本轮色板全白，仍用哈希和几何匹配的历史图。图标行绝对误差 12747 → 3945，最大单通道差 180 → 15，星号右邻格绝对误差 8807 → 5，两个私用区缺字各余 1953。Emoji 仍为 119808，ANSI 为 0。见 spill-release/pixels-vs-explicit-icons.json。移除子进程 NO_COLOR 后 fastfetch 三处误差仍为 289/349/56，见 spill-release-diff.log。Windows 原生彩色绘制和私用区缺字调整后，用 emoji-native-preview/win64 的程序抓图，见 build/history/desktop/emoji-placed/pixels-vs-explicit-icons.json。仅将测试启动的旧版和 Zig 窗口移至主屏左上角后 Zig 色板仍全白，同轮未通过。scripts/compare-chart-pixels.ps1 对照 explicit-icons 历史图，Emoji 绝对误差 119808 → 1269，最大单通道差 193 → 3，图标 3945 → 43、15 → 1，ANSI 为 0，英文含粗体、中文、真彩最大单通道差均为 1，右下格完整。此前 scripts/compare-chart.ps1 三版输入相同，Zig 和当前版均 1300×764 且 16 色一致，旧 C 为 1245×762。实际字体链中两个私用区图标在 Zig 和当前版均缺字，彩色 Emoji 的位置与细节仍有差异，见 build/history/desktop/lcd-chart/report.json 与同目录截图。build/history/lcd-preview 下的两端增量 Release 预览已验证哈希、管道与窗口，尚未正式发布。

旧 Zig 的四个窗口字体用例和一个配置用例逐名通过，另一个是 main.test_0，见 build/history/zig-variants-names.log。Windows GDI 与 Linux FreeType 验证独立样式字体、缺失回退及粗体单元绘制常规字形的像素。首轮 Windows windows_reload 的选区上沿滚动未达到预期行，见 build/history/variant-first.log。增加鼠标捕获诊断后全套及单独五轮通过，见 build/history/variant-repeat.log。首次失败原因未确认。

`main.dpi-aware` 默认关闭。开启后磅值按显示设备报告的物理 DPI 换算，像素字号固定。Windows 在 PerMonitorV2 下单独重复两组重载测试各三轮，窗口 DPI 为 120，物理 DPI 为 152，12pt 对应 25.33px。重载关闭该选项后 14px 对应 17.5px，见 build/history/physical-repeat.log。Xvfb 192 DPI 验证磅值网格增大、切换像素后复原，边距不变。X11 使用整块 X 屏幕报告的尺寸，未验证混合 DPI 多显示器。

Windows 启动前用实际字体计算客户区，超出 1 至 32767 像素时拒绝创建会话。windows_oversize_grid 用 80×1000 和 36px 字体核对退出码、诊断及子进程未运行。gdi_render 逐组验证 96、120、144、168、192、288 DPI 和 0.5、1、1.1、2、3 倍缩放的网格往返，详见 build/history/grid-dpi-matrix.log。使用注入的 DPI 和系统字体，未验证多台物理显示器切换。

Windows 固定窗口开启 dpi-aware 且首选字体缺失时，实际主字体 Consolas 从 18px 放大到 20px，重载为 14px 后保留 2px 缩放，再重置。PerMonitorV2 下子进程三轮均回报 60×40、54×37、66×47、75×52，临时标识跨重载保留，见 build/history/physical-repeat.log。Linux ft_font 核对实际加载的两个字体字号。旧 Zig 五项字体与 DPI 原始用例逐名通过，见 build/history/zig-face-names.log。独立粗体列表和物理 DPI 组合已由 gdi_render 验证。

Windows MinGW 指定 TERMOLE_LEGACY_TEST_ROOT 后，T22 在构建目录用当前静态库组装测试包。原 C++ 包装器分别配当前 C 头与 v0.1.1 原始 C 头，外部 CMake 项目编译示例并运行独立消费者。首次出现结构体截短未拒绝和清除选区后查询失败（build/history/sdk-client.log）。现保留旧版完整前缀，拒绝未对齐的截短结构体，ABI 3 清空选区后返回可释放的空串。两套各通过 90 项，View 捕获 9435 个非背景像素，见 build/history/t22_{sdk_consumer,original_headers}.log 与 fresh-abi-verified.xml。复制粘贴使用进程内 HGLOBAL，运行前由 objdump 排除系统剪贴板导入。此项不覆盖真实系统剪贴板和旧版安装器。文档清单与链接见 rc74。

  T22 复测曾出现子窗口全黑（fresh-launcher-streams.log、fresh-launcher-final.log）。六次同窗口对照中 PW_RENDERFULLCONTENT 返回 0、5667 或 9853 个不同于首像素的点，PW_CLIENTONLY 与标志 0 均稳定为 9853（probe22-{1..6}.log）。故测试副本只对 WS_CHILD 使用 PW_CLIENTONLY，父窗口保留完整抓取。两套各三次独立复验，原阈值下每轮 90 项通过、9435 个文字像素，见 build/history/t22_*-client-*.log。未证明桌面合成无黑帧。

Windows 的 cview_test 复现 WM_PRINTCLIENT 提前绘制待处理的选区并增加绘制计数。改为复用可见窗口同尺寸的已绘像素后通过。visual_preview_redraw 用子进程分段发送备用屏内容，检查隐藏光标期间的标题、选区、提交和恢复。仅在备用屏光标由可见变为隐藏且仍有旧文字时短暂等待，每 320 ms 检查旧字是否继续减少，最长 1600 ms。按用户确认恢复 ABI 3 的 termole_view_get_cell_metrics 像素语义，新增 termole_view_get_cell_metrics_dip。cview_test 验证 96 至 192 DPI 下两种单位和字体网格更新。首次全量 windows_ime 的第 7 个 UTF-16 单元为普通 a，预期 Ctrl+A。逐键设置模拟修饰键后全量通过，另连续通过 10 次，见 build/history/ime-repeat.log。未修改 v0.1.1 的 visual_test、termole.hpp 和采样逻辑，链接当前库后 alt-screen 通过，preview-redraw 从 13 条失败恢复为 34/34，日志见 build/history/current-{alt-screen,preview-redraw}.log。模拟 WM_DPICHANGED 不代表真实跨显示器验证。当前 GDI 路径没有运行旧版的 Direct2D 故障注入，旧程序仍在 09 阶段出现桌面采样与 WM_PRINTCLIENT 不符，见 fresh-visual.log。

Windows 无显式尺寸时按 80×24 初始化，保留显式像素尺寸和 TOML、-W 字符网格。windows_default_grid 在隐藏窗口下只读到初始 PTY 尺寸，改为显示后在修复前返回 15，修复后通过。windows_large_grid 使用 36px 字体和 120×30 验证大网格。能放下时约束窗口到工作区，超出时贴齐对应工作区起点，保留指定列行数。此项测量窗口位置和控制台网格，不能代替全屏像素验收。

  - `3e546f4` 独立包延迟采样对照（`build/history/rc12-fetch`）。采样端看到窗口后延迟 1800 ms，旧测试固定睡眠 1200 ms，彩色、单色均复现子进程退出 0 且无帧。改为 fastfetch 完成后通知父探针，像素断言全部通过才确认并退出，最多等 4 秒。相同延迟两种均通过；`rc12-title` 共用探针 22/22，彩色与单色各连续通过 20 次。`rc12-negative` 错误标签颜色、重复三次同一中文字形均采样 36 次后拒绝，退出 34。该对照证明旧测试有竞态，未能追溯首次无帧的确切原因。

  - 旧 Zig window.zig:5242 的字体组合已由 Windows gdi_render 连续三轮核对（build/history/rc22-font.log）。软件 DIB 与 WARP 8 位交换链对照黑底字形、红底切换与蓝底心形，gamma 开关仅改变平滑 H 的边缘，常规与粗体笑脸均有黄色内层。该回读不代替桌面合成截图。

  - `windows_font_desktop` 覆盖真实 GDI 和 WARP 窗口。宿主初测黑屏失败，确认 LockScreenBackstopFrame 遮挡（rc23-font-host-first.log、rc23-font.log）。在断网 Windows Sandbox 可见桌面三轮各 12 帧，180×96 的 RGB 与软件参考逐像素一致。实测字重 400/700，H 覆盖增加，另测 gamma、表情和 VS15/16。见 build/history/rc23-final/out-d3454b70-fcde-441e-8a06-ec8bff362309/fonts1.log 至 fonts3.log。

  - `window.zig:5242` 同一沙盒运行原始测试的亮度导出副本与现版。rc24-pair 的 32px Consolas 常规及粗体 H 分别有 84、74 点不一致。DirectWrite 改为中性灰度覆盖率，统一白字黑底生成掩码，切换 gamma 时清除字形缓存。原 Windows 测试假定线性模式下每一点都不暗于默认 ClearType，实测不成立，改验黑白反色线性亮度互补及动态切换恢复。原失败见 rc24-font.log，回归 rc24-final.log、rc24-linux.log 各 3/3。rc24-confirm/out-c4293f9b-4e6f-4477-a4e7-1b53229caf0b 中 gamma24.log 与 current.log 的两张 18×38 单通道亮度图零差异，gdi_render_test.log 的 12 帧桌面 RGB 通过。

- [ ] 同机同 DPI 同配置及字符尺寸对照三版截图，覆盖 fastfetch、Clink、PowerShell、Starship、Oh My Posh、图标表、色卡、中文及 Emoji。核对 Cascadia Mono、微软雅黑和 Emoji 回退、8×8 边距、1px 竖线光标、选区、蓝色残块和窗口边缘。
  - Windows 120 DPI 实测见本地 build/history/desktop/explicit-icons/report.json 与 chart-{old,zig,current}.png。通过 termole_check.exe -- pwsh -NoProfile -File scripts/compare-chart.ps1 在私有桌面运行，传入 -Old、-Zig、-Current 三个 exe、-Config 实际 TOML 及 -OutputDirectory。旧 C 指定深色、Cascadia Mono 21 DIP、81×25 后实际 80×24，客户区 1245×762。Zig 和新版读取相同 TOML，实际 80×24、1300×764。三版子进程写出前的色卡 SHA256 均为 F021DE546244A5B3DF4C1B668F80E4FB91B4A7E59AA7D3811036C37DDD698C3D，未据此推断 ConPTY 转发字节完全一致。
  - 034ad44 的 rc294-rc266-263soft、rc294-rc278-277gpu 按进程枚举窗口，排除输入指示器。三版均复现上述色卡输入、网格和尺寸。旧 C 两次截图与历史 PNG 哈希一致。两份候选截图 SHA-256 同为 0772E755F6A3C1CA9C5CC1A9402B50D2A1CA81A61256FD52BB27993B2A1497F3。旧 Zig 私有桌面实际截图全白，两轮在线色板断言均失败。另用 scripts/compare-chart-pixels.ps1 对照 desktop/explicit-icons 中相同 Zig 程序、配置、尺寸和输入的有效原图。两个 reference.csv 均为 ANSI 零差异，拉丁与粗体、中文、图标、真彩色最大通道差 1，Emoji 为 3，末格未裁切。保留原始失败，未把历史截图当成本轮实时呈现。
  - 缺 Cascadia Mono 时，rc295 隐藏沙箱内原 TOML 选用微软雅黑，80×24、120 DPI 的 Zig 为 1300×884，034ad44 两包均为 2100×884。rc296.log 在修改前同时复现微软雅黑和 Arial 列宽错误。Windows 改为按首个可用字体数字 0 的 DirectWrite 设计宽度和未取整字号计算，缺少数字时保留 GDI 估值。rc297、rc298 两版各 6/6，rc308 正常安装 Cascadia Mono 时两份色卡与改前哈希相同。rc299、rc302、rc305 来宾实屏均恢复为 1300×884，16 色一致。旧 C 在来宾显式指定 Consolas 后为 1169×768，三版输入和网格相同。rc299 底部截断。rc302、rc305 的两个候选末格均为 576 个绿色像素，Zig 仅 544，原末格断言仍失败。rc309 来宾窗口未就绪，修正探针对空句柄的判断。rc311 先定位窗口再输出相同字节，rc312 在 rc311/results/{soft,gpu}/compare.csv 完成两次实时对照，原尺寸、色板和末格断言均过。字体回退时仍有字形差异，软件拉丁字母与粗体的单通道最大差 180，D3D11 版 Emoji 最大差 193，不能认作像素完全一致。
  - Zig 和新版 16 色采样一致，中文分隔符对齐，Emoji 均彩色但形状有差异，旧 C 的 Emoji 为单色。配置字体不含 U+E0B0、U+F120，新版修复前误画符号和空白，见 desktop/comparison。修复后与 Zig 均显示缺字框，每格 188 个非背景像素。Windows 78/78 无跳过，见 build/history/fresh-icons.xml。真实图标另见下项。
- [ ] 验证基线、字宽行高、粗斜体、抗锯齿、Nerd Font、框线、块元素、Powerline、真彩色和属性、缩放滚动残影、全屏、最大化、无边框、多屏与空闲重绘。
  - 使用本地测试字体 JetBrainsMonoNerdFont-Regular.ttf（SHA256 A2F4268A1719B95D1F1448376173A42317919CB598423F18EA327EACA13DD916），不随产品分发。DirectWrite 家族名 JetBrainsMono Nerd Font 对应 GDI 名 JetBrainsMono NF。直接传长名时 GDI 取不到 U+E0B0、U+F120，使用字体元数据后字形编号为 1327、3581。Windows 临时加载该字体后运行 gdi_render_test.exe --nerd，Linux 运行 ft_font_test --nerd <字体文件>。两个图标分别有 302、135 和 320、166 个非背景像素，见 build/history/nerd-{gdi,ft}.log。Linux 此处验证 FreeType 掩码。
  - 独立 TOML 显式指定图标字体和 16 色，Windows 120 DPI 的 80×24 窗口见 build/history/desktop/nerd-alias。新版实际显示 Powerline 和终端图标，Zig 在临时加载条件下仍为缺字框。旧 C 使用独立参数。省略 16 色时另发现 Zig 与新版内置调色板不同（例如 regular1 分别为 #cc6666 和 #c50f1f），见 build/history/desktop/nerd/report.json。独立窗口现按 Zig 默认 16 色初始化两套主题，未改 C 嵌入默认值。复测见 build/history/desktop/default-ansi/report.json，Windows 120 DPI、80×24、未设置调色板时 Zig 与新版的 16 个色块中心值逐项相同。实际 TOML 再测见 build/history/desktop/explicit-ansi/report.json，16 项显式颜色也一致。双端窗口查询 256 项，X11 验证 OSC 104 后恢复主题色。OSC 4 的前 16 色覆盖随帧快照传递。链接标签、搜索框和滚动指示器默认跟随动态色，专门设置的覆盖层颜色优先，见 software 的 overlay_palette。Windows 以 WM_PRINTCLIENT、X11 以 XGetImage 检查颜色。两端分别用显式配置和未配置两组窗口验证搜索框、链接标签及滚动指示器。X11 还检查搜索未命中、Unicode 输入和打开链接确认框，确认框已改为沿用链接标签的颜色。

Windows 实测 DirectWrite 选择四种样式的 Consolas、微软雅黑和 Segoe UI Emoji，彩色图层经 DirectWrite 合成，普通和粗体笑脸各 467 个黄色像素。Linux 用 DejaVu Sans Mono 和 DejaVu Sans 验证跨字体像素及固定网格。此前 16pt 在 125% 下按 27px 绘制，120×30 客户区为 1940×1070。改用 DirectWrite 设计度量和未取整字号后行高由 35px 降至 31px。PrintWindow 截取超出屏幕部分会发白，移入屏幕后右下角为配置背景色，离屏 WM_PRINTCLIENT 四角像素通过。WSL 单独运行 ft_font_test 并仅向测试进程注册本机 Segoe UI Emoji，笑脸有 133 个黄色像素。Linux 复杂连字仍待核对。

Windows 单击空白处曾留下默认选区色 #264f78，已按 Zig 的拖选行为改为跨格后才激活选区。windows_reload 以隐藏窗口检查单击、拖选、取消的像素。实际 TOML 启动 CMD、Clink 和 fastfetch，限定 80×24 并隔离 Clink 状态，点击前后 #282c34、拖选 #5a6374、取消后 #282c34。原截图的具体操作未知。

光标回归在 Windows 32/32、Linux 33/33 中通过。terminal_modes 验证 DEC 12、应用覆盖、复位、DECRQSS 字节，software 验证失焦形状和持续输出重启闪烁计时。windows_reload 在 WM_PRINTCLIENT 检查配置竖线，x11_wheel_reload 用 XGetImage 检查应用指定竖线，两端均为白色 1px，邻列 #282c34。X11 子进程在 QuickJS 关闭闪烁后收到稳定方块报告 2，应用覆盖后收到竖线报告 6。默认 1.5 磅在 192 DPI 下换算为 4px，显式像素不缩放。Windows 32/32、Linux 33/33，日志 build/theme-{win,linux}.xml。Windows 隐藏窗口以 SetFocus 和 WM_PRINTCLIENT 检查 unchanged，300ms 周期下 328ms 采到隐藏，子进程更新第二行并恢复原光标位置后 16ms 采到显示。Xvfb 使用 None 清空焦点，PointerRoot 可能仍指向终端。两端验证失焦 350ms 保持显示和重新聚焦可见。x11_wheel_reload 连续通过三次。两端重载后分别检查默认空心、显式 hollow、none 和非法配置回滚，聚焦、失焦、恢复时采样左边、顶边和内部像素。

Windows 32/32，Linux 33/33。reflow、software 验证 SGR 5/25、9/29、隐藏与历史、独立的 500ms 文本闪烁及输出不重启文本计时。config 验证主题隔离、dim0–7、混色方向、粗体提亮和强度边界。dim-amount 为 0 或 1 时停用文本闪烁。Xvfb 实测闪烁删除线从 #78a0c9 到 #506a86 再恢复。windows_reload 和 x11_wheel_reload 在真实 PTY 的第 3 行输出闪烁下划线，两次从历史回到视口均在约 100ms 内先观察到 #78a0c9，再观察到 #506a86，排除沿用滚出前的暗相位。

rc37 对照 Zig window.zig:5616，Windows Release software、gdi_render 2/2。伽马关→开→关，普通 H 绿色覆盖总量 36210→37329→36210，粗体 49471→50224→49471，两个 Emoji 黄色像素各 440→456→440。无效帧后重试还原覆盖量。build/history/rc37-desktop 隔离桌面四项通过，含 WARP 和硬件故障回退、透明合成、字体桌面 RGB 14/14。两种伽马均先读回重建后的空白纹理，再将同一快照重绘到 180×96，逐像素核对交换链和桌面。

  - rc49 Windows 合成测试改为每种模式独立创建销毁背景并请求激活终端。只重建背景时第十轮仍被外部窗口挡住。启用前台后 rc49-focus.log 连续 12 轮通过，每轮四点归属与对比度检查保持原条件。两种半透明模式均为 backdrop=1、细纹和宽纹 127/127，不透明为 0/0，本轮未触发实际模糊。rc49 全量时锁屏阻挡合成。带链接修复的 rc49link 宿主 172 项通过，另四项在 rc49link-desktop 隔离桌面补跑，字体 14 帧、WARP、硬件恢复和合成均通过。

## VT 核心

v0.2.9 的 vt.zig 按 Git 换行规则核对标签一致，独立复跑缓存 Zig 测试程序 227/227，见 build/history/zig-vt-runs.log。双端 vt_chunks 覆盖分段、宽字符、800 行跨 16/32 KiB 的 SGR 复位，rectangle 覆盖 2049 条长链接及重置释放，search 覆盖重复查找与底部空滚。在构建目录单独编译 v0.2.9 的 VT 探针，原始三组输入的 18 个画面共 3696 格。修复前有 58 格与两处光标位置不同，修复左右滚动边界与非 emoji 变体选择符后差异为零。另加 25 个边界画面，固定预期见 tests/vt_chunks.c，原始输出见 build/history/zig-dump.log、zig-margins.log 和 zig-edits.log。两端核对字符与组合符、宽度、续格、粗体、前景色和光标位置。此处未比对实际字体栅格。

`vt.zig:9303` 对齐 CSI 11、13、14;2、15、19 t。位置查询始终返回零坐标，客户区与网格尺寸分开记录。Windows 48/48、Linux 53/53，`x11_keys` 经 PTY 核对 Xvfb 屏幕像素与整格换算。跨屏移动以核心切换尺寸验证，未实测多显示器，macOS 只保留实现。

`vt.zig:9261、9282` 的 DCS =1s/=2s 与 DEC 2026 共用一秒单调时钟期限。同步期间继续解析输入和应答，桌面会话暂缓发布新帧。Windows 48/48、Linux 53/53，Linux `posix_interactive_contract` 实测 shell 写入后文本网格已更新、帧仍挂起，静默 1050 ms 后可取帧。Windows 已测核心超时，未单独逐帧采集窗口。

`vt.zig:6485` 已接入 CSI 14/16/18/19 t 和 DEC 2048。Windows 48/48、Linux 53/53，另跑 Xvfb `x11_keys`，子进程通过 `TIOCGWINSZ` 核对 93×27 和像素乘积。Windows 尚缺应用经 ConPTY 接收尺寸应答的证据。未提供像素时返回零。DA 仍按当前能力应答，1100 次查询验证回调接收端整条截断，不能证明与 Zig 内部缓冲完全相同。

`vt.zig:6` 在 80×24 增高到 80×50 和 210×50 时均复现历史行挤走提示符。修复后按第 24 行第 5 列写入得到 `cmd>ls`，已完成的历史行留在回滚区，跨边界软折行仍能重排。Windows 48/48、Linux 53/53。另在双端单跑 `vt_adapter_test` 核对 `vt.zig:287`，尚缺 Sixel 像素断言。

`terminal_modes` 复现 DECSTR 只清通知、忽略自定义制表位与逆向换行的缺陷。vt.zig:6363 中 7 组曾在整段和逐字节输入下失败，修复 DEC 字符集、自动换行重新设置、绝对列定位及插删行光标后 39×2 组通过。补测软复位的主屏恢复、标题、调色板、输入和链接。DEC 2033 与 CSI ? 998 n 分别验证订阅和查询，`windows_reload` 验证隐藏窗口应答，`x11_wheel_reload` 通过 XUnmapWindow 和 XMapWindow 验证可见性变化。Windows 48/48、Linux 53/53，见 build/theme-win.log、build/theme-linux.log。备屏和复位相关的 Sixel 图像断言仍未验收。

`sized_text` 对照 vt.zig:5864、6288、6305、7195 复查反色像素、逐字节表情、三种宽度和标题。vt.zig:7215、7228、7243 在修复前复现 REP 重复后组合重音丢失，现复制前一格完整组合及宽度。将网格改为 6×3 后，超长参数最多重复 18 次，另在 256×257 核对 65535 次上限。`ctest -R "^sized_text$"` 及双端全套 Windows 48/48、Linux 53/53 通过，见 build/theme-win.log、build/theme-linux.log。

OSC 66 最初在 w=0;abc 上不推进光标。新增 sized_text 逐字节验证自然宽度和 1–7 列显式宽度、4096 字节上限、软换行、滚动区域、底部滚动、选中末列、重排、覆盖与中间插删、压缩和扩展链接的逐格命中。软件绘制以固定覆盖率检查横向缩放和越界。两轮全套 Windows 46/46、WSL Ubuntu 51/51 通过，最近日志 build/theme-win.log、build/theme-linux.log。后续修复 UTF-8 诊断和长文本帧传递。sized_text 先复现合法 U+FFFD 被丢弃，再按每个分片点检查合法字符、非法起始、截断、过长编码、代理项、越界及后续文本。超过八码点的显式组合按需存入帧，termole_frame_codepoints 返回完整内容。固定覆盖率验证第九个字符在实时和冻结帧均可见。session_contract 在两端核对 33 码点组合重排、重置、释放原 VT 后的快照和复制，Linux 另经真实 PTY 检查 16 码点组合。两轮全套 Windows 46/46、Linux 51/51 通过。固定大小的 termole_cell 保留八个内联码点，新增 termole_vt_cell_text 可按文档坐标从任一跨列位置读取完整 UTF-8。sized_text 验证 4089 字节载荷、容量边界、历史行和宽尾，并按 vt.zig:5945、5976、6001 逐列检查矩形选区、隐藏文字、强度和装饰线。

本机系统与打包 ConPTY 的 windows_pty_contract 探针通过 WriteFile 逐字节写入 OSC 66，原始输出完整包含 16 字符载荷，后续标记和子进程退出正常（build/sized-pty.log）。control_keys、windows_ime 和 Xvfb 的 x11_wheel_reload 在窗口使用真实字体绘制七列宽的八个空格加红色 X，检查第九个字符有墨迹且未越界。Windows 46/46、WSL Ubuntu 51/51 全套通过（build/theme-win.log、build/theme-linux.log）。复杂字形簇、搜索、重排后反向选择和资源上限仍待验。

Windows 42/42、Linux 47/47 通过。`vt_adapter` 逐字节复现 v0.2.9 vt.zig:7615 的 OSC 22 和 OSC 555，覆盖取消、相似编号、空名称、关闭响铃、单次消费和会话隔离。Windows 隐藏窗口用真实 ConPTY 输出指定手形，模拟指针位置和显示接口，检查全部 13 种系统资源及隐藏后恢复。`x11_wheel_reload` 用 Xfixes 检查指针变化和恢复时的序列号，并采样两次闪烁出现和恢复。OSC 555 的 50 毫秒计时由 `config` 断言，普通 BEL 仍使用 150 毫秒。macOS 仅接入原生可用形状，缺少的形状回退为箭头，未验证。

  - Zig vt.zig:6102、6126 的透明度断言已纳入 terminal_modes，另用 failed_transfer 串起 TOML、C 桥接和 VT 文档状态。修复前 Windows 两项在恢复 75% 处失败（build/history/rc14-BEFORE.log），修复后 2/2，Linux 连同合成与 Bash/Zsh 搜索 5/5（rc14-fixed.log、rc14-focused-linux.log）。调色板入栈时取有效值，出栈与当下主题比较，等于默认值则不锁定透明度。未改公开头文件。

- [ ] 对照 221 个 Zig VT 测试及旧 C 测试，覆盖 UTF-8、C0/C1、ESC/CSI/OSC/DCS、光标、换行、制表、编辑、边距、主备屏、DEC、SGR、颜色、宽字符、重排和历史。
  - 复核 Zig window.zig:5733 时，WARP 四档色深全部复现移入选区的 Sixel 消失。共享合成器改为选区替换底色，保留非透明图像像素。跨行移动、透明孔和移除恢复已通过 Windows 4/4、Linux 3/3（build/history/rc19-warp.log、rc19-linux.log）。

  - Zig window.zig:5733 三行图像在 WARP 四档色深连续三轮通过。逐像素核对中间色带擦除后露出的选区、光标显隐、其余行不变及移除图像后全帧恢复。现版仍走全帧合成（build/history/rc20-warp.log）。

  - `command_output` 复用 Zig vt.zig:7492 的字节序列，验证两会话标题回调隔离、旧副本所有权和复位后无命令输出，Windows/Linux 各连续三轮通过（rc25-title-win.log、rc25-title-linux.log）。

- [ ] 设备应答、鼠标、括号粘贴、焦点、同步输出、标题、链接、剪贴板、通知、OSC 133、Sixel、非法和截断输入、资源限制。流式用例按切分位置验证屏幕、属性、光标、模式、历史、应答和图文位置。
  - C 解码器的 sixel 用例复跑 v0.2.9 src/sixel.zig 五组原始输入，原版 build/history/zig-sixel-direct.log 5/5。双端同时跑 vt_chunks、rectangle、terminal_modes 和 sixel 各 4/4，见 build/history/sixel-decode.xml 和 build/sixel-decode-linux.xml。WSL 使用 cc -std=c11 -fsanitize=address,undefined 检查 tests/sixel_test.c，另用 build/sixel-random.c 对 5 万条固定种子输入检查尺寸及失败时不改变共享状态，见 build/sixel-{sanitize,stress}.log。现已接入 DCS、主题调色板、图块快照、历史及备屏。sixel_frame 逐字节覆盖 XTSMGRAPHICS、80/1070/8452、滚动边距、透明末行、1 MiB 跨 resize 输入、1024² 图像 128 次快照和跨线程释放。Windows 用 windows_sixel、windows_console_sixel 分别测内置 TUI 和 ConPTY，Linux 用 x11_sixel 测 PTY，均检查背景、自定义色号 15 和叠印后的实际窗口像素。图块按引用持有，估算存储上限 96 MiB。达到上限后拒绝新图，和旧版按图淘汰不同。sixel_frame 已核对备屏 47/1047/1049 和软重置后的图块释放、矩形擦除及填充。修复重排时将双宽字符首格图块错误复制到尾格的问题，双色图块各自保留。字体改变后跨格拼接、极限资源回收和图文重叠仍需验证。

新增 `command_output`，逐字节输入旧版 vt.zig:8173–8208、8392–8495 的命令输出案例。验证 C 到 D 或下一主提示符之间的文本、右边界、软换行、重排、覆盖、历史淘汰、主备屏隔离和重置。Windows `control_keys` 与 Linux `posix_interactive_contract` 通过真实子进程写入并覆盖 SESSION-OUT，分别从 Session 取回原值。Windows 36/36、Linux 40/40（`build/theme-{win,linux}.xml`）。QuickJS 读取见下文，Shell 事件和 pipe-command-output 尚未验证。

terminal_modes 逐字节复现了 10 项 Zig 测试，核对 47、1047、1049 共享屏幕状态，1048 保存顺序，主备屏独立光标，模式应答顺序，超长列表和 128 层标题栈。已验证 DEC 2027、组合 Emoji 分片、三种宽度算法及原点模式应答。x11_keys 通过真实 PTY 读取六列组合字符后的光标位置和模式报告。其他模式、图形和命令输出仍按历史映射逐项验收。

rectangle 在两端逐字节输入，核对 DECFRA、DECERA、DECCRA、DECCARA、DECRARA、选择性擦除、宽字符、重叠复制、原点边距、待换行与保存光标。OSC 8 的链接和 ID 随单元格保存，已测至 65537 字节，单包暂限 1048576 个码点。超长替换包此前让后续文字继承旧链接，现验证溢出后解除链接并允许重试。sized_text 同时核对 wcswidth 下 8 列家庭表情整体换行和尾格复制，及逆向矩形选择。修复前见 build/history/tile-before.log。链接窗口命中及资源压力仍待验收。

Windows 35/35、Linux 34/34。reflow 按 Zig vt.zig:6025 逐字节核对 SGR 冒号分组、上划线、五种下划线、颜色与复位。software 验证像素及隐藏，Xvfb 实测已有双下划线经 OSC 4 和 104 从 #13a10e 变为 #ffcc11 再恢复。颜色信息复用单元格对齐空隙，sizeof 仍为 56，前景色偏移 48。terminal_modes 验证 256 个连续查询及多槽查询。查询和渲染共用 TOML 主题默认值与应用覆盖。

windows_reload 与 x11_wheel_reload 用真实子进程连续查询 256 色并核对应答，分别覆盖 regular1=#e06c75 和 regular2=#15a23b。X11 另验 OSC 11 动态背景和重载后的查询，F8 后已绘制的单元格和光标保留应用指定的 #11ff33、#cc33dd，OSC 104 恢复当前主题。terminal_modes 覆盖 CSI #P/#Q/#R、128 槽上限、跨主题快照和选择颜色独立复位。OSC 11 支持百分比与 RGBA 解析，X11 合成窗口已验证 OSC 11 设零与 OSC 111 复位。默认选区现已对齐 Zig 的 #265b98 与白色，保留 TOML 和 OSC 覆盖。Windows 35/35、Linux 34/34，见 build/theme-{win,linux}.xml。

本轮 Windows CTest 29/29、Linux CTest 31/31 通过，仅计当前测试。reflow 覆盖软换行与硬换行、缩放时历史与主屏重排、宽字符和链接、滚动后选区跟随原文、切换主备屏清除选区。C 接口在尺寸变化时清除选区，备屏不暴露主屏历史，备屏 ED3 不删除主屏记录。Windows control_keys 通过真实 ConPTY 进入和退出 1049，核对两次切屏后窗口选区均失效。持续输出时的滚动定位、历史淘汰及拖选仍需窗口实测。

  - rc49 对照旧 Zig vt.zig:5667。双端 build/history/rc49osc.cpp 独立探针各 36 组，其中 12 组在 BEL、ST 或 CAN 后保留容量 3072 的 UTF-32 缓冲。超过 2048 个码点的 OSC 8 在重置时释放扩展存储，其他 OSC 保留原策略。两端 rc49after-{win,linux}.log 各 36/36 恢复初始容量 3，rectangle 永久回归同时验证结束前容量、结束后空串容量、旧链接及新链接。Linux Release、ASan/UBSan 含泄漏检测各三轮通过。rc49link Linux 122/122，Windows 172+4，详见视觉与字体。

  - rc50 复现 src/vt.zig:271 的制表位提前重建和异常转义后大缓冲滞留。缩放时预留新宽度，DCS 等字符串结束或取消后按最后宽度一次恢复制表位。双端 sixel_frame 各三轮，1 MiB 分片中途缩到 10 列再扩到 32 列，两种 ST 保留 24 像素，CAN、SUB、异常转义均无图块，随后三次制表前进到第 25 列。Linux ASan/UBSan 的 sixel_frame、reflow、search 共 9/9。Release Linux 122/122，Windows 宿主 172 项通过，锁屏四项在隔离桌面全部通过。见 build/history/rc50-{san,linux-all,editors,other}.log、rc50-desktop。

## 鼠标、剪贴板与搜索

粘贴确认预览按显示宽度换行，显示控制符，支持窄窗口、上下翻页和同按钮按下松开。Windows 7/7、Linux 5/5 定向通过（`build/history/prompt-win.xml`、`build/prompt-linux.xml`）。OSC 52 授权栏在空间足够时显示于底行，窗口大小变化会取消按钮按下状态。主题配色、像素和历史回归 Windows 8/8、Linux 6/6 通过（`build/history/bar-win.xml`、`build/bar-linux.xml`）。两端脚本粘贴验证见下方 QuickJS 和 TUI。

Windows 首次绘制前双击曾读到空选区，创建视图时改用会话行列数初始化。Windows 和 X11 搜索曾吞掉中键，现按鼠标绑定读取主选区。两端先复现再通过。补测切屏拖选、滚轮缩放和边框配置见 `build/history/drag-win.xml`、`build/drag-linux.xml`。

双端 `config`、`links` 覆盖 `[search-bindings]`、`[url-bindings]`、同键跨模式复用、`none`、冲突检查和链接详情切换。默认普通模式 Ctrl+R 无绑定，Ctrl+Shift+R 解析为 `search-start`，搜索模式 Ctrl+R 为 `find-prev`。Windows `control_keys`、`windows_ime` 在 Win32 窗口注入 Ctrl+Shift+R、hello、z、退格、Ctrl+R、Esc，断言选区原文及命中、未命中、关闭像素。WSL Ubuntu `x11_wheel_reload` 在 Xvfb 窗口搜索 Link，验证退出后 Ctrl+R 只向 PTY 发送 0x12，重新打开并召回后回车，Shift+Insert 粘贴原文 Link。Windows 47/47、Linux 52/52，日志见 build/theme-win.log 和 build/theme-linux.log。

`ctest -R "^search$"` 覆盖 VT 字面搜索，按原始网格定位 Unicode 命中。每行 70 个 X 共 2000 行，核对 14 万结果、65536 个缓存范围上限、首尾循环和中间位置。另核对覆盖、主备屏、软换行、重排和未命中恢复。双端全套见 build/theme-win.log、build/theme-linux.log。同一测试还覆盖按字符、单词、非空白串和行扩展、跨宽字换行、保留查询大小写及取消后恢复视口。重排时跟踪原视口首行，主备屏切换和重置后保留新选区。淘汰测试在固定 2500 行容量下追加一万行，未覆盖旧版动态缩容。窗口已接入字面搜索。`search` 另覆盖查询编辑、换行粘贴归一、扩展、召回和提交时重查。查询编辑和绘制共用 Unicode 18 分段。`grapheme` 核对 853 条 GraphemeBreakTest 的标量与 UTF-8 边界，`software` 检查组合重音、肤色 ZWJ、国旗、变体选择符的字形参数、彩色像素与光标位置。Windows 48/48、Linux 53/53。旧 Zig 搜索编辑筛选测试 4/4（含入口，build/history/zig-find-audit.log）。当前 Windows、Linux 分别复跑 search、grapheme、software 均 3/3。搜索输入框改用扩展绘制回调，4096 字节的单簇测试检查全部 2048 个码点与首尾光标像素。实际字形、窗口级输入法和粘贴组合流程还要验收。正则未接入。此项与 Shell Ctrl+R 分开记录。

OSC 66 三击回归在修复前三击三列左引号第二格会误选左引号和正文。现将点击坐标归到字形首格，从完整左引号之后开始选择，多字符载荷里的引号不作为分隔符。sized_text 按 vt.zig:8707、8749、8772、9416 核对逐格选词、反向拖选、软换行引号范围、矩形选区中间行和复制文本。windows_reload 读回选区，x11_selection 读回 PRIMARY，验证三击左右引号、正文和内嵌引号。Windows 46/46、WSL Ubuntu 51/51 全套通过（build/theme-win.log、build/theme-linux.log）。

普通网址识别按 v0.2.9 vt.zig:5784、5817、5829 补测。最初 Windows links 在协议数量检查失败。修复后逐字节验证 15 种前缀、成对符号、软换行、混合字符和显式目标的列范围。相同 OSC 8 ID 和 URI 只分配一个跳转位置，ID 复用且 URI 不同时分别保留。Linux 窗口首轮复制断言失败，原有第四行 dir/file:abc 现在参与复制标签排序。x11_wheel_reload 已分别验证 Shift+S 得到 file:abc、Shift+A 得到 HTTPS、打开模式 S 只选择 HTTPS，且窗口取得剪贴板所有权。定向连续四轮通过（build/prompt-linux.log），全套 Windows 45/45、WSL Ubuntu 50/50（build/theme-win.log、build/theme-linux.log）。OSC 66 链接位置见 VT 核心，窗口和自定义正则仍待验。

鼠标按 v0.2.9 window.zig:11114 在 Ctrl+Shift 按下左键时进入确认，右键复制。links 核对软换行范围、越界、中文宽尾、重复 ID 分段。Windows control_keys、windows_ime 测真实窗口确认条和隔离的 UTF-16 剪贴板内存块，首次失败 1073 是测试点击后焦点留在终端影响后续 DEC 1004 检查，恢复测试前焦点后原字节断言通过。Xvfb x11_wheel_reload 开启 DEC 1002/1006，左击 OSC 8 并取消，右击复制后 Ctrl+Shift+V 经 PTY 得到目标而非显示文本，未混入鼠标报告。Windows 45/45、WSL Ubuntu 50/50，见 build/theme-win.log 和 build/theme-linux.log。macOS 保留路径未实测。

Windows 45/45、WSL Ubuntu 50/50 通过（build/theme-win.log、build/theme-linux.log）。新增 links 测试逐字节输入，按 Zig window.zig:9537 检查六组字符集、八种数量边界及所有标签对的前缀关系。另验证 OSC 8 优先、软换行与硬换行、同址共用标签、输出变化后保留视口与字符集、退格和无匹配输入。普通网址扫描尚未覆盖完整正则语义。

窗口接入后 Windows 45/45、WSL Ubuntu 50/50 通过。control_keys、windows_ime 通过隐藏窗口验证 Ctrl+Shift+O、标签背景、选中后的确认条与 Esc 恢复。x11_wheel_reload 在 Xvfb 写入 OSC 8，验证相同交互，并按 F9、Shift+S 复制后核对 PTY 完整地址。首次 Linux 回归退出 79，链接探针写完后光标离开首列，恢复原位并清除探针后复跑通过。links 验证 Shift 只在末键生效、禁用插入、小键盘、持续模式、确认前禁止启动。未实际启动外部浏览器，Windows 真实剪贴板和完整键盘布局仍待验证，macOS 已接线未实测。

Windows 35/35、Linux 35/35。reflow 验证拖选锚点跟随文档、反向、越界和切屏取消。Windows 修复选区从宽字符后半格开始时的高亮。software 核对被选中的隐藏字符及装饰，OSC 66 仍待验证。X11 增加左键拖选、Shift 本地选择、PRIMARY 及 Ctrl+Shift+C 复制到 CLIPBOARD，单击不选中。x11_selection 在私有 Xvfb 从“中”的后半格反选，独立客户端读到“中B”。启用鼠标跟踪后 Shift 拖选得到“A中”，粘贴回 PTY 的剪贴板仍为“中B”。6696 字节跨块 INCR 测试覆盖接收方提前退出及再次读取，连续通过十轮，见 build/x11-selection-repeat.log。UTF-8 选区上限 16 MiB，同时最多 4 个分块接收窗口，10 秒无进展释放。Ctrl+左键矩形拖选已通过 Windows、Linux 各 35/35。reflow 复用 v0.2.9 的 6×4 输入，四角拖选均保留软换行、中文宽字和 11 格高亮。windows_reload 反向跨行检查矩形内外像素，x11_selection 读回三行 PRIMARY。右键扩展后两端各 35/35。reflow 核验跨宽字反向、滚屏、矩形固定角和 RIS 取消，windows_reload 检查 3×4 像素采样点，x11_selection 读回扩展后的三行。两端各 35/35 通过默认双击选词、Ctrl 双击空白分词、三击引号或逻辑行、四击整行相关回归。Windows 使用系统连击参数和双击消息，X11 暂用 400 ms 和横纵各 2 像素容差。x11_selection 读回带与不带方括号的路径、引号内容和整行，windows_reload 检查空格段和整行高亮。reflow 核对嵌套引号、逻辑行反选和按词右键扩展。[main] word-delimiters 可替换默认标点，空串只按空白分词，限 4095 个 UTF-8 字节。windows_reload 从斜杠切换到空串并验证无效重载保留旧值，x11_selection 以“。”和“🦀”分隔读回 foo:bar。reflow 覆盖移除配置恢复默认、双向跨行中文选词、全角句号后半格。越界拖选每 50 ms 滚动 1 至 8 行，Windows 和 Linux 各 35/35。windows_reload 实测停驻越界、反向回到底部，x11_selection 读回向上跨行文本和向下 29 行矩形。直接运行 Windows 单测曾在 0.03 秒退出且无诊断，恢复全量测试的 MinGW 路径、TEMP 和 ConPTY 缓存后 Windows 连过 4 轮，Xvfb 连过 10 轮，见 build/edge-win.log、build/edge-linux.log。两端 35/35 通过引号、行、矩形扩展和多键跟踪。tests/selection_gestures.h 共用旧版 12 组手势及未闭合引号后按行扩展。Windows 验证选区文本与释放捕获，X11 独立客户端读 PRIMARY。修复 Windows 重复 SetCapture 导致按键状态清空，control_keys 和 x11_selection 逐字节核对左右键交错释放时的拖动报告。Windows 35/35、Linux 39/39。selection-target 默认 primary，四种目标均验证正反向拖选及松键前不改剪贴板。Windows control_keys、windows_ime 使用替代剪贴板并通过 ConPTY 读回主选区与系统粘贴，both 打开剪贴板失败时保留原主选区。X11 x11_target_* 在独立 Xvfb 核对目标所有权和文本，both 共用一次快照。Windows 35/35、Linux 39/39 验证剪贴板快捷键，Shift+Insert 可显式改绑到系统剪贴板，禁用 primary-paste 后 PTY 收到 CSI 2;2~。两端追加复跑 config，clipboard-swap.toml 与 clipboard-swap.js 交换复制和粘贴，移除脚本后冲突拒绝并保留旧配置。剪贴板绑定支持 F1 至 F24、XKB 别名、标点、导航、媒体键和小键盘独立绑定。Windows 35/35、Linux 39/39。control_keys 经 ConPTY 验证 Return 和 KP_Enter 分别粘贴不同文本、F24、Shift+slash 和媒体键，x11_target_clipboard 验证 KP_Enter 和 question。主题切换、固定深浅主题、noop、quit 和 reload-config 已共用按键表。windows_reload 与 x11_wheel_reload 注入 Ctrl+Shift+T 重复按下及释放，核对主题只切换一次，Ctrl+Shift+F6 重载后恢复 Ctrl+Shift+F5。Windows 另验 noop 拦截和独立嵌入视图放行默认重载键。quit 仅核对绑定解析，[text-bindings] 通过 Windows 35/35、Linux 39/39。config 验证按解码后的字节替换和移除、无效转义及跨表冲突。windows_reload 通过 Ctrl+Shift+F7 读回中文、NUL、ESC [ A。x11_target_primary 通过 F7、Alt+K 读回同一序列及 FF，x11_keys 独立核对未绑定的 F7。当前上限 256 个文本组合键和 8192 字节，Windows 未验证非法 UTF-8 字节透传。普通模式支持八个键盘滚屏动作。`vt_adapter` 复用 v0.2.9 `window.zig:10531` 的 4 行窗口和 12 行输入，11 步首行应为 `iiedeceaaei`。`windows_reload` 和 `x11_selection` 验证 Shift+PageUp、Shift+PageDown 前后的首行背景色。`window.zig:10749` 的 OSC 133 A 导航用例已迁移，逐字节输入后的首行序列为 `ecaacee`，另测主备屏切换、重排和清历史。Windows 35/35、Linux 39/39（`build/theme-{win,linux}.xml`），`windows_reload`、`x11_selection` 核对 Ctrl+Shift+Z/X 后首行像素。备用屏改为放行滚屏和导航键，`control_keys`、`x11_wheel_reload` 核对 Shift+PageUp 字节，X11 另验 0x1A 和 0x18。OSC 133 命令输出提取见 VT 核心。搜索模式保留查询、其他动作、搜索共用分隔符和 OSC 66 仍待对齐。

- [ ] 单双三击、拖选反向与跨行、自动滚动、软换行、宽字符、鼠标协议、Shift 本地选择、滚轮精度、多行确认及延迟剪贴板。保留真实交互和像素证据。
  - `vt.zig:8806` 的形状切换在 `c18a0a0` 的 Windows 与 Linux 核心单独复测。`build/history/rc9-anchor-switch/anchor.cpp` 直接使用该版 `vt_bridge.cpp`，同一拖动从历史顶部反向回到底部，中间只将内部 `block` 置为真。锚点均保持 21，文本依次为 `aa\nbbb\ncc`、`cc\ndd`，边界和释放断言通过。此证据只覆盖内部状态，未新增窗口手势或公开接口。

- [ ] 正则、智能大小写、导航高亮、URL、提示符导航、历史容量和指示器。

已补 mouse.alternate-scroll-mode，默认开启，支持布尔值、重载和 RIS 恢复。terminal_modes 验证 DEC 1007 查询和动态覆盖。Windows control_keys 经 ConPTY 验证四次 1/4 刻度上滚、一次下滚及关闭模式后的输入。Xvfb x11_keys 实测普通下箭头、应用上箭头及禁用后无字节。posix_interactive_contract 在两行视口验证上滚三行、隐藏光标、回底恢复。Windows 29/29、Linux 31/31 通过。后续 Windows 29/29、Linux 32/32。keyboard 复现 Zig 12 步滚轮余量测试，config 覆盖 scrollback.multiplier 的 0 至 1000、非有限数和错误类型。x11_wheel_reload 以独立 TOML 启动禁用备屏滚动，Ctrl+Shift+F5 启用并设为 1.5，非法重载保留倍率与余量，再验证倍率 0 和 2 的子进程字节。Windows control_keys 验证 1.5 倍和 Shift 切换。完整鼠标跟踪和水平滚轮仍需验收。

mouse 在双端逐字节复核 Zig 的 6 项鼠标协议测试，覆盖 X10、UTF-8、SGR、1015、像素坐标、模式保存恢复、侧键和拖动去重。control_keys 与 x11_keys 经窗口发送按下、两次同位置移动、释放及滚轮，子进程只收到一次移动。Windows 子进程还核对了点击时先收到焦点报告、三次 40 单位滚动只收到一条跟踪报告。Windows 30/30、Linux 33/33。多键捕获取消、拖出窗口及应用交互仍待验证。

scrollback.lines 按旧版仅在启动时生效，默认 1000，0 禁用。解析接受 uint32 范围的整数值，实际文档行号使用有符号 32 位，保留上限为 INT32_MAX 减 1000。reflow 验证 0、1000、5000、9001，覆盖淘汰、重排、复位及 ED 3 只清历史。Windows 和 X11 窗口以 24 行视口输出 28 行色标，容量 2，验证顶部第 3 行、回底第 5 行。Windows 另测 39+1 滚轮单位。Windows 32/32，Linux 33/33。长时内存压力仍待测。

滚动指示器已接入共享渲染器。config、software 覆盖固定、相对、隐藏、百分比、行号、中文标签及颜色对。windows_reload、x11_wheel_reload 验证滚动定位和回底隐藏。实际 TOML 在 80×24 下显示 100 行输出时，#8898b3 色块从顶部 y=42 移至中途 y=404（49%），底部消失。截图位于本地 build/publish-030/scroll-indicator-{top,middle,bottom}.png。Windows 32/32、Linux 33/33。自定义标签暂限 255 个 UTF-8 字节，复杂字形与旧版 DPI 边距尚未逐像素对齐。

## CLI、PTY、Session 与 Pipe

Windows 独立窗口用 16 MiB 有界队列写入 ConPTY，按需提交内存，退出时取消阻塞写入。SDK 创建的会话仍同步写入。`windows_log_pipe` 验证队列所有权、断管与停读，`windows_queued_input` 以真实 cmd 验证顺序。两条路径分别通过 Clink、Windows PowerShell、pwsh 的 Ctrl+R，用例连同旧 SDK 宿主等共 24 项通过（build/history/queued-window.xml）。queued-check-preview 的 Windows dist 包校验哈希并通过鼠标输入、fastfetch 彩色和单色、边框、标题栏、透明背景、通知和托管检查。

Windows 重定向日志采用 256 KiB 有界队列，退出每 250 ms 检查实际写入进度，最多等 8 轮再取消。`windows_log_pipe` 覆盖慢读、停读、断管和环形回绕，`t25_pipe_e2e`、`t26_launcher_streams`、`windows_log_color`、`hosted_io` 通过（build/history/diag-wrap.xml）。Linux 的环境、管道、脚本诊断和托管回归 5 项通过（build/diag-pipe-linux.xml）。公开 Session 写入语义未变。

`windows_log_color` 通过真实 ConPTY 检查六组 stderr 模式、NO_COLOR 和显式开关，逐格检查前缀、正文、提示符和后续输入。两端 `hosted_io` 覆盖 `--client` 前后的日志选项和重定向，Linux 另用独立 PTY 检查客户端与服务端环境差异。

两端 PTY 启动前拒绝含内嵌 NUL 的命令、参数、目录和环境项。重定向失败后复用同一组输入输出管道，检查完整回显、退出码与写端释放。Windows 会话报告退出后，非空写入和回车现在返回 INVALID_STATE，原先会继续调用 WriteFile 并报告管道关闭。尚未覆盖写入期间对端断开与堵塞取消。

两端 terminal_environment 在修复前均返回 11 和 13，分别为 COLORTERM 错误和外层窗口标识泄漏。PTY 创建时过滤外层终端标识并设置 COLORTERM 和 PWD，再应用显式变量。并发会话各自读取独立环境和输入，重定向接收程序保留调用方身份。实际 TOML，80×24，120 DPI，独立 pwsh -NoProfile 启动 fastfetch，见 build/history/desktop/{environment,color}-{before,zig,current}.png。注入 TERM_PROGRAM=OuterTest、COLORTERM=outer 后 3c46907 原样继承，Zig 与修复版清空前者并设 truecolor。三版继承 NO_COLOR 时均灰白，仅从测试启动环境移除 NO_COLOR 后均有黄色字段和绿色占比，不能将该颜色差异归因于终端身份。Zig 与当前版的字形边缘仍不同。

  固定复现使用 tests/fastfetch.toml 和 tests/fastfetch.jsonc。Windows 配置时找到 fastfetch 才注册 windows_fetch、windows_fetch-mono。本机 2.72.0 在 ConPTY 自动判断颜色，精简 PATH 的发布产物也通过。无 NO_COLOR 时 OS 和 CPU 标签分别有 162 和 240 个精确色板像素，设置 NO_COLOR=1 后检查白字与无标签色。临时改错黄色会失败（build/history/wrong-fetch.log）。两种模式均核对左上边距、三个中文双格区域及末尾感叹号位置，见 build/history/pack-fetch*.log。Ubuntu 未安装 fastfetch，x11_fetch_replay 和解压版在 Xvfb 重放彩色字节通过。Windows 两种环境下“专、业、版”双格区域的像素指纹分别为 f94c2775、04a08808、5e3bbfcc。可排除同一缺字方框重复三次，仍需对照旧版字形和用户图标。

  Linux 全部指定字体缺失时，20px 字号的网格从 DejaVu Sans 的 37px 恢复到系统 monospace 的 12px。显式指定比例字体仍生效。monospace 放在具体字体前时也按配置顺序选字，见 build/font-fallback-before.log、build/font-order-{before,fixed}.log。Ubuntu 无中文字体时 x11_fetch_replay 仅验证颜色、边距和占位。在解压版测试中将 tests/fastfetch.toml 首字体换为 monospace，用 x11_child fetch-cjk 严格比较三个字形。无中文字体时按预期退出 30，私有 Fontconfig 只读加载本机微软雅黑后通过，无比例字体警告，见 build/font-order-pack-check.log。字体未打包。

文本动作的接收进程与写线程已在两端通过 pipe_job。5 路并发，正常、空输入、1 MiB 写入均收到 EOF 并返回 7，提前关闭和停读取消分别返回 42、9，未观察到接收程序的 stdout/stderr 标记。旧 C t25_pipe_runner 首次创建临时目录失败，见 build/history/old-pipe-runner.xml。仅将 TEMP、TMP 指向 build/history/tmp 后原版通过，见 old-pipe-runner-workspace.log。旧 Zig 两项用例见 zig-pjtest-names.log。四种来源已接入 TOML 键盘动作及窗口生命周期。Windows 和 X11 从 28 行输出中分别核对屏幕第 5 至 28 行、历史第 3 至 4 行、选区 27 和命令输出 28。接收进程返回 7 后会话继续交互。Pipe 接收程序沿用本机 OSC 7 目录解析和配置环境，Windows 核对 C 盘根目录与宿主变量不变，X11 核对含中文和空格的目录，两端均用含中文和等号的值覆盖父进程同名变量。旧 Zig session.zig:1540 和 window.zig:3916 已逐名重跑，见 build/history/zig-empty-names.log。主屏和备用屏没有选区与命令输出时，F3/F4 不启动接收程序且不发送按键。备用屏 F2 对应历史绑定，PTY 收到 ESC O Q。Windows 信号量和 Linux 追加计数均确认全过程只启动 4 个有效接收程序。四种 pipe-* 键盘动作的多命令数组经 TOML、脚本、CLI 与重载验证，windows_reload 和 x11_wheel_reload 的 F2 使用第二个滚动历史目标。build/history/groups-preview 两端包校验 SHA256，通过 1024 个独立按键及 16384 字节命令边界，1025 项按预期拒绝。每种来源总容量 16 KiB，超出时拒绝整组。Linux 解包后通过按键、Bash 和托管，Windows 在普通临时目录通过三轮托管及原 TUI 十项（tui-groups-release.log）。首轮 Windows 两项重载出现 QuickJS 栈溢出，定时器标题未变（fresh-groups.log）。改用堆保存脚本配置候选，在回调和重载入口更新 JS 栈顶，保留 256 KiB 限制。三项各连续复测三轮通过（group-repeat.log），首次定时器失败的原因未单独定位。两端窗口重载后通过 Ctrl 加侧键双击调用第二条鼠标管道命令，键盘命令保持独立。重复鼠标组合在写入脚本配置前拒绝。首次扩展鼠标配置后 Windows 定时器进程栈溢出（fresh-mouse-map.log，0xC00000FD），CLI 改用堆分配和指针传参，TOML 合并候选移至堆后全套通过。三项窗口测试各连续通过三轮（mouse-repeat.log）。mouse-map-preview 两端校验值和配置边界通过，Windows 托管 I/O 三轮和原 Zig TUI 十项通过（tui-mouse-map-release.log），Linux 解包后 Xvfb 管道、按键、Readline 和托管 I/O 通过。直接 --pipe 过去把外层控制台句柄传给新 ConPTY，旧 Zig test-shell 首条 CMD findstr 丢失 77（login-diag-shell.log）。启动时恢复调用者控制台并保留重定向，直接和托管模式共用控制台转发。原驱动现在通过管道阶段，随后因硬编码 Termole.Zig 窗口类失败（relay-old-shell.log）。在 v0.2.9 的 tests/hosted.zig 副本只将窗口查找类名改成 TermoleCGui，重编 hosted-test，运行 hosted-test.exe --isolated hosted-test.exe --shell-driver <Release包中的termole.exe> tests/shell-pipe.js，退出 0，原脚本与断言不变。relay-preview 两端包校验通过，Windows 直接及托管控制台输入、输出、错误和退出码连续三轮、旧 TUI 十项通过（tui-relay-release.log），Linux 解包后 Xvfb 按键、Readline、管道和托管检查通过。旧 C t25_pipe_e2e 已接入 TERMOLE_LEGACY_TEST_ROOT。还原无 --gui 的行列参数、旧配置默认 16 DIP、直接发送的管道快捷键和 cmd.exe /d /s /c。旧 [pipe.selected] 线性选区补齐空白格，普通复制及新版 pipe-selected 仍裁掉行尾未写入单元。见 build/history/t25-{new,key,grid}.log 的分步失败记录，原 v0.1.1 测试程序直接验证候选包通过，见 build/history/t25-pack.log。Windows 定向测试首次新终端参数探针失败，复跑与全套均通过，原因未确定。Linux 首轮窗口用例失败见 build/pipekeys-linux.log，输出同步由重复校验全调色板改为仅查询未变的背景色后通过。

pipe_stream 在关闭输入前验证原始字节和诊断去向，关闭后检查尾字节与退出码。Windows 当前 Release 复跑旧 C t26_cli_pipelines 通过，临时脚本仅将 --stdio 替换为 --pipe -e，见 build/history/current-cli-pipelines.log。未覆盖旧别名和文本动作。Windows 首轮 session_contract 同步输出超时检查失败，见 build/history/pipe-sync-first.log。测试改用单调时钟确认等待满指定时长，保持 1000 ms 上限及模式查询断言，连续十次通过，见 build/history/sync-repeat.log。首次失败原因未独立证实。

v0.1.1 的 run_cli_{args,help,error,cmd,ps,exit}.cmake 直接启动当前 Windows termole.exe 均通过，日志见 build/history/current-cli-*.log。显式 --gui 下子进程退出 7 保留窗口至手动关闭，添加 --close-on-exit 后立即退出，两者均传回 7。普通启动保持现有关闭策略。child_directory 在 Windows、Linux 对照含空格的中文工作目录与重复 --env 最终值“中文 a=b”。旧 app_window_test 仅验证相交，修复前窗口 (51,51)-(1617,945)，修复后 (0,18)-(1566,912)，工作区 (0,0)-(1536,912)。实际 TOML 与 -W 120x30 同时使用时子进程读到 120×30。保留指定宽度仍比工作区宽 30 个探针坐标单位，见 build/history/fresh-window.log。

旧 idle_paint_test、soak_test 链接当前静态库，见 build/history/current-{idle_paint_test,soak_test}.log。空闲 5 秒、唤醒、三次长输出、256 事件上限、24 轮会话和 8 路并发通过。工作区内 winget --version 返回 0x8A150001。独立构建后，v0.1.1 与当前库均完整通过，包含 winget 退出码 0，见 build/history/fresh-old.log 与 fresh-soak.log。

Windows 下用 v0.1.1 的 termole.hpp、host_api_test.cpp 和 t03_t05_test.cpp 链接当前静态库，测试与窗口共用进程内剪贴板。修复无扫描码 WM_CHAR 退格导致 PowerShell 输出 termole-C 后，两个程序均返回 0，输出恢复为 termole-VC。已安装 PowerShell 7，原测试跳过模拟 PATH 分支。日志见 build/history/current-{host_api_test,t03_t05_test}.log。cview_test 持续验证重复挂接、释放原会话句柄后继续编辑和窗口销毁。

Windows `ctest --test-dir build/audit-win -R "^(t02_host_args|t17_)" -V` 验证并发子进程各自的参数、目录和环境，CMD 命令结果与退出，以及 200 个 X 按 80、80、40 分布。用矩形选区核对物理行，屏幕文本接口会连接软折行。

`t17_wsl` 在工作区构建时复现 Wsl/E_ACCESSDENIED。使用用户临时目录下的独立 CMake 构建树，未修改 Windows 权限，v0.1.1 和当前版均通过。当前版验证 WSL-OK、stty 从 24×80 调至 30×100、中文-123 往返与退出码 7，见 build/history/fresh-old.xml、fresh-wsl.xml。Zig test-clipboard 在独立缓存及直接运行下仍报 CreateWindowStation 错误 5，见 fresh-zig.log 和 fresh-zig-direct.log。

Windows 44/44、Linux 49/49 通过。Windows 随后增加带空格配置路径逐字断言，单独复测通过。OSC 7 按会话保存原始 URI，只有新建窗口动作才解析成本地路径。`vt_adapter` 检查逐字节输入、取消、清除、会话隔离和缓冲区不足。`config` 检查主机、百分号转义、路径和改键。Windows 的 `windows_reload` 经 ConPTY 和 Ctrl+Shift+N 启动测试进程，用 CommandLineToArgvW 回读配置、脚本标志及以反斜杠结尾的盘符根目录，未检查第二个可见窗口。Linux 的 `x11_wheel_reload` 在 Xvfb 启动第二个 Termole，通过默认 Shell 的 pwd 核对含中文和空格的目录。指针检查与新窗口检查分开后连续三次通过，见 build/spawn-repeat.log。

Windows 44/44、Linux 49/49 通过。`config_include` 按 v0.2.9 config.zig:1720 覆盖 TOML、启动脚本、命令行的目录优先级，最后统一解析相对目录。按 script.zig:2158 删除专用测试目录后，修改标题仍成功，显式重设失效目录不提交，再改到存在的目录成功。`child_directory` 在 Windows 隐藏窗口和 Linux Xvfb 下用带中文与空格的目录作为最后覆盖，子进程检查相对路径标记文件。`invalid_directory` 验证检查配置时拒绝普通文件。目录只传给新建 PTY，宿主不调用 chdir。

  - Zig session.zig:1806 的管道重试在 Windows 和 Linux 各连续三轮通过。检查空命令、找不到接收器、原始 `42\r\n` 快照不变，以及重试后清空源缓冲仍完整写入并返回 42（build/history/rc21-pipe-win.log、rc21-pipe-linux.log）。命令内嵌 NUL 仍由配置入口验证。

  - rc32 Windows、Linux Release 的 search 各连续 3/3。按旧 Zig window.zig:10531 复现 20×4 主屏和备用屏搜索状态，逐次校验首行或备用屏零偏移、查询和光标。另测中英文、组合重音与 emoji 混排下的 UTF-8 字节位置和两种删词绑定。

  - 对照 v0.2.9 window.zig:4516，旧像素计数漏检波形、点距与虚线长度。Linux 新断言先复现，修复仅作用于链接，普通 SGR 保留原行为。1/2 px 笔宽逐点覆盖两行、两种策略、六种样式及普通→链接→普通切换，Windows Release software、gdi_render 2/2，Linux Release software 1/1。

  - rc39 对照 v0.2.9 window.zig:10616，Windows 独立剪贴板与 Linux 私有 Xvfb 均通过 Ctrl+V、Home、Shift+Insert、Unicode 1F980、取消后重开并 Ctrl+R 召回，命中 `选区🦀clip board`。Windows 还验证搜索 F7/F8 和普通 F8 隔离、逐词及跨行扩展、Ctrl+R/S 双向循环、提交和 Ctrl+G。Release 连续三轮，Windows search、windows_regex、windows_hint、windows_ime、control_keys 15/15，Linux search、x11_selection、x11_search_ime、x11_wheel_reload 12/12。

  - rc40 对照 v0.2.9 window.zig:5083，核心在 20×2 网格验证多次输出后一次刷新、撤销过期选择及提交后停止刷新。Windows 用 ConPTY 输出标题作同步点，不派发 WM_PAINT 即回车，Linux Xvfb 逐次检查首格高亮、搜索框命中/失效颜色和退出背景。两端匹配消失时主选区不变，bar 被 BAR 覆盖后提交 BAR。Windows 与 Linux 复跑 rc39 的九项 Release 测试各三轮，分别 15/15、12/12。现版按绘制合并，不保证旧版 150 ms 刷新间隔。

- [ ] 清点两版 CLI，验证工作目录、环境、Shell、引号、Unicode、空参数、ConPTY/POSIX 生命周期、信号、退出码、关闭清理和额外控制台。已确认仅保留 --pipe，独立启动 -- PROGRAM 等待退出。Applet 别名待裁定。

  Windows T26 对照将旧命令换成 --pipe -e。修复前两种关窗取消都清理了子进程但返回错误状态，见 build/history/t26-probe.log。现运行中关闭窗口返回 130，已退出程序保留原退出码，旧 --c-gui 仍按其约定关闭。t26_launcher_streams 首轮重用旧测试的 13 组探针，检查 2 MiB 慢读、原始字节、参数、启动失败、控制台、关闭与子进程回收。旧契约对照有三条失败（build/history/t26-compare.log，现版契约复验见 rc80），独立启动 -- PROGRAM 目前等待退出，旧版要求立即返回；旧 --stdio 要求拒绝控制台，现版 --pipe 允许控制台。-N 仅适用于 --client。Windows 打包产物在精简 PATH 下通过 75 条断言，2 MiB 慢读用时 4502 ms，见 build/history/t26-pack.log。
  - **禁止发布 `c18a0a0` 及此前含此缺陷的候选包**。Windows 托管高位退出码被 CLI 当作继续启动窗口，导致同一客户端递归。`rc10-exit.log` 末组超时，临时副本改名阻止新实例，进程链自行退出后核实剩余 0。另四组未提供空配置而发生 GridMismatch。修复将启动标志与退出码分开。`rc10-exitfix/` 在两端各连续三次通过托管与服务检查，Windows 新增重复启动保护和八种退出组合。另在限制进程数的作业中提供空配置，旧 Zig `hosted-test.exe --exit-probe` 独立/托管、默认/自定义、控制台/管道 8/8，核对 0、259、0x81234567、FF0080 与 diagnostic。改为 0xffffffff 再跑 8/8。

  - Windows `--pipe` 默认 stderr 原先传出 ConPTY 的传输管道，旧 Zig 子进程无法设置控制台模式。改为让系统提供真实控制台句柄，仅在 `--stderr` 时继承第三条流。`pipe_stream` 对两类句柄增加 Win32 查询，修复前失败，修复后两端管道、托管与定时器各三轮通过。`build/history/rc12-eof` 复用 v0.2.9 `--eof-probe` 与三段脚本。初测默认两组退出 1，重定向两组诊断不匹配；修复后独立/托管 × 默认/重定向全部返回 52，0..255、FF6B00、诊断字节正确。通过现版窗口 F6 触发失败重载，F8 验证旧回调，F6 和 F7 成功重载后 F8 回传 k，窗口身份未变。此处未验证旧版专用 IPC 重载和截图接口。

  - `build/history/rc12-eof/caller{,-fixed}.log` 复用 Zig --blocked-caller，独立和托管分别进入普通、系统菜单和移动循环。调用方异常退出时，修复前 6/6 残留，修复后 6/6 任务、客户端与窗口回收。手动关闭另六组均回收，返回 130，原断言 1 仍失败。新增 hosted_io 调用方退出回归。修复后 rc13-focused.log 三项通过，fixed13.log 原 EOF 四组仍通过。

  - `efd7089` 候选包 `build/history/rc12-eof/rc13-*.log` 和 prompt2.log、sib2.log。旧 Zig --blocked-caller 普通、菜单、移动、URL 确认四种状态，调用方退出 8/8 回收，WM_CLOSE 8/8 回收但客户端返回 130，旧断言 1。确认中正常退出 43 两组通过，未批准打开 URL。使用现版 [tui] 确认窗口代替旧内联提示，旧搜索标题按用户确认改验不泄露查询，见 rc367、rc368。断连后确认窗口清理，同服第二窗口持续可用，256 字节前缀、诊断、EOF 后按键及 FF6B00 尾部均正确，退出 52。诊断积压两组仍为 130，正常 EOF 四组通过。

  - rc31 Windows windows_reload 和 Linux x11_wheel_reload 各连续 3/3。Ctrl+BTN_EXTRA 在备用屏不启动历史管道，在主屏与键盘分开核对历史第 3、4 行。五个有效接收程序的输出分别校验，并通过信号量或计数文件排除额外启动。

- [ ] 三路标准流、二进制透传、并发大数据、EOF、提前关闭、取消和写失败、调用方异常、--pipe、--stderr、--hold。

POSIX 的 PTY 输入与设备应答按入队顺序交给独立写线程，队列上限 32 MiB，写入成功表示已入队。posix_interactive_contract 已验证不读输入时积压 1 MiB、拒绝超限批次、两秒内取消关闭及退出后拒绝写入。队列饱和时应答可能丢弃，持续压力与延迟仍待验收。

  - rc52 直接对照旧 C、Zig 和 rc51 Windows 候选，NO_COLOR=1，重定向 stderr，见 build/history/rc52-{c,log,bad}.csv。旧 C 不支持 -C 和 -lalways 等选项。Zig 与候选九组有效组合校验成功时输出逐字节一致，破损 TOML 均返回 230，红色前缀、复位、静默和 stdout 一致，正文从 InvalidToml 变为带行号和缺少右括号的诊断。-lbad 均返回 2，帮助内容不同。双端 hosted_io 增加三组错误日志覆盖顺序、复位和通道断言。各三轮通过，Windows 真实 ConPTY 的 windows_log_color、windows_log_pipe 各三轮通过，见 rc52-{win,linux}.log。

## QuickJS 和 TUI

`confirmation_open` 每次创建独立 QuickJS 上下文，向 stdin 交付 type、title、preview、lines、bytes。剪贴板及主选区请求预览为空。Windows 和 Linux 定向各 4/4 通过（`build/history/decision-win.xml`、`build/decision-linux.xml`），含 `examples/tui/paste.js` 交互、抛错、未处理拒绝和 exit(0) 后超时。`[tui]` 六个键已按声明文件解析，含多层覆盖、中文路径、非法值回滚。`confirmation` 通过真实 TOML 路径打开独立程序，Windows 和 Linux 各 6/6 定向通过（`build/history/cfg-dialog-win.xml`、`build/cfg-dialog-linux.xml`）。Windows 独立宿主已接入 `[tui].paste`，私有桌面验证加载失败回退、显式同意、默认拒绝、Esc、异常、关闭弹窗和父窗口、焦点及原始字节。17/17 定向通过（`build/history/dialog-extra-win.xml`）。Linux X11 已接入 `[tui].paste`，`x11_dialog`、`x11_dialog_error`、`x11_dialog_missing`、`x11_dialog_close` 验证中键粘贴、调整大小后的鼠标点选、键盘确认与取消、错误拒绝、缺文件回退、焦点恢复及父窗口关闭清理。`dialog-check-preview` Linux 解压包复验四项、Bash/Zsh、托管、通知、Sixel 和透明度通过。两端已接入 `[tui].clipboard` 和 `primary`，Windows 私有桌面模拟剪贴板明确断言授权前零读取，Linux 私有 Xvfb 验证弹窗失焦销毁、无读取请求及后续重新授权。`osc-popup-win.xml` 4/4、`osc-dialog-linux.xml` 6/6。Windows、X11 已接入 `[tui].url` 和 `launcher`。未配置脚本时沿用原生链接栏，启动器展示预先展开的完整命令，执行沿用同一份参数。`url-check-win.xml`、`url-check-linux.xml` 各 12/12，`url-full-linux.xml` 106/106，`url-full-win.xml` 146 通过、0 失败、1 跳过（锁屏遮挡 `windows_composition` 的 DWM 输出）。Windows 实测普通 URL 取消和配置变化后启动原参数，X11 实测原生与脚本授权、键盘和鼠标选择。未打开外部浏览器。`regex-grid-check-win.xml` 7/7 和 `regex-grid-check-linux.xml` 6/6 已覆盖 v0.2.9 `src/regex.zig` 的 14 项匹配器测试。`regex` 含 146 条原表数据、连续游标和拒绝用例，`links` 验证 UTF-16 到终端网格、软换行、组合字符及 OSC 8 优先级。独立的终端匹配器沿用项目 QuickJS 版本，16 MiB 分配预算、250 ms 扫描期限，Linux ASan、UBSan 和泄漏检查通过。`regex_config`、`windows_regex` 和 `x11_regex` 已验 TOML 前向引用、回调原子更新、双目标四次剪贴板复制、`[tui].command` 拒绝和允许。两端 `rules-window-check` 各 19/19。Windows 在选择标签前替换模板仍按进入模式时保存的命令启动。`windows_hint` 复验普通链接和命名规则各五组输入，真实 ConPTY 核对括号粘贴、主选区和重绑后的字节。数字标签受 Shift 影响时优先匹配可见标点。GDB 确认规则表增长导致 `apply_table` 栈溢出，改为复用加载器的未发布候选配置并在提交前验证，`gdi_render` 已复验通过。`key-label-check` 两端各 3/3 复验 OSC 8 的 T 标签详情和 Windows 取消、切换改绑。`build/history/rules-check-preview` 两端 Release 包 SHA256 校验后，以 Windows 临时安装和 Linux 解压目录复验托管、弹窗、透明度及三轮通知。Windows 另验 fastfetch 彩色和单色，Linux 另验命名规则、fastfetch 回放及 Bash/Zsh。

v0.2.9 的 `zig build test-tui --summary all` 默认缓存通过 53/53 构建步骤，原脚本十项通过。当前 C 版用同一脚本通过 hello、deny、cancel、stream、select、mouse、external，早期停在 --server 启动（build/history/tui-new-recheck.log）。加入监听后通过 ready.pid 等待，因 --client 未实现停在 tests/tui.ps1 第 154 行 hosted result mismatch（build/history/tui-server-ready.log）。独立保留原脚本末尾 CMD 和 PowerShell 用例，初测 CMD 收到两次 Tab 和一次 Enter，选项回到 no（tui-shell-trace.log）。Windows 消息循环对无扫描码且已在按下时发送的 Tab、Enter、Backspace、Escape 跳过 TranslateMessage，保留直接注入的 WM_CHAR。复测两个 Shell 均通过（tui-shell-fixed.log）。最终 windows_mouse_wire 对修复前预览版报 153609，即第六阶段首字节多出 0x09（tab-before.log）。修复后两个入口各十轮通过，九对截图重新核对一致（wire-tab-release.log）。修复后用只移除 Server 段的脚本副本连续跑通九项（tui-nine-audit.log），接入托管后原脚本不做删改，十项全部通过，Windows 打包产物复测十项通过（build/history/tui-detach-release.log）。build/history/detach-preview 两个平台产物均核验 SHA256。Windows 从仓库低完整性目录直接启动时，-N 子进程未写出普通临时目录的完成文件，诊断命令确认托管子进程带 S-1-16-4096。将原包复制到普通临时目录后哈希不变，子进程无此低完整性标签，hosted_io 连续三轮通过，Linux 解包后通过 hosted_io、流式传输、原始按键与 Bash Readline。

  - `script.zig:3069` 旧输入两端均复现 `invalid or unsupported configuration option`。已将 `termole.set` 的 search-bindings、url-bindings 和 scrollback 字符串接入现有配置校验。`timer_script` 在每次回调提交后读取配置，覆盖三击绑定与含 NUL 文本，双端连续三次通过。见 `build/history/rc8-timer-before` 与 `rc8-timer-final`。

- [ ] 清点 JS API，验证配置和运行时、模块缓存与路径、定时器、事件、独立和管道 TUI、termole.run、超时异常与释放、重载监听器、确认交互及全部示例，复用外部 JS 和 PowerShell 用例。

当前窗口保留显式启动脚本的 QuickJS 上下文。Windows 37/37、Linux 41/41（`build/theme-{win,linux}.xml`）。`session_script` 核对 ready 的尺寸、异常隔离、撤销监听器、可见文本与历史、普通和矩形选区、NUL、非法代理项和二进制视图。初测可变 ArrayBuffer 从 4 增至 7 字节后少发 33 44，恢复旧版 QuickJS 构建修正，通过增长、缩小和越界测试。`windows_reload`、`x11_wheel_reload` 在真实窗口重载回调里读取视口，反向框选 dir 后清空选区，再将 OSC 133 输出 X 或 Q 送回子进程。无效重载不应多发字节。跨会话寻址和其他配置字段仍待验证。

定时器和脚本主动重载已接入窗口循环。Windows 39/39、Linux 43/43（`build/theme-{win,linux}.xml`）。`timer_script` 验证无效编号、嵌套定时器、同步死循环与 Promise 循环超时后清理、异常配置回滚、已处理和未处理的拒绝、重载合并。用抛出的对象检查错误报告不调用其自定义 toString。双端窗口测试 `windows_script_timer`、`x11_script_timer` 观察标题从 Timer active 变为 Timer reloaded，分别由自取消的间隔定时器和异步请求重载后的新脚本设置。

独立窗口按 QuickJS 运行时保存 JSON 快照，成功重载后、新脚本收到 reload 前清空。Windows 40/40、Linux 44/44（`build/theme-{win,linux}.xml`）。`shared_script` 在同一运行时创建两个上下文，验证初始化全局对象隔离、含 NUL 的键、`__proto__`、循环引用拒绝、销毁写入方后读取、失败候选与排队任务隔离。`timer_script` 验证超时前的共享写入保留，异步任务不会跨上下文执行。两端窗口定时器测试验证重载清空。用户确认同一 Server 的托管窗口跨运行时共享 JSON，按最后写入者记录键所属窗口。单窗口成功重载只清该窗口所写项，进程重载清空一次，失败和写入窗口退出均保留。rc217 Windows session_script、hosted_io 连续三轮通过，rc218 Linux 127/127。含 NUL 键、跨窗口读取、覆盖所有权、循环引用写入失败、读副本、独立窗口隔离和写入方退出后新开窗口读取均有断言。

- 脚本命令和按键回归通过。Windows 41/41、WSL Linux 45/45，日志见 `build/theme-win.log`、`build/theme-linux.log`。`command_script` 覆盖命令隔离、异步返回、注销重复按键、回调失败保留文本绑定、1024 个回调整组入队、队满合并尺寸及候选脚本失败后的队列归属。`windows_reload` 和 `x11_wheel_reload` 在窗口发送 Ctrl+Shift+J 后验证子进程收到 J。

- OSC 133 事件已从 VT 接入会话和脚本。Windows 41/41、WSL Linux 45/45，日志见 `build/theme-win.log` 和 `build/theme-linux.log`。两个窗口测试仅在按序收到解码命令 echo ok 和退出码 -9 后才向子进程回传 J。`session_script` 检查事件数据归属和注销。`command_output` 逐字节测中文、容量和状态码，随后追加两条提示符导航完整视口断言，双端单独复跑通过。

- BEL 和 OSC 9、777 已接入脚本。Windows 41/41、WSL Linux 45/45，日志见 `build/theme-win.log` 和 `build/theme-linux.log`。`vt_adapter` 验证硬重置清空、重载保留原生通知与应答、UTF-16 截断和静音。`session_script` 核对同批顺序及 200 毫秒内重复响铃合并。两端窗口测试均要求收到 BEL 和 job/done 通知后按键才回传 J。系统弹窗和点击仍待验收。

- OSC 99 文本通知已接入脚本。Windows 41/41、WSL Linux 45/45，日志见 `build/theme-win.log` 和 `build/theme-linux.log`。`vt_adapter` 覆盖分片、Base64、元数据、按钮标签、损坏和超长输入恢复。`session_script` 覆盖两个上下文各自持有通知。两端窗口要求先收到 OSC 777，再从 OSC 99 读取 build、工具和中文后才返回 J。图标、实际桌面点击和显示策略仍未完成。

- OSC 99 控制请求和查询顺序已复验。Windows 41/41、WSL Linux 45/45，见 `build/theme-win.log` 和 `build/theme-linux.log`。`vt_adapter` 核对独立的显示和控制容量、软重置位置、后端确认活动标识后的关闭与存活应答、按钮编号及点击后关闭的字节顺序。X11 在两次空存活查询中间插入 CSI 5 n 并核对应答顺序。默认能力应答含图标、动作回报和声音。允许聚焦通知时追加 always，策略切换与重置证据见 rc8-osc99 和 rc8-reload。

- 响铃配置和闪屏回归通过。Windows 41/41、WSL Linux 45/45，见 `build/theme-win.log` 和 `build/theme-linux.log`。`config` 覆盖默认值、深浅主题和非法类型或透明度回滚。`software` 检查 25% 混色和边距。Windows 通过 WM_PRINTCLIENT、X11 通过 XGetImage 读取真实子进程响铃后的橙色闪屏及恢复。系统声音和失焦提示已接入平台调用，尚未验证实际听感和任务栏提示。响铃命令和脚本通知已接入。Windows 41/41、WSL Linux 45/45。`config` 以可控时间检查命令聚焦策略、通知开关、可见性和两条独立的 1 秒限流。`windows_reload` 通过测试子进程和信号量验证带空格参数，`x11_wheel_reload` 在临时目录检查命令调用次数。两端均连续发送两条通知，验证只收到第一条回执，超过 1 秒后再验证分包中文通知。实际系统弹窗和点击仍待验收。

- Windows 已接入 Shell_NotifyIconW。验证使用隐藏窗口、真实 ConPTY 子进程和注入的托盘接口，未向用户桌面发送通知。`windows_reload` 核对匿名活动编号 0、过期点击、菜单标签转义、超时、点击先于关闭及清空后查询。`session_script` 在两端验证点击快照、尺寸和注销。Windows 系统通知中心和自动鼠标点击已在独立沙盒验证，自动横幅与人工操作仍未确认。

使用 911653a 独立 EXE 的真实 OSC 777 测试，PowerShell 子进程经 ConPTY 发送通知。沙盒中打开 Windows 通知中心，确认标题 Termole-RC25、正文 Click-test-502 至 504，再向该通知发送鼠标按下与释放，脚本校验 notification 和 notificationClick 的标题、正文及点击时网格尺寸。三轮均只收到 NC，退出 0。首轮只等待横幅得到 N，两次多发 Esc 的探针收到 1b 4e 43，保留原结果。见 build/history/rc25-notice/out-1e81bae0-7642-4e23-b0a0-6d740264c51a 的 toast8.png 至 toast10.png 和 click8.log 至 click10.log。
- 复跑结果见 `build/tray-win.log`（41/41）和 `build/theme-linux.log`（45/45）。Windows 首次接入时修正了存活查询仍期待空列表的断言。另一次 `t21_idle_paint` 五秒内由 5 增至 6，原因未定位。保持原断言连续复跑三次，计数 3→3、3→3、2→2，见 `build/tray-idle.log`，随后整套通过。

- Linux X11 已接入可选的系统 libsystemd sd-bus。Windows 41/41、WSL Linux 46/46，见 `build/theme-win.log` 和 `build/theme-linux.log`。`x11_notification` 在 dbus-run-session 与 Xvfb 内启动模拟通知服务和真实 Termole、PTY 子进程，核对中文、正文转义、按钮、过期编号、点击与关闭顺序、超时、取消后迟到的服务应答。服务收到 3 条通知和对 17、19 的关闭请求，见 `build/desktop.log`。另由 `x11_wheel_reload` 禁用会话总线验证脚本独立工作。WSL 本机 libsystemd0 259.5-0ubuntu3.4。真实桌面服务的显示、焦点及人工点击仍未验收。

  - rc45 对照 src/script.zig:2742。两端复现 Object.prototype.id setter 中断 sessionInfo，修复为直接定义七个可枚举、可写、可配置的自有属性。补验隐藏备用屏、空标题和目录、查询失败、非法参数、拒绝 257 字节输入后继续发送。双端 Release 各三轮和 Linux ASan/UBSan 三轮通过。Linux 全量 122/122，Windows 首轮 174/176，字体桌面像素与独立 fzf 最终退出失败，隔离桌面四项通过。加窗口采样归属诊断后宿主两项各复跑三轮通过，首次原因未定。见 build/history/rc45-{linux-all,editors,other,font,san}.log。

## Server 与 IPC

Windows 托管请求按分隔字段划出环境块，在交给 PTY 前校验完整双 NUL 结尾和每项名称。`terminal_environment`、`hosted_io`、`server_ready` 两端各 3 项通过（build/history/snapshot-block.xml、build/snapshot-block-linux.xml），Windows 另验旧 Zig 六种非法输入、空块和真实子进程中的盘符变量。

托管客户端在初始化脚本中断开时，Windows 在 ResumeThread 前检查连接，X11 在 posix_open 前检查。旧 Windows 包会执行已取消命令（build/history/owner-before-win.log），旧 Linux 包本次未复现。检查与启动之间仍有竞态，当前没有独立 caller 和 client 两个进程句柄的契约。

根进程退出后，Windows 在等待输出结束前终止会话作业内的后代，避免继承 stderr 的进程卡住客户端。Linux 同时监听 PTY 和 pidfd，缺少 pidfd 时定期检查，回收前用 waitid 确认根已退出，再清理同进程组。两端 hosted_io 都复现过根进程退出但客户端超时，修复后确认退出码 19、客户端中断时清理进程树、其余两会话仍可完成读写。两端各五项连续三轮通过（build/history/owner-repeat.log、build/owner-repeat-linux.log）。未覆盖 Windows 无法分配作业、Linux 后代另建进程组或不支持 pidfd 的环境。

Windows 和 Linux 的 server_ready 从 CLI 启动实际进程。--server 绑定独立的 host-PID 端点后才发布 PID。cli list 先验证对端 PID，再区分空服务与已退出进程。验证三种输出目标、重复查询、同名文件拒绝、退出后查询失效，Windows 另验重定向 EOF、强制停止清理和无效参数，Linux 另验 SIGTERM 与同路径替换文件保留。Linux 非正常强杀可能遗留文件。--client PID --js 已接入私有窗口。hosted_io 同时启动三个窗口，断开第三个客户端并检查窗口消失，另两个分别校验跨 16 KiB 边界的中文、Emoji、长数据、诊断和退出码 37、38。Windows 另核对窗口所属进程。同一测试在三个 JS 窗口仍运行时分别用 cmd.exe 和 /bin/sh 验证外部程序托管，子进程检查中文含空格的相对工作目录及 --env 后返回 19，Linux 另检查含空格的中文参数。-N 和 --no-wait 在窗口及程序就绪后应答。hosted_io 在客户端返回 0 后才放行子进程写文件，并检查缺失程序和 --pipe 冲突均失败。Linux posix_pty_c 另验 exec 前目录错误与执行失败返回 errno，失败子进程已回收。-E / --client-environment 在验证端点 PID 后发送客户端环境，作为 PTY 基础环境。hosted_io 同时保留 -E -N 窗口，核验客户端与默认 Server 环境切换、Server 独有变量消失、中文、等号、空值及配置与脚本覆盖。build/history/env-preview 两端产物核验 SHA256，追加 --env 覆盖脚本的断言后 Linux 解包验证通过，Windows 普通临时目录三轮通过，原 TUI 十项见 build/history/tui-env-release.log。托管外部 --pipe 使用 Windows DuplicateHandle 或 Linux SCM_RIGHTS 直接传递重定向流，Windows 外层控制台用匿名管道转发。hosted_io 等待首字节后再送入 131073 字节，核对原始字节、EOF、独立诊断、退出码 37、默认 stderr 和客户端被终止后子进程回收。Windows 增加外层 ConPTY 实测。Linux 首次执行新增位置参数测试时二进制尚未同步重建，未得到子进程 PID（build/wired-linux.log），重新编译后的测试通过。build/history/wired-preview 两端产物均核验 SHA256，Linux 解包验证通过，Windows 普通目录三轮通过，原 TUI 十项见 tui-wired-release.log。v0.2.9 的 hosted-test.exe 探针通过 --env-stream 两组，--argv-probe 独立和托管各七组（zig-wired-probes.log）。补齐 -o、--override 和 -d 后，build/history/overrides-preview 两平台包通过 SHA256 和解包检查，Windows 三轮 hosted_io 及 TUI 十项通过（tui-overrides-release.log）。再次用 v0.2.9 的 hosted-test.exe 运行 --argv-probe，独立和托管各十组通过，--env-stream 两组通过（zig-overrides-probes.log）。config_include 覆盖 TOML、脚本及重复覆盖项顺序、重载、颜色、中文、include 数组、失败回滚。hosted_io 核验 -dinfo、--log-level=none 和客户端日志分流。四种 pipe 键盘动作的数组覆盖已接入，日志着色与覆盖顺序见 rc52，spawn-terminal 的命令行覆盖已在 rc51 双端候选实测。公开会话及读写授权仍未完成。

  - `session.zig:985` 退出组合已迁入 `tests/windows_pty_test.cpp`。使用退出码 42 的真实进程句柄和当前存活进程，在 `ResumeThread` 前检查仅 caller 退出、仅 client 退出、两者并存且分别退出，四次均返回 INVALID_STATE 且命令启动事件未触发。仅存活 client 的对照触发事件并返回 7。两种 ConPTY、无效缓存和真实 hosted_io 各连续三次通过，见 `build/history/rc10-owners/win.xml`。

  - `hosted.zig` 的 concurrentInput 使用 `build.zig` 原脚本与旧 `--slow-input`、`--fast-input` 子进程。JS `main.locked-title` 已与 TOML 共用布尔解析，成功提交与失败回滚由 `config`、`timer_script`、`config_discovery` 双端三轮验证。`rc10-fixed-pressure.log` 能收到 input-queued，但运行时分离，快窗口等共享值 15 秒超时。`rc10-fixed-title-control.log` 仅将共享值同步改为驱动等待标题后启动快窗口，快窗口 32 轮返回 52，放行后慢窗口按序收到 1 MiB 返回 51。再次阻塞时正常 WM_CLOSE 在 5 秒内回收，返回 130，旧 Zig 期望 1。e38428e 的 rc483 使用未修改的 concurrent-input.js 和原探针，两个客户端连续启动，无标题同步替代。慢窗口未放行时快窗口完成 32 轮返回 52，慢窗口放行后验证 128×8192 字节并返回 51。再次阻塞时 5 秒内关闭，现版 130 通过，旧断言 1 仍不通过。

  - `timer_script` 增补 Zig script.zig:3283 的 TERM 回滚，失败和后续成功回调均保留原值，双端各三轮通过（rc25-timer-win.log、rc25-timer-linux.log）。独立 EXE 与 Linux 解包程序指定不存在的通知助手，复用 OSC 99 分片红色 PNG 上传，两个平台均在终端退出前观测到创建和删除同名图标（rc25-notice-failure/win.log、pair.txt）。

- [ ] Server 启停就绪、Client 创建、多窗口隔离、会话标识、Hosted TUI、跨进程管道、共享发现、观察与输入授权、用户确认、撤销、异常回收。未发布草稿不自动纳入。

  - rc51 候选独立窗口端到端。Windows 定向投递 F7，Linux Xvfb 按键码 73，均实测父子标题一致，网格 83×19、含空格中文配置与目录、环境默认值以及重复 -o 的最后值生效。OSC 7 指向另一中文目录时子进程在那里写出结果，父进程仍在原目录。覆盖值含空格、双引号、等号和末尾反斜杠，退出后两窗口消失。双端各三轮通过，见 build/history/rc51child.c、rc51spawn.ps1、rc51spawn.sh、rc51spawn-{win,linux}{1,2,3}.log。Linux 默认 Ctrl+Shift+N 另验通过。rc51keys.log 证实本机 xdotool key F7 会发出 Mod1+F7，显式 Alt+F7 绑定通过，裸 F7 由 XSendEvent 与键码输入分别验证。

  - rc53 对照 hosted.zig 的 checkClientDirectory 和 checkScriptDirectory。两端修复前第一次 termole.run 均返回测试失败码 71。带 --script 的内部窗口请求附带客户端绝对基准目录，服务端按窗口线程保存，未改进程工作目录。旧客户端缺少该字段时沿用原行为，新客户端托管脚本需配套新版服务端。回调内设置的相对目录在启动子进程前解析，连续两次访问中文目录返回 42，切回点目录后两个托管客户端（含 -E）及独立窗口各得 43、44、45。脚本从兄弟目录加载，项目同名模块不得执行，Windows 大小写别名、Linux 点路径别名均只执行一次。用 termole.reload 验证重载，未代替旧版外部 reload PID。
  - rc53-san.log 发现 Linux 托管及独立进程退出时各有 320 字节 Fontconfig 残留。在主入口等全部窗口任务返回后调用 FcFini，未抑制泄漏。rc53final-san.log 的 hosted_io 开启 ASan、UBSan 和泄漏检测连续三轮通过。Linux rc53final-linux-all.log 122/122，Windows rc53-editors、rc53-other 共 172 项通过，锁屏四项在 rc53-desktop 补验通过。

  - rc54 实测旧 Zig Windows reload PID，见 build/history/rc54-isolated.ps1 和同名日志。非法参数返回 2，空服务端及只有无配置源窗口分别返回 1（WindowNotFound、NoConfigSource）。混合三个窗口时逐一损坏两份 TOML 均返回 1 且两标题保持原值。修复后返回 0，两标题更新，无源窗口仍在。独立脚本出错时保留旧标题，恢复后收到 reload。仅设 XDG 不能排除用户目录回退，-T 也计入覆盖项。用户已确认补齐 reload PID，按进程内有来源的窗口共同校验。
  - 现版 hosted_io 验证脚本内重载失败后保留旧定时器和共享值，并从旧定时器重试。以文件标记确认候选实际执行并拒绝，重试成功后共享值清空，三窗口目录断言继续通过。Windows 测试同时隔离 APPDATA。双端 Release 各三轮，Linux ASan/UBSan 含泄漏检测三轮通过，见 rc54-multi-{win,linux}.log 和 rc54-san.log。未据此判定跨窗口原子重载通过。

## 应用验收

Windows editor_helix_shell 曾在启动前因临时目录重名失败（build/history/appid-first.log）。编辑器测试改为独占新建目录，遇到残留的同名目录时尝试新后缀，避免复用其他测试的数据。双端复跑通过。

Windows 和 Linux 各六项 `editor_*` 测试连续三轮通过。Windows 使用 Neovim 0.13.0、Helix 25.07.1、lazygit 0.69.0，Ubuntu 使用 Neovim 0.11.6、Helix 25.07.1、lazygit 0.57.0。直接和 shell 启动均验证编辑器插入中文、100×30 缩至 80×20 后重绘、保存的 UTF-8 与原 CRLF 完整一致。临时 Git 仓库的差异标记在 120×35 和 100×30 均可见。shell 路径等待新的行尾提示符，核对后续命令、退出码、光标和鼠标模式。证据为 PTY 和会话帧，未覆盖桌面输入法。

Windows 配置 CMake 时找到 `fzf.exe` 后启用 `t06_fzf`、`visual_fzf_interaction` 和 `visual_fzf_standalone`。0.75.0 实测真实 ConPTY，按上下键切换高亮，Esc 返回 130，第二次输入 `ban` 只剩 `banana`，Enter 返回 0，随后 CMD 收到 `hello` 并正常退出。`build/audit-win/fz-*.bmp` 记录嵌入和独立窗口的主屏、移动、筛选和恢复。取消和确认后下半区非背景像素均为零，光标在预期单元格。独立窗口按实际 DPI 捕获 81×25 网格，逐字节验证回传行。候选文件使用 CRLF，避免 CMD 分组 echo 管道添加尾空格。三项各连续通过五次。

Ubuntu 26.04 通过真实 PTY 验证 tmux 3.6、fzf 0.67.0、htop 3.4.1、btop 1.4.6，各连续五次通过。后三者从 Ubuntu 软件源解压至 `build/history/ubuntu-apps/usr/bin`，通过 CMAKE_PROGRAM_PATH 注册。tmux 实测分屏、切换、放大和还原。状态栏移到新底行时，窗格内首次 stty 仍可能是旧尺寸，验证最终稳定为 39×124。POSIX 会话在同一锁内改变 PTY 和网格尺寸，避免读取线程提前处理新尺寸的重绘。fzf 回传 banana，两种监视器放大到 132×44 后核对末行内容和两次刷新。四项均核对退出码、主屏、可见光标、鼠标模式和后续输入。未据此判定 X11 像素和按键事件通过。全套 Windows 51/51、Linux 57/57。

- [ ] CMD、Clink、PowerShell 7、fastfetch、WSL、Bash/Zsh、fzf、Neovim、Helix、lazygit、tmux、htop/btop 逐一完成启动、实际操作、结果和退出恢复验证。

  - rc46 独立 fzf 退出检查分开记录进程等待、取码、取消、选择和后续输入错误。仅加诊断复跑 60/60 未复现 rc45 退出失败。build/history/rc46-prefix.c 对照仅输入 b 时已经唯一匹配 banana，旧截图检查放行，新检查识别输入格 93/264/0、光标格 0，等待补齐 an 后 93/78/69、光标格 264 才提交。保留原快速输入和选中内容、后续 hello 断言。rc46-check.log 三种 fzf 各 20/20，首轮退出失败原因仍未证实。

## 性能、稳定性和发布

- [ ] 通过统一隔离入口串行验证 Linux ASCII、Unicode、CSI 和长转义吞吐。对照 Kitty、foot、WezTerm、Alacritty，分开报告写入返回、终端吞吐及呈现延迟，复测交互延迟、滚动历史和重排内存，完成集成后的 Windows/Linux 全回归。宿主前台无本次范围和时段授权时保持待验。
  - `build/burst-cross-9b74/results` 保存 aab2360 加侧对话改动的初测。Linux 五轮中位 ASCII/Unicode/CSI 为 60.8/55.4/47.7 MB/s。Windows CSI 写入返回下降约 2.3%，涉及不同 GUI 版本，待同版本复核。旧记录 Linux 114/114，Windows t17_wsl 因访问被拒未验，均不能替代集成回归。

- [ ] 按[渲染加速分阶段计划](render-acceleration.md)完成分段测量、SIMD 与局部更新、共享绘制数据、双平台 GPU 合成、降级恢复和候选包验收。原有失败、超时和未验证项继续独立跟踪。

`dialog-check-preview` Windows 包复制到干净临时安装目录后哈希一致，弹窗、鼠标、fastfetch 彩色与单色、通知、透明度与托管通过。工作区副本 `-C` 和默认桌面窗口测试通过，但直接从工作区在私有桌面启动时 `windows_dialog_app` 与鼠标探针均返回 `0xc0000142`，未进入测试交互。相同 SHA-256 的构建、分发及临时安装目录副本均能启动，原因待查。

78e7835 干净构建证据在 build/history/clean-78e7835。用 git archive --format=tar 导出，Windows 用 System.Formats.Tar.TarFile 解包以保留中文路径，Linux 用 tar 解包。两端在新临时目录以 Release 构建并运行 release_artifact，仅复用外部应用测试的路径。win.xml 81/81，linux.xml 78/78，无跳过。Windows 单文件 SHA256 7187779a4f3e5479eb82f1a33df1d5cc3639751e254e540a13b11e4d880b4a77，Linux 压缩包 SHA256 585b1e94f6e9354c23933934299794ffd0a3c3b2ec6cd4b338d266e7259ee8e9。两端制品复制到独立目录验证哈希、版本、许可、配置、窗口和管道。Windows 仅保留系统 PATH 复跑 t02_cli_no_console、t26_cli_parallel 通过，旧版三项构建检查见 checks.log。Linux 清除 LD_LIBRARY_PATH，在私有 Xvfb 下用解包程序验证按键和 Bash 历史搜索。该包依赖 Xrandr，最高版本符号为 GLIBC_2.38 与 GLIBCXX_3.4.31，见 linux-libs.txt 和 linux-symbols.txt。此轮为本地预览，未发布或回下载。

61d0ec4 源码归档试构建见 build/history/clean-61d0ec4。两端在独立目录从 git archive 解包构建。旧 C t02_cli_no_console 与 t26_cli_parallel 使用原程序和原脚本对 Windows dist/termole.exe 直接通过，见 original-c.log、no-console.log 和 parallel.log。Linux 首轮 76/77，Windows 的 core.autocrlf=true 使归档中的 tests/x11_wm.sh 携带 CRLF，dash 报 Illegal option。新增 .gitattributes 固定 Shell 脚本 LF。Windows 首轮应用测试在系统 TEMP 目录失败，Helix 无法初始化日志，lazygit 明确报告临时目录不可写，见 win.log。Windows 自带 tar 还把主题.js 解成错误名称，导致 config 失败。3c46907 使用同一份 Git tar 源码，Windows 用 System.Formats.Tar.TarFile 解包并将 TEMP、TMP 指向独立工作区目录，两端均从空目录重建并打包。Windows 80/80、Linux 77/77 无跳过，见 build/history/clean-3c46907/{win,linux}.xml。加入 PTY 环境修复后直接运行 v0.1.1 的 CheckDeps 和 CheckSize 通过，见 build/history/current-size.log。

本地打包演练使用 7e2bf83 的程序代码和新增 release_artifact 目标。Windows x64 单文件在 build/history/local-preview/win64/termole.exe，SHA256 e77edff85754a71fb488545bf5e4e9fa143a784750463573af2306471d14c161。Linux x86-64 在 build/audit-linux/dist/termole-linux-x86_64.tar.gz，SHA256 c11b25df3af5c1cc875840cf2ddbc8a0a6afb2dc9ce85de84af09012c467543e，归档清单仅 termole。两端在独立目录使用系统 PATH 验证校验值、版本 0.3.0、许可证、配置检查、窗口与 pipe_stream_test，Linux 另在 Xvfb 复跑 x11_readline 的原始键和 Bash 历史搜索。Debug 参数被打包脚本拒绝。制品来自现有 Release 构建树，尚待干净候选提交重建、正式发布与回下载验证。

Windows 迁移 v0.1.1 两项 T21 延迟测试，运行 `ctest --test-dir build/audit-win -R visual_t21_latency --repeat until-fail:4 -V`。两种窗口各 20 次交替 WM_CHAR，观察客户区 (80/160/240,80) 红绿切换，计时后保存 BMP 和工作集。独立窗口用空 TOML 隔离配置。初始蓝色帧另查矩形外 (80,300)，定位后仅首帧允许重试刷新，启动数据不作冷启动结论。

改动前嵌入与独立中位数 47.28/46.57ms。读线程每窗口最多挂起一条输出通知，绘制前重新允许通知，保留 33ms 轮询。改动后各连续通过四轮共 160 帧，各轮中位数 15.45–15.71ms，详见 build/latency{,-wake,-final}.log。以 `windows_latency.exe <程序> <旧版 termole_visual_child.exe>` 同机对照独立窗口，旧 C 和当前版各 20 帧，中位数 15.81/15.52ms，P95 31.60/16.39ms。Zig 加 --single-window 读取顶层客户区，矩形内外均为蓝色背景，5 秒内未验证首帧，不能判断输入性能。见 build/audit-win/t21-{legacy,zig,current}.log。Windows 35/35、Linux 33/33。三版完整性能对照仍未验收。

Linux 在独立 Xvfb 运行 `ctest --test-dir build/audit-linux -R x11_latency --repeat until-fail:4 -V`。真实 X11 按键经 PTY 子进程回写，按 Windows T21 的三个采样点检查 20 帧交替红绿。只等 X11 连接时四轮中位数 19.87–19.95ms，P95 35.38–35.87ms。改为同时监听非阻塞 eventfd 后中位数 2.29–2.34ms，P95 2.39–2.67ms。日志 build/latlinux-{before,after}.log。采样间隔 2ms，虚拟显示结果不代表实体屏幕延迟。posix_interactive_contract 验证空闲无信号、输出通知、禁用回显后静默退出仅唤醒一次、关闭释放描述符。无通知描述符时保留 16ms 轮询。Windows 35/35，Linux 34/34。

Windows t21_idle_paint 对照 v0.1.1，窗口失焦并稳定 1.5 秒后采样 5 秒。Direct2D 首轮出现过 1→2，原断言独立复跑三次为 1→1，无法据此确定原因。为排除启动时序干扰，现先要求 CMD 执行带转义符的探针，再保持原 1.5 秒稳定期和 5 秒观察期。唤醒同样要求执行后的文本，不能由输入回显满足。连续三轮均为 2→2，见 build/history/d2d-ready-idle.log。修复前 paint_count 从 32 到 139，修复后从 2 到 2，输出 T21-LATENCY 后再次绘制。窗口定时检查只查文档状态、尺寸和闪烁相位，仍保留 33ms 轮询。此项只证明空闲绘制次数和输出唤醒，CPU 与输入延迟需另测。Windows 33/33、Linux 33/33，见 build/theme-{win,linux}.xml。

593811b 独立工作树 Release 候选包在 build/history/candidate-593811b。Windows 单文件 SHA256 38a9d6a9427987514abf8bc3996ffb6edd766cb1894bf2ba90a4b1278feda941，Linux tar.gz 38758407caeb648580d4c640038c50b882751199e0d39ed38fd661f9ca0c8685。摘要与构建输出一致，压缩包只含 termole，解出与原程序逐字节一致。Ubuntu 复用本地 HarfBuzz、curl 开发文件，第一轮 117/117。补入 XCOMPMGR 和 ZSH_PROGRAM 后 119/119（build/history/clean-linux-all.xml）。解包后 PATH=/usr/bin:/bin，Xvfb 下按键、Readline、Zsh 历史、30 位色和 fastfetch 回放 5/5（linux/smoke.xml）。

Windows 首轮 167/170，旧头消费者、fzf 独立窗口和 control_keys 原样复跑 3/3（clean-win.xml、clean-retry.xml）。旧 SDK 测试在输出文件创建后即读，可能早于实际写入。适配器在原 5 秒期限内等待 SDK-PASTE-OK 并保留原断言。两套 T22 均通过。第二轮误将生成的 CTest 清单移到子目录且未设置可写 TEMP，151/170，缺少相对路径夹具和临时文件写入失败等见 clean-win-second.xml。

第三轮原构建目录 169/170，无跳过（clean-win-third.xml）。control_keys 的 Ctrl+A 编码与后续输入失败，隔离测试桌面后连续 20 次通过（control-20.log）。候选包首次放在工作区，fastfetch 彩色、单色及窗口边缘通过，私有桌面启动失败。换同哈希普通用户临时目录后 PowerShell 5 通过，再将 PATH 中不存在的 PowerShell 7 路径替换成本机实际目录。最终七项通过，含两种 PowerShell 默认与显式绑定 Ctrl+R（build/history/smoke-third）。

Windows 三版交替试测见 build/history/baseline593/bench.c 和分轮日志。旧 C Release、Zig ReleaseFast、593811b Release 各 6 次，首轮分别 405、317、4166 ms，未清系统缓存，不计为冷启动。其余每版 5 次，每轮 20 键、1 秒空闲、两批各 1 万行 78 字节至可见帧。下表为中位数/P95，CPU 为 GUI 进程两批合计，内存和资源取第二批后。各版本空配置，程序路径和默认网格不同，需同路径条件和同网格复核。

| 版本 | 启动 ms | 按键 ms | 万行 ms | CPU ms | 私有 MiB | 句柄 | 线程 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| C | 215.60/242.22 | 21.70/34.58 | 77.78/98.41 | 62.50/109.38 | 43.20/43.54 | 810/811 | 21/21 |
| Zig | 238.96/289.72 | 15.35/18.61 | 28.99/42.77 | 46.88/46.88 | 83.54/84.93 | 1105/1107 | 22/23 |
| 593811b | 437.24/2246.78 | 14.58/17.69 | 118.99/123.96 | 250/265.62 | 17.68/17.73 | 249/249 | 10/10 |

已确认按键、万行和启动分别以同机同网格较快旧版 P95 的 1.2 倍为上限，扩大样本验证。

80×24 对照由子进程核实实际尺寸，各程序复制到同一临时根目录。原实现见 build/history/bench-grid，全屏滚动复用行后见 bench-ring。新版万行中位/P95 从 104.87/119.61 降到 49.19/57.69 ms，两批 GUI CPU 中位从 203.12 降到 109.38 ms。优化后同轮旧 C 万行 66.63/79.38，Zig 26.62/41.10 ms。新版按键 14.22/18.24 ms，私有内存 17.69/17.86 MiB。移动窗口并丢弃原像素的首帧观测出现 25.7 秒异常，分段计时确认窗口已出现，待排除采样影响。临时脚本将等帧时限从 5 秒增至 30 秒时，首次请求重绘相应推迟到 25.15 秒，不可直接作为启动门槛。

滚动回归另用 build/history/row-check.cpp 对 593811b 与新核心逐步比较两万步随机操作。快照的光标、历史长度、字符、前景色、宽度和组合字符数量输出逐字节一致（row-compare）。Windows 第四轮 168/170，组合窗口被 Chrome 遮挡，嵌入鼠标首报附加 Alt。测试恢复背景和前景置顶顺序并清空隔离线程的修饰键状态。滚动改动后全量 170/170，无跳过（ring-win.xml）。Linux 首轮 118/119，弹窗原用例复测 4/10 失败，诊断轮 3/20 均在缩放后点击未归还焦点。ConfigureNotify 后先应用新布局再处理后续点击，连续 30 次及全量 119/119 通过（dialog-fixed-repeat.log、dialog-fixed.xml）。

Linux Debug 核心 20 项开启 ASan、UBSan 和泄漏检查。software_test 的 mask 只给 16 个像素，4×4 字形按双列读取越界，见 ring-san.log。测试缓冲按所用最大 8×12 双列分配，san-fixed.xml 20/20。

fac2f67 后优化普通单列字符覆盖，避免先写空白再写正文，保留宽字符头尾清除。首帧诊断见 build/history/bench-ring。客户区 DC 采样在子进程写入后仍可能读到旧像素，取消窗口移动后 6 次中 1 次超过 30 秒。桌面合成采样 6 次为 216–239 ms。旧 Zig 在 125% 缩放时原点虚拟坐标 408×219，实际为 510×274，导致 bench-visible 前四轮 Zig 超时。移动到原点后重新观测到目标色块。诊断数据不用于正式判定。

3b29a71 同源工作区 Release 再测。build/history/bench-physical 下 bench.c 由 T21 扩展，进程使用 Per-Monitor V2，在桌面 DC 上核对三个目标点及背景并检查窗口归属，不移动窗口或请求重绘。原始日志、rounds.log 和 samples.csv 共 63 次成功，三版交替，每次由子进程确认 80×24。首轮单列，其后每版 20 次启动、400 次按键、40 批万行，P95 取排序后向上取整的第 95 百分位。显示数据包含合成与逐点采样，不等同于程序内部渲染用时。编译路径与正式独立构建不同。

| Windows 桌面实测 | 旧 C | Zig | 当前 | 已批准上限 |
| --- | ---: | ---: | ---: | ---: |
| 首轮 ms | 443.40 | 383.70 | 476.93 | 未清缓存，单列 |
| 启动 P95 ms | 347.65 | 352.53 | 226.56 | 417.18 |
| 按键 P95 ms | 41.52 | 41.93 | 41.95 | 49.82 |
| 万行 P95 ms | 142.57 | 95.85 | 95.75 | 115.02 |
| 两批 GUI CPU 中位 ms | 62.50 | 46.88 | 78.12 | |
| 两批后私有内存中位 MiB | 42.59 | 84.04 | 17.85 | |
| 句柄/线程中位 | 807/21 | 1102/22 | 249/10 | |


3b29a71 独立工作树（build/history/clean-3b29a71）两端 Release 通过 Windows 170/170、Linux 119/119，跳过和禁用均为 0，见 build/history/rc3-win.xml、rc3-linux.xml。Linux 核心 ASan、UBSan 与泄漏检查复跑 20/20（rc3-san.xml）。rc3-compare 两份 20000 步快照日志 SHA256 同为 1c899f5cc62612990978e7a20762a3b30feb1b2c6d29bf30811c2e007d7e4f85。Windows bench-physical/million.log 每万行验证一帧，100 批均通过，从第一批到第 100 批私有内存 18501632→18538496 B、句柄 249→249、线程 10→11。

两端 release_artifact 候选在 build/history/candidate-3b29a71。Windows termole.exe SHA256 164dc30809d617e56e8986e44364015974616a015b7d49800b0466beab0589fd，普通目录同哈希单文件精简 PATH 下验证 fastfetch 彩色、单色、边缘、Clink 和两版 PowerShell 默认与显式 Ctrl+R，8/8（smoke-rc3）。Linux tar.gz SHA256 70dbfb6849b0e0e789185a4af9fc52f437dfd0db55118256ef713c25dd266c39，解出唯一程序逐字节一致，PATH=/usr/bin:/bin 通过 X11 冒烟 5/5（linux/smoke.xml）。该 Windows 单文件 --check-config 自动发现、用户目录和 AppData 两份 TOML 均返回 0，诊断为空。未发布，未验证远端回下载。

24e28f2 的干净 Release 复验覆盖上一轮候选。Windows 172/172（含 Windows Sandbox），Ubuntu 120/120，均零跳过，见 build/history/rc4-{win,linux}.xml。build/history/candidate-24e28f2/ 下 win64/termole.exe SHA256 5abfd1b038af4883f28fd8613baebe776012e19a61c3b35b8f87db798651154b，linux/termole-linux-x86_64.tar.gz SHA256 40d6a7601df25d1851d8f013b1029add51d4d3632698cef4c32bc514816eac78。Windows 无额外 MinGW 运行库依赖，Linux 动态依赖无缺失、无构建路径。独立包 Windows 8/8（含两个 PowerShell 的默认和自定义绑定、Clink），Linux 6/6。尚未发布。

build/history/real-window.c 驱动候选包，使用上述 838AC017 开头的实际 TOML，-e 指定受控子进程。smoke-rc4/real-*.log 四组通过。120 DPI、120×30、单元格 16×31，客户区 1940×950，四边 10px。操作表 1070 是旧行高记录，按同配置 Zig 对照核验高度 950。显式配置与自动发现的 fastfetch 黄绿标签命中 162/240 像素，三个中文字形散列相同且互异，禁色输出无标签色，最小化恢复前后两角及边距检查通过。

build/history/bench-rc4/rounds.log 三版轮换各 21 轮，63/63 均为 80×24 且退出 0。沿用物理桌面可见像素判据。按旧 C / Zig / 24e28f2 排列，首轮启动 457.93 / 393.76 / 485.96 ms，未清系统缓存。其余每版 20 次暖启动、400 次按键、40 批万行，P95（ms）分别为 311.23 / 376.00 / 232.10、42.13 / 42.08 / 42.00、141.07 / 96.20 / 100.05。按同轮较快旧版 ×1.2，上限 373.48、50.50、115.44，均过。每轮两万行阶段 GUI CPU P95 均 93.75 ms，末尾私有内存 P95 为 43.12 / 84.88 / 17.60 MiB，句柄 783 / 1080 / 224，线程 21 / 22 / 11。

补充历史回归（仅测试构建）。build/history/rc4-primary/primary.xml 对应 Windows 窗口四项各三轮通过，17 组手势逐次核对活动选区和内部主选区，逐次松键检查拖动和捕获释放。rc4-merge/{win,linux}.xml 对应 config_include 两端各三轮通过，覆盖导入数量和深度上下界、嵌套覆盖、脚本导入失败回滚、CLI 尺寸覆盖及循环恢复。环境断言比对完整有序列表，未将首项当作生效值。

Windows ABI 3 多行粘贴。build/history/host-input4/triple-export/original.txt 保存旧 C 宿主未适配时从 Shift+Insert 开始的 13 条失败。适配版原断言通过后，host/input.log 仍显示确认后额外 0d0d。旧宿主向 TranslateMessage 投递无扫描码且松开标志为零的按键对，两条都生成 WM_CHAR。修复前 rc4-return/control.xml 取消时子进程报 203。修复后 windows_legacy_input 在离线 Sandbox 校验完整字节，fixed/ 下嵌入 104 条、独立 101 条、各 27 帧。进一步限定仅消费待处理的字符，rc4-return-both/control.xml 两种消息循环、Enter 与 Esc 取消及后续同键输入三轮通过。

db7bdd1 从干净工作树构建。Ubuntu 120/120、解包后 6/6，Windows 独立包 8/8 及真实配置 4/4。build/history/rc5-win.xml 记录 Windows 首轮 168 通过、4 失败、1 跳过，含新增 windows_legacy_input 通过。两个 OSC52 探针移到私有桌面并检查焦点后各连续三轮通过，rc5-osc/control.xml。补验 DECSTR 前后输入法上下文和链接提示，见 rc5-ime、rc5-links。Windows 物理屏幕被 LockScreenBackstopFrame 覆盖，两个恢复测试失败，桌面合成返回 77。隐藏沙箱没有屏幕 DC，可见沙箱的 offscreen、WARP 及硬件恢复均返回 0，rc5-visible 和 rc5-anchor 保留退出码。对照图案避开系统浮层后测得沙箱模糊模式 backdrop=3、fine=0、broad=0，普通透明模式两项均 127。保留首轮失败记录。

build/history/rc5-acrylic/ 使用可见沙箱同一远程桌面（SM_REMOTESESSION=1、协议 2、系统透明效果开启），按 db7bdd1 / 修复版交替各两次验证相同图案。基线两次模糊模式完全遮挡背景，退出 7。远程会话回退逐像素透明后两次退出 0，普通和请求模糊的半透明条纹对比度均为 127，不透明对照均为 0。仅调整测试窗口在被遮挡时的位置，保留像素判据。本机仍待解锁复验。

build/history/rc5-visible 首次诊断 63 轮中三轮被系统窗口遮挡。rc5-anchor 改为启动时固定到左上角并核实像素归属，三版 80×24 共 63/63 轮，1386 个帧样本。暖启动 / 按键 / 万行输出 P95（ms）旧 C 669.80 / 95.37 / 384.68，Zig 809.93 / 95.00 / 484.94，db7bdd1 为 375.88 / 94.90 / 591.89。远程沙箱前两项通过，万行输出超过 461.62 上限，慢样本集中在空闲一秒后的首批。保留该失败和原先本机结果。

  - Zig `vt.zig:215/287/307` 回归发现普通文本写入丢弃底层 Sixel，已区分写字与擦除。Windows 和 Linux 的 `sixel_frame` 各连续通过三次，Linux 检查器 20/20。修复前的独立构建 `6f9e94a` Linux 120/120，Windows 首轮 158 通过、12 失败、3 跳过，保留 `build/history/rc6-win.log`。

  - `6f9e94a` 同一 Windows 二进制单独复跑 12/12 通过，3 项跳过在 Windows Sandbox 的 WARP、硬件恢复和合成测试全部通过。三版轮换 63/63 次，80×24，1386 次可见观测通过。去掉各版首次后，新版启动、按键、万行 P95 为 371.89、94.81、440.77 ms，上限 909.14、113.95、454.76 ms。万行两批 CPU 合计 P95 109.38 ms，高于 C 的 62.50 和 Zig 的 78.12 ms。分段诊断共享内存未连通，不能用来归因。证据 `build/history/rc6-retry.xml`、`rc6-anchor/`。

  - `210da65` 独立 Release（`build/history/rc7-*`）。Windows 170 通过、0 失败，锁屏跳过的 3 项在 Sandbox 通过，Linux 120/120。`candidate-210da65` 解包 Linux 6/6，Windows 独立运行 8/8、真实 TOML 4/4，125% 下字符格 16×31 px，边距 10 px。`rc7-anchor` 三版各 21 次轮换，63/63 正常退出且均为 80×24，1386 次可见观测通过。每版去除首次后，启动、按键、万行各 20/400/40 样本，P95 毫秒为 C 751.43/95.52/451.53，Zig 717.90/94.85/482.82，新版 367.19/94.81/507.42，均低于 861.48/113.82/541.84。新版两批输出进程 CPU 时间 P95 125 ms，旧版均为 93.75 ms，结束私有内存 P95 17.63 MiB，增长 P95 8.07 MiB。沙盒远程显示与物理桌面分开比较。

  - `cfd8ce0`、`c18a0a0` 独立工作树 Release，证据 `build/history/rc8-*`、`rc9-*`。各自 Linux 120/120，Windows 170 通过、0 失败、锁屏跳过的 3 项在 Sandbox 通过。`c18a0a0` 的 Windows 候选 EXE 与构建结果一致，独立验证 8/8，实际 TOML 4/4，Linux 解包 6/6。`rc9-anchor` 三版轮换均 80×24，63/63 正常退出，1386 次可见观测成功。剔除各自首次，启动/按键/万行 P95（ms）旧 C 705.60/95.47/420.04，Zig 809.04/94.90/482.72，新版 370.65/94.73/500.18，门槛 846.72/113.88/504.05。新版万行仅余 3.87 ms，空闲后首批与连续第二批 P95 545.80/180.56 ms，子进程写入 P95 42.08/42.56 ms。两批 CPU 时间 P95 125 ms，旧版均为 93.75 ms。

  - `3426434`、`3e546f4` 各自干净 Release 通过 Windows 170 项、沙盒补测 3 项、Linux 120 项、解包 6 项。Windows 包均通过旧 Zig 两组共 16 次退出码与二进制输出检查、真实 TOML 4/4。`3e546f4` 独立包首次 7/8，单色 fastfetch 进程退出 0 但未取得有效帧，三次原样重跑各 8/8（见 `smoke-rc11` 与 `smoke-rc11-repeat*`），首轮原因未定。`rc10-anchor`、`rc11-anchor` 各 63/63 及 1386 次有效观测，均通过 P95 门槛。`3e546f4` 启动/按键/万行输出 P95（ms）旧 C 659.76/124.37/406.41，Zig 723.17/94.94/449.74，新版 367.38/94.77/465.37，上限 791.71/113.93/487.69。两批输出 CPU 时间 P95 125 ms，旧 C 78.12 ms、Zig 93.75 ms。Windows 与 Linux 的包及校验文件见 `build/history/candidate-3e546f4/`。

  - `454fc99` 在独立工作树构建 Release，Windows 主机 170 项通过，锁屏跳过的 WARP、硬件恢复和合成在 Windows Sandbox 均返回 0，另测离屏恢复通过。Linux 120/120，解包 6/6。见 `build/history/rc12-{win,linux}.*`、`rc12-anchor`。本地 `candidate-454fc99` Windows 单文件冒烟 8/8、个人 TOML 4/4（含真实历史搜索、fastfetch 和窗口边缘），旧 Zig 退出码两组各 8/8，EOF 4/4。未发布。
  - `rc12-eof` 仅在子进程移除 LOCALAPPDATA 强制系统 ConPTY，pipe_stream 通过，旧 Zig EOF 四组均超时退出 90。原始字节对照中内嵌版完整转发 DCS +q5846 ST，系统版仅转发后续标记，不能把系统回退计为等价。另用旧 Zig --blocked-output stderr 积压 65,575 字节，F8 后 WM_CLOSE 独立/托管分别 29/35 ms 关闭且回收任务，退出 130 与旧断言 1 不符。

  - `rc12-anchor` 80×24 三版轮换 63 次，全部退出 0，1386/1386 帧。每版去首次后启动 20、按键 400、万行 40 个样本。旧 C/Zig/454fc99 P95（ms）启动 718.36/818.29/366.52，按键 95.25/95.03/94.93，万行 451.54/385.72/473.08。前两项通过，万行超过上限 462.86。最慢三次写入约 33–35 ms，不能定位提交到屏幕采样间的具体瓶颈。两批 CPU P95 为 109.38/93.75/140.62 ms，私有内存 P95 为 24.89/59.96/17.66 MiB。

  - `efd7089` 干净 Release：Windows 170 项，锁屏跳过的三项在沙盒补测通过，Linux 120/120。Windows 单文件冒烟 8/8、实际 TOML 4/4；Linux 解包首次 Zsh 失败与修正见输入章。rc13-anchor 同条件 63/63，1386 帧齐全。旧 C/Zig/现版 P95（ms）启动 733.89/831.92/368.09，按键 97.87/94.95/94.97，万行 389.71/390.77/360.25，均在同轮较快旧版的 1.2 倍内。两批 CPU 78.12/93.75/140.62 ms，末次私有内存 24.88/59.85/17.56 MiB。

  - `04e5b00` 干净 Windows 主机 170 通过，3 项锁屏跳过在沙盒通过，Linux 120/120、解包 6/6。Windows 单文件 8/8、用户配置 4/4，旧 Zig 退出码 16/16、EOF 4/4、相邻窗口断连通过。rc14-{caller,prompt2,blocked} 强制关闭 10 项仍为 130 而非 1。
  - rc14、rc14b、rc14c 的 anchor 三组各 63/63，合计 4158/4158 可见标记。三组万行现版 P95 分别 475.16、542.83、455.05 ms。合并每版 60 次启动、1200 按键、120 批万行原始样本，旧 C/Zig/04e5b00 P95 启动 710.03/743.40/369.05、按键 95.71/94.95/94.93、万行 389.61/479.51/481.32 ms，万行超出 467.53 ms。见 build/history/rc14*-anchor。
  - `rc15-feed` 隔离 VT 每批 100×7800 字节，前三批预热后取 50 批。交错两轮原版中位 30.47/37.00 ms，按行连续写入 11.66/14.00 ms，仅反映核心。普通字符在右边界、单次字符集切换、插入、组合、宽字符等情形回到标量解码。新增 vt_chunks 双端逐字节与整块比较 1–32 列、换行、REP、颜色、保护、OSC 66、UTF-8 截断等。

  - `83550d4` 从独立工作树构建。Linux 120/120、解包 6/6，ASan、UBSan、泄漏检查 20/20（rc15-linux.xml、rc15-san.xml）。rc15-feed/compare.cpp 通过 C 接口分别链接 04e5b00 与 83550d4，固定种子 412、20000 次输入或调整尺寸，两份日志均为 e2c234a648a7d869a9dd7331827a4f3d895814a450da6107a0678829d5fa1cee。Windows 原始 rc15-win.xml 中 12 项超时或失败、3 项锁屏跳过；相同二进制新临时目录复测 12/12（rc15-retry.xml），再完整复跑 170 通过、3 项锁屏跳过、0 失败（rc15-repeat.xml）。未能确定首轮失败原因。WARP、硬件恢复、桌面合成和额外离屏测试分别在三组沙盒通过。
  - 三组 rc15、rc15b、rc15c 的 anchor 共 189/189 次，全部 80×24，4158 帧。每版合并 60 次暖启动、1200 按键、120 批万行，按序位向上取整。旧 C/Zig/83550d4 的 P95（ms）启动 747.27/769.10/369.73、按键 95.50/95.01/94.90、万行 449.37/479.65/481.10。合并上限 896.72、114.01、539.24 均通过，万行分组 534.77/481.10/451.11，首组超限。合并万行绝对值与优化前接近，较快旧版基线变化影响相对达标。两批 CPU 三版中位均 62.50 ms、P95 均 93.75 ms，末次私有内存 P95 24.89/59.93/17.54 MiB。虚拟桌面结果包含合成延迟，不推算实体桌面绝对耗时。
  - 本地包 `build/history/candidate-83550d4` 的 Windows EXE SHA256 697bef9c3481959d10613550f18fbcad7d2a81eeba0eed2515298fd47a583544，Linux tar.gz 为 191490c53ccc8ae8611618c542047840680025e772ee55adf5cb4db1968f163d。smoke-rc15 的 Windows 包 8/8、用户 TOML 4/4。rc15-{limited,sentinel,eof,caller,prompt2,sib2,blocked} 中退出码 16/16、EOF 4/4、被调用者正常退出 43 两组、调用方退出八组及同服断连均通过。WM_CLOSE 强制关闭仍有 10 组返回 130 与旧 Zig 1 不同，不能据此判定整套历史测试通过。未发布。

  - `b75f09e` 独立构建：rc17-win.xml 主机 170/170，其余三项在 rc17-anchor 通过，Linux 121/121 含 x11_pinyin。candidate-b75f09e 的 Linux tar.gz SHA256 921b5ee47ae59a735be1c3fdd19237ddc661f1e455d3aa7d6e76f8367d06a68a，解包 6/6 和五轮真实拼音均通过（rc17-xim/package.log）。Windows EXE SHA256 57e6004839abd5c4f9dcc6141aafa9f706327a05f3606748e7ea5529a42da292，smoke-rc17 独立 8/8、实际配置 4/4，旧 Zig 退出 16/16、EOF 4/4、断连及回收通过，强制关闭十组仍是 130 而非 1。无正式发布。
  - rc17-anchor 80×24 轮换 63 次全部退出 0，1386 帧命中。每版暖启动 20 次、按键 400 次、万行 40 批，P95（ms）旧 C/Zig/b75f09e 启动 716.41/729.27/367.08、按键 124.16/94.91/94.97、万行 448.99/352.34/415.63，均在较快旧版 1.2 倍内。两批 CPU P95 93.75/78.12/93.75 ms，私有内存 P95 24.86/59.92/17.62 MiB。

  - `e493ab3` 独立构建。Windows 主机 170 项通过，三项跳过的恢复与桌面合成在 rc20-anchor 沙盒通过。独立包 8/8、个人 TOML 4/4（smoke-rc20）。Linux 初测 119/121，旧候选 b75f09e 同样失败。X11 探针在管道接收文件刚创建仍为空时往被测 PTY 打印诊断，使预期第 3、4 行滚成第 4、5 或 5、6 行。隔离子进程 stderr 并区分退出码后两项各连续三轮通过，仅替换探针全量 121/121，解包 6/6。原始与复测见 rc20-linux.xml、rc20-control.log、rc20-pending.log、rc20-fixed.log、rc20-linux-final.xml。
  - `build/history/candidate-e493ab3` Windows EXE SHA256 ff8c143ee0ebc921c59acae08e3d3cc36b0327703bc503effbffa8cb3b11b101，Linux tar.gz SHA256 9f6f3a0b61c210726461bfc1b9679ce3b8a11108c59bd2028f563f8e54c1bad7。rc20-anchor 80×24 轮换 63 次全为 0，1386 帧命中。旧 C/Zig/新版 P95（ms）暖启动 684.22/815.09/390.73，按键 95.19/94.78/94.95，万行 537.47/389.95/407.70，均满足较快旧版的 1.2 倍上限。未正式发布。

  - Linux 在原 20 项 ASan、UBSan、泄漏检查上加入 ft_font，首次发现 320 字节残留（rc25-san.log）。无项目代码的 Fontconfig 最小程序复现，FcFini 后归零（fc25.c、fc25-default.log、fc25-finalize.log）。仅在独立测试进程退出时清理全局配置，未抑制泄漏报告。复跑 21/21，加入标题用例后再跑 21/21（rc25-san-final.xml、rc25-san-title.xml）。

  - `428d87b` 干净工作树 Release（build/history/clean-428d87b）。Windows 6 项编辑器单用工作区 TEMP、TMP，其余 170 项串行，主机 172 项通过，锁屏 4 项在 rc34-anchor 的独立桌面补验，字体 12 帧、WARP、硬件恢复、合成通过。Linux 122/122。清单见 rc34-editors.xml、rc34-other.xml、rc34-linux-all.xml。
  - candidate-428d87b 两端校验值已复核。Windows EXE SHA256 f13709161de0d08e372267afd02f0bea87e18413cf53847fae694b79ab811000，工作区低完整性下初测失败，普通安装目录相同哈希、移除开发工具路径后 12/12（smoke-rc34-min）。个人配置须按实际 120×30、锁定标题和主题色核对，40×8 测试配色断言不适用。显式和自动配置均验证 120 DPI、1940×950、16×31 单元格、10 像素边距与真实 fastfetch 中文及颜色。Clink 和两代 PowerShell 共五组历史搜索通过。Linux 压缩包 SHA256 f8bd81fa8a05a6978bd9f3fb683a6a319b0f400777fdd040e43dfbd4fe93f9bc，解包启动 7/7，扩展测试初次 60/62，补齐测试目录的 stream.toml、stream.js 和 process_reload_test 后 62/62（rc34-package-linux-fixtures.xml）。归档仍只含 termole。

  - `6e8bbde` 当前工作树 Release 全量，见 build/history/rc33-*。Linux 122/122，无跳过。Windows 首轮 176 项中 166 通过、6 失败、4 跳过（win-all.xml）。系统临时目录下 6 项编辑器失败可重现，单独运行无配置 Neovim 写入同样报 E212，工作区编辑器带低完整性标签。仅调整测试进程 TEMP、TMP 到工作区新目录后同名 6/6 通过（editor-alt.xml）。主机锁屏的 WARP、硬件恢复、窗口合成、字体在 rc33-desktop/out-482cc9f4-c767-4e9e-9e4c-e6f8e75e8a58 四项退出 0，字体 12 帧匹配。合并复测覆盖 Windows 176 项，未据此认定发布包已验收。

  - `911653a` 干净 Release。Windows 首轮通知探针占用单实例沙盒，旧输入和私有剪贴板无法启动（rc25-win.log）。释放后串行全量主机 170 项通过，4 项锁屏跳过。rc25-anchor 补验 WARP、硬件恢复和桌面合成均为 0。沙盒字体首轮桌面未就绪返回 77，等待就绪后 rc25-font-recheck 连续三轮 36 帧 RGB 通过。Linux 121/121，解包 6/6。见 rc25-serial.xml、rc25-linux.xml。Windows 独立 8/8 含 Clink 和两代 PowerShell 历史搜索，个人 TOML 4/4（smoke-rc25）。本地 candidate-911653a 的 Windows EXE SHA256 244ee3966eec4ac1bcbc902051cb93cc8a4af84a2cf8befeca1a5e8a3be3330f，Linux tar.gz SHA256 985a8f70fedc84c7bfb5e1351f39cdad00dc29085dd05212534ac7577cd3b618，尚未正式发布。
  - rc25、rc25b、rc25c 的 anchor 共 189 轮退出 0，80×24 观测 4158 帧。每版 60 次暖启动、1200 次按键、120 批万行，旧 C/Zig/新版合并 P95（ms）启动 709.65/816.47/368.03，按键 96.24/94.88/94.90，万行 437.88/446.67/504.57，合并满足较快旧版 1.2 倍。单组万行 468.12/423.64、472.24/462.65、533.76/561.68（实测/上限），前两组超标。首组有并行内存检查，后两组无并行编译。新版空闲后首批 P95 533.20，连续第二批 180.36，首批子进程写入 29.04。首批尾延迟仍有波动。

  - rc26 诊断（不计入验收）：首批万行开始后立即读屏和推迟 80 ms 读屏各 12 次，交错执行，两组最大耗时分别为 570/563 ms，仍出现 BeginDraw 或 GDI 提交长等待。跳过前景背景同色的字形绘制后，配对测试万行 P95 从 398.38 升至 437.69 ms，已撤回优化。配对组 42 轮抓到 924 帧，未记录退出码。保留同色粗体、独立下划线与相邻字形回归，恢复原路径后 software、sixel_frame、gdi_render 3/3，独立桌面三轮 36/36 像素检查通过。

  - rc34-anchor 三版 80×24 轮换 63/63 退出 0，1386 帧命中。每版首轮单列，余 20 次启动、400 次按键、40 批万行。旧 C/Zig/428d87b P95（毫秒）启动 692.58/782.32/368.39、按键 95.36/95.00/94.84、万行 388.68/501.09/500.60，万行超过上限 466.42。新版首批 P95 500.92，第二批 180.64，首批写入 P95 26.81。该轮未通过，保留独立结果。
  - rc35 在候选提交之外补回归。Windows、Linux keyboard 各连续 3/3，Windows gdi_render 3/3。版权字符 VS15 与 VS16 紧邻时斜体前景色对照有四处差异，隔开一格保留斜体右伸空间后再次逐像素比较，字体链和缺失字体的四种样式均通过。

  - rc36-anchor 单独诊断，沿用 rc34 三版二进制（新版 428d87b，不含后续 URL 修复）、80×24 和轮换顺序，仅更改沙盒 VGpu=Disable 并以 WARP 预检，日志提示回退 GDI。63/63 退出 0，1386/1386 帧命中。每版 20 次暖启动、400 键、40 批万行，旧 C/Zig/新版 P95 毫秒分别为启动 782.23/855.60/370.26、按键 95.32/94.98/94.97、万行 473.76/452.23/435.93。空闲 1 秒后首批 480.06/481.08/464.10，次批 211.39/180.73/180.48，首批写入 67.91/20.98/27.35。关闭 vGPU 仍有长尾，不能归因于 vGPU 单一因素。诊断不替代 rc34 开启 vGPU 时万行 500.60 超过 466.42 的失败。

  - rc38-anchor 用 4d23286 工作树 Release，宿主 WARP 探针返回 77，改在启用 vGPU 的隔离桌面以单次 BitBlt 读取同帧检测点。原 80×24 轮换与工作量不变，63/63 退出 0，1386/1386 帧命中。旧 C/Zig/新各 20 暖样本，启动 P95 毫秒 586.94/599.84/203.24，按键 59.37/32.84/32.85，万行 516.48/525.74/484.33。空闲后首批 P95 529.68/536.64/538.66，第一次读屏 499.31/511.04/509.48，首批写入 64.11/25.09/29.32，次批端到端 110.35/81.81/54.86。首批仅一次读屏即命中 10/11/12 例，读屏等待与程序绘制重叠，不能直接相减。采样方式改变，本轮仅诊断，保留 rc34 超限。
  - Windows visual_t21_latency 嵌入和独立、Linux x11_latency 各连续 4/4 通过。原 20 键后增加 1 秒空闲、连续两批各 100×100 行和结束变色，分别计时总耗时及读像素耗时。rc38-anchor/windows.log 和 linux.log 合计 240/240 键、24/24 批。宿主独立窗口复现 447.159 毫秒中读取客户区占 442.065 毫秒，此处不是解锁桌面可见帧。Linux Xvfb 八批 26.061–43.008 毫秒。

  - 275dd3b 独立工作树 Release，Windows rc41-editors.xml 6/6，rc41-other.xml 166 通过、4 项锁屏跳过。rc41、rc41b、rc41c 的 anchor 各补验字体桌面 14 帧、WARP、硬件故障恢复、透明合成，合计覆盖 Windows 176 项。Linux rc41-linux-all.xml 122/122，解包后冒烟 7/7、补齐测试夹具后 rc41-package-linux-fixtures.xml 62/62。smoke-rc41-min 精简 PATH 12/12，含用户 TOML 显式与自动发现、fastfetch 彩色/单色及边缘、Clink 和两代 PowerShell 历史搜索。自动发现 120 DPI、1940×950、16×31、边距 10 px。候选文件见 build/history/candidate-275dd3b，Windows EXE SHA256 99e7c361cc08ed5b87521a712b7961863b706c7e57e20cbf79dbe5070705bcf6，Linux 压缩包 3d20a1bc404bcc4737dca10b7dd7a887016a23f37e287086d10767b4dd0223bc。
  - rc41 三组固定原 GetPixel 观测器、开启 vGPU、80×24 轮换。189/189 退出 0，4158/4158 帧。每版 60 次暖启动、1200 键、120 批万行。旧 C/Zig/新版合并 P95 毫秒为启动 745.318/846.605/387.468，按键 95.312/94.923/94.881，万行 446.761/358.940/471.486，超过 430.728 上限。分组万行实际/上限为 384.79/577.71、512.85/443.44、190.13/227.23。新版首批写入 30.33，首批端到端 512.85、次批 180.97。仍未达标。复算 `./tests/compare_latency.ps1 -Directory (Get-Item build/history/rc41*-anchor/out-*).FullName`，见 build/history/rc41-p95.csv。脚本用未舍入值比较，核对四个程序及启动脚本哈希一致、轮换顺序和每个观测点。已复现 rc34 超限并验证拒绝重复组、混版、缺帧和按键序号重复。

  - rc42 修改终端整屏滚动，历史达到上限且行长相同时复用淘汰行，清空活跃网格时归还长组合字符缓冲。reflow、sixel_frame 覆盖仅一行历史、批量滚动、提示符、换行、宽字符、长组合字符、超链接与持有的图块快照。Release Windows 主机 172 项通过，锁屏跳过四项在三组隔离桌面各补验通过（字体 14 帧），Linux 122/122。Linux ASan、UBSan 与泄漏检测 search、reflow、sixel_frame 三轮 9/9。日志见 build/history/rc42-*.log。
  - build/history/rc42/core.cpp、allocation.cpp 直接对照 275dd3b 与修改后静态库，80×24、默认历史 1000 行，连续两批各 10000 行。Windows、Linux 的 C++ 分配计数首批 10604→1651，第二批 10625→625，第二批累计请求 77120000→320000 字节，不代表常驻内存。先后试过逐格重建、清空再复制和仅批量清空，均有性能波动。最终 wswap、lswap 交替对照各 40 暖样本，首批/次批 P95 毫秒 Windows 25.60/23.96→25.05/20.46，Linux 12.80/11.76→12.92/10.12。10000 行历史首批 Windows 51.23→54.71、Linux 12.26→15.33，未见稳定改善。
  - rc42、rc42b、rc42c 三版原 GetPixel 对照 189/189 退出 0，4158 帧命中。tests/compare_latency.ps1 复算 build/history/rc42-p95.csv，旧 C/Zig/修改版合并 P95 毫秒启动 747.00/859.60/390.00，按键 95.26/94.85/94.88，万行 442.94/452.51/461.00，合并均在 1.2 倍内。分组万行实际/上限 434.13/462.51、464.41/531.52、450.46/428.23。第三组超限，脚本返回 1。空闲后首批 P95 534.53、次批 179.99。仍需解决首批长尾。

  - rc43 在两端 reflow 复现 46aafe6 的等长行移动赋值会保留旧组合字符缓冲。改为清空淘汰行的单元格再在原空间移动构造。新增 0/1/31/1000 历史、1/79 列交替、连续四次覆盖检查。build/history/rc43/history.cpp 在 Linux 连续写 12000 行，每 6000 行中首 1000 行含 16 个组合标记。第 12000 行时旧版 79000 个额外缓冲容量合计 7584000 字节，修复版为 0，此为字符容量非 RSS。两端普通万行第二批仍为 625 次 C++ 分配。Windows Release 主机 172 项加 rc43-desktop 补验 4 项（14 帧字体），Linux 122/122，ASan、UBSan 和泄漏检测三项三轮 9/9，见 rc43-*.log。
  - rc43-desktop 的 control.log 为独立纯色 Win32 窗口诊断，未启动 Termole，无 PTY、VT 和子进程写入。build/history/rc43/control.c 复用 rc25-anchor/bench.c 的 wait_frame，交替静止与 GDI 改色各 30 轮。静止 1 秒后三点 GetPixel 读回 P95 469.093 ms，紧接着再读 95.406 ms。改色 GDI 绘制含刷新 P95 0.665 ms，读回 452.866 ms，再读 95.283 ms。60/60 轮颜色命中。可独立复现环境长尾，不能据此扣减三版延迟或将 rc42c 超限改判通过。

  - rc44 复验 7f8f1af 的 Release，EXE SHA256 6fc93ec654e75cdbe47620388f346698b499e38ad7ebf9f7a737b381250b42e0。宿主探针仍返回 77。隔离桌面原 GetPixel 方法 rc44、rc44b、rc44c 三组轮换 189/189 轮，4158 帧，四项桌面检查各通过三次。每版 60 暖启动、1200 键、120 批万行，旧 C/Zig/新版合并 P95 毫秒启动 769.286/862.717/392.851，按键 95.311/94.995/94.999，万行 448.721/389.391/475.817，较 467.2692 上限慢 8.5478。各组万行实际/上限 475.82/538.48、508.62/464.71、371.36/460.14。第二组及合并超限，tests/compare_latency.ps1 返回 1，见 build/history/rc44-p95.csv。
  - 独立诊断 build/history/rc44/paired.c、analyze.ps1 与 rc44-paired。横向布局有系统窗口遮挡，已拒绝。三版窗口沿左侧纵向轮换，校验采样点窗口归属、80×24 网格和启动背景，发键顺序轮换。一次 BitBlt 同时读取三个窗口的九点，60/60 轮，4140 条完整记录。旧 C/Zig/新版按键 P95 毫秒 35.443/35.407/35.421，万行 518.058/518.501/518.281，首批 531.296/524.086/523.950、次批 123.210/94.236/94.207。首批超过 300 ms 的 29 轮全部三版同时超过，次批均未超过。此对照共享读屏延迟与 CPU 竞争，仅验证长尾相关性，不替代独立验收。

- [ ] 三版冷暖启动、CPU、内存、线程、句柄、吞吐、重绘、输入延迟、历史增长。测基线后确定门槛。持续输出、重复开关、多窗口、内存越界和泄漏检查。
  - rc47 Windows 宿主前台同机对照通过。ff58b24，Release EXE SHA256 8fd1f463e31c41d8407c55ca7e07d0d4f732c9f41414b09eb8e1d483ef03e621。沿用 rc25 的旧 C、Zig、bench.exe 和轮换顺序，run.cmd 仅调整运行和输出目录。80×24 三组各 63 轮，189/189 成功，4158 个按键与万行帧命中。每版排除每组首次启动后 60 次启动、1200 键、120 批万行。tests/compare_latency.ps1 分组及合并 12/12 通过，返回 0，见 build/history/rc47{,b,c}-anchor、rc47-p95.csv。合并 P95 毫秒旧 C/Zig/新版及较快者 1.2 倍上限如下。

    | 指标 | 旧 C | Zig | 新版 | 上限 |
    |---|---:|---:|---:|---:|
    | 启动 | 382.701 | 417.308 | 272.899 | 459.2412 |
    | 按键 | 44.386 | 43.869 | 45.295 | 52.6428 |
    | 万行 | 147.428 | 101.125 | 99.849 | 121.3500 |

  - rc47-resources.csv 同批进程第二次万行后的 P95，旧 C/Zig/新版累计 CPU 毫秒 421.875/421.875/250，私有内存 MiB 43.273/84.703/17.625，峰值工作集 MiB 58.938/64.156/35.328，句柄 808/1104/249，线程 22/22/11。新版按键后到第二批结束私有内存增量 P95 为 8.223 MiB，两批结束之间增量最大为 0。此结果不覆盖长期泄漏或冷缓存，保留 rc44 隔离桌面的超限记录。

  - rc68、rc68b、rc68c 三组独立 vGPU 沙箱复验 a75e087（宿主输入桌面探针返回 77）。rc44 原版程序、bench 和 run.cmd，189/189 次 80×24 轮换、4158/4158 个按键及输出帧。每版暖启动 60 次、按键 1200 次、万行 120 批。合并 P95 毫秒启动 386.092 ≤ 880.8588、按键 94.641 ≤ 113.6544、万行 526.598 ≤ 562.8192。分组万行 501.127 > 428.1144、571.845 > 537.4116、510.414 > 465.2712，验收脚本退出 1，不能放行。
  - tests/compare_latency.ps1 -TraceCsv 可导出子进程分段，rc68 全部 12 行统计与原计算一致，rc47 旧宿主记录仍返回 0。build/history/rc68-timings.csv 中首批与次批新版耗时 P95 分别 571.845、180.083，写完标记至观测分别 547.474、160.559，包含终端处理、合成和读屏，未扣减。rc68-resources.csv 第二批后旧 C/Zig/新版累计 CPU P95 毫秒 359.375/328.125/218.750，私有内存 MiB 24.883/59.914/17.594。

  - rc69 系列在独立 a75e087 工作树加 QPC 内存探针，五组 80×24 各 21/21 成功，诊断不替代 rc68。每组排除首轮。rc69b 静置后首批 VT 累计 P95 22.679 ms，最终帧绘制返回 P95 417.659 ms，读屏命中 P95 495.060 ms。rc69c 同色字形省绘使栅格化 P95 从 412.929 降至 7.892 ms，但 SetDIBitsToDevice 累计 P95 从 3.249 增至 327.681 ms。rc69d 加 8 位 DXGI 仍需 498.862 ms 才观测到，未采用这两项实验改动。
  - rc69e 恢复原 GDI 和字形逻辑，终端 .text 与 rc69b 哈希相同。仅探针延后 80 ms 开始读屏，首批绘制返回 P95 421.330 ms，次批 29.807 ms。第 2 轮首批 SetDIBitsToDevice 在 7.834 ms 进入、461.238 ms 返回，首次读屏 84.208 ms 才开始。证据指向静置后首个图形调用阻塞，不能把延迟全部归因于探针或 VT。详见 build/history/rc69-probe、rc69-analyze.ps1、rc69[b-e]-phases.csv。宿主输入桌面仍返回 77。

  - rc70pack 同一干净提交 b6e7a5b。Windows SHA256 4E2608214C43CB50F1BB62ECACBF35EB0E776AAD3CF1E66C050B18CB5B4E2476，173 项直接通过，4 项隔离桌面补跑通过（透明回退），最小 PATH 12/12、托管和窗口几何通过。Linux SHA256 f6275cd9b0b4b504f28d75e992da763e901afc687f6b9f32a950507c6bcd29ac，122/122，解包 7/7、配套夹具 62/62。
  - rc70、rc70b、rc70c 原三版 vGPU 沙箱轮换，宿主探针仍返回 77。189/189 完成，4158 帧命中，build/history/rc70-p95.csv 合并 P95 毫秒启动 388.415 ≤ 908.712、按键 94.671 ≤ 113.6688、万行 527.538 ≤ 574.0344。前两组全部达标，第三组万行 518.081 > 454.5312，脚本返回 1。rc70-resources.csv 第二批后旧 C/Zig/新版累计 CPU P95 毫秒 343.75/359.375/203.125，私有内存 MiB 24.895/59.906/17.051。

- [ ] 所有适用历史及新增回归通过，用户配置、fastfetch、Clink/PSReadLine/Readline 搜索通过，无未经确认退化。Windows/Linux 从候选提交干净构建，独立验收后正式发布，回下载验证。

  - rc48 从干净工作树 52f7bc6 生成 0.3.0 候选，build/history/candidate-52f7bc6。Windows EXE SHA256 64c7f89346c904a4a5b767c659b69653b476bd83d7f6aa095a940cf8ed00495a，Linux tar.gz 97089cbf1bcc30731fe7124d41ce81e55ddf38664b48acf2af5191fbdc3032e0。两端校验通过，Linux 122/122，解包后 7 项与含夹具的 62 项均通过，见 rc48-linux-all.log 和 linux/{smoke-seven,package-with-fixtures}.log。Windows 独立 EXE 12/12，含 Clink、两种 PowerShell 默认与绑定、个人 TOML 显式与自动发现、fastfetch 和边缘，见 smoke-rc48-min/results.txt。
  - Windows rc48-editors、rc48-other 首轮共 175/176，字体 8 帧 RGB 不符，复跑前 22 项再现。STATIC 默认命中透明，直接要求 WindowFromPoint 会令原先通过的 6 帧也失败，旧诊断 0/9 不能证明遮挡。测试窗口增加 SS_NOTIFY，桌面场景创建时置顶，截图前后各验九点归属，仍限 50 次且要求 14 帧全像素一致。前 22 项通过，rc48verify 全套 175/176，字体通过，合成被 ContrastPattern 遮挡。试调测试窗口层级仍见遮挡与一次零对比，已撤回。rc48-final 宿主字体与透明度各 3/3，合成再次被背景挡住。rc48-clean-desktop 原版和 rc48-desktop 更新探针均在隔离桌面 4/4，字体各 14/14，合成 127/127、127/127、0/0。未将宿主两轮合并算作单轮全过。

  - rc51 干净工作树 246d0da 含长链接和 Sixel 修复。build/history/candidate-246d0da 的 0.3.0 Windows EXE SHA256 ffff7a18c466cbb7fc3e3de89e198ba643bc4c573c089b24ab610e01911bc9f6，Linux tar.gz 50cb118a560022bb78816fea2c25fe168ef7e849828ab3759adebc2fba19595d。Linux 122/122，解包后 7 项冒烟和 62 项回归通过。Windows 172 项通过，锁屏四项在 rc51-desktop 全部补验通过，含 14 帧字体、两种恢复和透明合成回退。独立 EXE 12/12，含个人配置自动发现、fastfetch、Clink 和 PowerShell 搜索，120 DPI、16×31 字格、10 px 内边距。见 rc51-{editors,other,linux-all}.log、smoke-rc51-min/results.txt 和候选目录 linux/{smoke-seven,package-with-fixtures}.log。尚未发布。

  - rc54pack 从干净的 e1cb45c 构建 0.3.0。Windows 编辑器 6 项及其余 166 项通过，宿主锁屏跳过的 4 项在隔离桌面用候选包全部通过，14 帧命中。backdrop=1 只验证透明回退。安装副本与候选 EXE 一致（SHA256 65DC3C6CAA9E28FCBBCCF3E4CD9087A8BE84BC8B04158B493CB5A8F606B9B1AE），最小 PATH 下 12 项及 hosted_io 通过，个人 TOML 自动加载后 120 DPI、16×31、边距 10，fastfetch 标签和中文验证通过。Linux 122/122，归档 FA22E4C377DEC4108A3EDD72EBE26206305CEA7E78123940D461DF48BBF5D280 解包后独立 7/7、附测试夹具 62/62。证据见 build/history/rc54pack-*、smoke-rc54pack-min、candidate-e1cb45c。

  - rc55 补齐旧 hosted.zig checkDiscovery 中的独立 -C 6+5 组、托管 -E 初始发现。客户端配置故意损坏，窗口标题仍取 Server 配置，子进程单独核对客户端 XDG_CONFIG_HOME 并返回 37。Linux 无 APPDATA 回退，最后一例要求 0。Windows 夹具改用 Join-Path 统一分隔符后，两端 config_discovery、hosted_io 各连续通过三轮，见 build/history/rc55-config-*.log、rc55-host-win2.log、rc55-host-linux.log。rc365.log 与 rc366-audit-linux.log 补齐删除及恢复配置后的外部 reload PID。两端保留仍在运行的 -E 客户端，删除配置后必须拒绝并保留旧标题，恢复配置后必须提交新标题，两次核对同一窗口句柄，最终子进程退出 37。

  - rc56 旧 checkLaunchGeometry 启动矩阵复现托管最大化及全屏 4 组退出 2（rc56-geo.log）。修复客户端和 Server 共用校验遗漏的 -m/--maximized、-F/--fullscreen。独立/托管 × PTY/管道 × 3 种模式及关闭回收，两端各 12×3 通过。Windows 120 DPI 客户区 804×449，最大化与全屏分别以系统恢复及 F7 回到 839×466。Linux Xvfb 检查 643×359、671×373 和 EWMH 属性，不代表真实 WM 已切换。见 build/history/rc56-close.log、rc56-linux-close.log。自定义最大化、最小化快捷键另计。

  - 371a879 Release 全量 Linux 122/122，Windows 编辑器 6 项和其他 167 项通过，4 项因宿主锁屏跳过后在隔离桌面使用干净构建补验通过（backdrop=1，仅透明回退）。干净工作树打包 Windows SHA256 3D402D0E7334B1E2E5B26FF9A58CFA2EC4B86E791CCFF570EC83BF516CE13246，最小 PATH 安装副本 12 项、hosted_io 和窗口几何 12 组通过；Linux 归档 SHA256 21280EEE66C6043ABE937492C56C8701F104EA3CC3CFB2B4AE3E02E9CC5DBA49，解包独立 7/7、带夹具 62/62。见 build/history/rc56-*、rc56pack-*、smoke-rc56pack-min、candidate-371a879。

  - rc57 双端复现托管 --config=、--working-directory=、--term= 组合退出 2，另验未指定工作目录时找不到客户端目录标记。按 v0.2.9 config.zig:485 将客户端目录用于默认值及相对路径解析，保持 Server 配置发现根独立。两端 hosted_io 各三轮通过，验证 TOML、覆盖项、中文空格和内嵌等号、TERM 优先级。见 build/history/rc57-before-*、rc57-cwd-before-*、rc57-cwd-after-*。新客户端应配套重启 Server。

  - rc57pack 干净 94c4d07 Release。Linux 122/122，归档 SHA256 B987843B854E33C453E0286DD0E11AA1CCF1779FADD87BF721063A5A1D871141 解包独立 7/7、带夹具 62/62。Windows 编辑器 6 项及其他 167 项通过，锁屏跳过的 4 项在隔离桌面通过（backdrop=1，仅透明回退）。EXE SHA256 B0C6EDB66C1F1606C11E630387D1A1B64C1A20EF1007C69A541E3A6513B1FF1E，最小 PATH 安装副本通过 12 项、hosted_io 和 12 组窗口几何。见 build/history/rc57pack-*、smoke-rc57pack-min、candidate-94c4d07。

  - rc58 复现双端托管 -L 返回 2，独立应用标识正确但托管无法启动。共用参数校验补上 -L/--login-shell、-a/--app-id/--class 及已有等号形式。登录探针验证默认、TOML、短长参数、管道不改 argv[0]，保留中文、空参数、引号和尾反斜杠。几何矩阵增加 Windows IPropertyStore 与 X11 WM_CLASS 实测。双端各三轮通过，见 build/history/rc58-before-*、rc58id-*、rc58fix-geo.log、rc58fix-linux-geo.log。

  - rc58pack 干净 4043724，Linux 122/122，归档 SHA256 5C7A278AD9C9412E11BFCC1DC27ABE5C10775D4DABB0A10267062955BF887A6E 解包独立 7/7、带夹具 62/62。Windows EXE SHA256 F31E5A2F138DAB96E8FBC04998C029C07DA62E106B14EDFCD8035C31D6EF1638。宿主 161 项通过、4 项跳过、12 项失败或超时；12 项原机重试仍失败。隔离桌面分别补测 4/4（backdrop=1）、12/12 通过。安装副本最小 PATH 下 7/12，另 5 项 Ctrl+R 功能断言通过后关窗超时，隔离桌面用相同 EXE 复测 5/5 通过。安装 hosted_io 和 12 组几何及应用标识通过。宿主问题未关闭，不能计作首轮全绿。证据见 build/history/rc58pack-*、rc58-retry.*、rc58-12-desktop、rc58-installed-desktop、smoke-rc58pack-min、candidate-4043724。
  - 宿主私有桌面对照 94c4d07 和 4043724 均复现 PowerShell 历史回放后关窗超时。无 Termole 依赖的 rc58-native.c 用 STATIC 父子窗口复现 DestroyWindow 逾 245 秒未返回，等待链显示同进程线程等待，根因待查。见 build/history/rc58-*-close.log、rc58-native.log。旧 Zig 27E2001 实测独立和托管 -H/--hold 子进程写标记后留窗，关闭后分别返回原 0 和 37；与 --pipe 两种顺序和 --js 组合共六组返回 2。见 rc58-hold*.log，现版未实现。

  - rc59 关窗对照自然返回，DestroyWindow 耗时 442781 ms。rc59-native-stack.log 显示主线程等待 UninitLocalMsCtfMonitor，所等待线程经 MSCTF 调用 CoCreateInstance，具体阻塞源未确认。未终止对照、重启服务或改动原超时。4043724 原宿主失败项复跑 12/12，随后 Windows 全套 173 项通过、4 项锁屏跳过并在隔离桌面补验通过（backdrop=1），最小 PATH 安装副本 12/12。tests/sandbox_text_services.ps1 从 CTest 读取测试命令与时限，在独立来宾中避免 PowerShell 7 启动器把 PSModulePath 带给 Windows PowerShell，候选包及安装副本分别 12/12。见 build/history/rc59-host.log、rc59host-*、smoke-rc59host-min、rc59-desktop、rc59-cleanenv.log、rc59-installed.log。原 rc58pack 失败证据保留。

  - rc59 复核 Zig vt.zig:6485。vt_adapter 分片验证 8184、8192 字节和溢出后清空，session_contract 使用同一测试程序作真实 PTY 子进程，等 40×10、单元格 1×1 生效后检查 1100 次 CSI 16 t 及 CSI 18 t 应答。Windows、Linux Release 和 Linux ASan/UBSan 带泄漏检查各连续三轮通过。现版将 8810 字节完整传给子进程，区别于旧 Zig 的内部告警缓冲限长。见 build/history/rc59-{win-both,linux-both,san}.log。

  - rc60 在真实 XCompose 路径复现 183 字节提交丢失（退出 181）。X11 遇 XBufferOverflow 按所需长度重试同一事件，限于 PTY 输入队列上限。128、129、183 字节及后续单次按键，真实 Fcitx 拼音、键盘和会话各三轮通过。LeakSanitizer 发现 x11_selection 早退未关显示连接（62977 字节），现已统一关闭。扩测 14 项时 11 项通过，3 项对话框触发 QuickJS M4 有符号移位，见 build/history/rc60before-*、rc60bounds-*、rc60-allsan.log。

  - rc60 QuickJS 2026-06-04 的 M4 打包高字节时，UBSan 报告 168 左移 24 位超出 int。仅在生成引擎时以 unsigned 移位再转回可变参数读取的 int，保留上游原包及校验。Linux ASan、UBSan halt_on_error 和泄漏检查下 13 项 X11 用例及 session_contract 三轮 42/42，无运行时错误，见 build/history/rc60-fixed.log。

  - rc60 补齐 Zig window.zig:352 的 96 DPI 半点增量、4 像素步长在两种基础字号下的结果及极端值检查。Windows 和 Linux config 各三轮通过，见 build/history/rc60-{win,linux}-zoom.log。

  - rc60pack 干净 6cd1515 Linux 全量 122/122，归档 SHA256 80FB8AE29CF58A45ECE9B29D80C898D6B2F771453D01131B5C16886FFE6D4345，解包 7/7 和带夹具 62/62，含长组合输入。Windows EXE SHA256 F1C3DA3BA9460A358EF0FE028060C667A93750ABAE946A22349B5A45AA1E31BB，安装副本一致。两轮全量各 161 项通过、锁屏 4 项跳过（隔离桌面补验 4/4，透明回退）、同 12 项超时或失败，首项均为 windows_osc52，前面 regex、hint、touch、wheel_axes 通过。12 项在 Sandbox 全过。纯 Win32 对照 DestroyWindow 等待 506578 ms 自然返回后，宿主原 12 项按原超时重跑 12/12，最小 PATH 安装从 7/12 恢复到 12/12；随后第二轮全量再次复现，未判连续通过。安装 hosted_io 和几何 12 组通过。见 build/history/rc60pack-*、rc60-installed.log、rc60-native.log、rc60-restored.log、smoke-rc60restored-min、rc60repeat-*。

  - rc61 原启动方式缩至 regex、hint、touch、wheel_axes、osc52 五项时三项超时。纯 Win32 对照隐藏窗口销毁 0 ms，显示并聚焦后 191062 ms，同一私有桌面另 10 个聚焦进程各 0 至 16 ms。新增测试专用 windows_input_batch，在单批次保持私有桌面与焦点窗口，退出前等待销毁并计时。原 16 项三轮通过，两次完整 Release 回归均 173 项通过，无失败，4 项因锁屏跳过并在 Sandbox 补验 4/4（透明回退）。两轮批次清理 16 和 0 ms。JUnit 与 rc60repeat 的 177 项名单一致；无匹配时原生及批次均返回 8。未变更产品和超时，逐项新建桌面的系统等待仍可能复现。见 build/history/rc61{q,-focus,-shared-*,-run,a-*,b-*,-desktop,-neg*}。

  - rc61pack 以干净工作树 6b2cbaf 构建 Windows Release，使用批次启动器第三轮 173 项通过、4 项锁屏跳过，批次窗口清理 0 ms。独立 Sandbox 补验 4/4（backdrop=1，仅透明回退）。安装副本与候选 EXE 同为 SHA256 4271CFEA76B3B78FEFACD316D1F4AA652ACA6D9697F8EBE339600E8A6EEE2E6D，最小 PATH 下 12/12、hosted_io、应用标识和窗口几何 12 组通过。自动发现个人 TOML 时 120 DPI、16×31、边距 10，fastfetch 标签、中文和边缘通过。宿主呈现探针仍返回 77。见 build/history/rc61pack-*、smoke-rc61pack-min、candidate-6b2cbaf。

  - rc63 Windows 背景刷新。系统透明效果关闭时，在测试窗口改写 DWM 属性后发送 WM_SETTINGCHANGE，修复前仍为 3，修复后设置、主题、合成和显示变化四种消息均恢复 1，半透明像素保持 80091a2b。未修改系统设置，实际亚克力模糊仍待验证。

  - rc63pack 干净 e7cd9f3 Windows Release SHA256 F775F535269FBD55DB8EDDEA07D6B4DC8F93CD7DA843FC7A86F43E7F0C8A6140。173 项直接通过，锁屏跳过的 4 项在隔离桌面补跑通过（合成走 backdrop=1）。最小 PATH 安装 12/12、托管退出与二进制管道、120 DPI 12 组窗口几何通过。

  - rc64 补齐 window.zig:5087 的 Windows 联合闪烁回读。windows_reload、windows_overlay_palette、windows_font_reload、windows_physical_reload 各三轮通过。前两项共六次测得绿色 255→170，单独移动光标后光标可见、绿色仍为 170，见 build/history/rc64-op.log。

  - rc65 Sixel 缓存按图块变化重绘行带，弱引用不占用旧图像预算。首次回归发现首帧复制范围错误，已修正。rc65b Linux 122/122，ASan、UBSan 与泄漏检查 software、sixel_frame 均通过，Windows software、sixel_frame、gdi_render 通过。

  - rc65pack 干净 1d01bab。Windows SHA256 92315316653674EFEC7F52262FA62E9C7F655CF3015183CB59577B450C3AB593，173 项直接通过，4 项在隔离桌面补跑通过（合成 backdrop=1）。安装副本最小 PATH 12/12、托管及几何通过。Linux 包 SHA256 a0c576bba9c09916d15d6007d43c9735bfe7b76c2087c53761caf9b0bb7d1505，122/122，解包 7/7、配套夹具 62/62。

  - rc66 Windows 将行带范围传至 D3D11 上传和 Present1。WARP 8/10/16/自动色深删除 Sixel 仅提交 [38,57)，回读与 CPU 一致，重定向后全幅恢复。隔离桌面硬件及 WARP 实测中间行 [19,38) 更新且相邻像素不变，强制缩放失败仍可回退 GDI。

  - rc66pack 干净 ccb60dc Windows Release SHA256 3545149F9A6F17C263A7A067EF5D6A40119C10C9C711FE77919ADB0BCC83707B，173 项直接通过，4 项隔离桌面补测通过（硬件和 WARP 局部提交通过，背景合成走 backdrop=1）。最小 PATH 安装副本 12/12、托管及 120 DPI 几何通过。

  - rc67 Windows 透明交换链。WARP 8/10/16/自动各验证 0.65、0.3、0、0.5、1 的预乘色、Alpha、局部更新与恢复不透明。rc67b 隔离桌面实测 8 位和 FP16 半透明对比度 127，10 位 A2 在 1/3 和 0.5 下分别为 170、85。未改变选区不透明契约。

  - rc67pack 干净 a75e087 Windows Release SHA256 8CB4845AD88745CA5A889979403CDDA009594CDA212F0D3B8424A3E5A649DE8E，173 项直接通过，4 项在隔离桌面补跑通过（8 组背景合成，模糊使用 backdrop=1 回退）。安装副本最小 PATH 12/12，托管与 120 DPI 窗口几何通过。

  - rc70 对齐 vt.zig:7103、7259。长 OSC 66 后缀由单元格和快照共享，每终端按需分配 256 个弱引用槽，冲突比较全文后替换，不保留过期文本。Windows 定向与 Linux ASan、UBSan、泄漏检查各 6/6。build/history/rc70-memory.cpp 在 80×24、1000 行历史、每行 40 个重复 512 字节组合下实测额外私有内存从 102504–102520 KiB 降至 7404–7408 KiB。rc42/core.cpp 纯 VT 万行两轮中位数由 8.96/9.53 ms 变为 9.41/8.94 ms，不替代可见窗口验收。

  - rc71 对齐 window.zig:9485。复现通知到期后、下一次周期清理前的点击仍恢复窗口，处理回调时先检查期限。rc71j-desktop 隔离沙箱实际点击系统通知，收到 1026 和 1029，目标窗口恢复且成为前台。仅收到 1026 和 1028 的运行不计通过。tray-focus 四种激活事件、过期和重复事件验证通过，rc71k-op.log 中托盘压力和四项重载入口各三轮通过。

  - rc71pack 干净 3a1a902 Windows Release SHA256 E7374C45694BFC8BDA239AC0B060430F69B39D69BACBBA93A986D16049F92B22。173 项直接通过，4 项在隔离桌面补测通过（背景透明回退），最小 PATH 12/12、托管及 120 DPI 几何通过。额外系统通知首轮定时截图未见弹窗，未点击；rc71pack-toast2 改为等待可见，实际收到 1026 和 1029，恢复后前台正确，超时和过期均不恢复。

  - rc72 对齐 `src/vt.zig:9207`。修复前 XIM 提交 `aa` 时 PTY 首字节为 `1b`，应为 `61`。修复后 Linux Release 及 ASan/UBSan（关闭泄漏检查）各 3/3，Windows Release 的 keyboard、terminal_modes、control_keys 3/3。

  - `6095add` 干净 Release（`build/history/rc72pack-*`）。Windows 173 项直接通过，锁屏跳过的字体、WARP、硬件恢复和合成在隔离桌面补跑 4/4（backdrop=1，未证明真实 Acrylic）。安装副本 Ctrl+R、fastfetch、配置与边缘等 12/12，另通过宿主及 120 DPI 几何检查。Linux 123/123，解包后冒烟 7/7、配套测试 63/63。`candidate-6095add` 下 exe SHA256 `ba3a8ad7bb55d36f98a8973f1f17a51ec9aa1bb443a11656977fa07bd5f0f9fc`，tar.gz `9202fe50dfc3c347843cf23b74a55047fd094dbbf050be334b89a44f5c29468e`。宿主输入桌面探针返回 77，本轮未重测宿主 P95。

  - rc73 补齐 `src/vt.zig:7728` 搜索缓存内部断言。Windows、Linux Release 和 Linux ASan/UBSan（含泄漏检测）各通过 search。仅新增测试及内部友元声明，未改变产品行为。

  - rc74 恢复 T22 历史文档清单、原版链接检查与失效锚点反例。首次失败定位 `docs/sdk.md:165` 指向缺失的 `script.h`，原版头文件组改用完整目录。全新目录两套各 90 项通过、各核对 18 份 Markdown（`build/history/rc74c-fresh.log`，详见对应 ROOT 下 consumer.log 和 markdown-links.log）。测试包单独校验现版静态库内容，不打包旧 VT 依赖，不作为公开 SDK。

  - rc75 T22 已用 CMake 安装及导出替代手写依赖表。全新目录 `rc75c-fresh.log` 两套各 90 项通过、各检查 18 份 Markdown，独立项目精确查找 0.3.0、拒绝 999.0.0，11 个静态库路径全部位于搬迁后的包内。仅显式安装 LegacySdk 组件导出库和配置，默认安装到空目录后仍为 0 项。旧版文档及头文件由测试单独组装，未发布 SDK。

  - rc76 对齐 `src/session.zig:1010`。独立调用方退出 12 后，Linux 两种 --pipe 启动方式下客户端、任务与后代在 5 秒后仍全部存活（rc76-linux-all.log）。检测父进程变化后沿用会话关闭流程，Release 与 ASan/UBSan（禁用泄漏检测）均不再残留，另验仅 EOF 后延迟输出并返回 42。Windows 两种路径均通过，调用方退出后分别 55 和 58 ms 内收齐三进程。

  - `8ca0fa3` 干净 Release（`build/history/rc76pack-*`）。Windows 直接 173 项通过，锁屏跳过的字体、WARP、硬件恢复、合成在隔离桌面通过 4/4（backdrop=1，未验证真实 Acrylic）。安装副本 12/12，另通过宿主 I/O（独立和托管回收分别 55、71 ms）与 120 DPI 几何检查。Linux 123/123，解包后冒烟 7/7、配套测试 63/63，两个调用方退出场景均无存活进程。`candidate-8ca0fa3` 下 exe SHA256 `a55a4842d8bf2e26da2ae8c28bead214656efde56273ab90f5d239b07aa831ec`，tar.gz `5e7147c84504b596b2d356814363eb4a003789c59230b073e196cc870f10357d`。宿主桌面探针返回 77，未复测宿主 P95。

  - rc77 在独立 --pipe 的启动脚本中等待，调用方正常返回 12 后放行。修复前两端都进入 `pipe started`（rc77-hosted.log、rc77d-linux-all.log），命令可能在回收前已执行。创建会话前复查调用方，修复后 Windows 与 Linux hosted_io 通过，核对未进入启动日志、未生成命令标记、窗口进程已退出，保留原托管客户端断开测试。Linux ASan/UBSan 同样通过（关闭泄漏检测）。

  - rc77pack Linux 首轮 122/123，解包 63/63。`hosted_io.py` 读取已打开的 `/proc/<pid>/stat` 时进程恰好被回收，抛出 ESRCH（rc77pack-linux-all.log:259）。进程检查兼容打开前 ENOENT 和读取时 ESRCH，保留僵尸判断、存活断言及其余异常。

  - rc77pack Windows `5769fd2` 直接通过 173 项，锁屏跳过的 4 项在隔离桌面通过（backdrop=1，未证明真实 Acrylic），安装副本 12/12，另通过宿主 I/O 与 120 DPI 几何检查。exe SHA256 `6738ed1d9d79a33e9c65b9db82d8311e7d9723e342b4ad2016734ce7135abef8`。rc77fpack Linux `c8185db` 仅改测试和记录，两个包内可执行文件 SHA256 一致。单独核验存活、僵尸、ENOENT、ESRCH 和权限异常，干净重跑 123/123、解包 7/7 和 63/63。tar.gz SHA256 `32aacafd0402fd07cdfb27cefc32d03976c1bad8c765c6af8ab5838ba40579df`。宿主探针 77，未复测宿主 P95。

  - rc78、rc78b、rc78c 复验 Windows 候选 5769fd2，三组 stage 的 SHA256 均与候选一致。宿主输入桌面仍返回 77。隔离 vGPU 80×24 三版轮换 189/189、4158 个按键和输出帧命中，12 项通过 11 项。合并 P95 毫秒启动 383.191 ≤ 889.5204、按键 94.703 ≤ 113.6952、万行 482.807 ≤ 597.1032。第二组万行 482.807 > 467.5860，验收返回 1。对应新版第 9 轮首批派发 0.484、写入 19.463、标记 0.115、其后至读屏 462.745 ms。不能用合并值覆盖分组失败。
  - `tests/compare_latency.ps1` 增加可选 `-ResourceCsv`。每组首轮单独标记，不当作已清缓存；校验四次采样顺序与工作集，保留 `-TraceCsv`。rc70 复算 12 项阈值表完全一致、180 轮各 7 项资源值与旧记录相符，缺采样、重复序号、缺峰值三种反例均被拒绝。rc78 的 189 份资源记录和 360 批暖轮分段见 build/history/rc78-{resources,trace,p95}.csv。第二批后旧 C/Zig/新版暖轮累计 CPU P95 毫秒 328.125/343.75/234.375，私有内存字节 26099712/62861312/17850368，句柄 778/1063/255，线程 7/9/11。

  - rc79 软件渲染复用相邻相同单元格行，排除光标所在行及下一行、有扩展数据的帧。裁切、选区、边框及光标 35 组和强制逐行路径逐像素一致。Windows software、sixel_frame、gdi_render、两种 T21 5/5，Linux ASan/UBSan 含泄漏检查 2/2。`build/history/rc79-bench.c` 80×24 四类画面交替五轮各 150 帧，单帧 CPU 耗时中位数毫秒重复行 2.925→0.272、逐行不同 2.925→2.844、空白 0.052→0.025、末列选区交替 2.923→2.783。只衡量栅格化，不代替桌面 P95。

  - `da7428e` 干净 Release（rc79pack）。Windows 173 项直接通过，锁屏跳过 4 项在隔离桌面补跑通过（backdrop=1，未证实真实 Acrylic），安装副本 12/12、宿主 I/O 和 120 DPI 几何通过。Linux 全套 123/123，解包 7/7 与 63/63。`candidate-da7428e` 的 exe SHA256 `50ee8bbc3d2f3149c6a4fdfcd184261b166e90358682bb1ce694b419d3c9ced1`，tar.gz `97237538069d09e44c615756691530ccd4b037bf0814d8ae2e01fb99173a4d94`。
  - rc79、rc79b、rc79c 三组性能程序哈希均与以上 Windows 包一致，宿主 77，vGPU 轮换 189/189，4158 帧。合并 P95 毫秒启动 389.175 ≤ 907.3572、按键 94.703 ≤ 113.7060、万行 446.155 ≤ 498.9300。三组万行 446.155/468.958/250.275，第二组上限 466.5408，12 项通过 11 项，验收返回 1。新版首批与次批分开 P95 468.958/179.844，第二批后进程累计 CPU P95 旧 C/Zig/新版 359.375/343.75/218.75。与 rc78 之间存在环境波动，不将差值全部归因于优化。见 build/history/rc79-{p95,resources,trace}.csv。

  - rc80 T26 按已确认契约补回两组。独立 `-- PROGRAM` 传入含空格参数，目标停留 3500 ms，等待期间按旧 1000×640 捕获、至少 8 色及明暗像素各超过 100 的阈值验图，然后核对自然退出、时长、状态 0 和窗口消失。CREATE_NEW_CONSOLE 下 `--pipe -e` 返回 0，旧 `--stdio` 返回 2。15 组本地 90/90，`da7428e` 候选安装副本仅系统 PATH 连续 3 轮 270/270，见 build/history/rc80-{t26,package}.log。

  - rc81 对齐 `src/session.zig:1806`。在脚本入口连续验证含 NUL 的非法命令、可执行前缀后的 NUL、缺失接收器，三次失败均保留四字节输入且不回调。用同一 Uint8Array 重试后立刻清零，接收器核对 `42\r\n` 和 EOF，仅一次成功回调返回 42。Windows、Linux Release 各 3/3，Linux ASan/UBSan 含泄漏检测 2/2。`build/history/rc81-controls.py` 正例退出 0，截断、改写、重复和提前报告四种反例各退出 4。

  - rc82 补齐旧 `checkPidFile` 的磁盘重定向和 PID 发布后首客户端断言。Windows 直接传入独占写句柄给 `-s -p 1`，父进程关闭副本后独占重开，核对 PID 加单 LF。Linux 比对完整字节及重定向文件描述符，额外保留 fd 9 的反例在第 200 次检查被拒绝（rc82-negative.log）。Windows stderr 和 Linux stdout 发布后首客户端各返回 19，服务器继续运行。`da7428e` 两端安装副本各连续 3 轮 hosted_io、server_ready 6/6，见 build/history/rc82-{win,linux}-installed.log。

  - rc83 `da7428e` 两端安装副本各三轮 hosted_io、server_ready 6/6（build/history/rc83-{win,linux}-installed.log）。一个托管客户端停在启动脚本时，第二个客户端可运行命令并返回 23，随后取消首个客户端，原命令未执行。保持两路 stdin 开放，Windows 终止专用测试 Server、Linux 向其发送 SIGTERM，两个客户端均非零退出，两个根任务与两个后代在共用 5 秒期限内停止。Linux 后代忽略 SIGHUP，按 /proc 状态确认不再运行。Linux SIGKILL 见 rc84。

  - rc84 Linux 外部托管 --pipe 在 da7428e 安装包强杀 Server 后仍有任务运行。改为由同组兄弟进程监测 Server，正常结束时回收，客户端转交后释放 stdin/stdout。SIGTERM 和 SIGKILL 均在 5 秒内停止两组任务及忽略 SIGHUP 的后代。验证命令 wait 不见监护进程、启动失败回收、退出前 EOF 和 POLLERR。posix_pty_c、hosted_io、server_ready 连续三轮通过，ASan/UBSan（关闭泄漏检测）3/3，见 build/history/rc84{e,esan}-linux-all.log。

  - rc84pack 从干净 ac3c62e 构建。Linux 123/123，解包 7/7、带夹具 63/63，归档 SHA256 5978AB00B81D1AE9CCB8DFC9450777A7EBC592BBB4974F7C4835D8767D0965C3。Windows 173 项直接通过（windows_legacy_input 193.38 秒），锁屏跳过的 4 项隔离补测通过，backdrop=1，真实 Acrylic 仍未验证。安装副本 12/12，托管回收与 120 DPI 几何通过。EXE SHA256 A7A29F76D8665104547F59EB27BFE388B3F8657007607FFA6B1BA0866E666B1E。日志见 build/history/rc84pack*，产物在 build/history/candidate-ac3c62e。

  - ac3c62e 隔离 vGPU 三版 80×24 轮换 189/189，三组及合并 12/12 达标。合并 P95 毫秒启动 394.393、按键 94.810、万行 400.300，见 build/history/rc84-p95.csv。宿主恢复后补跑字体、WARP、硬件恢复、合成 4/4（rc85-desktop.log，仍为 backdrop=1）。宿主 rc85、rc85b 各 2 轮超时，Zig 12/19 与候选 17 未观测首帧，候选 20 第三次按键未观测更新。保留失败，不合并。rc85c 63/63，启动 253.381 ≤ 387.7236，按键 56.801 ≤ 63.8208，万行 146.334 > 125.1528。宿主性能未过。

  - rc86 Windows ConPTY 输出管道请求 64 KiB、读取 32 KiB，保留托盘 64 KiB 积压阈值（最多再加一次读取）。私有桌面 ac3c62e 与调整版交替各 10 次，每次每类 1500×7800 字节，ASCII、SGR、中文写入中位毫秒 278.947→265.215、277.815→260.351、474.083→418.388（build/history/rc86-burst）。只计 WriteFile，不代表显示耗时。
  - rc86-contract 15/16，T25 复现一次多收 09 5A，原断言只允许 5A，Tab 来源未确认。前后交替各 6 次全过；同一套原版夹具复制到工作区私有桌面连续 10 次通过（rc86-private4.log），其余 15/15 复验通过，含积压取消与退出。
  - rc86 宿主三组 188/189，首组 Zig 第 15 轮首帧超时。完整 b/c 两组及合并 8/9 项达标，c 组万行 126.009 > 124.464 毫秒，仍未过。合并启动/按键/万行 P95 毫秒 278.533/80.185/126.009，见 build/history/rc86-p95.csv。

  - rc86pack 干净 b4965c5。Windows 177/177 直接通过，其中 legacy_input 242.11 秒，安装副本 12/12、托管树回收及 120 DPI 几何通过，隔离桌面 4 项通过（backdrop=1）。EXE SHA256 77471ACA4B6EF4DB4F8C6C96E87D6AF8389647754AF7A87E8CE5C29F96D722D2。Linux 123/123、解包 7/7、带夹具 63/63，归档 SHA256 805B2888DE43D54D38C2D472F425737A702FE4C1322CD6AA82054D25230A51B1。日志 build/history/rc86pack*。
  - rc87 仅诊断构建用 -DTERMOLE_RENDER_TRACE=ON，TERMOLE_RENDER_TRACE_PREFIX 设为独立可写的文件前缀，正常退出生成前缀-PID.csv。ctest -V -R '^visual_t21_latency-standalone$' 或 '^x11_latency$'，python3 tests/render_trace.py 追踪.csv --probe 窗口.log。私有桌面 GDI 与 Xvfb XPutImage 各 23 次观测通过，零丢样（build/history/rc87v-win/summary.log、rc87w-linux-summary.log），默认构建两项通过且无追踪文件。窗口读取只给出可见时间上界，XPutImage 返回前首行可能已显示。多次提交保留候选范围。尚未证明硬件、显存占用和所有场景。

  - rc88d WSL Release 对照 b4965c5，每类输入 4.68 MB、各十轮，VT CPU 中位毫秒重复行 60.191→58.448、变化行 50.094→47.530、SGR 48.550→50.210、中文 69.732→71.422、密集控制码 60.901→59.513（build/history/rc88dbench.csv）。预扫描全部短串的原型在密集控制码上 64.465→71.783，改为前八字节走标量、仅长段向量扫描且跨行复用。未证明所有工作负载都有收益。

  - rc89 X11 仅提交缓存变化的行，窗口重映射或 Expose 重新上传完整背板。x11_damage 在旧实现返回 34，修改后中行更新保留带外像素、清窗暴露后全图一致。定向三轮 4/4，Linux 全量 125/125（rc89full-linux-all.log）。Xvfb T21 追踪 23 次观测、30 帧合成，rc87w 全量 72,919,440 字节，rc89t 29 次 XPutImage 共 25,836,888 字节。

  - rc90 仅在输出触发且无系统失效区域时向 GDI 提交变化行，保留 WM_PAINT 暴露和 PrintWindow 全图。未变帧、邻行、选区和移动光标与全帧逐像素对照通过，Windows 定向 8/8。rc90full 174 项直接通过，4 项锁屏。首次补测误取 e1cb45c 的 EXE，10 位 0.5 合成得到 127 而非 85，不计为当前结果。rc90verify 核对程序 SHA256 B3A646360F8A7695305D920440CFEC4CBAEDDA3E19DD377E8BC9ADB8094424F9 与全量一致，隔离补跑四项均通过，含三轮合成（backdrop=1）。

  - rc91b 核对每种内核 2400 万像素。10 像素灰度行标量/SSE2/AVX2 为 57.51/13.22/9.08 ms，20 像素 RGB 行 39.09/7.94/4.95 ms，10 位转换 14.37/12.47/6.22 ms。独立源的尾部覆盖最后一个向量，原地转换保留标量尾。此为内核测量。WSLg 默认 llvmpipe；只给探针指定 GALLIUM_DRIVER 和 MESA_LOADER_DRIVER_OVERRIDE 为 d3d12、LD_LIBRARY_PATH 包含 /usr/lib/wsl/lib 后，GLX 报告 AMD Radeon 780M、Mesa 26.0.3、OpenGL 4.6、Accelerated yes（rc91-arm/gpu-hw.txt）。待 Termole 实际字形合成验收。

  - rc93 可选绘制列表用可见矩形、颜色和掩码描述字形，立即复制平台临时缓冲。图集按内容逐行复核，达到上限只在帧间清空。draw_list 对照普通软件绘制、生成列表时的帧和重放结果，覆盖裁切、重复行、灰度/LCD、重叠、选区、框线、光标、容量和跨帧失效。Windows 8/8、Linux 8/8、Linux ASan/UBSan 5/5。此时尚未启用 GPU。

  - rc94 内部 TERMOLE_GPU_GLYPHS 构建。D3D11 实例绘制与软件逐像素一致（AMD Radeon 780M 1002:1900 和 WARP 分测），首帧、改色、缩放、销毁重建分别上传 3072/0/0/3072 字节。rc94 直接 T21 两项及 rc94t 私有桌面首帧失败，追踪 Present 返回 0x087A0001。遮挡时整帧回放后 rc94b 5/5、rc94u 23 个观测通过，后者按键 P95 48.315 ms，仅算回退功能证据。仍需可见硬件窗口验收。

  - rc95 内部 GLX 3.3 实例绘制。llvmpipe 与 WSLg D3D12 (AMD Radeon 780M Graphics) 分测，四帧像素和上传量均与 rc94 一致。rc95f Xvfb 绘制列表、GL、X11 延迟通过。WSLg 首轮根窗口查找失败，改用唯一标题后发现 depth 32 实际为 ff1e37dc，临时探针按 32 位校验不透明 Alpha，产品允许不透明 ARGB 视觉走 GL。rc95hw-310 23/23 观测，33 帧无 XPutImage，29 帧图集零上传，共 15488 字节。启动含 xdotool 定位，不纳入性能结论。

  - rc96 重建设备按需等待 100/400/1600 ms，连续成功 60 帧恢复预算。rc96c Windows 8/8、Linux 4/4，尺寸故障重建后 AMD 两端、WARP、llvmpipe 像素一致。rc96b Xvfb 与 rc96hw-326 WSLg 创建、图集、上下文解绑、提交四类注入各 23 个观测通过，后者逐项 XPutImage→GL 交换帧数 2→30、22→5、2→30、2→30。rc96w Windows 创建、图集、提交三轮 23 个观测均通过，GDI 后再次调用 D3D11 仍为遮挡。待验证可见硬件恢复、显示器切换及实际设备丢失。

  - rc97b 统一绘制列表覆盖搜索、Unicode 输入、滚动提示、边框和预乘透明，Windows 8/8、Xvfb 11/11、ASan/UBSan 5/5。WSLg rc97hw-2080 首轮窗口定位竞态、无中文字形退出 30。rc97hw-4597 私有 Fontconfig 只读加入微软雅黑，临时探针按唯一标题等待窗口并核对不透明 Alpha，透明切换、fastfetch 回放、三字形区分通过（GL 7/5/6 帧，无 XPutImage）。全套实验构建已发现 x11_damage 整窗交换覆盖哨兵和 Windows editor_nvim_direct 退出等待失败，保留追踪。

  - rc98 GL 按图集世代和实例差异计算新旧覆盖行，局部裁剪并使用 GLX_MESA_copy_sub_buffer。rc98b 局部哨兵保留后，首个差异在 (2,2) 的 24 位图像填充字节，测试改为恢复原始 4 字节并保留全图 memcmp。Readline 初次失败时 Bash 输出含 echo done，原测试再跑 20 次未复现。改按提示符编号同步，保留 Ctrl+R、取消、历史顺序和退出码断言。rc98c 14/14，rc98e 局部更新与 Ctrl+R 各 20/20。WSLg rc98hw-1329 透明及 fastfetch 两项通过，rc98lat-1823 23 次外部观测，24 次局部提交、6 次整窗交换，无软件回放。Windows rc98-editor 临时目录隔离后 6/6。

  - rc98full 127/129，配置重载时 GLX 窗口已缩小，ConfigureNotify 尚未送达，按旧高度做局部提交引发 MIT-SHM BadValue。请求调整及收到尺寸变化时强制整窗更新。rc99a 16/16、rc99glfull 实验版 129/129。Windows 实验版 rc97full 171 直接通过，11 失败、2 跳过。旧输入 223.41 秒通过。rc99hw 隔离桌面 AMD vGPU 正常窗口 27 次成功提交，无 GDI，创建、图集和提交故障分别回放 2/8/8 帧再成功提交 26/18/18 帧。字体、WARP 和硬件恢复通过，合成第一轮 case 3 失败后两轮通过，backdrop=1。两套 T22 及 fzf 嵌入捕获仍失败。

  - rc101 主机旧 C/Zig/9ece13c 默认 Release 各轮转 63 次，三组失败 0/4/1。第一组 P95 毫秒启动 380.75、按键 89.01、万行 117.94，均达标。第二组 Zig 15、18 和当前 15 首帧超时，Zig 20 按键 16 超时，第三组旧 C 2 按键 7 超时。保留全部样本，拒绝合并判通过。此前 rc87 三组 49/63/32 次失败，锁屏与并行负载期间不作正式判定。Linux 9ece13c 默认 Release 127/127，解包 7/7，rc101old 旧 C 六项全过。rc102b 实际 WSLg 80×24 三路各 23 个观测通过，保留独立探针和三组比较脚本，尚未正式跑满。

  - rc100 同线程 PrintWindow 进入 WM_PAINT 时 ISMEX_SEND 未置位，GetDC 同时被重定向，两个 T22 和嵌入 fzf 获得纯黑位图。缓存 WM_SIZE 时的窗口位图，仅在嵌入窗口重定向时回放软件帧。rc100f SDK 23 次 GPU 提交、1 次打印回放。rc101sdk 发现独立窗口 DWM 切换位图误判导致 case 7 为 127，限定后 rc102-win 10/10，case 7 恢复 85，backdrop=1。此次增量构建含并行工作区变动，须独立干净复测。

  - rc105b 按确认补齐 maximize、minimize 键盘动作，默认不绑定。Windows 私有桌面和 Linux X11 各 7/7，含真实窗口状态及 Zig 配置冲突用例。rc103 软件版 126/127，组合键探针改为等待 raw-ready 再发键，保留字节断言，随后连续 10 轮通过。macOS 仅同步实现。

  - rc104c 在 Windows Sandbox 144 DPI 对 9ece13c 重跑旧 C 输入，交互和独立模式均正常退出，各导出 27 帧。独立用例显式设 Consolas 12pt，与 ABI 3 探针的 16 DIP 一致，断言 13×29 像素下网格为 80×24，未改产品默认字体或放宽鼠标断言。

  - rc103 的 520b741 Linux GPU 构建 128/128，两个包各 7/7。rc106-live 在 WSLg Radeon 780M 轮换 b4965c5、520b741 软件、硬件，共 63/63、57/63、60/63。第一组 P95（毫秒）启动 72.177/96.909/385.076、键入 4.664/4.601/7.503、万行 40.405/38.381/43.529，仅万行三者达标。后两组有 9 次窗口失效，合并不通过。rc108 五次诊断首次 glXGetConfig 所在段 153–181 ms，上下文 22–28 ms，程序编译链接 5–7 ms。探针新增退出码，故意触发输入不匹配确认保留 client_exit=4 和失败状态，原九次原因尚未确定。

  - rc109-live 同包新探针重跑 189/189，未复现 rc106 退出。三组与合并软件全部达标，硬件仅万行达标。合并 P95（基线/软件/硬件/上限，ms）启动 61.885/63.089/288.573/74.262，按键 4.987/4.266/6.978/5.9844，万行 37.521/35.871/43.621/45.0252。rc110 之后将 GL 局部复制缩到新旧矩形并集的外接矩形，Radeon 780M 和 llvmpipe（含缩放故障恢复）移动、删除、无变化前台像素均与软件一致，性能待重测。

  - rc111 f63afd0 两套 Linux 安装包均 7/7。Windows tar 将唯一中文路径 tests/modules/主题.js 解错，核对 Git blob 后更名，Windows config 重跑通过；原 Linux 软件版 x11_script、config 失败及 hosted_io、server_ready 超时保留待复验。rc113 前台探针捕捉到一次 client_exit=4（输入不符，来源未确定）。按确认改用实验版软件首帧、独立连接后台 GLX 初始化和整窗切换。TERMOLE_GL_PROBE 仅基准构建启用，首硬件帧单报，全程核对渲染器，软件回退令硬件样本失败。rc114 Xvfb 实测 D3D12 Radeon 780M，静态窗口未触发重试，改为到期重绘，rc115 创建、图集、上下文、呈现四处故障均有注入记录并恢复，resize 未触发，仍需单独验收。

  - rc111/117/121 f63afd0 软件 Linux 原超时两项及中文模块修复后整套 127/127，GL 128/128。Windows 编辑器 6/6、其他 173/175，配置与调色板原失败项各复跑 5/5，调色板宽度偶发差异原因未定。安装包 fetch、Clink、PowerShell、托管和 144 DPI 几何通过。透明合成两次被 CoreWindow 遮挡，rc121 仅在新沙箱发 Escape，合成、字体、硬件和 WARP 均通过。rc118b 独立缩放记录 gpu_fault→xput→glcontext→glswap。

  - rc120 对照 b4965c5 / f63afd0 / aab2360（仅硬件探针构建）。隔离 Xvfb Radeon 780M 189/189，合并首硬件帧 P95 532.896 ms，混合启动 119.481/上限119.602、按键 11.573/5.683、万行 76.054/60.756 ms，分组及合并不通过。WSLg 前台 178/189，7 次子进程输入不匹配、4 次启动阶段失败。rc121 复用相同整行的绘制实例，四行 40 个实例取字形 10 次，Windows 绘制列表及 Linux 7/7 通过，尚未重测性能。

  - rc122-iso 在独立 Xvfb、D3D12 Radeon 780M 完整跑完 189 轮（b4965c5、f63afd0、5ee3506 GL 探针），混合启动三组通过，首硬件帧合并 P95 为 359.872 ms。按键三组未过，合并 9.765 ms，限 5.4888 ms。万行合并 46.688 ms 通过，第三组 44.840 ms 超过 44.5452 ms。rc120 前台 4 个启动失败含两次超时及 X 连接异常，保留待验，不再自动启动前台测试。

  - rc123–129 统一入口集成回归包含侧线 OSC、UTF-8、CSI、REP、ASCII 历史和 Linux PTY 合并，重排即时压缩并验证分配失败恢复，Linux 每 32 KiB 检查一次锁内解析耗时，满 1 ms 时发布进度。Linux 127/127。Windows 编辑器 0/6、其他 167/175（含 t17_wsl 通过）；rc126 单层桌面仍失败。rc127 传入真实调度器路径，隐藏沙箱 7/7，rc128 相同编辑器与工作目录迁到独立临时目录 6/6，rc129 隐藏沙箱原 offscreen 探针通过。累计覆盖 181 项，非一次无失败。

  - rc125-results，统一入口 Xvfb 两核，嵌套 Weston 运行 foot。Kitty kitten 同套 16 次、5 轮交错，30/30 网格 80×24，输入哈希一致。ASCII/Unicode/CSI/长转义中位 MB/s 依次为侧线 burst/l 61.7/52.1/49.5/98.9，92ba0f2 62.4/56.7/52.2/100.3，Kitty 57.6/59.9/41.3/89.5，foot 93.3/53.3/33.1/90.0，WezTerm 21.0/34.3/13.5/66.1，Alacritty 51.4/59.9/39.8/74.4。测解析吞吐，不代表显示。rc125writer/131/132b 双端各 60 组确定负载逐字节相同、4 组非法参数拒绝。rc134 Windows 私有桌面两版分进程轮换五轮 60/60，f63afd0→92ba0f2 写端返回中位 MiB/s 依次为 ASCII 47.88→126.51、Unicode 43.40→62.81、CSI 45.92→60.30、未知 OSC 27.49→92.28、未知 DCS 91.18→120.82、OSC8 24.25→80.87，未复现 CSI 降幅。ConPTY 可能消费序列，不推断下游收到全部字节。

  - rc137-anchor 默认 Windows 版、旧 C、Zig 分三次启动无剪贴板重定向的隐藏 Sandbox，189/189 网格与状态有效，三组与合并 12/12 达标，合并启动、键入、万行 P95 为 382.971/94.489/178.052 ms，上限 907.4388/113.4132/222.6816。不是宿主或实验 GPU 路径。Linux rc135-iso 189/189，混合启动及万行全过，硬件键入未过，按[按键延迟专项](render-acceleration.md#linux-gpu-按键延迟专项)继续。

  - rc139–141 GPU 常规帧改为脏行录制和复杂格局部栅格，保留完整实例和原快照回退，VBO 增量写入。trace 版 8/8，Radeon 前台缓冲逐像素和上传断言通过。rc141 同机 27 次诊断，2/0.5/0.25 ms 轮询下硬件 60 键 P95 各 7.408/7.486/5.913 ms。修订 3–22 的 180 帧 CPU 组帧 P95 0.275 ms，GLX 复制 3.970 ms，flush 0.006 ms；异步 GPU 153 条结果 P95 65480 ns，按提交时刻关联，不与 CPU 时长相加。仍需非追踪构建和独立原生环境复验。

  - 按[Windows 与 Linux 联合优化](render-acceleration.md#windows-d3d11-与-linux-opengl-联合优化)推进双端延迟像素、增量实例和失效重绘。rc142-iso 同提交 486ef64 的 b4965c5 基线/软件/硬件混合启动 P95 77.533/68.968/83.626 ms，首硬件帧 354.276 ms，按键 3.269/2.580/8.910 ms（上限 3.9228），万行 38.627/32.213/38.331 ms。硬件按键未过。

  - rc144 Windows 跟踪构建私有桌面 6/6，rc145-desktop 隐藏 Sandbox 7/7。Radeon 780M 与 WARP 各验 14 步离屏像素和上传，Present1 更新 (14,20) 至 (30,36) 右下开区间 范围（16×16），拒绝后整帧 288×180 重绘并核对像素。GDI 回放、14 组桌面字体和高色深恢复通过。rc143 Linux 486ef64 软件 127/127，GL 127/128，x11_reload_window 退出 10，rc146 六次复现三次，保留待修。

  - rc148 重载失败 9/12，PTY 已到 100×22，右下角正确，但左上红块消失。rc149 重绑 GLX 仍失败 2/12。网格尺寸生效时强制完整重绘，rc150 诊断 12/12，rc151 原 x11_reload_window 默认 GL 20/20、指定 D3D12 Radeon 780M 环境 10/10，另验 GL_RENDERER。

  - 06b487f 的 rc152-audit-gl95 全量 129/129。按[原生 Linux 对照方案](render-acceleration.md#linux-gpu-按键延迟专项)保留同机 Xorg、Xvfb 与 WSL 三方验收。未提供已授权的独立 Linux 实体机，当前入口自动使用 Xvfb，原生项待验。

  - rc152-audit-linux 默认构建 127/127。rc153 的局部读回实验未命中 77,440 像素的按键区域。rc154 扩大实验范围，三轮各 20 键，读回 309,760 字节/键，读取 P95 2.353 ms，可观测按键 4.850 ms，同轮 GLX 7.181 ms。仍需同步读回，未达 rc142 参考上限，未并入产品。诊断数据不替代正式三组验收。

  - rc155 Windows GPU 关闭跟踪构建，rc156 176/177，rc157 六个编辑器全过，rc159 同一程序隐藏 Sandbox 补过私有桌面失败的 windows_recovery_offscreen，累计 183/183。rc158 跟踪版核对正常及创建、图集、呈现、局部呈现故障。按[Windows 延迟专项](render-acceleration.md#windows-按键延迟归因与原生桌面验证)排查约 94 ms，暂无授权独立物理桌面。

  - rc160-anchor 三组 189/189，关闭跟踪的 rc155 GPU 构建 12/12 过线。合并 P95 启动 772.183、按键 94.433、万行 188.215 ms，上限 890.4228、113.2668、219.8652 ms。原探针未记录逐帧后端，不据此断言全程硬件。rc158→rc162 实验版将合帧到期改为内部重绘，正常跟踪整帧 816816 像素由 23 次降至 2 次，20 键各 133168 像素，Present1 成功 3→24 次。创建、图集、Present 与 Present1 故障均验到最终帧。新二进制待全回归及三组复验。

  - rc161b 客户区三点软件与 GPU 的 P95 相差 15.796 ms，单独列入 Windows 延迟专项。与桌面 DC 三点的同步读取分开验证。

  - b611174 的 rc164 176/177，rc165 编辑器 6/6，rc166 隐藏沙箱补过 offscreen，累计 183/183。rc168–170 逐键对照定位到 GPU 覆盖率路径重复调用 Direct2D。复用白前景值 0xffffff、黑背景的字形缓存后，rc170 同一隐藏沙箱三组交错，客户区三点按键 P95 修前 32.568、修后 16.703、软件 16.651 ms。详见 Windows 延迟专项。

  - 231e15c 工作区 Release 关闭跟踪，rc171gpu 176+6+1=183，rc172soft 174+6+1=181。均由隐藏 Sandbox 补过私有桌面 windows_recovery_offscreen，原始失败保留。rc173-anchor GPU 与 rc174-anchor 软件各 189/189，三组和合并各 12/12。合并启动/按键/万行 P95 分别 687.969/94.379/173.355 和 393.482/94.453/178.268 ms。bench.exe 不记录逐帧后端，保留独立硬件验收。rc175 Linux Radeon 创建、图集、上下文、呈现各命中一次故障并重建，普通探针未触发缩放，另用 rc175x 独立变窗验证 glswap→gpu_fault→xput→glcontext→glswap。

  - rc176-iso 由 231e15c 归档构建，Xvfb + Radeon 780M 三组 189/189。混合启动、首硬件帧、按键、万行合并 P95 为 64.935、295.988、8.771、31.993 ms。按键三组 7.049/8.892/8.052 均超限，合并上限 3.1212 ms。默认软件 2.485 ms。硬件按键仍阻塞发布。

  - rc177 实验用 512×256 离屏缓冲读回变化区域，60 键 P95 6.850 ms，对照 6.768 ms，未采用。rc178 保留 GL 3.3 局部裁剪，按相交范围偏移实例起点。8/8 定向回归及 Radeon 逐像素对照通过。移动、删除、无变化和单格改色分别绘制 2、1、0、1 个实例，上传 36、0、0、36 字节。单轮按键 P95 6.793 ms，仍超限。

  - f260e8a 归档 Release，rc180-soft 127/127、rc180-gl 128/128。rc179-iso 189 轮，硬件按键 P95 三组 8.907/8.993/8.846 ms，合并 8.923 ms 超 3.2256 ms，软件 2.580 ms。第二组启动 82.361 ms 超 76.7124 ms，合并 68.801 ms，首硬件帧 308.605 ms。万行三组均过、合并 34.743 ms。保留失败，不发布。

  - 按用户要求，未获授权 Linux 实机前暂停 Linux GPU 专项和 WSL/Xvfb 重复基准。保留 rc179 超限、原生对照和必要回归。rc181 延后 GL 初始化、rc182 统一呈现方式未解决键入延迟。rc183 合并图集上传虽通过像素检查，rc184/185 交错对照 P95 均变差，实验保存在 build/history/rc183-atlas.patch，已从工作区撤出。rc186 两个 Linux 候选归档校验和解包比较通过，软件和 GL 各 7/7，GL 包含诊断探针，仅供验证。

  - Windows 打包副本与 rc173/174 各三组二进制同哈希。rc195 临时目录精简 PATH 经 termole_check 与 windows_input_batch，默认及 GPU 各 19/19（14 项经 EXE 或 TERMOLE_HISTORY_EXE 检查打包程序，另 5 项为宿主配套）。含两类 fastfetch、Ctrl+R、网格边缘和 hosted_io。rc188–193 的超时保留，私有桌面缺常驻批次窗口时原版与安装版完整脚本分别用 90.236/89.763 秒，rc194 恢复批次入口后同目录原 35 秒限制内 14.05/15.96 秒。rc187b/196 工作区 D 盘运行仍失败，rc197 在私有桌面交叉更换工作目录和相同哈希程序的所在目录，纯控制台均成功，D 盘工作区的最小 USER32 程序在 main 前和 Termole 同报 0xc0000142，C 盘临时目录程序均成功。尚不能断言所有 D 盘路径或原生桌面都受影响。

  - 按用户批准补齐 sessions()、sessionInfo(id) 和 setWindowMode(mode,id?)。仅同一 Server 的托管窗口共享会话目录，窗口发布快照，16 项有界 FIFO 由目标窗口线程处理。rc201 新测试结束后未移除测试进程引用，导致后续断连断言误判，已修复夹具。rc204 Linux 软件版 127/127。rc205soft Windows 软件版 174/175，另六个编辑器通过，私有桌面失败的 windows_recovery_offscreen 在隐藏 Sandbox 补过，累计 181/181。rc202 Windows 私有桌面、rc203 Linux 独立 Xvfb 的 session_script、hosted_io 各三轮通过，旧 Zig src/script.zig:2742 的队列拒绝和过期 ID 另有单测。macOS 保留接入、暂免验证。

  - 按确认补齐 `reload PID`。同用户本地通道核实目标 PID，窗口线程各自校验配置、QuickJS 和字体，X11 另同步 PTY 网格结果。rc209 Windows 定向三轮，rc211 Linux 127/127，rc212gpu Windows 私有桌面 176/177、编辑器 6/6、原失败 windows_recovery_offscreen 隐藏 Sandbox 通过，累计 183/183。rc213/214 两端补测 letter-spacing=32767 失败、逐一损坏两份 TOML、恢复后共同提交，混合无源窗口保留。未模拟操作系统拒绝恢复旧 PTY 尺寸。

  - Server JSON 共享、跨窗口命令与原子重载集成后，rc219soft / rc220gpu Release 关闭跟踪。私有桌面分别 174/175、176/177，编辑器各 6/6，唯一失败 windows_recovery_offscreen 同程序在隐藏 Sandbox 分别通过，累计 181/181、183/183。rc221 两份 make-asset 产物 SHA-256 对上构建程序，rc222 最小 PATH 干净目录两版各 19/19（14 项直接使用包内程序，另 5 项配套探针），含 hosted_io、Clink 和 fetch。未发布。

  - rc223 Windows 软件版私有桌面及 rc224 Linux Xvfb 的 hosted_io 重放旧 Zig 四种脚本拒绝。连续拒绝后新客户端写入 42，旧回调应答 43，新客户端读回旧 JSON 与标记并退出 48，恢复原文件后进程级重载成功。rc225 两份 rc221 干净包各 19/19，已核对 hosted_io 实际引用包内程序及 SHA-256。rc227 复现字体诊断不匹配，rc231 复现 Windows 调用端错误行结尾多出 CR。改用已有诊断通道，调用端精确比对返回码和完整错误行，目标窗口另验错误类别和脚本消息。rc237、rc238 Windows 软件和 D3D11 定向各 17/17，rc239 Linux 127/127。覆盖未知布尔项、缺 URL 占位符、字体超限、含 NUL 模块名、异步异常、监听器超限和 Promise 超时。timer_script 单测同步与异步回调超时。rc240 两份候选包核对 SHA-256，rc241 干净目录各 19/19。rc242、rc244 Windows 两版 hosted_geometry、hosted_io 和 rc243 Linux session_script、hosted_io 均通过。旧快捷键 F8 读共享值，F7 排队异步写入 99 后超时，验证旧值仍为 1、超时消息正确。新客户端完成往返并退出后 F9 通过已处理的 Promise 拒绝读取同伴留下的 4，成功重载前后核对窗口句柄。rc254-links.log 已覆盖旧 Zig 的九组 URL 和正则交互。rc255-audit-linux.log 为 127/127。rc256soft 与 rc257gpu 的 -win.log 各有一项离屏恢复失败，隐藏沙箱同程序补验通过，-editors.log 各 6/6。rc258-256soft、rc258-257gpu 内 termole.exe.sha256 分别为 7c06c4a1dae83903db817a67bf057206400e51fb22ae26dcf7607d3941839628 和 24f130e1a9dc49b102497c7f707a36df2b42427e400063a3371f22eaa810c892。rc259 两版精简 PATH 各 19/19，含辅助探针。rc260 两份 -links.log 各 9/9，原命令接收程序核对中文 URL、正则参数、默认取消、明确确认和退出诊断，保留窗口正常关闭返回 0。

  - 按用户确认实现普通终端 `-H` / `--hold`。独立、托管各测正常和非零退出，等待进程结束后 F8 读取原输出，F9 关窗返回 0、47，拒绝管道、JS TUI 和检查配置组合。rc245/246 定向通过，rc248 GPU 15/15、rc249 Linux 127/127。rc247 Windows 软件 14/15，hosted_io 末段管道重载返回 1 而非 43，stderr 空。rc250 同一构建 hosted_io、pipe_stream 各连续五轮通过，首次异常原因待查。

---

## 迁移前的 Zig 计划与证据（历史记录）

在 Windows 10 1809 及以上 x64 系统上用 Zig 实现 foot 可迁移功能与 [设计索引](../design/README.md) 所列能力的超集。用户可以独立运行 Shell 和 TUI，也可以从桌面工作流使用 `--pipe` 启动交互程序，通过标准流交换数据并取得退出状态。

## 自包含 QuickJS TUI

- [x] 独立 QuickJS 终端程序、ANSI、键鼠与调整大小。hello 实拍中文、彩色文本和 48×10 重排，正常直接启动无子进程。
- [x] 无边框、管道、退出码与真实 Shell 回传。CMD 收到 yes/0，Windows PowerShell 收到 no/1，取消 130。跨块中文与 54 KB 输出、stderr 和延时退出已验证。
- [x] 先接入可选粘贴脚本。原生及脚本桌面验收通过，包括实际 Clink、CMD、双版本 PowerShell、括号模式、长行、200 行翻页、窄窗、父子窗关闭、焦点、输出隔离、错误拒绝和缺失或语法错误回退。
- [x] 接入 url、launcher、command、clipboard 和 primary。六场景通过宿主确认入口验证类型、净化文本、空授权预览、显式退出与异常拒绝。ReleaseSafe 完整默认回归 110/110 步，更新用法断言后复跑 245/245 项，其余复用缓存。独立 test-tui、test-tui-paste、test-shell-paste 各 53/53 步通过。独立执行测试从临时目录运行单 EXE，规避缓存目录运行时创建 PID 文件失败。桌面焦点受限时检查命中窗口再点击并恢复指针。

## 确认框视觉优化

- [x] 居中确认框按标题、分页提示和最长行的显示宽度布局，保留 76 列上限。使用主题色绘制完整边框、分层背景与等宽按钮。简短授权仍使用单行底栏。
- [x] ReleaseSafe 渲染与输入专项 105/105，真实桌面 test-shell-paste 53/53 步通过。深浅主题截图核对中文和边框，短例 37 列，200 行预览翻页像素变化。另用桌面鼠标实点 PowerShell 的 No 和 Yes，首次因 Clink 失焦停止，重跑通过。

## 多行粘贴确认

- [x] v0.2.7 的 CMD 用 `prompt $e[?2004hPasteReady$G` 复现直接粘贴。现于规范化前检查原文 CR/LF，批准后保留 DECSET 2004 编码。ReleaseSafe 下 `test-vt test-input single` 64/64 步、290/290 测试通过。
- [x] 新增独立 `zig build test-shell-paste`，ReleaseSafe 53/53 步通过。真实桌面检查 CMD、带提示符过滤器的 Clink、Windows PowerShell、显式开启括号粘贴的 CMD，核对 Ctrl+Shift+V、浮层像素、默认拒绝与批准后的屏幕文本。另用 clip 写入 200 行检查翻页和 Esc。旧版前三种默认会话也能弹框，未证实用户原窗口当时的模式。

## 内置 TUI 交互

- [x] 按[设计验收条件](../design/rendering.md#内置-tui-交互)实现底部确认栏和居中预览，覆盖链接、外部命令、危险粘贴、剪贴板授权。
- [x] 验证键盘和鼠标、默认拒绝、输入隔离、取消和历史完整性。离屏 Direct2D 核对两种浮层的网格位置、主题颜色和文字，真实子进程验证浮层输入隔离。修复布局整数溢出和 CRLF 预览分配长度。Debug 输入及渲染专项 104/104，托管专项 61/61 步，最终 ReleaseSafe 完整回归 110/110 步、470/470 测试通过。此功能在 v0.2.6 发布后实现。

## v0.2.6 发布

- [x] 以 863032f 发布为 Latest，唯一附件 termole.exe，ReleaseSafe 110/110 步、468/468 测试通过。匿名下载、版本与许可验证通过。SHA-256 967A085D26AA0B1C1FF04764D5E6A312E688AD2BB959CC1CD3E11AC52A25417B。

## Termole 图标定稿与双仓同步

- [x] 同步 Artwork C 款到 `src/termole.ico`，嵌入 EXE，设置窗口及临时通知默认图标，保留自定义图标优先。双仓哈希一致，EXE 含 16、32、48、256 四帧，Debug 构建及 `test-input` 61/61 通过。
- [x] Windows 11 桌面验收通过。EXE、运行中窗口的大小图标、任务栏新增的 Termole 按钮及 Alt+Tab 切换器均显示 C 款。

## 管道提前关闭与真实窗口吞吐

- [ ] 确认管道窗口提前关闭的根因。上轮等待 `old-realm-live` 时窗口提前关闭，当前桌面独立重定向 EOF、拒绝重载和快捷键流程修改前后各 40 轮均通过。成功但无字节的 CONIN$ 读取继续等待，保留看门狗和意外字节失败断言，读取错误带 Win32 码。正式 Debug `test-hosted` 61/61 步通过。临时精简驱动在隔离桌面另见 0xc0000142，发生在初始化阶段，未证实和原来失败有关。
- [x] 真实窗口 12 轮四版交替。将 ConPTY 输出管道请求容量调至 64 KiB，单次读取上限 32 KiB，简化 SGR 复位。相对上轮 40 MB ASCII 201.97 → 167.36 ms，24.9 MB ANSI 280.60 → 215.69 ms，20.5 MB UTF-8 198.60 → 146.66 ms，三项均 12/12 轮更快。可见输入 7.59 → 7.54 ms，48 次翻页 351.62 → 343.52 ms。
- [x] Debug 和 ReleaseSafe 分别 110/110 步、467/467 测试通过，包含管道重载、跨 16 / 32 KiB 读取边界的文本和 SGR 样式对照。本机报告见 `.local/perf235/stream.md`。

## 输入、滚动与离线输出复测

- [x] 隔离输入与滚动。去掉同窗口大输出后，上一轮优化版与 v0.2.5 的 12 轮可见输入配对中位差为 +0.13 ms，48 次翻页总耗时中位数 358.85 / 358.93 ms。没有稳定复现上一轮的大幅差距。
- [x] 复用绘制暂存区，预分配网格，单个 ASCII 字符直接引用 UTF-16 表。独立 12 轮对照上一轮优化版，可见输入 8.24 → 7.96 ms，48 次翻页 351.72 → 344.98 ms。配对差异小，不能保证每轮提速。
- [x] 优化空白行 ASCII、UTF-8，核对分块和宽字符行为。四版各 12 轮窗口和 20 轮离线复测。相比上轮，可见输入 7.78 → 7.74 ms，连续 48 次翻页 352.53 → 347.97 ms，翻页进程 CPU 时间 234.38 → 203.13 ms，翻页总耗时 P95 429.68 → 372.70 ms。空白行融合检查与写入，常用汉字按双宽处理。离线 ASCII / UTF-8 分别降低 22.7% / 31.1%，四版可见文本哈希一致。对比 v0.2.3，离线 ASCII 20 轮仅 11 轮更快，真实 40 MB ASCII 仍慢 4.4%。ANSI 比上轮离线和窗口中位数分别增加 14.4% 和 4.2%，逐轮配对差中位数 +0.13 ms 和 +0.41 ms。
- [x] ReleaseSafe 110/110 步、466/466 测试通过。首次 Debug 466/466 测试通过，但 hosted-test 在独立重定向管道等待 old-realm-live 时窗口提前关闭。仅在失败后等待退出码以增强诊断，未改变正常等待和断言。重跑 Debug 110/110 步通过，本次执行 209/209 测试，未再复现，根因未确认。本机报告见 `.local/perf235/next.md`。

## 原生 Zig 输出性能

- [x] 定位 ASCII 回退并优化可打印文本。仅在解析器空闲、空白行无旧引用且不触及右边界时直接批量写入，其他情况沿用 Ghostty。
- [x] 处理 UTF-8 和 ANSI。启用上游 SIMD 解码，常用完整数字 SGR 直接分发给 Ghostty。排除手写 UTF-8 转码，离线实测慢于 v0.2.5。
- [x] 重新对比两个发布版与优化版本，完成完整回归。按确认的配置，ReleaseSafe 下 Ghostty 使用上游 ReleaseFast，Termole 保留安全检查。Debug 110/110 步、466/466 测试，ReleaseSafe 110/110 步、465/465 测试通过。新增分块输入与原生解析的文本、光标及样式对照。
- 12 轮真实窗口大输出相对 v0.2.5 耗时中位数，ASCII 40 MB 降低 4.8%，UTF-8 20.5 MB 降低 7.0%，ANSI 24.9 MB 降低 11.1%。相对 v0.2.3 分别为 +0.5%、+2.2%、−8.4%。18 轮离线回放三版可见文本哈希一致，ASCII 和 UTF-8 仍比 v0.2.3 慢 41.7% 和 12.4%。常规输出第 12 轮旧版与优化版均有长尾，可见输入和滚动有波动，未确认原因。实测数据见本机 `.local/perf235/result.md`。

## 实测版本性能与 XDG 路径

- [x] 对比 v0.2.3 和 v0.2.5。12 组真实窗口配对中启动、可见输入和翻页未见稳定退化。大输出复测中，40 MB ASCII 耗时中位数增加 12.3%（10/10 组更慢），ANSI 增加 4.2%，中文增加 7.2%。18 组离线 VT 对照也有回退，仅启用 SIMD 不能恢复 ASCII 性能。十倍量预热出现一次 ANSI 完成标记超时，未确定原因。
- [x] 配置和 ConPTY 缓存优先使用 XDG 目录。已用临时用户目录实测配置优先级、旧配置回退、HOME 展开、中文多级缓存以及运行库文件哈希。ReleaseSafe 完整回归 106/106 步、465/465 项通过。

## 发布 v0.2.5

- [x] 已推送 88de59c 并发布 [v0.2.5](https://github.com/Coh1e/termole/releases/tag/v0.2.5) 正式版，已核实 Latest。提交归档 ReleaseSafe 构建与 VT、Shell 复验 58/58 步成功，224/224 项通过。匿名下载唯一附件 termole.exe，版本 0.2.5，SHA-256 与构建产物一致（ba1a02f1e9f14dff786ab4c8d58f8218f9afddbf8d1f0d40e27c5c46db459b6a）。

## 复核原生 Zig 迁移回退

- [x] 复现输入路径重复滚动和三处行为差异。修复前 test-vt 原有 219 项通过，新加 4 项失败。已在底部的 64 次请求使压缩活动序号从 3 增至 67。相同查询重复提交停在第一项，RIS 后会话名应答损坏，最长内联 OSC 66 文本的矩形选区缺列。
- [x] 恢复活动视口快速返回、同词搜索续选、RIS 后会话名和长 OSC 66 选区。普通字符及无链接单元格跳过额外查表，首次布局前恢复鼠标默认几何值。新增 5 项回归。Debug、ReleaseSafe 各自运行 zig build test single，均为 104/104 步、464/464 项通过，含 VT 224/224。连续 64 次底部请求不再递增压缩活动序号，未测量实际耗时收益。

## 发布 v0.2.4

- [x] 发布提交 ded40f0 已推送。[v0.2.4](https://github.com/Coh1e/termole/releases/tag/v0.2.4) 正式版已设为 Latest。使用全新 Zig 缓存从提交归档构建，ReleaseSafe single 和 test-shell 共 52/52 步成功。匿名下载唯一附件 termole.exe，版本 0.2.4，SHA-256 与构建产物一致（4cfb142f8cdec4a545ea02a1c2363927656dce82eb2a99bcb456eb658bbc63b9）。

## 清理旧工程并接入原生 Zig VT 核心

- [x] 移除旧版自研 C/C++、SDK、CMake、专用测试与脚本。删除前逐文件校验本地备份，保留第三方运行库、源码与许可。
- [x] 锁定上游 vt-1.0.1，直接导入 ghostty-vt。Zig 0.17.1 已通过 test-vt，包括原生流、输入、渲染、搜索、选区和 ConPTY 协议探针。首轮发现 OSC 66 发送整块缓冲区和设备属性回调缺失，已修复。
- [x] 更新构建、设计说明、使用说明与内置许可。Debug、ReleaseSafe 分别运行 zig build test single，均为 104/104 步、459/459 项通过。ReleaseSafe 的 bin 目录只有 termole.exe（6,532,096 字节）。独立剪贴板测试普通权限创建窗口站失败（错误 5），同一 ReleaseSafe 测试程序经 UAC 提权后退出码为 0。

## 修复交互式 Shell 的管道返回

- [x] 用 v0.2.3 复现 CMD 无选择输出、Windows PowerShell 5.1 直接赋值为空且退出码未更新。控制台子系统修复 Shell 等待，外层控制台输出另由客户端转发。重定向到文件或管道时沿用原始句柄。
- [x] 保留单 EXE 和 Windows 10 1809 x64 目标。Windows 11 24H2 及以上通过嵌入清单避免额外控制台。旧系统允许双击出现额外控制台，未实机验证。
- [x] 新增 `test-shell`，从交互式 CMD 进入 Windows PowerShell 和可用的 PowerShell 7，直接检查结果行、空结果和退出码。可用时用 fzf 的 load:accept 自动确认。未加下游过滤。无父控制台启动时检查可见窗口与 AttachConsole 结果。
- [x] 完整回归通过。几何测试先在同一窗口确认键盘队列可用。先前的搜索标题与热重载超时在最后两套完整回归中没有重现，未确认同一根因。

## 统一终端启动和管道参数

- [x] 先验证普通 Shell。CMD、Windows PowerShell、PowerShell 7 和 WSL Bash 通过脚本发送命令、上方向键、Tab、Ctrl+C、多行输入和退出命令，核对历史、补全、输出与退出码 42。WSL 服务首次返回 E_UNEXPECTED，直接调用也失败，恢复后 Bash 复验通过。
- [x] 将管道入口并入普通终端的 `--pipe` 参数，保留 `--stderr`，删除旧子命令、窗口默认值分支及独立脚本启动接口。
- [x] 复验独立与托管管道、脚本任务迁移和完整回归，更新[标准流设计](../design/stdio.md)与 README。
  - PowerShell 5.1、7 的六组重定向检查通过。真实 fzf 在 `--pipe -e`、`--pipe --` 以及直接写程序名时均用 load:accept 自动返回 PIPE_target。独立和托管默认 80×24，EOF 探针已同步更新。脚本专项 45/45，管道双重载通过。
  - 最终 `zig build test single` 两种构建各 68/68 步，Debug 实跑 240/240、ReleaseSafe 实跑 209/209，其余复用缓存。首轮 DXGI 颜色、窗口 F6、EOF 窗口采样、PID 客户端超时等波动未确定共同原因。单独测得 CMD 客户端约 0.37 秒返回 19，ReleaseSafe 托管专项 22/22，完整回归按原断言通过。

## 复查桌面失败、验证独立剪贴板并补齐 foot 差异

- [x] 同一份 v0.2.0 ReleaseSafe 快照在解锁桌面后 73/73 步成功，字体、DXGI 和 Sixel 采样均恢复。Debug 也通过。未改渲染实现，截图不匹配时增加输入桌面访问诊断，保留原有断言。
- [x] 本轮独立原生剪贴板复验通过。普通权限 CreateWindowStation 返回 5，仅对本次构建的 clipboard-test.exe 进行 UAC 提权后退出码 0。创建具名窗口站后，原主线程 SetThreadDesktop 失败。改为新线程先切换桌面，确认隔离后再建立窗口，退出并回收线程后才关闭桌面。
- [x] 单文件发行与 Windows 10 1809 x64 编译目标（本阶段本机范围）。目标 win10_rs5，使用 icuuc.dll、GUI 子系统和父控制台连接。Windows 11 build 26300 的系统 ConPTY 会吞掉部分查询，改用内嵌运行库并在缓存不可用时回退系统版。ReleaseSafe 首轮 415/415，最后一轮 66/66 步、实跑 204/204，含管道会话和许可查询。独立目录仅 termole.exe，Shell 启动 cmd.exe 时未新增 Windows Terminal，PrintWindow 采到 2228 个非背景样本，管道 CLI 返回 42。交互式 CMD 需 start /wait 获取同步等待语义。Windows 10 1809 与旧版 Windows 11 尚未实机验收。
- [x] 按[验收缺口](gaps.md)完成 foot 1.28.0 本阶段本机可验范围。
  - 收尾回归。真实拖动改用 SendInput 并读回指针位置，Debug 和 ReleaseSafe 各连续两轮 15/15 步。托管搜索核对原窗口标题转换，仅对未生效的空搜索启动补发一次 F5。响铃焦点与限频专项随输入测试通过。最终默认回归两种构建各 66/66 步、实跑 240/240 项通过，未变化项复用缓存。
  - 范围外。旧系统实机、跨屏 DPI、触屏和人工感知验收另列。Windows 平台适配及已确认的行为差异保留。历史指针错误 5、标题超时及注入轮单次探针管道关闭未能确定唯一诱因，最终回归未复现。详见[逐项验证记录](foot-evidence.md)。
  - [逐项验证记录](foot-evidence.md) · 输入、渲染、协议与桌面测试。已实测 Windows 通知横幅、焦点抑制、人工点击恢复窗口并置前、OSC 99 关闭，修复仅删除托盘图标后横幅仍可见的问题。独立与托管各复验 7 组命令行参数，受控延迟复现 `keypad-probe-ready` 超时并修复跨阶段共用计时器的问题，单阶段超时负例通过。独立与托管 普通及管道会话已读回默认及显式行列数，`test-hosted` 两种构建均通过 22/22 步。
  - I397、I426 的 12 种窗口启动组合通过，覆盖像素尺寸、最大化与全屏优先级和恢复。新增检查前后两轮默认套件 Debug、ReleaseSafe 均通过 66/66 步，实跑 191/191。
  - I201、I384、I448 已核对 WARP 字形边缘、主题切换和粗体提亮。I234 按确认保留末键 Shift 规则，URL 和命名正则的复制与粘贴均已验证。 修正 DXGI 回退装饰线跨帧采样。最终 Debug、ReleaseSafe 默认套件各 66/66 步、实跑 194/194。
  - I873、I886 已按确认对齐 foot 的 URL 下划线默认值，保留显式旧外观并更新 README。I465、I1766 已验四种复制目标和双向拖选。
  - 已隔离剪贴板命令测试的焦点和修饰键，并为管道会话 EOF 增加输入同步标记。两项受控复现及负例见[验证记录](foot-evidence.md)。I460、I1776、I1783 已通过双击选词与搜索边界对照。 最终两种构建输入专项各 49/49，默认套件各 66/66 步，Debug 实跑 197/197、ReleaseSafe 228/228。
  - [鼠标绑定](parity/configuration/mouse-bindings.md)已实测三击、四击、右键扩选、双轴滚轮、应用捕获覆盖、中键粘贴和缩放重绑。 Debug 和 ReleaseSafe 输入专项各 52/52，默认套件各 66/66 步、实跑 200/200。
  - I1328–I1351 按确认对齐备用屏幕普通输入的八种回滚快捷键，已更新 README。I1520–I1648 [搜索绑定](parity/configuration/search-bindings.md)已补本机验证。
  - 托管重载与 URL 确认框改用原窗口按键往返确认，脚本退出改为隔离桌面、独立限时、ConPTY 字节与真实 Shell 双重验证。历史三次异常的确切诱因未复现。I1365、I1659、I1663 已核对搜索入口及 URL 动作优先级。Debug、ReleaseSafe 输入各 55/55，完整默认各 66/66 步、234/234。管道会话重载追加各五轮均 16/16 步，含错误字节负例的说明见[验证记录](foot-evidence.md)。
  - I1458、I1462 已按确认对齐备用屏幕提示符跳转键并更新 README。I1324、I1368–I1376、I1466、I1492 已补[快捷键验收](parity/configuration/key-bindings.md)。Debug、ReleaseSafe 输入各 57/57，WARP 渲染各 38/38，默认套件各 66/66 步、236/236。
  - I1379–I1393、I1511 已验证派生终端、窗口状态往返、四种 Pipe 来源与定向关闭。修复重复进入全屏时普通边框回返，按确认转交备用屏幕的 pipe-scrollback 快捷键。Debug、ReleaseSafe 输入各 57/57，默认套件各 66/66 步、实跑 205/205，见[窗口与 Pipe 验证](foot-evidence.md)。
  - I506、I841–I858、I1354–I1361、I1432、I1452 已补环境变量、回滚指示器、双来源粘贴和命名正则多目标[验证](foot-evidence.md)。Debug、ReleaseSafe 输入各 58/58，WARP 渲染各 39/39，默认套件各 66/66 步、实跑 207/207。
  - I975、I981 已按确认对齐下划线光标粗细及位置，更新 README，并修正 DXGI 固定贴底采样。I995、I999 已核对指针隐藏及滚轮模式。Debug、ReleaseSafe 输入各 58/58、渲染各 40/40、默认各 66/66 步及 208/208，真实桌面各 15/15 步。中间失败见[验证记录](foot-evidence.md)。

## 范围与验收资料

- [已确认范围](scope.md)
- [已有成果](results.md)
- [验收记录与缺口](gaps.md)
- [功能对照清单](parity/README.md)
- [已完成：验证共享 VT 核心并修复已复现的差异](shared-vt.md)
- [v0.2.1 单文件发行](release-021.md)
- [已发布：Windows 11 x64 正式版 v0.2.0](release-020.md)
- [后续工作建议](suggestions.md)
- [待确认](questions.md)
