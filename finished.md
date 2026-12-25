# 已核查记录

## 读档与中间站预报

- 已按 SCS 回调顺序处理同帧的合同配置和计时器重置。回归用例验证读档收到新线路时保留区段，读入空合同或仅收到重置时清除旧线路。
- 已知中间站使用车辆与站点坐标估算距离。在进入预报范围前持续接近的采样可计入趋势判断，避免短范围内来不及收齐采样。新增回归用例及 Windows CTest 8/8 通过。
- 日志新增 `job_configured_before_start` 和 `world_position`，供实机回放诊断。尚需在游戏中复测读档和中间站进站。

## 联网集成验证

- Node.js v26.12.1、npm 12.2.3 可运行。当前沙箱 DNS 仍受限，主机侧完成官方源安装。已生成并验证 `remake/ui/package-lock.json`，`npm ci` 和 `npx vite build` 通过。CI 使用 Node 22 和 `npm ci`。
- SPF v1.2.9 官方双 ZIP、DLL 和资源校验通过，Windows x64 Release 构建成功，CTest 8/8 通过。SPF 模拟测试 3/3 通过。
- Chrome 网页和桌面桥接模拟测试通过。WebView2 设置宿主自测、命名管道联调和安装包临时目录自测通过。安装包输出至 `remake/out/node-integration/dist`。
- 真实游戏加载、实际系统卸载注册、WebView2 交互和内存测量仍待实机验证。未发布安装包。

## 2.0.0-beta.1 本地开发验证

- A 已从官方 v1.2.9 发行资产核对两个 ZIP 的 SHA256，另锁定框架 DLL 的 SHA256。核对标签下的 Apache 2.0 许可，正文与已有副本一致。以该标签的七个原生头文件在 Windows x64、MSVC 2022 下编译插件和面板。两轮 CTest 均为 8/8 通过，覆盖配置迁移、SDK 回调、路线、音频、车门、自动触发、SPF 面板、共享内存。test_spf.py 的 3 项模拟包测试通过。
- B 临时目录使用旧载荷和模拟 SPF 验证首次安装、重复安装、锁定回滚、默认卸载和数据保留。精简载荷另验证选择删除 SDK 与修改音频，改为读取映射版本后再次通过。未实测系统卸载注册、快捷方式、实际游戏和完整升级交互。
- C/D 独立 C# 自测、C++ 测试和 SettingsBridgeTest 通过。C# 离线导入后启动隔离测试宿主，使用真实命名管道修改配置，拒绝旧修订，退出后读回中文 metadata 和未知字段。在线变化通过保存响应及轮询同步。未在游戏中加载。
- E Chromium 已单独验证编辑器拖拽、撤销、预设往返和素材说明。素材说明保存在 JSON，WAV 不变。尚未运行打包后的 Svelte 界面、WebView2 实机和内存测试。
- 本地外部依赖下载受限，尚未取得官方运行时 ZIP 或 npm 依赖。真实 ZIP 校验、安装包及完整前端测试留待联网构建。未发布。


## 2026-12-25

- 核查根目录 `.gitmodules`，当前仅列出 RenCloud 的 `scs-sdk-plugin`。
- 核查项目存在 `old`、`remake` 和 `remake/Setup.cs`。
- Git 状态检查因子模块目录权限错误未能完成，使用 git status --short --ignore-submodules=all 已核对主仓库，子模块内部状态未确认。

其余内容仍为待审核方案。音频数量及三个差异文件列于 [tasks.md](tasks.md)，catalog.py 显式排除根目录录音，旧包包含两音色各 normal/semi 成品，来源和播放映射待核实。
