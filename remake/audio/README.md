# 音频资源与元数据说明

在仓库根目录安装 Python 依赖 `python -m pip install numpy soundfile` 后运行 `python remake/voicepack.py`，生成 `remake/out/voices/*.bjvoice.zip`。每个音色目录使用自己的 manifest.json。工具逐条解码比较 PCM 和采样率，验证成功后替换该包。游戏优先读取同路径松散 WAV，其余片段从音色包按需解码。

安装包的三个音色包共收录 3,392 个 FLAC 片段。两套音色各 1,496 个，另有肖丽君旧版带后缀站名 398 个、共用英语提示 2 个。根目录的三份售票原始录音不打包。

## 一、目录结构与基础音频格式

| 每套音色的目录 | 数量 | 用途 |
|---|---:|---|
| stations_base | 398 | 纯站名 |
| parts/suffix | 3 | 公交场站、景区站、观景台 |
| parts/carriers | 21 | 播报句段 |
| parts/doors | 6 | 各车型上下车提示 |
| parts/tickets | 2 | 无人、准无人售票 |
| parts/route_tokens | 62 | 含 6 个荣誉称号、4 条快速公交和线路词元 |
| parts/route_numbers | 每套 999 | 号码与“路”整段录音，缺失时使用同音色词元 |
| parts/slogans | 4 | 宣传语 |
| chime.wav | 1 | 提示音 |

已合入肖丽君 455 条、小媛 442 条合成任务。新 WAV 没有内嵌标题时，catalog.py 读取 colab 目录的清单生成中文索引。下面的标签结构和历史片段对照仅描述原始音源。

所有音频文件的基础编码规格保持统一：
- 容器：`RIFF` / `WAVE`
- 编码：未压缩 16-bit 有符号 PCM（`pcm_s16le`）
- 采样率：中文 22050 Hz，bj-en 48000 Hz
- 声道数：`1`（单声道）

## 二、元数据存储形式

为兼顾零依赖 RIFF 解析、FFmpeg/`ffprobe` 生态、现代播放器/标签工具以及本项目既有 C++ 加载器（`old/src/audio_clip.cpp`），每个 WAV 文件采用 **双块尾部追加** 的形式存储中文词/台词：

### 1. RIFF 块排列顺序

```text
[RIFF header: "RIFF" + chunk_size(uint32 LE) + "WAVE"]
  ├── fmt   # 原样保留音频格式描述块
  ├── data  # 原样保留 PCM 音频数据块（奇数长度按 RIFF 规范补 1 字节 0x00 偶对齐）
  ├── LIST  # LIST/INFO 块，子项 INAM 存储 UTF-8 中文词
  └── id3   # ID3v2.3 块，帧 TIT2 存储 UTF-16LE (带 BOM) 中文词
```

无损与兼容约束：
- `fmt ` 与 `data` 块字节未做任何重编码或改动。
- 文件头第 `4..7` 字节的 RIFF `chunk_size` 严格等于 `file_size - 8`（小端 `uint32`），兼容 `old/src/audio_clip.cpp` 与 `old/tools/bj_voice/validate_pack.py` 的长度校验。
- 所有子块均遵循 RIFF 2 字节偶对齐规则；若某子块载荷为奇数长度，末尾补 1 字节 `0x00`（该填充字节不计入子块自身的 `size` 字段，但计入外层 RIFF `chunk_size`）。
- 重复写入时会先移除旧的 `LIST(INFO)` 与 `id3 ` 块再重新追加，保证幂等。

### 2. `LIST` / `INFO` → `INAM` 块

| 字段 | 说明 |
| --- | --- |
| 块 ID | `"LIST"`（4 字节 ASCII） |
| 块长度 | `len(b"INFO" + subchunk)`（小端 `uint32`） |
| 列表类型 | `"INFO"`（4 字节 ASCII） |
| 子项 ID | `"INAM"`（标题 / Title，4 字节 ASCII） |
| 子项长度 | `len(val)`（小端 `uint32`，含末尾 `\x00`，不含对齐填充字节） |
| 子项值 `val` | `text.encode("utf-8") + b"\x00"`（UTF-8 编码，单字节 NUL 结尾） |
| 偶对齐填充 | 若 `len(val)` 为奇数，在末尾补 1 字节 `0x00` |

### 3. `id3 ` → ID3v2.3 `TIT2` 块

| 字段 | 说明 |
| --- | --- |
| 块 ID | `"id3 "`（小写 `id3` 加 1 个空格，4 字节 ASCII，RIFF/WAV 标准 ID3v2 块 ID） |
| 块长度 | `len(id3_bytes)`（小端 `uint32`，不含对齐填充字节） |
| ID3v2 头 | `b"ID3\x03\x00\x00"` + `syncsafe_uint32(len(frame))`（10 字节，ID3v2.3，无扩展头/标志） |
| 帧 ID | `"TIT2"`（标题 / Title，4 字节 ASCII） |
| 帧长度 | `struct.pack(">I", len(payload))`（大端 `uint32`，ID3v2.3 帧长度**不是** syncsafe） |
| 帧标志 | `b"\x00\x00"`（2 字节） |
| 帧载荷 `payload` | `b"\x01" + b"\xff\xfe" + text.encode("utf-16-le") + b"\x00\x00"`（`0x01` 表示带 BOM 的 UTF-16，`FF FE` 为 UTF-16LE BOM，双零字节结尾） |
| 偶对齐填充 | 若 `len(id3_bytes)` 为奇数，在块末尾补 1 字节 `0x00` |

### 4. 双块并存与编码兼容性说明

- **为何同时写入 `LIST(INFO)` 与 `id3 `**：`LIST(INFO)` 是 RIFF WAV 最通用的原生元数据块，解析极简；`id3 `（ID3v2.3 `TIT2`）携带明确的编码标记（`0x01` + UTF-16LE BOM），可被 `ffprobe`、FFmpeg 及绝大多数现代音频库/播放器准确识别中文，避免编码歧义。
- **Windows 资源管理器提示**：Windows 资源管理器默认按系统 ANSI（简体中文环境下为 GBK/CP936）解释 WAV 的 `LIST/INFO` 字符串，且通常不读取 WAV 内的 `id3 ` 块，因此在资源管理器“详细信息 → 标题”列中 UTF-8 中文可能显示为乱码。**这是 Windows Shell 的历史行为，并非文件损坏**；建议使用 `ffprobe`、现代播放器或程序按 UTF-8（`INAM`）或 ID3v2.3 UTF-16LE（`TIT2`）读取。

## 三、内容约定与类别示例

| 类别路径 | 数量 | 元数据内容约定 | 示例 |
| --- | --- | --- | --- |
| `*/chime.wav` | 2 | 纯提示音无台词，统一标注 | `提示音` |
| `xiaolijun/parts/carriers/*.wav` | 21 | 播报载体句完整文本 | `welcome-01.wav` → `乘客您好，欢迎您乘坐` |
| `xiaoyuan/parts/carriers/*.wav` | 17 | 播报载体句完整文本 | `outer-01.wav` → `车辆进站，请注意安全，乘客您好` |
| `*/parts/doors/*.wav` | 10 | 门位上下车提示句 | `door_on_3.wav` → `请您从中门上车。` |
| `*/parts/slogans/*.wav` | 8 | 完整文明宣传语 | `01.wav` → `文明乘车，从我做起，请您下车后，横过马路时，走人行横道、过街天桥、地下通道。` |
| `xiaoyuan/parts/route_tokens/*.wav` | 21 | 线路号词元对应字词 | `kuai_su_zhi_da_zhuan_xian.wav` → `快速直达专线`、`default_coach.wav` → `无人售票车` |
| `xiaolijun/stations_zh/*.wav` | 398 | 与 `old/tools/bj_voice/synthesis_manifest.tsv` 一致的中文站名 | `aalborg.wav` → `奥尔堡公交场站`、`bihac.wav` → `比哈奇景区` |

**语音包内容差异说明**：
- `xiaolijun/parts/carriers/welcome-03.wav` 开头包含 `方向，`（`方向，车辆起步，请扶稳坐好，刚上车的乘客，请往里走，持卡请刷卡，无卡请投币，本车支持刷码乘车，前方到站是`），且目录包含 `outer-03.wav`（`方向`）。
- `xiaoyuan/parts/carriers/welcome-03.wav` 开头**不含** `方向，`（`车辆起步，请扶稳坐好，刚上车的乘客，请往里走，持卡请刷卡，无卡请投币，本车支持刷码乘车，前方到站是`），新版已补齐 outer-03.wav。

## 四、读取与校验方式

### 1. 使用 `ffprobe` 命令行读取

```powershell
ffprobe -v error -show_entries format_tags=title -of default=noprint_wrappers=1:nokey=1 remake/audio/xiaolijun/stations_zh/aalborg.wav
```

也可以 JSON 形式查看完整标签：

```powershell
ffprobe -v error -show_entries format_tags -of json remake/audio/xiaoyuan/parts/route_tokens/kuai_su_zhi_da_zhuan_xian.wav
```

> **提示**：请直接向 `ffprobe` 传入文件路径，而不要通过标准输入管道（`-`）传入 WAV，否则 `ffprobe` 无法 seek 到 `data` 块之后读取尾部元数据块。

### 2. 使用 Python 标准库（零依赖）读取

```python
import struct
from pathlib import Path


def _parse_syncsafe(b: bytes) -> int:
    return ((b[0] & 0x7F) << 21) | ((b[1] & 0x7F) << 14) | ((b[2] & 0x7F) << 7) | (b[3] & 0x7F)


def read_wav_zh_metadata(path: str | Path) -> dict[str, str | None]:
    data = Path(path).read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("不是有效的 RIFF/WAVE 文件")
    if struct.unpack("<I", data[4:8])[0] != len(data) - 8:
        raise ValueError("RIFF 长度与实际文件大小不符")

    inam: str | None = None
    tit2: str | None = None
    pos = 12
    while pos + 8 <= len(data):
        cid = data[pos : pos + 4]
        csz = struct.unpack("<I", data[pos + 4 : pos + 8])[0]
        payload = data[pos + 8 : pos + 8 + csz]
        if cid == b"LIST" and payload[:4] == b"INFO":
            sub_pos = 4
            while sub_pos + 8 <= len(payload):
                sub_id = payload[sub_pos : sub_pos + 4]
                sub_sz = struct.unpack("<I", payload[sub_pos + 4 : sub_pos + 8])[0]
                sub_val = payload[sub_pos + 8 : sub_pos + 8 + sub_sz]
                if sub_id == b"INAM":
                    inam = sub_val.rstrip(b"\x00").decode("utf-8")
                sub_pos += 8 + sub_sz + (sub_sz & 1)
        elif cid == b"id3 " and payload[:4] == b"ID3\x03":
            tag_size = _parse_syncsafe(payload[6:10])
            fpos, end = 10, 10 + tag_size
            while fpos + 10 <= end:
                fid = payload[fpos : fpos + 4]
                if fid == b"\x00\x00\x00\x00":
                    break
                fsz = struct.unpack(">I", payload[fpos + 4 : fpos + 8])[0]
                fbody = payload[fpos + 10 : fpos + 10 + fsz]
                if fid == b"TIT2" and fbody[:3] == b"\x01\xff\xfe":
                    raw_text = fbody[3:]
                    if raw_text.endswith(b"\x00\x00"):
                        raw_text = raw_text[:-2]
                    tit2 = raw_text.decode("utf-16-le")
                fpos += 10 + fsz
        pos += 8 + csz + (csz & 1)

    return {"INAM": inam, "TIT2": tit2}
```
