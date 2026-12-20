# 北京公交报站 · ETS2 Coaches 重制版

适用 Windows x64、ETS2 1.62.x 和官方 Coaches DLC。首次使用可直接下载 [BeijingBus-Setup.exe 所在发布页](https://github.com/StevenShenPRC/ETS2_Coach_BJ_announcer/releases/latest)。首次发布前该地址可能没有对应文件。

## 安装与卸载

1. 可选地将 BeijingBus.scs 放入游戏用户目录的 mod 文件夹。在模组管理器查看详情，复制或手动输入发布页地址。该包提供静态说明，不能检测本机 DLL、自动下载或运行 EXE。若合入其他模组，保留其原 manifest 和资源，将本包 description.txt 内容附加到对应语言的简介。
2. 退出游戏，运行安装程序。优先读取 Steam App 227300 注册信息，未找到时手选包含 bin/win_x64/eurotrucks2.exe 的根目录。确认后安装 bin/win_x64/plugins 下的 CoachAnnouncer.dll 和 scs-telemetry.dll。目录需可写。其他遥测插件如也写入 Local\SCSTelemetry，请先排查冲突。
3. 资源位于 %LOCALAPPDATA%\CoachAnnouncer。升级保留 settings.ini 和 TSV 表，覆盖同名音频和 DLL 前备份到 backup 下的独立目录。旧配置若为 voice_pack=original 且缺原语音，请改成 xiaolijun。启动时允许 SDK 插件，接客运合同试播。
4. 退出游戏后移除本次新增的 DLL，可从备份恢复被替换的版本。如有其他程序共用遥测插件，请保留它。按需保留用户数据和日志。停用 .scs 不会卸载 DLL。

## 旧版功能核对

|模块|行为与重制范围|
|---|---|
|合同与站序|沿用原生 SCS configuration / gameplay。支持班线、旅游、观景点、当前区段、下一站、终点、到发时间、合同取消和完成、终点补播。|
|通用遥测|RenCloud 提供速度、导航剩余距离、ETA、地图比例。每 250 ms 采样，未连接、暂停、版本不符或时间戳不变时使用游戏原生通道。世界坐标沿用原生回调。|
|手动广播|小键盘 1 欢迎、2 下一站、3 即将到站、5 终点。支持自定义按键、组合键、前台检查、暂停、播放队列和切换合同清理。|
|自动广播|auto_next=on，观察到发车、速度至少 2.5 m/s 且持续移动 2 秒后按条件播下一站。auto_approach_m=0 默认关闭预报，可设 300–25000 米。auto_finish=on 使终点预报使用终点话术。含距离趋势、瞬移过滤、冷却及手动播后去重。|
|地图|打包时逐条核对 JSON 的 223 个线路站、56 个旅游站，TSV 另含 137 个观景点。支持旅游站回退、站点学习和终点 GPS 辅助。|
|北京公交语音|默认肖丽君，398 个站名。小袁缺独立站名时使用通用话术。支持提示音、线路号分段、车型自动识别或指定 2/3/4 门、上下车提示、宣传语关闭/隔站/每站和音量。缺少的英文片段跳过。|
|原版四语|保留德英中日单语与串播代码，安装器不含原四语素材。单独的 bj-en 片段未接入。|
|面板与诊断|保留日志、状态和控制接口。旧 SPF 面板有线路查看、切换目标、试听、停止、设置保存与重置，默认左 Ctrl + 左 Shift + F8。当前双 DLL 安装包不含 SPF 或面板，使用 INI 和快捷键。日志在 logs 下。|

## 开发与发布

重制版从 old/src 迁移，原生合同接口使用 old/third_party/scs_sdk。vendor 内含 [RenCloud](https://github.com/RenCloud/scs-sdk-plugin/tree/d7216cb16c178be34feb04d9d6f67dd8e71ab8de) 的遥测实现、头文件、导出表和 MIT 许可。两个 DLL 共用同一版共享内存结构（修订号 12）。升级需一起更新并复测。构建仍依赖 old 的 SDK、测试和声明文件。

在仓库根目录使用 Visual Studio 2022 C++、Windows SDK、CMake、Python 3 和 .NET Framework 4.5+。

~~~powershell
cmake -S remake -B remake/out -A x64
cmake --build remake/out --config Release --parallel 4
ctest --test-dir remake/out -C Release --output-on-failure
python remake/package.py
~~~

.github/workflows/remake.yml 在分支推送、PR 和手动触发时测试并上传 BeijingBus-Win64。推送 remake-v1.0.0 这类标签才会创建正式 Release 并设为 latest。dist 包含 EXE、SCS 和 SHA256SUMS.txt。安装器未签名。发布前确认素材及旧代码分发权限，并在实际游戏验证模组详情、两个 SDK 初始化、发车、到站、终点及升级。
