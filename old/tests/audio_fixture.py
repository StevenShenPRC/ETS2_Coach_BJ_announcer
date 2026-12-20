import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path


def wav(root, filename, *samples):
    path = root / filename
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
        output.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as fixture:
        root = Path(fixture)
        wav(root, "parts/welcome.before.wav", 1000)
        wav(root, "stations/sample.wav", 2000)
        wav(root, "parts/welcome.after.wav", 3000, 3000)
        wav(root, "parts/next.before.wav", 1000, 1000)
        wav(root, "parts/finish.before.wav", 1000)
        wav(root, "stations/long.wav", *([3000] * (15 * 22050 + 1)))
        (root / "stations/broken.wav").write_bytes(b"RIFF")
        wav(root, "welcome.wav", 4000)
        wav(root, "finish.wav", 4000)
        wav(root, "parts/terminal_soon.before.wav", 1200)
        wav(root, "parts/terminal_soon.after.wav", 3200)
        wav(root, "terminal_soon.wav", 3600)
        wav(root, "welcome.custom.wav", 5000)
        wav(root, "parts/approaching.before.wav", 1000)
        wav(root, "parts/approaching.between.wav", 3000)
        wav(root, "parts/approaching.after.wav", 4000)
        wav(root, "chime.wav", 1000)
        wav(root, "de/next.wav", 2000)
        wav(root, "en/next.wav", 1000, 3000)
        wav(root, "zh/next.wav", 4000)
        wav(root, "ja/next.wav", 5000)
        wav(root, "de/terminal_soon.wav", 2000)
        wav(root, "en/terminal_soon.wav", 3000)
        wav(root, "zh/terminal_soon.wav", 4000)
        wav(root, "ja/approaching.wav", 6000)

        # 北京公交语音包（xiaolijun）音频夹具
        bj = root / "packs/xiaolijun"
        wav(bj, "chime.wav", 700)
        wav(bj, "stations_zh/berlin.wav", 2100)
        wav(bj, "stations_en/berlin.wav", 2200)
        wav(bj, "stations_zh/prague.wav", 2300)
        wav(bj, "stations_en/prague.wav", 2400)
        wav(bj, "parts/carriers/welcome_prefix.wav", 1100)
        wav(bj, "parts/carriers/welcome_to.wav", 1200)
        wav(bj, "parts/carriers/welcome_mid.wav", 1300)
        wav(bj, "parts/carriers/next_prefix.wav", 1400)
        wav(bj, "parts/carriers/arriving_mid.wav", 1500)
        wav(bj, "parts/carriers/arriving_care.wav", 1600)
        wav(bj, "parts/carriers/outer_to.wav", 1700)
        wav(bj, "parts/carriers/outer_dir.wav", 1800)
        wav(bj, "parts/carriers/finish_prefix.wav", 1900)
        wav(bj, "parts/carriers/finish_mid.wav", 1950)
        wav(bj, "parts/carriers/finish_thanks.wav", 1970)
        wav(bj, "parts/carriers/finish_end.wav", 1990)
        wav(bj, "parts/carriers/en_next.wav", 2500)
        wav(bj, "parts/carriers/en_arriving.wav", 2600)
        wav(bj, "parts/carriers/generic_welcome.wav", 900)
        wav(bj, "parts/carriers/generic_next.wav", 910)
        wav(bj, "parts/carriers/generic_approaching.wav", 920)
        wav(bj, "parts/carriers/generic_finish.wav", 930)
        wav(bj, "parts/doors/door_off_2.wav", 3002)
        wav(bj, "parts/doors/door_on_2.wav", 3102)
        wav(bj, "parts/doors/door_off_3.wav", 3003)
        wav(bj, "parts/doors/door_on_3.wav", 3103)
        wav(bj, "parts/doors/door_off_4.wav", 3004)
        wav(bj, "parts/doors/door_on_4.wav", 3104)
        wav(bj, "parts/route_tokens/default_coach.wav", 4000)
        wav(bj, "parts/route_tokens/zhuan.wav", 4070)
        wav(bj, "parts/route_tokens/d7.wav", 4007)
        wav(bj, "parts/route_tokens/d3.wav", 4003)
        wav(bj, "parts/route_tokens/lu.wav", 4080)
        wav(bj, "parts/slogans/01.wav", 5001)
        wav(bj, "parts/slogans/02.wav", *([5002] * (60 * 22050)))

        # 纯中文北京公交语音包（xiaoyuan，无 stations_en 与英文母句）夹具
        xy = root / "packs/xiaoyuan"
        wav(xy, "chime.wav", 710)
        wav(xy, "stations_zh/berlin.wav", 2110)
        wav(xy, "stations_zh/prague.wav", 2310)
        wav(xy, "parts/carriers/welcome_prefix.wav", 1110)
        wav(xy, "parts/carriers/welcome_to.wav", 1210)
        wav(xy, "parts/carriers/welcome_mid.wav", 1310)
        wav(xy, "parts/carriers/next_prefix.wav", 1410)
        wav(xy, "parts/carriers/arriving_prefix.wav", 1490)
        wav(xy, "parts/carriers/arriving_mid.wav", 1510)
        wav(xy, "parts/carriers/arriving_care.wav", 1610)
        wav(xy, "parts/carriers/outer_prefix.wav", 1690)
        wav(xy, "parts/carriers/outer_to.wav", 1710)
        wav(xy, "parts/carriers/finish_prefix.wav", 1910)
        wav(xy, "parts/carriers/finish_mid.wav", 1951)
        wav(xy, "parts/carriers/finish_thanks.wav", 1971)
        wav(xy, "parts/carriers/finish_end.wav", 1991)
        wav(xy, "parts/doors/door_off_2.wav", 3012)
        wav(xy, "parts/doors/door_on_2.wav", 3112)
        wav(xy, "parts/doors/door_off_3.wav", 3013)
        wav(xy, "parts/doors/door_on_3.wav", 3113)
        wav(xy, "parts/doors/door_off_4.wav", 3014)
        wav(xy, "parts/doors/door_on_4.wav", 3114)
        wav(xy, "parts/route_tokens/default_coach.wav", 4001)
        wav(xy, "parts/slogans/01.wav", 5011)

        subprocess.run([sys.argv[1], fixture, sys.argv[2]], check=True)
