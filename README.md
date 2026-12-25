# 欧卡2 北京公交报站MOD · ETS2 Coaches

> **2.0.0-beta.1 开发中** · 新版请参阅 [2.0 安装、迁移与构建](remake/README.md)。下文的 INI、active.bjp 直接写入和手动卸载步骤适用于 1.x。2.0 使用 settings.json，安装后请使用桌面设置保存，卸载可从 Windows「已安装的应用」进入。


在《欧洲卡车模拟 2》的客运合同中，用北京公交风格的语音播报发车、下一站、到站和终点。插件根据合同填入站名，支持手动按键、自动触发和可视化语音编排。

本项目于2026年12月20日重制。 [remake 重制版](remake/README.md)。适配目标为 Windows x64、ETS2 1.62.x 和已启用的官方 Coaches DLC。安装包包含报站与 RenCloud 遥测两个 DLL、语音资源和离线编辑器。无需另外安装 Python、SPF 或遥测插件。

本项目由`YSLier`的[ETS2-CoachAnnouncer](https://github.com/YSLier/ETS2-CoachAnnouncer)魔改而来。感谢他的灵感和框架。

本项目维护者有权授权的代码采用 [GNU Affero General Public License v3.0](LICENSE)（`AGPL-3.0-only`），不提供任何担保。上游代码、第三方组件、地图数据、录音和模型权重的授权范围见[许可与来源说明](old/THIRD_PARTY_NOTICES.md#主项目许可)。

**默认已启用全部自动播报（发车后下一站、接近中途站与终点 1000 米预报），并默认禁用三类站名后缀。** 首次使用建议先完成手动试播确认音量和按键。

[安装与试播](#install) · [自动报站](#auto) · [编辑器](#editor) · [编排示例](#examples) · [预设管理](#presets) · [全部设置](#settings) · [故障排查](#help) · [升级与卸载](#upgrade) · [扩展与构建](#build)

<a id="install"></a>
## 1. 安装与首次试播

### 1.1 获取安装包

在 [GitHub Releases](https://github.com/StevenShenPRC/ETS2_Coach_BJ_announcer/releases) 选择 `release-v1.2.1` 或更新的正式版本，下载附件 **BeijingBus-Setup-v1.2.1.exe**。预发布标有 Pre-release。安装包内含两套语音、两个插件、设置程序和离线编排页面，无需下载源码、训练权重或其他模组。

两套音色各有 398 个纯站名。安装后运行 `%LOCALAPPDATA%\CoachAnnouncer\BeijingBus-Settings.exe`，选择音色、门数、售票类型，分别开关公交场站、景区站和观景台后缀。观景台专用站名需另备。点击“打开音频编排页面”即可编辑播报顺序。设置保存后重启游戏生效。

### 1.2 安装

1. 完全退出 ETS2。若已有同名 DLL 或其他报站插件，先备份。旧版用户先看[升级说明](#upgrade)。
2. 运行 `BeijingBus-Setup-v1.2.1.exe`，核对弹出的游戏目录。安装器优先读取 Steam 的安装记录。
3. 如果弹出文件夹选择框，在 Steam 库中右击游戏，选择“管理 → 浏览本地文件”，找到游戏根目录。选择包含 `bin` 的那一级，例如 `D:\SteamLibrary\steamapps\common\Euro Truck Simulator 2`。该目录下应有 `bin\win_x64\eurotrucks2.exe`。
4. 确认安装。安装器需要对游戏目录有写入权限。请使用平时玩游戏的 Windows 账户安装，语音和配置按用户保存。
5. 启动游戏，若出现 SDK 插件确认提示，允许加载。安装完成后无需常驻运行安装器或编辑器。

**检查安装结果。** 游戏目录和用户数据目录各有一部分文件。按 `Win + R` 输入 `%LOCALAPPDATA%\CoachAnnouncer`，可直接打开用户数据目录。

| 位置 | 应看到的内容 |
| --- | --- |
| 游戏根目录下的 `bin\win_x64\plugins\` | `CoachAnnouncer.dll`、`scs-telemetry.dll` |
| 游戏根目录下的 `bin\win_x64\plugins\spfPlugins\CoachAnnouncerPanel\` | `CoachAnnouncerPanel.dll`、`localization\en.json`、`localization\zh.json` |
| `%LOCALAPPDATA%\CoachAnnouncer\` | `settings.ini`、`vehicle-doors.tsv`、`station-map-ets2-1.62.tsv` |
| `%LOCALAPPDATA%\CoachAnnouncer\audio\` | `editor.html`、`editor.js`、`catalog.js`、`default.bjp` 和各语音目录 |
| `%LOCALAPPDATA%\CoachAnnouncer\logs\` | 插件运行后生成的 `.jsonl` 日志 |

### 1.3 在游戏里播第一条语音

接取并开始一份 Coaches 客运合同，确认游戏中已有下一站和终点。让游戏窗口保持前台、解除暂停，打开 Num Lock。在始发站先按一次 **小键盘 1**，确认欢迎语中的终点与下一站正确。

| 默认按键 | 场景 | 建议使用时机 |
| --- | --- | --- |
| 小键盘 1 | 发车欢迎语 | 始发站准备发车时 |
| 小键盘 2 | 下一站提示 | 离开中途站后 |
| 小键盘 3 | 到站提示 | 接近中途站、合同仍指向该站时 |
| 小键盘 5 | 终点站提示 | 接近终点或抵达终点时 |

主键盘数字行和小键盘是不同按键。没有小键盘可按[设置示例](#settings)改用组合键。已手动播过的下一站或到站提示可能会消耗本区段的自动触发机会，测试自动模式时请换到新的一段行程。

<a id="auto"></a>
## 2. 开启自动报站

退出游戏，用文本编辑器打开 `%LOCALAPPDATA%\CoachAnnouncer\settings.ini`。修改原有同名行，保存为 UTF-8 后重启游戏。下面三种设置可直接对照选用。

| 使用方式 | `auto_next` | `auto_finish` | `auto_approach_m` |
| --- | --- | --- | --- |
| 出厂设置，启用全部自动播报（1000 米预报） | `on` | `on` | `1000` |
| 只自动报下一站，关闭距离预报 | `on` | `on` | `0` |
| 全部手动 | `off` | `off` | `0` |

`1000` 是便于试车的起始值，单位为米。感觉太早可调小，太晚可调大。可用范围为 `300` 至 `25000`，填 `0` 会同时关闭中途站与终点预报。单独设置 `auto_finish=on` 无法开启距离触发。

- **下一站**需要观察到发车事件，车速达到约 9 km/h 并持续移动约 2 秒。已经进入到站范围时，插件会优先处理到站提示。
- **中途站**需要可用的站点位置，并根据连续采样判断车辆是否正在接近。瞬移、暂停、原地停车或经过附近道路时不一定触发。
- **终点站**可利用导航剩余距离辅助判断。请检查导航目标与合同终点是否一致。关闭 `auto_finish` 后仍可手动按小键盘 5。
- **欢迎语**由小键盘 1 手动触发。若希望发车时只听欢迎语，可关闭 `auto_next`。

<a id="editor"></a>
## 3. 用可视化编辑器编排报站

按 `Win + R`，粘贴下面的路径并回车。建议使用 Edge 或 Chrome 打开。编辑器可离线使用，试听无需启动游戏。

```text
%LOCALAPPDATA%\CoachAnnouncer\audio\editor.html
```

从源码试用时，请在本地打开 [remake/audio/editor.html](remake/audio/editor.html)，保留同目录的脚本和 WAV 文件。GitHub 的代码预览页不能直接播放本地素材。

### 3.1 从空白编排一条广播

1. 在顶部选择 **下一站提示**。四个场景各自拥有独立的播放顺序。
2. 点击 **清空**。需要恢复时点 **撤销**，或用 **恢复本场景** 载入该场景的出厂顺序。
3. 在左侧搜索 `next-01`，可看到类型、文件名、台词、音色和时长。点 **▶** 单独试听，再拖到右侧，或点 **＋** 追加。
4. 把左侧类型切换到 **动态字段**，清除搜索词，找到 **下一站** 并拖到提示语后。右侧站名块的下拉框可随时切换站名来源。
5. 清除类型筛选，搜索 `The next stop is`，追加英文提示。复制前面的“下一站”块并拖到英文提示之后。
6. 拖动右侧片段排序，或用 **↑ / ↓** 微调。**⧉** 复制，**×** 移除。右侧数字表示播放该片段**之前**的停顿，单位为毫秒，第一段忽略停顿。可从中文衔接 70 ms、中英文切换 350 ms 开始试听。
7. 点击 **试听整段**。底部可切换示例音色、门数和“末段”。听到满意后按[下一节的预设说明](#presets)保存并应用。

片段和站名可以任意交替、连续排列或重复。可以只放一个站名、只播放固定语句，也可以把整个场景留空使其静音。单场景渲染上限为 **60 秒**，长站名、线路号和文明标语会改变实际时长，建议留出余量。

### 3.2 选对站名和其他动态字段

以“塔林 → 多佛尔 → 赫尔辛基”为例，车辆从塔林驶向多佛尔时，各字段含义如下。

| 字段 | 示例 | 在游戏中的取值 |
| --- | --- | --- |
| 线路首站 | 塔林 | 合同第一个区段的起点，中途发车后仍保持不变 |
| 下一站 | 多佛尔 | 当前区段的目的地，合同推进后更新 |
| 本次到站 | 多佛尔 | 本次广播选定的目标站，适合放在“各位乘客”和“到了”之间 |
| 线路末站 | 赫尔辛基 | 整份合同的终点 |
| 线路号 | 默认“无人售票车” | 根据 `route_number` 和可用线路语音拼接 |
| 本车由 | 本车由 | 有有效首站时才播，建议紧接“线路首站” |
| 终点站提示 | 终点站 | 在最后一个区段使用，适合放在下一站名之前 |
| 上车门、下车门 | 请您从后门下车 | 根据车型或指定门数选取录音 |
| 文明标语轮播 | 从现有标语中轮换 | 欢迎语、下一站场景遵循 `slogan_mode` |

**固定站名**始终播放选定的 WAV。**动态站名**随游戏合同变化。想让每条线路都能用同一个预设，请拖入动态字段。合同没有提供首站时，首站字段会跳过。删掉某个站名时，也要检查相邻的“由”“开往”等连接词。

“跟随音色”片段随游戏的 `voice_pack` 选择录音。直接选择某一音色的素材会固定该片段的音色。底部试听选项只改变示例，不会修改游戏设置。英文提示后目前沿用中文站名录音。

<a id="examples"></a>
## 4. 三种可以照着搭的方案

以下用方括号表示动态字段。固定话术可在素材区按文件名或台词搜索。

### 北京公交风格的始发欢迎语

参考原版专 73 路欢迎语，默认编排分为四句。

1. 提示音 → `welcome-01`“乘客您好，欢迎您乘坐” → [线路号]
2. [本车由] → [线路首站] → `welcome-02`“开往” → [线路末站]
3. `welcome-03`“方向，车辆起步……前方到站是” → [终点站提示] → [下一站]
4. `beijing-en-next_stop` → [下一站] → [文明标语轮播]

不想播英文时，同时删掉英文提示和它后面的第二个站名。只删除英文提示会造成中文站名连播两次。

### 精简到站提示

在 **到站提示** 中清空后依次加入以下片段。

`arriving-01`“各位乘客” → [本次到站] → `arriving-02`“到了” → [下车门]

若需要完整版本，可继续添加 `arriving-03`、英文到站提示、[本次到站]。默认方案还在其后加入车外安全提示、[线路号]、“开往”、[线路末站] 和 [上车门]。这些片段按顺序从同一音频输出播放。

### 只报站名或关闭某一类广播

保留单个 [下一站] 即可只报站名。想保留手动功能、关闭自动触发，请改 `settings.ini`。想让某个场景在手动和自动触发时都静音，请清空该场景并应用。

<a id="presets"></a>
## 5. 保存、分享和恢复预设

| 操作 | 结果 |
| --- | --- |
| 另存预设 | 给当前四个场景命名，保存在当前浏览器的本地存储中。清理浏览器数据或换电脑前请先导出 |
| 顶部预设下拉框 | 切换到浏览器中保存的方案或默认方案。切换前先保存当前修改 |
| 导出 | 下载 `active.bjp`，包含四个场景的顺序、素材标识和停顿，不包含 WAV 和 `settings.ini` |
| 导入 | 读入已有 `.bjp` 文件供编辑和试听。接收方需要相同的素材 |
| 保存到游戏 | 选择已安装的 `audio` 文件夹并允许写入。编辑器将当前方案写为 `active.bjp` |

**让游戏使用新预设**有两种方法，任选其一。

- 在编辑器点击 **保存到游戏**，选择 `%LOCALAPPDATA%\CoachAnnouncer\audio`。选中包含 `default.bjp` 和 `xiaolijun` 的目录，避免误选下载目录、源码目录或游戏的 `plugins` 目录。
- 如果浏览器不支持选择文件夹，点 **导出**，把下载的文件复制到上述目录。确保名称准确为 `active.bjp`，避免出现 `active (1).bjp` 或 `active.bjp.txt`。覆盖旧预设前先备份。

插件在下一次广播时重新读取预设，当前正在播放的片段不会改变。编辑器重新打开时显示默认编排，需要继续编辑游戏正在使用的方案时，先导入已安装目录里的 `active.bjp`。

**恢复出厂编排**时，可选择“北京公交 · 默认”再应用，或将安装目录中的 `active.bjp` 改名为 `active.bjp.bak`。保留 `default.bjp`。如果只想重置某一类广播，点击“恢复本场景”后再应用。

<a id="settings"></a>
## 6. 配置文件速查

编辑已安装的 `%LOCALAPPDATA%\CoachAnnouncer\settings.ini`。下面是[出厂配置](remake/settings.ini)的简版。

```ini
voice_pack=xiaolijun
volume=65
welcome=Num1
next=Num2
approaching=Num3
finish=Num5
route_number=
door_mode=auto
ticket_mode=auto
suffix_line=off
suffix_tourist=off
suffix_viewpoint=off
slogan_mode=alternate
auto_next=on
auto_finish=on
auto_approach_m=1000
```

| 设置 | 可用值及说明 |
| --- | --- |
| `voice_pack` | `xiaolijun` 肖丽君，`xiaoyuan` 小媛。两版均有独立站名 |
| `volume` | `0`–`100`，`0` 为静音 |
| `welcome`、`next`、`approaching`、`finish` | 四个场景的快捷键，可用 `Num0`–`Num9`、`F1`–`F24` 及 Ctrl、Shift、Alt 组合键。避免与游戏或其他插件冲突 |
| `route_number` | 手动填写，例如 `专74路`。留空使用默认客车称呼。肖丽君和小媛均支持 1～999 路整段录音。两套均支持荣誉前缀、内外环后缀和 BRT1～4 |
| `ticket_mode` | `auto` 双门无人售票，三、四门准无人售票。`normal` 和 `semi` 可强制指定 |
| `suffix_line`、`suffix_tourist`、`suffix_viewpoint` | 普通站、景区站和观景台后缀，分别设置 `on` 或 `off`（默认全部 `off`） |
| `door_mode` | `auto`、`2`、`3`、`4`。自动模式读取 `vehicle-doors.tsv`，按顺序取第一条匹配规则，无匹配时按双门处理 |
| `slogan_mode` | `off` 关闭轮播，`alternate` 隔次轮播，`every_stop` 每次轮播。需在发车场景中保留轮播字段，手动插入的固定标语不受此开关影响 |
| `auto_next`、`auto_finish` | `on` 或 `off`，分别控制自动下一站与终点提示（默认全部 `on`） |
| `auto_approach_m` | `0` 或 `300`–`25000`，单位为米（默认 `1000`）。详细逻辑见[自动报站](#auto) |

例如，笔记本没有小键盘，车辆是三门车，想用组合键并开启提前约 1 km 的到站预报，可修改下列行。

```ini
welcome=Ctrl+F5
next=Ctrl+F6
approaching=Ctrl+F7
finish=Ctrl+F8
route_number=专74路
door_mode=3
auto_approach_m=1000
```

<a id="help"></a>
## 7. 常见问题

| 现象 | 建议按顺序检查 |
| --- | --- |
| 在模组管理器启用了 SCS，游戏没有声音 | 运行 EXE，核对两个 DLL 的目录，重启游戏并允许 SDK 插件 |
| 编辑器能播，游戏按键无反应 | 确认正在执行客运合同，游戏在前台且未暂停。打开 Num Lock，检查按键冲突、音量和 Windows 音量混合器 |
| 只报下一站，不报到站 | 检查 `auto_approach_m` 是否被设为 `0`（默认 `1000`）。地图模组或缺少坐标时先用手动键 |
| 报错站或重复站名 | 检查是否拖入固定站名，核对合同是否已推进。移除英文提示时同时移除重复站名 |
| 编辑器显示默认预设，游戏却在播自定义内容 | 导入安装目录的 `active.bjp`。浏览器预设列表与游戏配置分别保存 |
| 应用后还是旧内容 | 确认写入当前 Windows 账户的 `audio\active.bjp`，不是源码副本。检查音色是否为北京公交包、素材是否缺失、单场景是否超过 60 秒。无效场景可能回退到内置拼接 |
| 打开编辑器后空白或无法试听 | 从安装目录打开完整的 `editor.html`，确认同级有 `editor.js`、`catalog.js` 及 WAV 子目录。不要只复制 HTML |
| 没播指定线路号 | 检查预设是否含“线路号”，再检查 `route_number` 和线路词元。素材不全时会使用默认称呼，不能自动合成任意路线 |
| 门位不正确 | 临时指定 `door_mode=2`、`3` 或 `4` 验证，再检查 `vehicle-doors.tsv` 的规则顺序 |
| 安装失败或提示 DLL 被占用 | 退出游戏，确认目录包含 `bin\win_x64\eurotrucks2.exe` 且当前账户可写。若已有其他插件提供同名遥测 DLL，先确认依赖与备份 |
| 面板快捷键无响应或 SPF 显示 i18n 键名 | 面板需先安装 SPF Framework 1.2.6+ 并在插件管理中启用 `CoachAnnouncerPanel`（默认左 Ctrl + 左 Shift + F8）。若界面显示原始 i18n 键名，请确认 `bin\win_x64\plugins\spfAssets\localization\`（SPF 框架本体语言包）与 `bin\win_x64\plugins\spfPlugins\CoachAnnouncerPanel\localization\`（`en.json`、`zh.json`）均存在且未缺失。未安装 SPF 时可使用独立设置程序或 INI 修改设置 |

### 需要进一步排查时

打开 `%LOCALAPPDATA%\CoachAnnouncer\logs`，查看最近的 `.jsonl` 文件。也可在 PowerShell 中执行：

```powershell
$log = Get-ChildItem "$env:LOCALAPPDATA\CoachAnnouncer\logs" -Filter *.jsonl |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if ($log) { Get-Content -LiteralPath $log.FullName -Tail 80 -Encoding UTF8 }
```

常见记录包括 `no_route`（没有可用合同目标）、`muted`（静音）、`missing_audio`（缺少可播放音频）、`audio_error`（音频输出失败）和 `playing_assembled`（拼接音频已开始播放）。如果完全没有日志，先查游戏用户目录的 `game.log.txt` 是否记录了插件加载错误。

反馈问题时请说明游戏版本、路线、触发时机、预期与实际播报内容，附上相关日志片段、INI 和预设，并移除不希望公开的个人路径。

<a id="upgrade"></a>
## 8. 升级、回滚与卸载

1. **升级前**退出游戏，备份 `%LOCALAPPDATA%\CoachAnnouncer` 和原有的两个 DLL，尤其是自定义 WAV、`settings.ini` 和 `audio\active.bjp`。
2. **覆盖安装**新版 EXE。安装器保留已有 INI 和 TSV，替换同名 DLL 与随包资源前将旧文件备份到 `%LOCALAPPDATA%\CoachAnnouncer\backup` 下的独立目录。升级后若希望使用更新的站点或车门表，先比较保留的旧表。
3. **旧版迁移**时若旧 `settings.ini` 含 `voice_pack=original` 或 `language=...`，插件会自动回退至 `xiaolijun` 并忽略旧语言字段。引用旧文件名的自制方案需要重新选择编号后的片段。
4. **回滚**时退出游戏，从对应备份中将 `plugins` 下的旧 DLL 放回游戏插件目录，把 `data` 下需要的文件放回用户数据目录。备份仅包含被替换的文件。
5. **卸载**时移除本次新增的 `CoachAnnouncer.dll`。若其他程序依赖 `scs-telemetry.dll`，保留或恢复原版本。按需移除提示包并保留个人预设。停用 SCS 不会卸载 DLL。

<a id="build"></a>
## 9. 扩展录音与从源码构建

### 添加自己的拼接片段

1. 准备单声道、16 位 PCM WAV，采样率支持 22050、44100 或 48000 Hz。建议写入 RIFF INFO 的 `INAM` 标题，编辑器会显示台词。没有标题时会尝试其他标签或显示文件名。
2. 将新录音放入对应音色的 `parts/carriers`，例如 `remake/audio/xiaolijun/parts/carriers/welcome-05.wav`。使用未占用的编号。路径和文件名使用英文字母、数字、下划线及短横线。
3. 在仓库根目录运行 `python remake/catalog.py`，重新打开本地编辑器，搜索文件名并试听。常用前缀有 `welcome-`、`next-`、`arriving-`、`finish-` 和 `outer-`。
4. 将新增 WAV 按相同相对路径放入安装目录，并同步 `catalog.js`，或重新打包安装。分享预设时请同时提供有权分发的新增录音。

### 构建及自动发布

在 Windows x64 安装 Visual Studio 2022 的 C++ 桌面开发工具、Windows SDK、CMake、Python 3 和 .NET Framework 4.x 编译工具。保留完整仓库，构建过程仍会读取 `old` 中的 SDK 头文件、测试和许可声明。在仓库根目录依次运行：

```powershell
cmake -S remake -B remake/out -A x64
cmake --build remake/out --config Release --parallel 4
ctest --test-dir remake/out -C Release --output-on-failure
python remake/package.py
```

构建产物写入 `remake/dist/`。打包脚本会重建音频索引，并在临时游戏目录验证安装、升级和失败回滚。自动化测试不能替代 ETS2 实机验证。

[GitHub Actions 工作流](.github/workflows/remake.yml) 在分支推送、PR 和手动运行时进行构建测试（手动选择 release-v 标签时也发布）。推送标签 `release-v1.2.1-beta.1` 创建预发布，不替换 Latest。`release-v1.2.1` 等不带后缀的版本发布为正式版。两种发布都仅附一键安装 EXE。

[模型权重说明](remake/weights/README.md) · [合成任务与原音对照](remake/colab/comparison.tsv)

更多资料见[重制版实现说明](remake/README.md)、[音频与元数据](remake/audio/README.md)、[默认预设](remake/audio/default.bjp)、[第三方资源声明](old/THIRD_PARTY_NOTICES.md)及 [RenCloud 上游项目](https://github.com/RenCloud/scs-sdk-plugin)。

## 自动更新与发布

从 v1.2.1 起，游戏启动时默认在独立进程检查正式版。设置程序可关闭自动更新或手动检查。安装包下载至 %LOCALAPPDATA%\CoachAnnouncer\updates，校验通过后等待游戏和设置退出再安装。安装器保留 settings.ini、已有 TSV 配置和 audio/active.bjp。安装需要对游戏目录有写权限。遇到权限问题请退出游戏后手动运行安装包。

推送 release-v1.2.1 发布正式版。仅在本地创建标签或推送分支不会触发发布；必须额外推送该标签。后缀 -alpha、-beta、-rc 及其带点号的序号形式（如 -beta.2）只发布预览版，不更新稳定通道。正式版发布后工作流向 remake 分支写入 docs-web/metadata.json，需允许 github-actions[bot] 推送。安装包未签名，SHA-256 用于核对文件与清单是否一致。GitHub 清单优先，无法读取时要求两个镜像清单一致。同步脚本与部署说明见 [下载站文档](docs-web/README.md)。
