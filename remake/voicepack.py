"""Build and verify Store-only voice archives from the existing loose WAV tree."""
import csv
import io
import json
import os
from pathlib import Path
import tempfile
from zipfile import ZipFile

import numpy as np
import soundfile as sf

import catalog

OUTPUT = catalog.audio.parent / "out" / "voices"


class VoicePack:
    """Keep one archive in memory and decode only the requested clip."""

    def __init__(self, path):
        self.archive = ZipFile(io.BytesIO(path.read_bytes()))
        self.manifest = json.loads(self.archive.read("manifest.json"))
        self.clips = json.loads(self.archive.read("catalog.json"))["clips"]
        names = {"manifest.json", "catalog.json", "README.txt"}
        names.update(f"audio/{key}.flac" for key in self.clips)
        if (len(names) != len(self.archive.infolist()) or names != set(self.archive.namelist())
                or any(item.compress_type for item in self.archive.infolist())):
            raise ValueError("Invalid voice archive layout")

    def decode(self, key):
        if key not in self.clips:
            raise KeyError(key)
        return sf.read(io.BytesIO(self.archive.read(f"audio/{key}.flac")), dtype="int16")


def build(voice, entries):
    root = catalog.audio / voice["id"]
    clips = {}
    source_tags = {}
    for name in ("numbers", voice["id"]):
        table = catalog.audio.parent / "colab" / f"synthesis_manifest_{name}.tsv"
        if table.exists():
            with table.open(encoding="utf-8-sig") as stream:
                for row in csv.DictReader(stream, delimiter="\t"):
                    source_tags[row.pop("rel_path").removesuffix(".wav")] = row
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=OUTPUT, delete=False) as temp:
        path = Path(temp.name)
    try:
        with ZipFile(path, "w") as archive:
            archive.write(root / "manifest.json", "manifest.json")
            archive.write(catalog.audio / "README.txt", "README.txt")
            for key, title, seconds in entries:
                prefix, relative = key.split("/", 1)
                if prefix != voice["id"]:
                    continue
                samples, rate = sf.read(root / (relative + ".wav"), dtype="int16")
                buffer = io.BytesIO()
                sf.write(buffer, samples, rate, format="FLAC", subtype="PCM_16")
                archive.writestr(f"audio/{relative}.flac", buffer.getvalue())
                tags = source_tags.get(relative, {}).copy()
                short = tags.pop("is_short", "0") == "1"
                tags.update(voice.get("metadata", {}).get(relative, {}))
                clips[relative] = dict(title=title, seconds=seconds, metadata=tags,
                                       is_short=short or relative in voice.get("is_short", []))
            if not clips:
                raise ValueError(root)
            archive.writestr("catalog.json", json.dumps(dict(schema=1, clips=clips), ensure_ascii=False))
        pack = VoicePack(path)
        if pack.clips != clips or pack.manifest != voice:
            raise ValueError("Catalog mismatch")
        for key in clips:
            original, rate = sf.read(root / (key + ".wav"), dtype="int16")
            decoded, decoded_rate = pack.decode(key)
            if rate != decoded_rate or not np.array_equal(original, decoded):
                raise ValueError(key)
        dest = OUTPUT / (voice["id"] + ".bjvoice.zip")
        os.replace(path, dest)
        print(dest, len(clips), "verified clips", flush=True)
    finally:
        path.unlink(missing_ok=True)


if __name__ == "__main__":
    entries = catalog.build()
    for voice in catalog.voices():
        build(voice, entries)
