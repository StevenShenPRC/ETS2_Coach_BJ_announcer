# 北京公交语音包制作与 Google Colab 训练使用指南

本目录提供从本地原音无损切分、1 对 1 站点映射生成到 Google Colab（T4 GPU）微调 `GPT-SoVITS v2Pro` 并批量回传资产的完整工具链。

## 一、本地准备阶段

1. **从北京公交原版录音无损裁切/拼接全部 `parts/` 零件**
   ```powershell
   python tools/bj_voice/slice_parts.py
   ```
   - 直接从 `BeijingPubTrans_Announces/` 原音频无损直切或精细拼接出全部载体句 (`parts/carriers/`)、原生门词 (`parts/doors/`：肖丽君 6/6 全原音；小媛 4/6 原音，仅缺失“中”“三”的 3/4 门上车留待合成) 与原音已出现的线路词元 (`parts/route_tokens/`，含两版原音“无人售票车”作为 `default_coach`)。

2. **生成 1 对 1 站点映射与按音色最小化 Colab 合成清单**
   ```powershell
   python tools/bj_voice/generate_station_map.py
   ```
   - 生成 [station_mapping_bj.tsv](station_mapping_bj.tsv)：将全部 398 个 ETS2 真实城市 1 对 1 映射为 `XX公交场站` / `XX景区` 完整中文译名（100% 译名覆盖），并将 137 个观景台 (`viewpoint`) 独立分离至 [synthesis_manifest_viewpoints.tsv](synthesis_manifest_viewpoints.tsv)。
   - ~~生成 [synthesis_manifest.tsv](synthesis_manifest.tsv)：472 条全中文待合成主清单（398 城市中文站名 + 16 条母句 + 6 条 2/3/4 门词 + 52 个自定义线路词元）。~~
   - 现改为生成按音色精简的最小化清单：
     - [synthesis_manifest.tsv](synthesis_manifest.tsv)：纯 398 条真实城市中文站名（不含任何本地原音 `parts/`）。
     - [synthesis_manifest_xiaolijun.tsv](synthesis_manifest_xiaolijun.tsv)：398 城市站名 + 35 个肖丽君原音物理缺失词元（0 载体，0 门词）。
     - [synthesis_manifest_xiaoyuan.tsv](synthesis_manifest_xiaoyuan.tsv)：398 城市站名 + 2 条小媛缺失门词（`door_on_3` / `door_on_4`）+ 31 个缺失词元（0 载体）。

3. **提取独立提示音、4 条文明宣传语与纯净统一声线训练集**
   ```powershell
   python tools/bj_voice/extract_assets.py
   ```
   - 自动提取双音色包的独立 `chime.wav` 至 `02-LocalAppData/CoachAnnouncer/audio/packs/{xiaolijun,xiaoyuan}/chime.wav`。
   - 无损截取原音尾部的 4 条北京公交经典文明宣传语至 `parts/slogans/01.wav`～`04.wav`（可自行增删 WAV，插件启动或切换语音包时会自动按文件名排序扫描轮播）。
   - 彻底剔除前奏叮咚与第三人英式英语报站（`The next stop is` / `We are arriving at`），并跳过肖丽君源文件中不同时期录混片段以保证声学空间与麦距统一，同时写入精确对应的 `ref.wav` + `ref.txt`，打包至 `tools/bj_voice/work/dataset_xiaolijun.zip` 与 `tools/bj_voice/work/dataset_xiaoyuan.zip`。

## 二、Google Colab 云端微调与批量合成

1. 在 Google Drive 创建文件夹 `MyDrive/BJ_Announce_TTS/`。
2. 将以下文件上传到 `MyDrive/BJ_Announce_TTS/`：
   - `tools/bj_voice/work/dataset_xiaolijun.zip`
   - `tools/bj_voice/work/dataset_xiaoyuan.zip`
   - `tools/bj_voice/synthesis_manifest_xiaolijun.tsv` 与 `tools/bj_voice/synthesis_manifest_xiaoyuan.tsv`（~~旧版统一使用 `tools/bj_voice/synthesis_manifest.tsv`~~）
3. ~~使用 Google Colab 打开 [BJ_Announce_GPTSoVITS_Colab.ipynb](BJ_Announce_GPTSoVITS_Colab.ipynb)，切换 **T4 GPU**，先以 `SPEAKER = 'xiaolijun'` 按顺序执行 Cell 1～6（若已训练完成，重连后只需运行 Cell 1 装好依赖并挂载 Drive，然后直接设置 `SPEAKER` 跑 Cell 5～6）；完成后将 `SPEAKER` 改为 `'xiaoyuan'` 运行对应步骤（权重直存 Drive `weights/`，批量合成支持按文件断点续传）。~~
   使用 Google Colab 打开 [BJ_Announce_GPTSoVITS_Colab.ipynb](BJ_Announce_GPTSoVITS_Colab.ipynb)，切换 **T4 GPU**。所有参数均为 Colab 表单（下拉框 / 滑块 / 复选框），无需改代码：
   - **Cell 0 全局配置**：下拉选择 `SPEAKER`（`xiaolijun` / `xiaoyuan`）与 Drive 目录，每次重连或切换音色后先运行。
   - 首次训练：Cell 0 → 1 → 2 → 3 → 4 → 5 → 6；切换音色：Cell 0 → 2～6；已训练完成仅合成：Cell 0 → 1 → 5 → 6。
   - Cell 1 在同一运行时内重复执行会跳过依赖安装；若 `requirements.txt` 改动了 numpy 版本会自动重启运行时，重启后重跑 Cell 0、1 即可。
   - Cell 4 可分别勾选是否训练 SoVITS / GPT，并用滑块设置 epoch、batch size、保存间隔。
   - Cell 5 加载推理管线后显示**交互式试听面板**：可下拉切换各 epoch 权重（热加载）、调节 top_k / top_p / temperature / 语速 / seed、输入任意文本试听；面板最后一次使用的权重与参数会被 Cell 6 沿用。
   - Cell 6 支持抽样试跑（`PREVIEW_ONLY_N`）、可选追加观景台清单、裁剪首尾静音（保留句中停顿）与目标响度设置；Drive `cache/` 记录权重与参数指纹，变更后自动作废旧缓存，仅打包当前清单内文件。
4. 合成完成后，从 Drive 下载 `packs_synthesized_xiaolijun.zip` 和 `packs_synthesized_xiaoyuan.zip`，分别解压覆盖到：
   - `02-LocalAppData/CoachAnnouncer/audio/packs/xiaolijun/`
   - `02-LocalAppData/CoachAnnouncer/audio/packs/xiaoyuan/`

## 三、本地入库质检

```powershell
python tools/bj_voice/validate_pack.py
```

该脚本会逐一检验 `RIFF` 头长度（确保 `C++` 加载器完全兼容）、采样率（`22050 Hz / 单声道 / 16-bit PCM`）、文件完备度与时长异常。
