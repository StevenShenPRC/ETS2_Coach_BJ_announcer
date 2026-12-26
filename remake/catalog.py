"""Build a local, file:// compatible clip index from RIFF INFO and ID3."""
from pathlib import Path
from route_numbers import number_text, SPECIAL, SHORT
import csv, json, re, struct, wave

audio = Path(__file__).resolve().parent / 'audio'
def chunks(data, start):
    while start + 8 <= len(data):
        tag, size = struct.unpack_from('<4sI', data, start)
        start += 8
        yield tag, data[start:start+size]
        start += size + (size & 1)

def title(path):
    tags = {}
    for kind, data in chunks(path.read_bytes(), 12):
        if kind == b'LIST' and data[:4] == b'INFO':
            for tag, raw in chunks(data, 4):
                if tag in (b'INAM', b'ICMT'):
                    raw = raw.rstrip(b'\0')
                    try:
                        tags[tag] = raw.decode('utf8')
                    except UnicodeError:
                        tags[tag] = raw.decode('gb18030','replace')
        if kind.lower() == b'id3 ' and data.startswith(b'ID3'):
            offset = data.find(b'TIT2', 10)
            if offset >= 0 and offset+11 <= len(data):
                size = int.from_bytes(data[offset+4:offset+8],'big')
                frame = data[offset+10:offset+10+size]
                if frame and frame[0] < 4:
                    tags[b'TIT2'] = frame[1:].decode(('latin1','utf16','utf-16-be','utf8')[frame[0]],'replace').strip('\0')
    return tags.get(b'INAM') or tags.get(b'TIT2') or tags.get(b'ICMT') or ''

def voices():
    result = []
    for path in audio.glob('*/manifest.json'):
        voice = json.loads(path.read_text('utf-8-sig'))
        if voice['id'] != path.parent.name or not voice['name']:
            raise ValueError(path)
        result.append(voice)
    return sorted(result, key=lambda v: (v.get('region_order', 0), v.get('region', ''),
                                        v.get('order', 0), v['id']))

def build():
    clips = []
    # New Colab WAVs omit RIFF titles. Preserve Chinese search and labels.
    titles = {}
    for manifest in sorted((audio.parent / 'colab').glob('synthesis_manifest_xiao*.tsv')):
        voice = manifest.stem.removeprefix('synthesis_manifest_')
        with manifest.open(encoding='utf-8-sig') as f:
            for row in csv.DictReader(f, delimiter='\t'):
                clip = voice + '/' + row['rel_path']
                if not (audio / clip).is_file():
                    raise FileNotFoundError(clip)
                titles[clip.removesuffix('.wav')] = row['text']
    for path in sorted(audio.rglob('*.wav')):
        if path.parent == audio:  # source recordings, never ship loose takes
            continue
        key = path.relative_to(audio).with_suffix('').as_posix()
        if not re.fullmatch(r'[a-zA-Z0-9_./-]+',key):
            raise ValueError(key)
        if path.parent.name == 'route_numbers' and path.stem.isdecimal():
            titles[key] = number_text(int(path.stem))
        if path.parent.name == 'route_tokens' and path.stem in SPECIAL:
            titles[key] = SPECIAL[path.stem]
        if path.parent.name == "route_tokens" and path.stem in SHORT:
            titles[key] = SHORT[path.stem]
        with wave.open(str(path)) as wav:
            if wav.getparams()[:2] != (1,2) or wav.getframerate() not in (22050,44100,48000) or not wav.getnframes():
                raise ValueError(path)
            clips.append([key,title(path) or titles.get(key, ""),round(wav.getnframes()/wav.getframerate(),3)])
    data = dict(clips=clips, voices=voices(), preset=(audio/'default.bjp').read_text('utf8'))
    (audio/'catalog.js').write_text('const library = '+json.dumps(data,ensure_ascii=False)+';\n','utf8')
    return clips

if __name__ == '__main__':
    print(len(build()),'clips')
