# 项目交接

## 最新范围

A–E 计划一次大版本发布，目标版本 2.0.0-beta.1 已批准。B 保留 WinForms EXE 并加入卸载，C 迁移为 settings.json。仓库内 remake/sdk-versions.json 按基础版本映射 targetSdk。去除可选 v 前缀及预发布后缀，2.0.0 正式版和全部预发布版固定使用 SPF v1.2.9。未映射的新系列须显式添加，不自动追随 latest。B 卸载逐项选择，共享 SDK 和已修改音频分别警告并确认。

F 源码目录和发行包保持相同逻辑结构，可直接加载松散目录。G 已接入按需解码，组合播放设计见 plan.md。语义词典保留 planned。

A–E 已有实现。联网集成构建、Windows 原生测试 8/8、跨语言联调和安装包临时目录自测通过。游戏及系统交互验收仍待完成。实施顺序与验收项见 [tasks.md](tasks.md)，核查边界见 [finished.md](finished.md)。

## 项目定位

北京公交项目为 ETS2 Coaches 提供报站功能。`old` 保留旧版参考，`remake` 为重制工作区。保留现有用户设置与音频数据，升级须可回滚。

## 当前交接

- 联网构建已验证。下一步核验真实游戏加载、WebView2 交互、系统卸载注册、快捷方式和内存占用。测试安装包位于 `remake/out/node-integration/dist`。
- F 至 H 在 audiopack 分支进行集成验证，语义词典暂缓。
- A 从 remake 分支的 .github/workflows/remake.yml、remake/CMakeLists.txt 和 remake/package.py 开始，验证官方 ZIP 内容及许可。音频另行核对成品来源，详见任务清单。
- 共享框架、第三方许可及原始音频须保持可追溯。
