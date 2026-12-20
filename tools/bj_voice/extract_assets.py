"""从北京公交原版 WAV 提取提示音(chime)、4 条尾部文明宣传语，并输出 100% 纯单人中文 GPT-SoVITS 训练集。"""

from __future__ import annotations

import math
import shutil
import struct
import subprocess
import wave
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = ROOT / "BeijingPubTrans_Announces"
PACKS_DIR = ROOT / "02-LocalAppData" / "CoachAnnouncer" / "audio" / "packs"
WORK_DIR = Path(__file__).resolve().parent / "work"

# 4 条北京公交原版文明宣传语及已定位静音起点下界（位于 "The next stop is <站名>" 之后）
SLOGANS = [
    ("01.wav", "Z73 BJJYBQB.wav", 19.60, "文明乘车，从我做起，请您下车后，横过马路时，走人行横道、过街天桥、地下通道。"),
    ("02.wav", "Z73 GJYBEJ.wav", 19.10, "共建文明乘车秩序，树立良好道德风尚，请您下车后，要直行通过马路，不要斜穿猛跑。"),
    ("03.wav", "Z74 GJYBSJXZ.wav", 19.95, "为了您和他人的安全，请自觉遵守乘车秩序，请您下车后，不要从车前猛跑，注意交通安全，注意来往车辆。"),
    ("04.wav", "Z74 GJYZJDZ.wav", 19.60, "有序上车，礼貌让座，尊老爱幼，文明乘车，请您下车后，注意看管好自己的小孩，确保安全。"),
]

# 肖丽君 Z73/Z74 各类型文件统一声线切分说明：
# 原始音频中提示语与主干同为肖丽君本人不同时期录音拼接，仅英式英语（The next stop is / We are arriving at）为第三人；
# 为保证 GPT-SoVITS 声学空间与麦距高度一致，仅保留主力统一声线片段，跳过不同时期录混片段并彻底剔除第三人英语。
XIAOLIJUN_TERMINALS = {
    "Z73 DTSHGJYZ1.wav",
    "Z73 BJJYWQ2.wav",
    "Z74 DTSHGJYZ1.wav",
    "Z74 GJYBSJDZ2.wav",
}

# 小媛 C125/KZ87 英文 "The next stop is" 起点（发车/欢迎文件直接在此之前截断）
XIAOYUAN_DEP_CUT_END: dict[str, float] = {
    "C125 BJJYEQDM.wav": 15.72,
    "C125 DTSHGJYZ.wav": 16.72,
    "C125 HY.wav": 22.72,
    "C125 HY2.wav": 25.90,
    "KZ87 BJJYBQN.wav": 15.40,
    "KZ87 DTSHGJYZ.wav": 16.72,
    "KZ87 GJYBEJ.wav": 15.30,
    "KZ87 GJYBSJ.wav": 14.70,
    "KZ87 GJYBSJXZ.wav": 13.55,
    "KZ87W HY.wav": 25.90,
    "KZ87Z HY.wav": 24.10,
}

# 小媛 C125/KZ87 到站文件：(前段纯中文结束秒数, 后段纯中文外播起始秒数或 None)
XIAOYUAN_ARR_SPANS: dict[str, tuple[float, float | None]] = {
    "C125 BJJYEQDM1.wav": (12.35, 15.90),
    "C125 BJJYEQDM3.wav": (12.35, 15.90),
    "C125 BJJYWQN1.wav": (11.95, 15.15),
    "C125 BJJYWQN2.wav": (16.58, None),
    "C125 BJJYWQN3.wav": (16.22, None),
    "C125 DTSHGJYZ1.wav": (16.40, None),
    "C125 DTSHGJYZ2.wav": (15.75, None),
    "C125 DTSHGJYZ3.wav": (12.35, 16.08),
    "KZ87 BJJYBQN1.wav": (9.92, 13.18),
    "KZ87 BJJYBQN2.wav": (9.92, 13.18),
    "KZ87 BJJYWQN1.wav": (9.92, 13.18),
    "KZ87 DTSHGJYZ2.wav": (15.90, None),
    "KZ87 GJYBEJ1.wav": (9.92, 13.18),
    "KZ87 GJYBEJ2.wav": (9.92, 13.18),
    "KZ87 GJYBSJ1.wav": (15.55, None),
    "KZ87 GJYBSJ2.wav": (9.80, 12.90),
    "KZ87 GJYBSJXZ1.wav": (10.05, 13.54),
    "KZ87 GJYBSJXZ2.wav": (10.05, 13.54),
}

# 固定高质量纯中文参考音频与精确文字稿（供 GPT-SoVITS Cell 5/6 直接使用）
REF_SPECS: dict[str, tuple[str, float, float, str]] = {
    "xiaolijun": (
        "Z73 BJJYBQN.wav",
        7.12,
        12.48,
        "持卡请刷卡，无卡请投币，本车支持刷码乘车。",
    ),
    "xiaoyuan": (
        "C125 BJJYEQDM.wav",
        7.18,
        12.08,
        "持卡请刷卡，无卡请投币，本车支持刷码乘车。",
    ),
}


def run_ffmpeg_slice(
    src: Path,
    dst: Path,
    start_s: float,
    end_s: float | None,
    sample_rate: int,
    loudnorm: bool = False,
) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    cmd = ["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-ss", f"{start_s:.3f}"]
    if end_s is not None:
        cmd += ["-to", f"{end_s:.3f}"]
    cmd += ["-i", str(src)]
    if loudnorm:
        cmd += ["-af", "loudnorm=I=-16:TP=-1.5:LRA=11"]
    cmd += ["-ar", str(sample_rate), "-ac", "1", "-c:a", "pcm_s16le", "-fflags", "+bitexact", "-map_metadata", "-1", str(dst)]
    subprocess.run(cmd, check=True)


def wav_duration(path: Path) -> float:
    with wave.open(str(path), "rb") as w:
        return w.getnframes() / float(w.getframerate())


def compute_rms_series(path: Path, frame_ms: int = 20) -> tuple[float, list[float]]:
    with wave.open(str(path), "rb") as w:
        sr, ch, nframes = w.getframerate(), w.getnchannels(), w.getnframes()
        raw = w.readframes(nframes)
    vals = struct.unpack(f"<{nframes * ch}h", raw)
    step = int(sr * frame_ms / 1000) * ch
    rms = []
    for off in range(0, len(vals) - step + 1, step):
        block = vals[off : off + step : ch]
        rms.append(math.sqrt(sum(x * x for x in block) / len(block)))
    return nframes / float(sr), rms


def detect_segments(
    rms: list[float],
    total_s: float,
    start_s: float,
    end_s: float | None,
    thresh: int = 200,
    min_sil_ms: int = 160,
) -> list[tuple[float, float]]:
    stop_s = min(total_s, end_s) if end_s is not None else total_s
    start_idx = max(0, int(start_s / 0.02))
    stop_idx = min(len(rms), int(stop_s / 0.02))
    min_sil = max(1, int(min_sil_ms / 20))
    segs: list[tuple[float, float]] = []
    in_seg = False
    seg_start = 0
    last_active = 0
    sil_run = 0
    for i in range(start_idx, stop_idx):
        if rms[i] > thresh:
            if not in_seg:
                in_seg = True
                seg_start = i
            last_active = i
            sil_run = 0
        elif in_seg:
            sil_run += 1
            if sil_run >= min_sil:
                s0 = seg_start * 0.02
                s1 = (last_active + 1) * 0.02
                if s1 - s0 >= 0.25:
                    segs.append((s0, s1))
                in_seg = False
    if in_seg:
        s0 = seg_start * 0.02
        s1 = (last_active + 1) * 0.02
        if s1 - s0 >= 0.25:
            segs.append((s0, s1))
    return segs


def split_long_span(
    rms: list[float],
    s0: float,
    s1: float,
    max_chunk_s: float = 8.8,
    min_chunk_s: float = 2.4,
) -> list[tuple[float, float]]:
    """对超过 max_chunk_s 的长片段在内部能量最低停顿处递归自然切分，保证符合 GPT-SoVITS 时长窗口。"""
    if s1 - s0 <= max_chunk_s:
        return [(s0, s1)]
    lo_t = s0 + min_chunk_s
    hi_t = min(s1 - min_chunk_s, s0 + max_chunk_s)
    if lo_t >= hi_t:
        mid = 0.5 * (s0 + s1)
        return split_long_span(rms, s0, mid, max_chunk_s, min_chunk_s) + split_long_span(rms, mid, s1, max_chunk_s, min_chunk_s)
    lo_i = max(0, int(lo_t / 0.02))
    hi_i = min(len(rms) - 1, int(hi_t / 0.02))
    best_i = min(range(lo_i, hi_i + 1), key=lambda idx: rms[idx])
    cut_t = best_i * 0.02
    return split_long_span(rms, s0, cut_t, max_chunk_s, min_chunk_s) + split_long_span(rms, cut_t, s1, max_chunk_s, min_chunk_s)


def merge_chunks_for_training(
    rms: list[float],
    total_s: float,
    segs: list[tuple[float, float]],
    min_chunk_s: float = 2.4,
    max_chunk_s: float = 8.8,
) -> list[tuple[float, float]]:
    merged: list[tuple[float, float]] = []
    for s0, s1 in segs:
        if s1 - s0 < 0.22:
            continue
        if merged and (s1 - merged[-1][0]) <= max_chunk_s and (
            (merged[-1][1] - merged[-1][0]) < min_chunk_s or (s0 - merged[-1][1]) < 0.50
        ):
            merged[-1] = (merged[-1][0], s1)
        else:
            merged.append((s0, s1))

    final_spans: list[tuple[float, float]] = []
    for s0, s1 in merged:
        for a, b in split_long_span(rms, s0, s1, max_chunk_s=max_chunk_s, min_chunk_s=min_chunk_s):
            if b - a >= min_chunk_s:
                final_spans.append((max(0.0, a - 0.05), min(total_s, b + 0.07)))
    return final_spans


def extract_chimes() -> None:
    print("== 1. 提取双语音包独立提示音 chime.wav ==")
    # 肖丽君 Z73/Z74 前奏叮咚在 1.65s 结束，小媛 C125/KZ87 前奏在 0.08s–1.80s
    z73_src = SRC_DIR / "Z73 BJJYBQN.wav"
    c125_src = SRC_DIR / "C125 HY.wav"
    for pack, src, s0, s1 in [
        ("xiaolijun", z73_src, 0.00, 1.65),
        ("xiaoyuan", c125_src, 0.08, 1.80),
    ]:
        out = PACKS_DIR / pack / "chime.wav"
        run_ffmpeg_slice(src, out, s0, s1, 22050, loudnorm=False)
        print(f"  [{pack}] chime.wav ({wav_duration(out):.2f}s) -> {out}")


def extract_slogans() -> None:
    print("== 2. 无损截取 4 条文明宣传语至双语音包 parts/slogans/ ==")
    for out_name, src_name, start_bound, desc in SLOGANS:
        src = SRC_DIR / src_name
        total_s, rms = compute_rms_series(src)
        segs = detect_segments(rms, total_s, start_bound, None, thresh=150, min_sil_ms=900)
        if segs:
            s0, s1 = max(start_bound, segs[0][0] - 0.06), min(total_s, segs[0][1] + 0.08)
        else:
            s0, s1 = start_bound, total_s
        out_xlj = PACKS_DIR / "xiaolijun" / "parts" / "slogans" / out_name
        out_xy = PACKS_DIR / "xiaoyuan" / "parts" / "slogans" / out_name
        run_ffmpeg_slice(src, out_xlj, s0, s1, 22050, loudnorm=False)
        out_xy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(out_xlj, out_xy)
        print(f"  {out_name} [{s0:.2f}s - {s1:.2f}s] ({wav_duration(out_xlj):.2f}s): {desc}")


def collect_xiaolijun_spans(src: Path, carrier_quota: dict[str, int]) -> list[tuple[float, float]]:
    name = src.name
    stem = src.stem
    total_s, rms = compute_rms_series(src)
    segs = detect_segments(rms, total_s, 1.66, None, thresh=200, min_sil_ms=160)
    spans: list[tuple[float, float]] = []

    if " HY" in stem:
        # 欢迎语：前段（跳过不同时期录混片段 "刚上车的乘客，请往里走"）+ 中段至 "The next stop is" 之前
        safety_idx = next(
            (i for i, (a, b) in enumerate(segs) if 14.5 <= a <= 17.5 and 1.9 <= (b - a) <= 2.8),
            None,
        )
        en_idx = next(
            (i for i, (a, b) in enumerate(segs) if a >= 25.0 and 0.95 <= (b - a) <= 1.32),
            len(segs),
        )
        if safety_idx is not None:
            spans.extend(merge_chunks_for_training(rms, total_s, segs[:safety_idx]))
            spans.extend(merge_chunks_for_training(rms, total_s, segs[safety_idx + 1 : en_idx]))
        return spans

    if name in XIAOLIJUN_TERMINALS:
        # 终点站到站：只取开头 1.66s~6.40s ("各位乘客，终点站<站名>到了")，保证主力统一声线与麦距一致
        front = [(a, b) for a, b in segs if b <= 6.45]
        return merge_chunks_for_training(rms, total_s, front, min_chunk_s=2.0)

    if stem[-1] in ("1", "2"):
        # 普通到站：截断在 "We are arriving at"（~13-17.5s, 0.90-1.25s）之前
        en_idx = next(
            (i for i, (a, b) in enumerate(segs) if 13.0 <= a <= 17.8 and 0.88 <= (b - a) <= 1.25),
            None,
        )
        if en_idx is None:
            return []
        front_segs = segs[:en_idx]
        # segs[0..1] 通常是 "各位乘客 <站名>到了"（或单个 merged 段）；避免重复保留过多相同的 "请您从前后门下车...安全"
        station_part = [s for s in front_segs if s[0] < 6.0]
        if carrier_quota["arr_tail"] < 4 and len(station_part) < len(front_segs):
            carrier_quota["arr_tail"] += 1
            spans.extend(merge_chunks_for_training(rms, total_s, front_segs))
        else:
            spans.extend(merge_chunks_for_training(rms, total_s, station_part, min_chunk_s=2.2))

        # 从外播结尾取最后 2 段 ("开往<终点站>方向，请您从中门上车")，保持同一主力统一声线
        if carrier_quota["arr_outer"] < 6 and len(segs) >= 2 and segs[-2][0] >= 23.0:
            outer_segs = segs[-2:] if (segs[-1][1] - segs[-1][0]) < 3.0 else [segs[-1]]
            carrier_quota["arr_outer"] += 1
            spans.extend(merge_chunks_for_training(rms, total_s, outer_segs, min_chunk_s=2.0))
        return spans

    # 普通发车：segs[0]="车辆起步，请扶稳坐好"；segs[1]="刚上车的乘客，请往里走"（不同时期录混声线，跳过）
    if carrier_quota["dep_start"] < 2 and len(segs) >= 1 and (segs[0][1] - segs[0][0]) >= 2.1:
        carrier_quota["dep_start"] += 1
        spans.extend(merge_chunks_for_training(rms, total_s, [segs[0]]))

    if name == "Z74 BJJYBQXM.wav":
        end_bound = 16.25
    else:
        en_seg = next(
            ((a, b) for a, b in segs if a >= 14.0 and 0.98 <= (b - a) <= 1.32),
            None,
        )
        end_bound = (en_seg[0] - 0.04) if en_seg else 16.5

    after_safety = [s for s in segs[2:] if s[1] <= end_bound]
    if not after_safety:
        return spans
    if carrier_quota["dep_card"] < 3:
        carrier_quota["dep_card"] += 1
        spans.extend(merge_chunks_for_training(rms, total_s, after_safety))
    else:
        # 跳过固定重复的 "持卡请刷卡，无卡请投币，本车支持刷码乘车" (~7.1..12.45s)，仅保留 unique 站名部分 "前方到站是，<站名>"
        station_only = [s for s in after_safety if s[0] >= 12.50]
        spans.extend(merge_chunks_for_training(rms, total_s, station_only, min_chunk_s=2.2))
    return spans


def collect_xiaoyuan_spans(src: Path, carrier_quota: dict[str, int]) -> list[tuple[float, float]]:
    name = src.name
    total_s, rms = compute_rms_series(src)
    segs = detect_segments(rms, total_s, 1.85, None, thresh=200, min_sil_ms=140)
    spans: list[tuple[float, float]] = []

    if name in XIAOYUAN_DEP_CUT_END:
        end_cut = XIAOYUAN_DEP_CUT_END[name]
        clean_segs = [s for s in segs if s[1] <= end_cut]
        if " HY" in name:
            return merge_chunks_for_training(rms, total_s, clean_segs)
        if carrier_quota["dep_full"] < 4:
            carrier_quota["dep_full"] += 1
            return merge_chunks_for_training(rms, total_s, clean_segs)
        # 去重固定前导，保留唯一 "前方到站是，<站名>"
        station_only = [s for s in clean_segs if s[0] >= 12.0]
        return merge_chunks_for_training(rms, total_s, station_only, min_chunk_s=2.0)

    if name in XIAOYUAN_ARR_SPANS:
        front_end, back_start = XIAOYUAN_ARR_SPANS[name]
        front_segs = [s for s in segs if s[1] <= front_end]
        if carrier_quota["arr_full"] < 6:
            carrier_quota["arr_full"] += 1
            spans.extend(merge_chunks_for_training(rms, total_s, front_segs))
        else:
            station_only = [s for s in front_segs if s[0] < 6.0]
            spans.extend(merge_chunks_for_training(rms, total_s, station_only, min_chunk_s=2.0))
        if back_start is not None:
            back_segs = [s for s in segs if s[0] >= back_start]
            spans.extend(merge_chunks_for_training(rms, total_s, back_segs, min_chunk_s=2.2))
        return spans

    return []


def build_dataset(pack: str, files: list[Path]) -> None:
    ds_dir = WORK_DIR / "datasets" / pack
    wavs_dir = ds_dir / "wavs"
    if ds_dir.exists():
        shutil.rmtree(ds_dir)
    wavs_dir.mkdir(parents=True, exist_ok=True)

    count = 0
    total_s = 0.0
    carrier_quota = {"dep_start": 0, "dep_card": 0, "arr_tail": 0, "arr_outer": 0, "dep_full": 0, "arr_full": 0}

    for src in sorted(files):
        if pack == "xiaolijun":
            spans = collect_xiaolijun_spans(src, carrier_quota)
        else:
            spans = collect_xiaoyuan_spans(src, carrier_quota)
        for s0, s1 in spans:
            if s1 - s0 < 1.8:
                continue
            count += 1
            out = wavs_dir / f"{pack}_{count:04d}.wav"
            run_ffmpeg_slice(src, out, s0, s1, 32000, loudnorm=True)
            total_s += wav_duration(out)

    # 生成 100% 纯中文高质量参考音频与精确对应的 ref.txt
    ref_src_name, ref_s0, ref_s1, ref_text = REF_SPECS[pack]
    run_ffmpeg_slice(SRC_DIR / ref_src_name, ds_dir / "ref.wav", ref_s0, ref_s1, 32000, loudnorm=True)
    (ds_dir / "ref.txt").write_text(ref_text + "\n", encoding="utf-8")

    zip_path = WORK_DIR / f"dataset_{pack}.zip"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for file in sorted(ds_dir.rglob("*")):
            if file.is_file():
                zf.write(file, arcname=file.relative_to(ds_dir).as_posix())
    print(
        f"  [{pack}] 净化切分 {count} 条纯单人中文样本（总计 {total_s / 60:.2f} 分钟），"
        f"参考音 {wav_duration(ds_dir / 'ref.wav'):.2f}s (来自 {ref_src_name}) -> {zip_path}"
    )


def main() -> None:
    if not SRC_DIR.is_dir():
        raise FileNotFoundError(f"找不到原始音频目录: {SRC_DIR}")
    extract_chimes()
    extract_slogans()
    print("== 3. 导出 100% 纯单人中文 GPT-SoVITS 训练集 (32kHz mono) ==")
    xlj_files = sorted(list(SRC_DIR.glob("Z73 *.wav")) + list(SRC_DIR.glob("Z74 *.wav")))
    xy_files = sorted(list(SRC_DIR.glob("C125 *.wav")) + list(SRC_DIR.glob("KZ87*.wav")))
    build_dataset("xiaolijun", xlj_files)
    build_dataset("xiaoyuan", xy_files)


if __name__ == "__main__":
    main()
