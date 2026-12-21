"""Read-only audit of local training data and Colab archives."""
from collections import Counter
from pathlib import Path
import statistics, wave, zipfile
import extract_assets as source

root = Path(__file__).resolve().parent
raw = root.parents[2]/'BeijingPubTrans_Announces'
report = ['# 北京公交训练数据分布', '',
          '按 work/datasets 下 wavs 统计，参考音单列。原线路和时间窗由 extract_assets.py 按原始文件名顺序重放选段规则推算，非人工转写。时间单位为秒。', '']
detail = ['speaker\tfile\tseconds\tsource\tstart\tend']
for voice,name,patterns in [('xiaolijun','肖丽君',['Z73 *','Z74 *']),('xiaoyuan','小媛',['C125 *','KZ87*'])]:
    ds = root/'work/datasets'/voice
    files = sorted((ds/'wavs').glob('*.wav'))
    with zipfile.ZipFile(root/'work'/f'dataset_{voice}.zip') as z:
        members = {p.relative_to(ds).as_posix():p for p in files+[ds/'ref.wav',ds/'ref.txt']}
        diff = set(members) ^ {n for n in z.namelist() if not n.endswith('/')}
        diff.update(n for n,p in members.items() if n in z.namelist() and z.read(n)!=p.read_bytes())
    quota = Counter()
    spans = []
    for src in sorted(p for pat in patterns for p in raw.glob(pat+'.wav')):
        for a,b in getattr(source,'collect_'+voice+'_spans')(src,quota):
            if b-a>=1.8: spans.append((src.name,a,b))
    assert len(files)==len(spans),(voice,len(files),len(spans))
    durations = []
    groups = {}
    formats = set()
    for p,(src,a,b) in zip(files,spans):
        with wave.open(str(p)) as w:
            formats.add((w.getframerate(),w.getnchannels(),w.getsampwidth()*8))
            t = w.getnframes()/w.getframerate()
        assert abs(t-(b-a))<0.1,(p,t,b-a)
        durations.append(t)
        groups.setdefault(src.split()[0],[]).append(t)
        detail.append(f'{voice}\t{p.name}\t{t:.3f}\t{src}\t{a:.3f}\t{b:.3f}')
    text = (ds/'ref.txt').read_text('utf-8-sig').strip()
    ref = source.wav_duration(ds/'ref.wav')
    report += [f'## {name}', '',f'{len(files)} 段，共 {sum(durations):.2f} 秒。均值 {statistics.mean(durations):.2f}，中位数 {statistics.median(durations):.2f}，范围 {min(durations):.2f}～{max(durations):.2f}。格式（Hz、声道、位深）{sorted(formats)}。','',
               '| 原线路 | 片段 | 时长 | 时长占比 |','|---|---:|---:|---:|']
    for k,v in groups.items(): report.append(f'| {k} | {len(v)} | {sum(v):.2f} | {sum(v)/sum(durations):.1%} |')
    report += ['','| 时长区间 | 片段 |','|---|---:|']
    for a,b in zip([0,2,3,5,8,10],[2,3,5,8,10,float('inf')]):
        report.append(f'| [{a}, {b}) | {sum(a<=t<b for t in durations)} |')
    report += ['',f'参考音 {ref:.2f} 秒，文本为“{text}”', '', 'ZIP 文件逐一比对一致。' if not diff else f'ZIP 差异 {sorted(diff)}。','']
    if text!=source.REF_SPECS[voice][-1]:
        report += ['当前参考文本与旧提取脚本的默认值不同。重新提取会替换现有参考音，请保留当前数据包。','']
report += ['## 使用说明','','训练切片的选段下限为 1.8 秒。单独合成一两个字与训练片段长度相差较大，可在 Colab 推理时包裹短词，再定长裁剪。训练音频和推理参考音不做此裁剪。按字词的频次需要实际 train.list，不能用合成清单推断。','','逐条时间窗见 [training_segments.tsv](training_segments.tsv)。运行 python training_stats.py 可更新统计。']
(root/'training_distribution.md').write_text('\n'.join(report)+'\n','utf8')
(root/'training_segments.tsv').write_text('\n'.join(detail)+'\n','utf8')
