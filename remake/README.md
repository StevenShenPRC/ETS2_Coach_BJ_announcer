# 北京公交报站 · ETS2 Coaches 重制版

项目代码许可为 [AGPL-3.0-only](../LICENSE)，适用范围及上游授权情况见[许可与来源说明](../old/THIRD_PARTY_NOTICES.md#主项目许可)。

## 2.0.0-beta.1 · 开发版

适用于 Windows x64 和 ETS2 1.62.x Coaches。开发中的版本请以 [发布页](https://github.com/StevenShenPRC/ETS2_Coach_BJ_announcer/releases) 实际附件为准。

## 安装与卸载

1. 退出游戏和设置程序，运行 BeijingBus-Setup-v2.0.0-beta.1.exe。自动定位失败时选择包含 bin/win_x64/eurotrucks2.exe 的游戏根目录。桌面和开始菜单快捷方式默认不勾选。
2. 资源位于 %LOCALAPPDATA%\CoachAnnouncer。确认安装后可打开设置。再次运行安装器可执行修复、升级或卸载。不要在其他 MOD 需要现有框架时强行覆盖共享文件。
3. 首次打开设置或启动游戏时，程序读取旧 settings.ini 和 audio/active.bjp 并创建 settings.json。已有有效 JSON 优先，损坏时请先备份，再检查旧配置和 .bak 文件。旧格式后续改动不会自动导入。游戏运行期间由 DLL 写入，离线时由桌面程序加锁保存。出现冲突时先导出草稿，再载入最新配置。
4. 在 Windows「已安装的应用」或安装器内选择卸载。核对预览中的删除和保留路径。配置、预设、备份和自定义素材默认保留，可分别选择删除。仅处理有记录的共享组件，不清空游戏插件目录。

> **共享 SDK** · 删除 SPF、spfAssets 或遥测 DLL 可能使其他 MOD 无法运行。无法确认依赖时建议保留。
>
> **修改过的录音** · 重装只能恢复官方版本。删除前请先另存副本，备份目标应在卸载目录外。

## 旧版功能核对

|模块|行为与重制范围|
|---|---|
|合同与站序|沿用原生 SCS configuration / gameplay。支持班线、旅游、观景点、当前区段、下一站、终点、到发时间、合同取消和完成、终点补播。|
|通用遥测|RenCloud 提供速度、导航剩余距离、ETA、地图比例。每 250 ms 采样，未连接、暂停、版本不符或时间戳不变时使用游戏原生通道。世界坐标沿用原生回调。|
|手动广播|小键盘 1 欢迎、2 下一站、3 即将到站、5 终点。支持自定义按键、组合键、前台检查、暂停、播放队列和切换合同清理。|
|自动广播|auto_next=on，观察到发车、速度至少 2.5 m/s 且持续移动 2 秒后按条件播下一站。auto_approach_m=1000 默认开启预报，可设 0 关闭或 300–25000 米。auto_finish=on 使终点预报使用终点话术。含距离趋势、瞬移过滤、冷却及手动播后去重。|
|地图|打包时逐条核对 JSON 的 223 个线路站、56 个旅游站，TSV 另含 137 个观景点。支持旅游站回退、站点学习和终点 GPS 辅助。|
|北京公交语音|默认肖丽君，398 个站名。小媛也有独立的 398 个纯站名。支持提示音、线路号分段、车型自动识别或指定 2/3/4 门、上下车提示、宣传语关闭/隔站/每站和音量。缺少的英文片段跳过。|
|语音包选项|已移除原版四语包（`original`）与 `language` 设置项，仅保留肖丽君（`xiaolijun`）与小媛（`xiaoyuan`）；旧配置中的 `original` 会自动回退为 `xiaolijun`。默认禁用三类站名后缀（`suffix_*=off`）。bj-en 的两条英文提示已接入，英文提示后的站名复用中文音频。|
|面板与诊断|保留日志、状态和控制接口。已集成新版 SPF 游戏内面板 `CoachAnnouncerPanel`（含完整 `localization/en.json`、`zh.json`，默认左 Ctrl + 左 Shift + F8），覆盖线路查看、切换目标、试听、停止、语音包、线路号、车门规则、售票类型、站名后缀、宣传语、自动播报、音频重扫与编排页路径复制，需配合 SPF Framework 1.2.6+ 使用。同时保留独立 Windows 设置窗口。日志在 logs 下。|

读档时，插件保留游戏在计时器重置所属帧发送的 `bus_job` 配置，并重新采样车辆状态。如果游戏没有重发配置，插件清除旧线路并等待新的 `bus_job`。可在日志中用 `job_configured_before_start` 核对读档时序。

中间站预报使用车身世界坐标和已知站点坐标，按地图比例估算接近距离。已知站点来自随包地图表或游戏确认到站后学习的位置。SDK 的导航剩余距离只有一个数值，公开接口未提供途经点列表或各途经点的剩余路程。实测预报时可在日志中检查 `world_position`、`bus_job` 区段和初始化记录中的 `station_map_points`。

## 音色包

安装目录的 audio 下包含 xiaolijun、xiaoyuan 和共用 bj-en 三个 .bjvoice.zip。游戏和桌面设置优先使用同名松散 WAV，便于替换录音。升级时安装器清理由旧清单管理且内容未变的旧版 WAV，保留用户修改过的录音。直接打开源码网页试听时使用源目录 WAV。

游戏的报站工作线程在切换音色时校验包目录和 CRC。当前包与待切换包的压缩数据合计超过 128 MiB 时，新包改用磁盘索引。此预算仅计算常驻包数据，另有索引、校验缓冲和播放 PCM。打包方式见 [音频说明](audio/README.md)。

## 开发与发布

重制版从 old/src 迁移，原生合同接口使用 old/third_party/scs_sdk，SPF 接口与运行时按 sdk-versions.json 锁定。上游 [RenCloud/scs-sdk-plugin](https://github.com/RenCloud/scs-sdk-plugin) 通过 Git Submodule 链接至 `remake/vendor/scs-sdk-plugin`（跟踪 `master` 分支），克隆或更新方式如下：

~~~powershell
git submodule update --init --recursive
~~~

两个 DLL 共用同一版共享内存结构（修订号 12），升级上游子模块后需一起重建并复测。构建仍依赖 old 的 SCS SDK、测试和声明文件。若 SPF 框架界面显示 i18n 键名，请检查游戏目录下 `bin\win_x64\plugins\spfAssets\localization\` 与 `bin\win_x64\plugins\spfPlugins\CoachAnnouncerPanel\localization\` 是否完整。

在仓库根目录使用 Visual Studio 2022 C++、Windows SDK、CMake、Python 3.12、Node 22、.NET SDK 和 .NET Framework 4.8。可设置 SPF_ARCHIVES 指向含两个官方原名 ZIP 的本地目录。校验 SHA256 后，面板和测试宿主共用同一版本的 API。

~~~powershell
python remake/tests/test_spf.py
python remake/spf.py
cmake -S remake -B remake/out -A x64
cmake --build remake/out --config Release --parallel 4
ctest --test-dir remake/out -C Release --output-on-failure
dotnet restore remake/WebView2.csproj
npm ci --prefix remake/ui --ignore-scripts --no-audit --no-fund
npm run build --prefix remake/ui
python -m pip install playwright numpy soundfile
python -m playwright install chromium
python remake/tests/editor_ui.py
python remake/package.py
~~~

.github/workflows/remake.yml 在~~分支推送、~~PR 和手动触发时测试（手动选择 release-v 标签时也发布）并上传带版本号的独立 EXE。推送 release-v2.0.0-beta.1 这类标签创建预发布，纯版本标签创建正式 Release。预发布附件示例为 BeijingBus-Setup-v2.0.0-beta.1.exe，正式版附件为 BeijingBus-Setup-v2.0.0.exe。安装器未签名。发布前确认素材及旧代码分发权限，并在实际游戏验证模组详情、两个 SDK 初始化、发车、到站、终点及升级。

## 自定义报站

双击 audio/editor.html。安装版位于 %LOCALAPPDATA%\CoachAnnouncer\audio。使用 Edge 或 Chrome，无需联网。左侧按类型、音色、台词搜索，拖到右侧插入；每个场景可清空、重复片段或只放固定语句。站名块的下拉框切换目标，停顿单位为毫秒，首段忽略。单场景渲染上限 60 秒，实际时长随站名和线路号变化。

- “另存预设”保存在当前浏览器。导出得到 active.bjp，包含四个场景的编排与停顿，引用本机 WAV。导入后可继续编辑。
- 桌面设置使用单个 WebView2。通过「报站设置」调整参数，保存后写入 settings.json。网页模式仅支持导入导出，BJP 可交换编排，JSON 可携带素材说明。修改说明不会重写原始 WAV。
- 试听使用塔林、多佛尔、赫尔辛基和默认线路称呼。动态轮播演示第一条标语，游戏中按发车轮播设置执行。固定标语可插入任意位置。首站读第零段起点，末站读最后一段终点。预报到站时的“本次到站”和“下一站”通常指向同一目标。“本车由”与“终点站提示”可按条件省略。
- 编排格式为 BJ-1，每行使用场景名、等号和空格分隔的“前停顿毫秒:素材标识”。空场景静音。文件内的 @voice 跟随游戏音色，其他路径相对于 audio，不含扩展名。站名和线路等动态标识由 src/preset.inc 解析。无效配置回退到内置拼接。
- 新片段可使用 welcome-05.wav 等编号放入相应音色的 parts/carriers，路径使用英文字母、数字、下划线、短横线。单声道 PCM16，采样率 22050、44100 或 48000。运行 python remake/catalog.py 并刷新编辑器。打包时自动重建索引。

默认顺序参考原始专 73、专 74 路录音，保留车内、英文、车外及车门提示的先后关系。welcome-04 取自 Z73 HY2 的 7.04–8.00 秒，next-02 取自 Z73 BJJYWQ 的 14.18–15.08 秒，finish-05 取自 Z73 BJJYWQ2 的 9.03–11.69 秒。英文提示缺少标题时使用听写文本。没有英文站名录音时使用中文站名。

## 双音色重制与设置

两套合成任务已合入。训练资源见[权重说明](weights/README.md)。

安装后在资源管理器打开 `%LOCALAPPDATA%\CoachAnnouncer\BeijingBus-Settings.exe`。可选择音色、门数、售票类型，独立开关公交场站、景区站、观景台，并打开音频编排页面。设置写入同目录 `settings.json`，在线保存时由游戏插件应用。

- `ticket_mode=auto` 跟随生效门数。双门为无人售票，三、四门为准无人售票。`normal` 或 `semi` 可手动覆盖。
- 发车默认在 `@route` 后插入 `@ticket`。没有线路号时只播放一次售票提示。首次迁移时旧 `active.bjp` 优先于默认编排，有自定义线路号的旧预设需手动插入“售票类型”。固定录音里的售票词不会随设置变动。
- 网页编辑完成后导出，在桌面设置中导入并保存。
- `stations_base` 中每站只有纯站名。游戏按合同选普通或旅游后缀，观景台优先。未安装新音频时回退 `stations_zh`，旧整句自带后缀，不能单独关闭。两个音色均有独立的无人售票与准无人售票提示。

### Colab

1. `python prepare_colab.py` 根据重制版实际文件、旧词元清单、站名映射生成 `colab/comparison.tsv`、两份合成表及独立的观景台表，并将这些表和原始训练集打进 `dist/Colab-Drive.zip`。需保留 `old/tools/bj_voice/work` 下原始训练集。请在导入合成包前生成清单。
2. 将 ZIP 解压到 Google Drive 的 `MyDrive/BJ_Announce_TTS/remake`，保留两份内层 `dataset_*.zip`。上传 `BJ_Announce_GPTSoVITS_Colab.ipynb` 到 Colab，选 T4。首次依次执行 0–5，每次一个音色。已有匹配权重可运行 0、1、5。标注如需纠错，将修订的 `<音色>_train.list` 另存为 `<音色>_train.list.edited` 后重跑第 2 格。
3. 第 5 格选 base 试听下车句和售票提示。第 5 格 `PREVIEW_ONLY_N=0` 才会全量合成并打包。观景台表默认关闭，需校对占位译名并把 `needs_review` 改为 0 才能选入。
4. 备份后，把两份 `packs_synthesized_*.zip` 直接解压覆盖到 `%LOCALAPPDATA%\CoachAnnouncer\audio`。压缩包已包含音色目录。若在源码中更新，解压到 `remake/audio`，然后执行 `python catalog.py` 刷新网页静态素材索引。仅覆盖安装目录的 WAV 时游戏可直接读取，网页静态目录仍是安装时的版本。

### 线路数字整段补合成

两套音色共用 [synthesis_manifest_numbers.tsv](colab/synthesis_manifest_numbers.tsv)。每套 1057 条（999 个号码、6 个荣誉前缀、4 条快速公交、48 个线路短词），数字和“路”一次合成，方向和其他前后缀分别拼接。项目采用以下读法，允许根据实录修订。

| 输入 | 播报组成 |
|---|---|
| 专73路 | 专 + 七十三路 |
| 昌125路 | 昌 + 幺二五路 |
| 300 或 300路 | 三百路 |
| 300路内环 | 三百路 + 内 + 环 |
| 300路外环 | 三百路 + 外 + 环 |

一至两位数按数值读，整百读一百路、二百路等，其他三位数逐位读，1 读幺。两套音色均已收录全部 999 条。现有自定义整条录音优先；缺少数字整段、带前导零或超出范围时沿用旧的逐字拼接。

将共用清单放在 Colab 的 DRIVE_ROOT，选择音色，已有权重和参考音频包时运行 0、1、5。第 5 格选 numbers，抽样 4 条依次为 73路、全国工人先锋号线路、快速公交一线车、300路。试听后设置 PREVIEW_ONLY_N=0 全量运行。两份 route_numbers_<音色>.zip 解压到 audio，路径形如 audio/xiaolijun/parts/route_numbers/300.wav。执行 python catalog.py 刷新索引。编辑器中搜索号码或选“线路数字”查看，默认列表不展开这些片段。运行 python route_numbers.py 可独立重建清单。

### 荣誉线路和快速公交

在设置 EXE 的线路号框中选择前缀后补全号码，例如“全国工人先锋号线路5路”。也可以输入“工人先锋号线路300路内环”“青年文明号线路专73路”或“敬老爱老示范线路1路”。这些是可选示例，不代表具体线路获奖。另支持“全国青年文明号线路”和“全国敬老文明号线路”。未安装前缀音频时保留基础线路。

快速公交1线车至4线车可输入 BRT1、快速公交1线、快速公交1线车等。整句播放，跳过动态 @ticket，包括手动指定的售票类型。固定插入的音频仍按编排播放。第 5 格选择 special 和 PREVIEW_ONLY_N=0 可只补这 10 条，两个音色各运行一次，把 route_special_音色.zip 解压到 audio，再运行 python catalog.py。

运行设置程序需要 Microsoft Edge WebView2 Runtime 和同目录的依赖文件。请通过安装包部署。

### Colab 线路短词

第 5 格默认 short，从 synthesis_manifest_numbers.tsv 选取 48 个 is_short=1 的词。清单只写原文。推理时用 cut0 一次合成“测试，专……结束。”，按原采样率定长裁掉首尾，再处理静音和响度。base 同样遵循标记。numbers 包含号码、荣誉称号和快速公交，共 1009 条，不含 short。

先用 PREVIEW_ONLY_N=4 试听专、昌、内、环。SHORT_HEAD_MS 和 SHORT_TAIL_MS 初值 800 和 1000 毫秒，仅供试调。两者设 0 可听完整包裹句。按音色调整后设 PREVIEW_ONLY_N=0 批量生成 route_short_音色.zip。修改裁剪参数自动切换缓存。小媛已有部分原录音，覆盖前请备份。保留原录音时用 base 中标记的缺失词。训练集分布见 [统计](../old/tools/bj_voice/training_distribution.md)。

## 自动更新与发布

从 v1.2.1 起，游戏启动时默认在独立进程检查正式版。设置程序可关闭自动更新或手动检查。安装包下载至 %LOCALAPPDATA%\CoachAnnouncer\updates，校验通过后等待游戏和设置退出再安装。安装器保留 settings.ini、已有 TSV 配置和 audio/active.bjp。安装需要对游戏目录有写权限。遇到权限问题请退出游戏后手动运行安装包。

推送 release-v1.2.1 发布正式版。仅在本地创建标签或推送分支不会触发发布；必须额外推送该标签。后缀 -alpha、-beta、-rc 及其带点号的序号形式（如 -beta.2）只发布预览版，不更新稳定通道。正式版发布后工作流向 remake 分支写入 docs-web/metadata.json，需允许 github-actions[bot] 推送。安装包未签名，SHA-256 用于核对文件与清单是否一致。GitHub 清单优先，无法读取时要求两个镜像清单一致。同步脚本与部署说明见 [下载站文档](../docs-web/README.md)。
