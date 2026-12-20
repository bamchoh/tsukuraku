# Tsukuraku (ツクラク) — 由 AI 绘制画面的 HMI

[English](README.md) | [日本語](README.ja.md) | **简体中文**

> 本文是英文版 [README.md](README.md) 的简要中文说明，只包含概要。各项功能的详细说明请看英文版。
> 中文由 AI 翻译，尚未经过以中文为母语的人校对。如有错误，欢迎在 [issues](https://github.com/bamchoh/tsukuraku/issues) 中指出（可以用中文）。

[![CI](https://github.com/bamchoh/tsukuraku/actions/workflows/ci.yml/badge.svg)](https://github.com/bamchoh/tsukuraku/actions/workflows/ci.yml)

> **画面交给 AI 来画，轻松做出 HMI。**

Tsukuraku 是一套**可以让 AI 绘制画面的 HMI 设计器和运行程序**。对 Claude 等 AI 说出你想要的画面，例如
"做一个有三个仪表、一个 XY 图和状态表的生产画面"，AI 就会编写画面、用运行程序把画面画成图片、查看图片并自行修改。
打开着的设计器会自动重新读取结果，最后由你手动完成。完成的项目可以直接在 PC 和触摸屏（树莓派等 Linux 板）上运行，
并通过 Modbus、SLMP（三菱 MELSEC）、FINS（欧姆龙）、S7（西门子）、EtherNet/IP（罗克韦尔、欧姆龙）、OPC UA 和 MQTT 连接 PLC。

![客户的需求、AI 绘制并修改的过程、完成后运行中的画面](docs/images/demo_ai_zh.gif)

*一句需求，3 分 24 秒，绘制并修改 6 轮，没有人工修改：这是一个只通过说明（skill）了解本工具的新 AI 做出的画面。
每一轮的图片和 AI 的笔记在 [`projects/bottling/renders`](projects/bottling/renders) 中。*

名字来自日语的 *tsukuru*（作る，制作）+ *raku*（楽，轻松）。

**手边有 PLC 吗？** 西门子 S7、EtherNet/IP（罗克韦尔、欧姆龙 NJ / NX）、三菱 MELSEC 和欧姆龙 FINS 的驱动还没有在真实的控制器上测试过。
[测试方法](docs/plc-testing.md)（英文，约 20 分钟）：每个驱动都有现成的测试项目，除了你创建的测试区域外只读取。结果可以用报告表单提交（可以用中文）。

**第一次使用？请看 [最初的五分钟](docs/quickstart.md)**（英文）：下载、打开演示项目、让 AI 做一个画面。版本为 0.x，见下文"版本"。

| | | |
| --- | --- | --- |
| ![生产：仪表、XY 图、表格](docs/images/demo_production_en.png) | ![报表：日志显示和报警统计](docs/images/demo_reports_en.png) | ![计划：日期时间、数据传输、声音、邮件](docs/images/demo_planner_en.png) |

演示项目的这三个画面，以及定时任务、声音和数据传输的设置，**都是由只拿到说明（skill）的 AI 做的**（没有给它文档，也没有给源代码）。

## AI 为什么能画画面

1. **画面是文本。** 一个项目由 `project.json` 和每个画面一个 JSON 文件组成。AI 可以像写其他文件一样写它。
2. **说明（skill）告诉 AI 怎么写。** `tools/skill/hml-screens/` 列出了所有部件、属性和动作（由设计器自身的定义生成，不会和实际不一致），
   还有布局、触摸操作的规则和可以运行的示例。它随设计器一起发布。说明是英文的。
3. **运行程序检查结果。** `hml_runtime --check --render` 不打开窗口，也不连接设备；它列出错误
   （未知的键、不存在的变量、没有翻译的文字），并把每个画面画成图片。AI 读这两样东西，然后自己修改。
4. **需要时也能写连接。** 给 AI 一份地址表（CSV、表格、PLC 的标签），它会写出变量和驱动的地址表
   （`tools/skill/hml-screens/reference/drivers-guide.md`）：先只读，只在你允许的地方写入，文件里不写密码。
   连接本身由你来试：AI 不会连接设备。
5. **从旧 HMI 的照片开始。** 给 AI 现有 HMI 每个画面的照片（或手绘草图），它会做出同样的画面，
   并列出照片看不出来的内容（每个值从哪里来、按钮实际做什么），而不是去猜
   （`tools/skill/hml-screens/reference/from-photo.md`）。
6. **设计器跟着更新。** 它会重新读取 AI 改过的文件，显示问题列表，你可以移动、改样式或重写任何东西。

它不做的事：AI 不会设置与 PLC 的连接（驱动、用户和设备的设置由你决定），画面的*含义*（变量对不对、单位对不对）仍需要人来确认。
AI 只写文件，不会连接设备。

## 包含什么

- **设计器**（`hml_designer`，Windows）：画面、变量、报警、配方、多语言文字的编辑，以及向设备部署。
- **运行程序**（`hml_runtime`，Windows / Linux / 树莓派）：报警、趋势图、配方、数据 / 操作 / 系统日志、用户和权限级别、Lua 脚本、
  定时任务、声音、邮件、日志上传、设备之间的数据传输、远程操作（VNC）、OPC UA 服务器。
- **设备上的系统设置画面**：网络、显示、用户、驱动、变量、PLC 地址、部署、U 盘更新。可以显示英文、德文、日文或**简体中文**
  （`"system_language": "zh"`）。
- **中文字体**：设计器附带简体中文字体（Noto Sans SC，GB 2312 的 6763 个汉字）。在新建项目的对话框中选择"Simplified Chinese"，
  或在项目页的"Font"中添加。
- **演示项目**（`projects/`）：`demo`（800x480）、`bakery`（面包工厂，21 个画面）、`bottling`（上面视频中的灌装线）、`factory`、
  `metro`，以及 3.5 英寸 480x320 面板用的项目。

可执行文件和文件格式保留简称 `hml`（`hml_runtime`、`hml_designer`、`.hmlproj`）。

## 让 AI 做画面

需要的只有设计器的安装包（`hml_designer` 和同一文件夹中的 `hml_runtime`），以及一个能在电脑上读写文件的 AI
（Claude Code、Claude 桌面应用等）。不需要编译环境。

1. 在设计器中打开项目，按工具栏上的 **AI**。
2. "复制"出现的文字交给 AI，在最后一行写上你想要的画面。文字中包含随设计器附带的说明（skill）、项目文件夹和运行程序的位置。
3. AI 改了文件后，**打开着的设计器会自动重新读取**。请检查外观和问题列表。

**关于在中国使用的 AI：** 我们只用 Claude Code 试过。说明（skill）使用通用的 Agent Skills 格式（`SKILL.md`），
Qwen Code、TRAE、Kimi Code 等工具也能读取这种格式。但 Tsukuraku 需要 AI 能够**查看图片**（`--render` 画出的画面），
请使用支持图片的模型。我们还没有用这些工具实际试过；如果你试了，欢迎告诉我们结果。

## 支持的 PLC 和协议

| 驱动 | 连接对象 |
| --- | --- |
| `modbus_tcp` / `modbus_rtu` / `modbus_ascii` | Modbus 设备（RTU / ASCII 用串口） |
| `slmp` | 三菱 MELSEC 的 CPU 或以太网模块（SLMP / MC 协议的 3E / 4E 帧，TCP） |
| `fins` | 欧姆龙 PLC（CS / CJ / CP / NJ / NX，FINS/TCP） |
| `s7` | 西门子 S7-300 / 400 / 1200 / 1500（S7-1200 / 1500 需要在 CPU 中允许 "PUT/GET 通信"）。只用模拟 PLC 和 Snap7 服务器测试过，尚未用真实的 PLC 测试 |
| `enip` | EtherNet/IP（CIP 显式消息）：罗克韦尔 ControlLogix / CompactLogix、欧姆龙 NJ / NX 的变量（按名称，如 Studio 5000 中的写法）。只用模拟 PLC 和 cpppo 的模拟器测试过，尚未用真实的控制器测试 |
| `opcua_client` / `opcua_server` | OPC UA 客户端（连接到 OPC UA 服务器）/ 运行程序自身作为 OPC UA 服务器 |
| `mqtt` | MQTT broker |
| `sim` | 没有设备时的模拟 |

各驱动的设置写法见英文版 README 和 `tools/skill/hml-screens/reference/drivers.md`。

## 下载

请从 [releases](https://github.com/bamchoh/tsukuraku/releases) 下载：

| 文件 | 内容 |
| --- | --- |
| `windows-x64.zip` | PC 用的设计器和运行程序。解压后启动 `hml_designer.exe` |
| `linux-aarch64.tar.gz` | 树莓派用的运行程序（64 位 Raspberry Pi OS 12 或更新版本） |
| `linux-x64.tar.gz` | Linux PC 用的运行程序（framebuffer） |

从 0.1.1 起，每个安装包都有 **attestation**（由 GitHub 保存的签名声明，证明文件是由本仓库的发布流程，从对应标签的提交构建的）。
可以用 GitHub CLI 检查：

```
gh attestation verify tsukuraku-0.1.1-windows-x64.zip --repo bamchoh/tsukuraku
```

程序还没有代码签名证书，所以第一次启动设计器时 Windows 会显示警告。

如果从中国访问 GitHub 下载较慢，目前还没有国内的镜像。

## 0.19.0 的变化（升级前请看）

- **设计器：点击按钮里面的图标或标签会选中按钮**（像分组一样），再点一次才选中里面的部件。
- **设计器：驱动页面**中很少修改的设置（超时、重连等待等）折叠在“More settings”下，寄存器映射紧跟在连接设置之后。
- **新的建议**：Modbus 寄存器按 16 位整数读取而标签是 `"type": "float"` 时，`--check` 和设计器会给出建议（默认仍为 uint16，读取方式不变）。示例项目 demo 和 lcd35 的 recipes 画面去掉了从未使用的键盘。完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.18.2 的变化（升级前请看）

- **通信徽章自动折叠**：项目画面上的“No connection”/“Not sent”徽章打开 10 秒后自动折叠为右上角的小符号（有新问题或经过 `comm_warning_reopen_min` 后会再打开）。以前它一直打开，会挡住右上角按钮的一次点击。
- **新部件 `comm_badge`**：在画面上放置它（例如顶部栏中），徽章就显示在那里而不是右上角，右上角可以放按钮。
- **键盘**：显示时总在画面之内；设计器中弹性布局里的键盘画在其对齐的位置。完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.18.0 的变化（升级前请看）

- **自动键盘**：画面上有输入字段而没有 `keyboard` 时，运行时会自动加上一个（底部，全宽）。要改变位置或大小，请自己放置 `keyboard`。弹出窗口仍需自己放置。
- **部件自带的文字跟随系统画面的语言**：报警列表、横幅、报警汇总、日志、配方表和趋势自带的文字（"No alarms"、"UNACK"、"Now" 等）以系统画面的语言显示（日语、德语；中文在字体没有该字时仍为英语）。项目自己的 `labels` 优先。
- **`--check --render`**：检查使用自己的时钟，每次画出相同的画面；`--at` 默认 1000，第一张画面之前项目运行启动后的 3 秒。
- **新功能**：Modbus 的 `read_max`（地址相连的行用一次请求读取，默认关闭）；数值显示的数字等宽，计数时不再跳动；设计器的标签页显示每个标签连接到哪里，绘图、分组、撤销等多处改进。完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.17.0 的变化（升级前请看）

- **`slider` 和 `arc` 只写一次**：手指松开时写入那个值（以前拖动时每一步都写入，PLC 收到了没人选择的值）。需要跟随手指的调光或点动，请写 `"write_on": "change"`。
- **OPC UA 服务器返回值的状态**：设备尚未读取时为 `Bad_WaitingForInitialData`，设备拒绝该地址时为 `Bad_DeviceFailure`，设备未连接时为 `Uncertain_LastUsableValue`（以前总是 Good）。会丢弃非 Good 值的客户端，请检查其设置。
- **日志的 CSV 多了最后一列 `utc_offset`**（如 `UTC+08:00`）。其他列不变。
- **`display.width` / `height` 是 `display.rotation` 旋转之后的尺寸**。旋转 90 / 270 的项目，请确认宽和高。
- **新功能**：标签的 `"retain": true` 在重启和断电后保留值；系统 > 日期和时间 可设置时钟和 NTP；`"from"` 表示由设备标签计算出的标签；`hml_runtime --check --usability` 找出难按、难读的地方。树莓派上带数据日志运行时，内存不再每天增长约 0.9 MB。

## 0.16.0 的变化（升级前请看）

- **远程画面（VNC）必须加密**：来自网络的 VNC 查看器必须使用 VeNCrypt（X509Vnc，如 TigerVNC Viewer）。RealVNC Viewer 和许多手机应用只能在设备本机或通过 SSH 隧道使用。系统 > 远程 显示证书的 pin-sha256，可与查看器核对。
- **屏幕键盘改版**：键盘内侧有一条显示栏，显示字段名、正在输入的值和范围；超出范围等被拒绝的值不会关闭键盘，并用红字说明原因。键盘高度增加约 64 px。
- **新功能**：SLMP 和 FINS 支持 UDP（`"transport": "udp"`）；`bind` 的 `x`、`y`、`rotation` 让部件随标签移动和旋转；`image` 支持 SVG；`shape` 支持扇形和 `fill_from`；设计器中可用点击绘制和编辑折线、多边形。
- **OPC UA 服务器**：SourceTimestamp 为从 PLC 读取该值的时间。
- 每个版本附带 SBOM（CycloneDX）。完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.15.0 的变化（升级前请看）

- **新的 `shape` 部件**：绘制矩形（可圆角）、椭圆和多边形，可按标签显示液位（罐）。`line` 支持任意角度的虚线和箭头。两者都由 ThorVG 绘制。
- **`line` 的旧样式键不再生效**：请把 `style.line_color`、`style.line_width`、`style.line_rounded` 改为 `stroke`、`stroke_width`、`"stroke_linecap": "round"`。`--check` 会指出旧键。
- **检查项目各部分的连接**：`--check` 和设计器会提示什么都不做的按钮、没有来源的标签等。`--test` 不开窗口运行测试场景；project.json 中的 `equipment` 记录每台设备的标签和画面。
- **Modbus RTU / ASCII**：其他单元迟到的应答不再使整条线路重新连接。
- 完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.14.0 的变化（升级前请看）

- **inc / dec / toggle 先从 PLC 读取再写入**：快速按 3 次就加 3。对只写的行（`"access": "wo"`）和 MQTT 订阅标签的 inc 会被拒绝；对不应答的单元按下会被拒绝并提示；长按的 `+` 松开后立即停止。
- **脚本在一次运行中能读到自己写入的值**（不改变标签的实际值）。
- **一条线 / 一个网关上的多个单元**：一个单元不应答时只灰显它的标签、减少询问次数，只有所有单元都不应答时才重新建立线路 / 连接。
- 完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

## 0.12.0 的变化（升级前请看）

0.12.0 简化了通信（issue #483）。下面只列出升级时可能需要检查的部分；完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

- **PLC 标签只显示从 PLC 读到的值**：写入后，开关、输入框等在下一次读取后才显示新值；被拒绝的值不会显示。
- **一个标签只连接一个设备**；**驱动的 `name` 是它的 ID**。同一类型有两个没有 `name` 的驱动（或两个同名驱动）的项目：升级前请在本版设计器中打开并保存（驱动会得到 0.11 使用的名字 `modbus_tcp`、`modbus_tcp#2`），再部署。否则第二个同名驱动不会启动。
- 所有 PLC 驱动、OPC UA 客户端和 MQTT 使用同一个连接流程：先读完再写，写入优先；无应答或应答损坏时从头重新连接；错误应答只提示并继续通信。
- 已知问题见 issue #526。

## 0.11.0 的变化（升级前请看）

0.11.0 是规格评审（issue #452）及其三次复查的结果。下面只列出升级时可能需要检查的部分；完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

- **所有写入走同一条路径**（画面、动作、脚本、配方、数据传送、MQTT、OPC UA 客户端）：PLC 未连接、尚未读完、值超出标签或地址的范围时，写入会被拒绝并显示原因。
- **通信中断时，正在进行的写入全部放弃；重新连接等同于启动**：读完 PLC 之前不写任何值。
- **按住才 ON 的按钮：** 发不出去的 OFF 不再在重新连接后补发（0.10.0 会再次发送），而是显示一直保留的 "Not sent" 标志，由人决定。
- **同名的两个驱动会被区分**：第二个叫 `<name>#2`。第一个被关闭（`"enabled": false`）时，运行中的那个就是 `#2`，用到 `sys.comm.lost.<name>` 的报警等需要改名（`--check` 会提示）。
- Modbus 同一条线上某个单元不应答时，它的标签显示为"无值"，写入被拒绝。OPC UA 客户端：服务器不应答（即使 TCP 仍连着）按通信中断处理。
- 已知问题：OPC UA 服务器只停止推送订阅通知时还发现不了（与 0.10.0 相同），将在 0.12 修正。

## 0.10.0 的变化（升级前请看）

0.10.0 是第五次质量评审的结果。下面只列出升级时可能需要检查的部分；完整列表见 [CHANGELOG.md](CHANGELOG.md)（英文）。

- **`--check` 会发现更多问题，而设备不会安装有问题的项目。** 部署之前请先运行 `hml_runtime <project.json> --check`（或看设计器的问题列表）：
  拼错的键、超出范围的驱动设置、加上模板后超过 10 000 个部件的画面等，现在都会报告。
- **从 PLC 读取的 32 位浮点数按它代表的数值处理**（显示 `20.1`，而不是 `20.100000381469727`）；超过 6 位有效数字的数也不再被四舍五入。
- **按住才 ON 的按钮：** PLC 拒绝 OFF 时会再次发送，直到 PLC 接受或读回的值已经是 OFF；部署时改变"谁可以操作设备"（增加用户、降低等级等）需要在设备上确认。
- **通信中断时**，部件以不透明的灰色显示（不再半透明），报警横幅在无法检查报警时显示 "Alarms not checked"。
- **导出和上传在后台进行**，不会再让 HMI 停顿；文件完成时 `sys.export.busy` 回到 0。
- 从这个版本起，每次修改都会在 CI 里和上一个版本用同样的项目、模拟 PLC 进行对比。


0.9.0 改变了下面这些行为。这里只列出可能需要检查项目或设备的部分；完整的列表在 [CHANGELOG.md](CHANGELOG.md)
（英文；之后的修改在 [`changelog.d/`](changelog.d)），各项的写法见英文版 README。

**项目文件**

- **项目中写的文件必须在项目文件夹内。** 字体、启动画面、画面文件、脚本等使用绝对路径或 `..` 时不再读取；
  CSV 导出（包括 `system_log.export`）只能写到项目文件夹内或 U 盘。
- **带 `"input": true` 的数值 / 文字输入：只有按 OK / Enter 才写入。** 点到别处或关闭键盘不会写入。
- **系统设置画面的变量（`sys.<页面>.<键>`）只能由人在系统设置画面上写入。** 项目自己的画面、动作、脚本、定时任务不能再写
  `sys.network.*`、`sys.driver_<名称>.*`、`sys.mail.*` 等（读取不受影响；`sys.sound.mute` 和 `sys.sound.volume` 仍可写）。
  请用 `{ "action": "system" }` 打开对应的页面。
- **Modbus 支持 `write_ranges`**（`["holding:100-199", "coil:0-15"]`），与 SLMP、FINS、S7、EtherNet/IP 相同：
  写了它，就只有这些范围可以写入。没有写时，`--check` 和设计器会提示 "no write_ranges"。
- **MQTT：订阅主题上的保留消息（retained）默认被忽略。** 如果它是设定值而不是命令，请在该条目（或驱动）上写
  `"accept_retained": true`。
- **OPC UA 服务器：`"security": "none"` 时客户端只能读。** 确实需要写入时写 `"allow_insecure_write": true`
  （网络上的任何人都能改变量，请只在封闭的网络中试用）。超出变量 `min` / `max` 的值会被拒绝，而不是被限制到范围内。
- **每个有连接的驱动都有一条通信报警**（项目有 `alarms` 时：连接中断 5 秒后出现 "No connection: <驱动名>"，等级 critical）。
  已经用 `status_tag` 自己做了报警的项目会出现两条：删掉自己的，或在驱动上写 `"comm_alarm": false`。
- **按住才为 ON 的按钮（点动）**：连接断开时写入会被拒绝并显示在画面上；按钮被禁用、隐藏或删除时立即执行 `on_release`；
  通过 VNC 按住的按钮在 3 秒没有收到数据后松开。**建议使用心跳**：HMI 不断改变一个计数器，
  PLC 程序在计数器停止时放弃所有保持中的命令（见英文版 README "Commands that are ON only while a button is pressed"）。
- **第一次完整读取 PLC 之前不写入任何值**（`startup` 脚本、`--set`、定时任务）。
- **"项目能做什么"的指纹**（`--capabilities`，以及项目到达设备时的询问）现在包含所有脚本和所有会写入、发送、监听的设置。
  升级后设备会对同一个项目再询问一次。
- 配方：整数（`int`）变量不接受带小数的值；系统设置的"变量"页不再写入超出范围的值。
- **数值输入框和日期时间输入（`datetime_input`）不再悄悄修改输入的值**：整数（`int`）变量的输入框输入小数（12.7）时不写入
  （以前四舍五入为 13），显示红色提示"未写入：只能是整数"；`datetime_input` 的变量有 `min` / `max` 时，范围外的日期时间不写入
  （以前写入最近的界限），滚轮回到变量的值并显示范围。需要小数时请把变量改为 `float`。
- **`--check` 和设计器的问题列表会指出 `set` 动作中写不进去的常数**：超出变量 `min` / `max` 的值（设备上会写入最近的界限）、
  整数变量的小数（会被四舍五入）。弹出画面的 `set`、定时任务的 `do`、扫码器的 `on_scan` 也一样。请改成真正想写入的值。
- **Windows 的设备名不能作为项目中的文件名或文件夹名**：`con.json`、`nul.txt`、`aux/x.png`、`COM1`、`LPT1` 等
  （CON、PRN、AUX、NUL、COM0-9、LPT0-9，不论大小写和扩展名）在所有系统上都被拒绝，包含这种名称的项目文件（`.hmlproj`）不能打开或部署。
  在 Linux 上做的项目如果有这样的名称，请先改名。
- 日志的 `max_rows` 写 1 到 999 时按 1000 处理（`0` 表示不限制，不变）；一个画面最多 10 000 个部件；`display.width` / `height` 为 1 到 8192。

**画面上的通信警告**

- **右上角红色的 "No connection"（无连接）标记可以收起**：点一下，它（以及 "No value"、"Not sent" 等）缩成同一角上的一个 ⚠ 符号，
  再点符号就重新展开。问题还在时它不会消失：收起后，出现新的问题（又一个驱动断开、有写入没有发出、恢复后再次断开）时会自动展开，
  过 10 分钟也会自动展开——时间用 project.json 的 `"comm_warning_reopen_min"` 修改（`0` = 只在出现新问题时展开）。
  标记现在会接收点击：项目中放在右上角下面的按钮不能再隔着它按下，请移动按钮，或先收起标记。
- **在系统设置页面和登录画面上，标记在标题栏中有自己的位置**（标题和时钟之间的符号），不再盖住"应用"按钮、时钟和登录画面的标题。
  点符号在标题栏下面显示文字。系统页面的标题因此少了约 52 px 的宽度。
- 画面上的 `alarm_banner` 已经显示某个驱动的 "No connection" 报警时，标记不再在旁边重复同一句话，只显示符号。

**用户和设备**

- **PIN 和卡号用 PBKDF2 保存**（`pbkdf2-sha256$20000$...`）。旧的写法仍然可以登录；自己写 `pin_hash` 的工具请改用新的写法（或 `"pin"`）。
  输错 PIN 的次数和锁定在重启后仍然有效。
- 脚本、定时任务、扫码器的 `on_scan` 和项目画面上的按钮不能在登录画面上输入 PIN（`user.key`、`user.select`）。
- **远程显示（VNC）只由在设备上设置的内容打开**：随项目一起带来的 `project.local.json` 中的 `"remote"` 不起作用。
  手写的少于 6 个字符的密码不会被使用。
- 有 `users` 且以全屏启动的设备：只有可以打开系统设置的用户（`users.system_level`）才能用 `F11` / `Esc` 退出 HMI。
- **树莓派**：请更新运行程序，并在运行程序的文件夹中再运行一次 `sudo ./tools/rpi/install_service.sh`。
  启动画面不再以 root 运行；免密码的 `sudo` 只允许重启和一个只修改 IPv4 设置的小程序（`/usr/local/sbin/hml-net`），
  不再允许 `nmcli` 本身。
- **通过 SSH 发送运行程序**（"send runtime"）与 Direct 部署相同：先在设备上试着启动一次，原来的运行程序保留为
  `hml_runtime.prev`；在使用服务的树莓派上，新的运行程序 3 次都没有启动时会自动换回原来的。

**设计器**

- 设计器的窗口只显示设计器自己的页面；部署到设备的文件夹不能包含 `..`。
- 设计器不再使用程序旁边 `keys/` 中的 `known_devices.json`（已接受的设备列表保存在用户自己的文件夹中）。
- **设计器也不再接管程序旁边 `keys/` 中的 `designer.crt` / `designer.key`**（别人放在那里的密钥会成为这台设计器的身份）。
  设计器会生成自己的身份，部署对话框和部署日志会说明旁边的密钥没有被使用。从 0.3.1 或更早的版本升级、并想继续使用原来的身份
  （设备不必重新接受）时：关闭设计器，自己把这两个文件复制到 `%APPDATA%\hml_designer\keys`。否则设备会把设计器当作新的，
  需要在设备上再接受一次。

## 版本

Tsukuraku 目前是 **0.x：可以使用，但仍在变化**。版本号遵循 [语义化版本](https://semver.org/lang/zh-CN/)。
0.x 期间，新的次版本号（0.1 → 0.2）可能会改变行为或写法，[CHANGELOG.md](CHANGELOG.md)（英文）的 "Changed" 中会写明。
在 1.0 之前，请让设计器和设备上的运行程序保持相同版本（部署时可以一起发送运行程序）。

## 许可证

Tsukuraku 使用 [Apache License 2.0](LICENSE)：可以使用、修改和再分发，也可以用于商业产品，只要保留许可证和声明。
程序中包含使用其他许可证（MIT、MPL-2.0、zlib、SIL OFL 等）的第三方组件，列在 [NOTICE](NOTICE) 中，请与二进制文件一起分发。

用它做出的项目（画面、变量、脚本）归你所有。

安全问题请按 [SECURITY.md](SECURITY.md) 报告。
