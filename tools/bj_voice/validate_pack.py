"""校验北京公交语音包 WAV 格式、RIFF 完整性、时长范围与关键模块齐备度。"""

from __future__ import annotations

import struct
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACKS_DIR = ROOT / "02-LocalAppData" / "CoachAnnouncer" / "audio" / "packs"
PACK_NAMES = ("xiaolijun", "xiaoyuan")

REQUIRED_CARRIERS_BASE = [
    "welcome_prefix", "welcome_to", "welcome_mid",
    "next_prefix", "arriving_prefix", "arriving_mid", "arriving_care",
    "outer_prefix", "outer_to",
    "finish_prefix", "finish_mid", "finish_thanks", "finish_end",
    "generic_welcome", "generic_next", "generic_approaching", "generic_finish",
]
REQUIRED_CARRIERS_BY_PACK: dict[str, list[str]] = {
    "xiaolijun": [*REQUIRED_CARRIERS_BASE, "outer_dir"],
    "xiaoyuan": REQUIRED_CARRIERS_BASE,
}
REQUIRED_DOORS = ["door_off_2", "door_on_2", "door_off_3", "door_on_3", "door_off_4", "door_on_4"]
REQUIRED_TOKENS = ["default_coach", "zhuan", "ye", "kuai", "te", "lu"] + [f"d{i}" for i in range(10)]


def check_wav(path: Path) -> float:
    data = path.read_bytes()
    assert len(data) >= 44, f"文件过小: {path}"
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE", f"非 RIFF/WAVE 头: {path}"
    riff_size = struct.unpack("<I", data[4:8])[0]
    assert riff_size == len(data) - 8, f"RIFF size 不等于 file_size - 8（将被 C++ 加载器拒收）: {path}"
    with wave.open(str(path), "rb") as w:
        assert w.getnchannels() == 1, f"非单声道: {path}"
        assert w.getsampwidth() == 2, f"非 16-bit PCM: {path}"
        assert w.getframerate() == 22050, f"非 22050Hz: {path}"
        assert w.getcomptype() == "NONE", f"非未压缩 PCM: {path}"
        dur = w.getnframes() / 22050.0
    assert dur > 0.05, f"音频为空或过短: {path}"
    return dur


def check_pack(pack: str) -> int:
    pack_dir = PACKS_DIR / pack
    if not pack_dir.is_dir():
        print(f"[跳过] 目录不存在: {pack_dir}")
        return 0
    errors = 0
    warnings = []
    wav_files = sorted(pack_dir.rglob("*.wav"))
    for wav_path in wav_files:
        try:
            dur = check_wav(wav_path)
            rel = wav_path.relative_to(pack_dir).as_posix()
            min_dur = 0.10 if "route_tokens/" in rel else 0.25
            if "slogans/" not in rel and (dur < min_dur or dur > 15.0):
                warnings.append((rel, dur))
        except AssertionError as exc:
            print(f"[格式错误] {exc}")
            errors += 1

    def count_present(sub: str, stems: list[str]) -> tuple[int, list[str]]:
        missing = [s for s in stems if not (pack_dir / "parts" / sub / f"{s}.wav").is_file()]
        return len(stems) - len(missing), missing

    has_chime = (pack_dir / "chime.wav").is_file()
    slogans = sorted((pack_dir / "parts" / "slogans").glob("*.wav"))
    zh_stations = list((pack_dir / "stations_zh").glob("*.wav"))
    req_carriers = REQUIRED_CARRIERS_BY_PACK[pack]
    c_ok, c_miss = count_present("carriers", req_carriers)
    d_ok, d_miss = count_present("doors", REQUIRED_DOORS)
    t_all = sorted((pack_dir / "parts" / "route_tokens").glob("*.wav"))
    t_ok, t_miss = count_present("route_tokens", REQUIRED_TOKENS)

    print(f"=== 语音包检查: {pack} ===")
    print(f"  WAV 总数: {len(wav_files)} | 格式错误: {errors}")
    print(f"  chime.wav: {'有' if has_chime else '缺'} | 宣传语: {len(slogans)} 条")
    print(f"  载体句 carriers: {c_ok}/{len(req_carriers)}" + (f" (缺: {', '.join(c_miss[:5])})" if c_miss else ""))
    print(f"  门词 doors: {d_ok}/{len(REQUIRED_DOORS)}" + (f" (待合成: {', '.join(d_miss)})" if d_miss else ""))
    print(f"  线路词元 tokens: 已有 {len(t_all)} 个 (核心 {t_ok}/{len(REQUIRED_TOKENS)}" + (f", 待补: {', '.join(t_miss)}" if t_miss else "") + ")")
    print(f"  站点音频: 中文 {len(zh_stations)} 站")
    if warnings:
        print(f"  [时长提醒] 发现 {len(warnings)} 条可能过短/过长:")
        for rel, dur in warnings[:10]:
            print(f"    - {rel}: {dur:.2f}s")
    return errors


def main() -> int:
    total_errors = 0
    for pack in PACK_NAMES:
        total_errors += check_pack(pack)
    return 1 if total_errors else 0


if __name__ == "__main__":
    sys.exit(main())
