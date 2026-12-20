"""从北京公交原版录音中无损裁切并精细拼接 parts/ 音频（carriers、doors、route_tokens）。

彻底不使用模型合成载体与已有字词，优先整段原音直切；对需拼字的门词和单字词元，
严格禁用会导致底噪骤升的 loudnorm，改用温和平滑淡变与主干电平对齐后输出至
22050 Hz 单声道 16-bit PCM（符合 src/audio_clip.cpp RIFF size == file_size - 8 要求）。
"""

from __future__ import annotations

import math
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = ROOT / "BeijingPubTrans_Announces"
PACKS_DIR = ROOT / "02-LocalAppData" / "CoachAnnouncer" / "audio" / "packs"

FadeSlice = tuple[str, float, float]
Piece = FadeSlice | float  # float 表示段间静音停顿（秒）

# === 单一事实来源：供 generate_station_map.py 与 validate_pack.py 复用 ===
NATIVE_CARRIERS: dict[str, set[str]] = {
    "xiaolijun": {
        "welcome_prefix", "welcome_to", "welcome_mid",
        "next_prefix",
        "arriving_prefix", "arriving_mid", "arriving_care",
        "outer_prefix", "outer_to", "outer_dir",
        "finish_prefix", "finish_mid", "finish_thanks", "finish_end",
        "generic_welcome", "generic_next", "generic_approaching", "generic_finish",
    },
    "xiaoyuan": {
        # C125/KZ87 原版车外报站不念“方向”，故不产生杜撰的 outer_dir
        "welcome_prefix", "welcome_to", "welcome_mid",
        "next_prefix",
        "arriving_prefix", "arriving_mid", "arriving_care",
        "outer_prefix", "outer_to",
        "finish_prefix", "finish_mid", "finish_thanks", "finish_end",
        "generic_welcome", "generic_next", "generic_approaching", "generic_finish",
    },
}

NATIVE_DOORS: dict[str, set[str]] = {
    "xiaolijun": {"door_off_2", "door_on_2", "door_off_3", "door_on_3", "door_off_4", "door_on_4"},
    # 小媛原录音物理缺失“中”“三”二字，door_on_3 / door_on_4 保留由 Colab 合成补齐
    "xiaoyuan": {"door_off_2", "door_on_2", "door_off_3", "door_off_4"},
}

NATIVE_ROUTE_TOKENS: dict[str, set[str]] = {
    "xiaolijun": {
        "default_coach", "zhuan", "lu",
        "men", "dong", "xi", "nan", "bei", "gao",
        "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d8",
    },
    "xiaoyuan": {
        "default_coach",
        "kuai_su_zhi_da_zhuan_xian", "zhuan_xian", "kuai", "zhuan", "lu", "xian",
        "chang", "huan", "men", "dong", "xi", "nan", "bei", "gao",
        "d1", "d2", "d4", "d5", "d7", "d8",
    },
}

SPECS: dict[str, dict[str, dict[str, list[Piece]]]] = {
    "xiaolijun": {
        "carriers": {
            "welcome_prefix": [("Z73 HY1.wav", 1.64, 4.08)],
            "welcome_to": [("Z73 BJJYBQB1.wav", 23.75, 24.42)],
            "welcome_mid": [("Z73 HY1.wav", 12.01, 25.18)],
            "next_prefix": [("Z73 BJJYBQN.wav", 1.69, 14.14)],
            "arriving_prefix": [("Z73 BJJYBQB1.wav", 1.66, 2.58)],
            "arriving_mid": [("Z73 BJJYBQB1.wav", 4.68, 5.24)],
            "arriving_care": [("Z73 BJJYBQB1.wav", 7.70, 13.38)],
            "outer_prefix": [("Z73 BJJYBQB1.wav", 17.14, 20.95)],
            "outer_to": [("Z73 BJJYBQB1.wav", 23.75, 24.42)],
            "outer_dir": [("Z73 HY1.wav", 12.01, 12.60)],
            "finish_prefix": [("Z73 DTSHGJYZ1.wav", 1.67, 3.42)],
            "finish_mid": [("Z73 DTSHGJYZ1.wav", 5.81, 9.39)],
            "finish_thanks": [("Z73 DTSHGJYZ1.wav", 12.32, 14.04)],
            "finish_end": [("Z73 DTSHGJYZ1.wav", 16.95, 18.55)],
            "generic_welcome": [
                ("Z73 HY1.wav", 1.64, 4.08),
                0.10,
                ("Z73 HY1.wav", 5.65, 6.89),
                0.16,
                ("Z73 BJJYBQN.wav", 1.69, 12.45),
            ],
            "generic_next": [("Z73 BJJYBQN.wav", 1.69, 12.45)],
            "generic_approaching": [
                ("Z73 BJJYBQB1.wav", 1.66, 2.58),
                0.12,
                ("Z73 BJJYBQB1.wav", 17.14, 19.70),
            ],
            "generic_finish": [
                ("Z73 DTSHGJYZ1.wav", 1.67, 3.42),
                0.10,
                ("Z73 DTSHGJYZ1.wav", 5.81, 9.39),
            ],
        },
        "doors": {
            "door_off_3": [("Z73 BJJYBQB1.wav", 5.52, 7.56)],
            "door_on_3": [("Z73 BJJYBQB1.wav", 26.70, 28.52)],
            "door_off_2": [
                ("Z73 BJJYBQB1.wav", 5.52, 6.29),
                0.02,
                ("Z73 BJJYBQB1.wav", 6.59, 7.56),
            ],
            "door_on_2": [
                ("Z73 BJJYBQB1.wav", 5.52, 6.29),
                0.02,
                ("Z73 BJJYBQB1.wav", 6.29, 6.59),
                0.02,
                ("Z73 BJJYBQB1.wav", 27.72, 28.52),
            ],
            "door_off_4": [
                ("Z73 BJJYBQB1.wav", 5.52, 6.29),
                0.02,
                ("Z73 BJJYYQ.wav", 15.22, 15.46),
                0.03,
                ("Z74 HY1.wav", 5.05, 5.22),
                0.02,
                ("Z73 BJJYBQB1.wav", 6.78, 7.56),
            ],
            "door_on_4": [
                ("Z73 BJJYBQB1.wav", 5.52, 6.29),
                0.02,
                ("Z73 BJJYEQDM.wav", 15.32, 15.47),
                0.03,
                ("Z73 HY1.wav", 4.99, 5.18),
                0.02,
                ("Z73 BJJYBQB1.wav", 27.72, 28.52),
            ],
        },
        "route_tokens": {
            "default_coach": [("Z73 HY1.wav", 5.65, 6.89)],
            "zhuan": [("Z73 HY1.wav", 4.28, 4.55)],
            "lu": [("Z73 HY1.wav", 5.20, 5.47)],
            "men": [("Z74 BJJYLQDM.wav", 16.04, 16.33)],
            "dong": [("Z74 BJJYLQDM.wav", 15.75, 15.96)],
            "xi": [("Z74 BJJYQQXM.wav", 15.74, 15.93)],
            "nan": [("Z73 BJJYBQN.wav", 15.77, 16.17)],
            "bei": [("Z73 BJJYBQB.wav", 15.78, 16.09)],
            "gao": [("Z73 GJYBEJ.wav", 14.23, 14.43)],
            "d1": [("Z73 BJJYYQ.wav", 15.22, 15.46)],
            "d2": [("Z73 BJJYEQDM.wav", 15.32, 15.47)],
            "d3": [("Z73 HY1.wav", 4.99, 5.18)],
            "d4": [("Z74 HY1.wav", 5.05, 5.22)],
            "d5": [("Z73 BJJYWQ.wav", 16.12, 16.34)],
            "d6": [("Z74 BJJYLQDM.wav", 15.24, 15.47)],
            "d7": [("Z73 HY1.wav", 4.56, 4.78)],
            "d8": [("Z73 BJJYBQB.wav", 15.30, 15.52)],
        },
    },
    "xiaoyuan": {
        "carriers": {
            "welcome_prefix": [("C125 HY.wav", 1.97, 4.26)],
            "welcome_to": [("KZ87 GJYBSJXZ1.wav", 20.66, 21.12)],
            "welcome_mid": [("C125 BJJYEQDM.wav", 1.75, 13.53)],
            "next_prefix": [("C125 BJJYEQDM.wav", 1.75, 13.53)],
            "arriving_prefix": [("C125 BJJYEQDM1.wav", 1.66, 2.61)],
            "arriving_mid": [("C125 BJJYEQDM1.wav", 4.85, 5.28)],
            "arriving_care": [("C125 BJJYEQDM1.wav", 7.30, 12.34)],
            "outer_prefix": [("C125 BJJYEQDM1.wav", 15.93, 19.30)],
            "outer_to": [("KZ87 GJYBSJXZ1.wav", 20.66, 21.12)],
            "finish_prefix": [("C125 DTSHGJYZ1.wav", 1.67, 3.58)],
            "finish_mid": [("C125 DTSHGJYZ1.wav", 5.74, 9.23)],
            "finish_thanks": [("C125 DTSHGJYZ1.wav", 11.65, 13.02)],
            "finish_end": [("C125 DTSHGJYZ1.wav", 16.53, 18.25)],
            "generic_welcome": [
                ("C125 HY.wav", 1.97, 4.26),
                0.10,
                ("KZ87 GJYBSJXZ1.wav", 19.24, 20.47),
                0.16,
                ("C125 BJJYEQDM.wav", 1.75, 12.02),
            ],
            "generic_next": [("C125 BJJYEQDM.wav", 1.75, 12.02)],
            "generic_approaching": [
                ("C125 BJJYEQDM1.wav", 1.66, 2.61),
                0.12,
                ("KZ87 GJYBSJXZ1.wav", 13.57, 15.84),
            ],
            "generic_finish": [
                ("C125 DTSHGJYZ1.wav", 1.67, 3.58),
                0.10,
                ("C125 DTSHGJYZ1.wav", 5.74, 9.23),
            ],
        },
        "doors": {
            "door_off_2": [("C125 BJJYEQDM1.wav", 5.50, 7.05)],
            "door_on_2": [("KZ87 GJYBSJXZ1.wav", 22.72, 24.42)],
            "door_off_3": [
                ("C125 BJJYEQDM1.wav", 5.50, 6.08),
                0.02,
                ("KZ87 GJYBSJXZ1.wav", 23.42, 23.63),
                0.02,
                ("C125 BJJYEQDM1.wav", 6.13, 7.05),
            ],
            "door_off_4": [
                ("C125 BJJYEQDM1.wav", 5.50, 6.08),
                0.02,
                ("KZ87Z HY.wav", 29.70, 29.92),
                0.03,
                ("KZ87 GJYBSJXZ.wav", 14.55, 14.73),
                0.03,
                ("C125 BJJYEQDM1.wav", 6.35, 7.05),
            ],
        },
        "route_tokens": {
            "default_coach": [("KZ87 GJYBSJXZ1.wav", 19.24, 20.47)],
            "kuai_su_zhi_da_zhuan_xian": [("KZ87Z HY.wav", 4.27, 5.47)],
            "zhuan_xian": [("KZ87Z HY.wav", 5.02, 5.47)],
            "kuai": [("KZ87Z HY.wav", 4.27, 4.45)],
            "zhuan": [("KZ87Z HY.wav", 5.02, 5.27)],
            "xian": [("KZ87Z HY.wav", 30.38, 30.56)],
            "lu": [("KZ87Z HY.wav", 6.07, 6.30)],
            "chang": [("C125 HY.wav", 4.42, 4.76)],
            "huan": [("C125 HY.wav", 6.73, 7.00)],
            "men": [("C125 BJJYEQDM.wav", 15.33, 15.62)],
            "dong": [("C125 BJJYEQDM.wav", 15.09, 15.27)],
            "xi": [("KZ87 GJYBSJXZ.wav", 15.16, 15.47)],
            "nan": [("C125 BJJYWQN2.wav", 16.07, 16.53)],
            "bei": [("KZ87 GJYBSJXZ.wav", 14.37, 14.55)],
            "gao": [("KZ87 GJYBSJXZ.wav", 13.57, 13.82)],
            "d1": [("KZ87Z HY.wav", 29.70, 29.92)],
            "d2": [("C125 BJJYEQDM.wav", 14.65, 14.87)],
            "d4": [("KZ87 GJYBSJXZ.wav", 14.55, 14.73)],
            "d5": [("C125 BJJYWQN2.wav", 15.68, 15.94)],
            "d7": [("KZ87Z HY.wav", 5.83, 6.07)],
            "d8": [("KZ87Z HY.wav", 5.48, 5.65)],
        },
    },
}


class AudioCache:
    """缓存已解码为单声道 float (-1..1) 的原版 WAV（44100 Hz）。"""

    def __init__(self) -> None:
        self._cache: dict[str, tuple[int, list[float]]] = {}

    def load_mono(self, filename: str) -> tuple[int, list[float]]:
        if filename not in self._cache:
            path = SRC_DIR / filename
            with wave.open(str(path), "rb") as w:
                sr = w.getframerate()
                ch = w.getnchannels()
                nf = w.getnframes()
                raw = w.readframes(nf)
            vals = struct.unpack(f"<{nf * ch}h", raw)
            if ch == 1:
                mono = [v / 32768.0 for v in vals]
            else:
                mono = [
                    sum(vals[i * ch : (i + 1) * ch]) / (ch * 32768.0)
                    for i in range(nf)
                ]
            self._cache[filename] = (sr, mono)
        return self._cache[filename]


def active_rms(samples: list[float], gate: float = 0.015) -> float:
    active = [s * s for s in samples if abs(s) >= gate]
    if not active:
        return math.sqrt(sum(s * s for s in samples) / max(1, len(samples)))
    return math.sqrt(sum(active) / len(active))


def apply_cosine_edge(samples: list[float], fade_samples: int) -> list[float]:
    n = len(samples)
    f = min(fade_samples, n // 3)
    if f <= 1:
        return list(samples)
    out = list(samples)
    for i in range(f):
        w = 0.5 * (1.0 - math.cos(math.pi * (i + 1) / f))
        out[i] *= w
        out[n - 1 - i] *= w
    return out


def render_pieces(
    cache: AudioCache,
    pieces: list[Piece],
    target_rms: float,
    align_gain: bool,
    tmp_dir: Path,
    out_wav: Path,
) -> float:
    sr_ref = 44100
    fade_ms = 5
    combined: list[float] = []
    for piece in pieces:
        if isinstance(piece, (int, float)):
            combined.extend([0.0] * max(0, int(round(piece * sr_ref))))
            continue
        src_name, s0, s1 = piece
        sr, mono = cache.load_mono(src_name)
        sr_ref = sr
        i0 = max(0, int(round(s0 * sr)))
        i1 = min(len(mono), int(round(s1 * sr)))
        seg = mono[i0:i1]
        if align_gain:
            rms = active_rms(seg)
            if rms > 1e-4:
                gain = max(0.75, min(1.35, target_rms / rms))
                if abs(gain - 1.0) > 0.08:
                    seg = [s * gain for s in seg]
        seg = apply_cosine_edge(seg, int(round(sr * fade_ms / 1000.0)))
        combined.extend(seg)

    # 软限幅保护，避免极端瞬态削波
    peak = max((abs(s) for s in combined), default=0.0)
    if peak > 0.92:
        scale = 0.92 / peak
        combined = [s * scale for s in combined]

    tmp_in = tmp_dir / (out_wav.stem + "_44k.wav")
    out_wav.parent.mkdir(parents=True, exist_ok=True)
    pcm = [max(-32767, min(32767, int(round(s * 32767.0)))) for s in combined]
    with wave.open(str(tmp_in), "wb") as w:
        w.setparams((1, 2, sr_ref, 0, "NONE", "not compressed"))
        w.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))

    subprocess.run(
        [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-i", str(tmp_in),
            "-ar", "22050", "-ac", "1", "-c:a", "pcm_s16le",
            "-fflags", "+bitexact", "-map_metadata", "-1",
            str(out_wav),
        ],
        check=True,
    )
    return len(pcm) / float(sr_ref)


def main() -> None:
    for pack in ("xiaolijun", "xiaoyuan"):
        for sub, mapping in (("carriers", NATIVE_CARRIERS), ("doors", NATIVE_DOORS), ("route_tokens", NATIVE_ROUTE_TOKENS)):
            assert set(SPECS[pack][sub].keys()) == mapping[pack], f"规格清单不一致: {pack}/{sub}"

    cache = AudioCache()
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        for pack, cats in SPECS.items():
            # 以同音色主力干线 next_prefix 的活跃 RMS 作为温和对齐基准
            ref_file, r0, r1 = cats["carriers"]["next_prefix"][0]  # type: ignore[misc]
            sr, mono = cache.load_mono(ref_file)
            base_rms = active_rms(mono[int(r0 * sr) : int(r1 * sr)])
            print(f"== 裁切原音零件: {pack} (基准活跃 RMS={base_rms:.4f}) ==")
            counts: dict[str, int] = {}
            for cat, items in cats.items():
                align = cat in ("doors", "route_tokens")
                for stem, pieces in items.items():
                    dst = PACKS_DIR / pack / "parts" / cat / f"{stem}.wav"
                    render_pieces(cache, pieces, base_rms, align, tmp_dir, dst)
                counts[cat] = len(items)
            print(
                f"  [{pack}] 完成 carriers={counts['carriers']}, "
                f"doors={counts['doors']}, route_tokens={counts['route_tokens']}"
            )


if __name__ == "__main__":
    main()
