"""Rebuild the comparison and per-voice Colab inputs from the source inventory."""
from pathlib import Path
import csv, json, zipfile
from collections import Counter
import catalog
import route_numbers

root = Path(__file__).resolve().parent
old = root.parent / 'old/tools/bj_voice'
out = root / 'colab'
out.mkdir(exist_ok=True)
voices = ('xiaolijun','xiaoyuan')
def rows(path):
    with path.open(encoding='utf-8-sig') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def save(name, header, data):
    with (out/name).open('w', newline='', encoding='utf8') as f:
        w = csv.writer(f, delimiter='\t',lineterminator='\n')
        w.writerow(header.split())
        w.writerows(data)

route_numbers.generate()
clips = {k+'.wav':t for k,t,_ in catalog.build()}
targets = {}
def add(path,text):
    if not text or targets.setdefault(path,text)!=text:
        raise ValueError((path,text,targets.get(path)))

for v in voices:
    for k,t in clips.items():
        if k.startswith(v+'/parts/') and '/route_numbers/' not in k:
            targets.setdefault(k.split('/',1)[1],t)
    for r in rows(old/f'synthesis_manifest_{v}.tsv'):
        if r['category']!='station_zh':
            add(r['rel_path'],r['text'])
for name,text in [('line','公交场站'),('tourist','景区站'),('viewpoint','观景台')]:
    add('parts/suffix/'+name+'.wav',text)
optional = []
for r in rows(old/'station_mapping_bj.tsv'):
    if r['stop_class']=='viewpoint':
        optional.append(['viewpoint','stations_base/album.viewpoints.'+r['station_id']+'.wav','ZH',r['base_zh'],r['needs_review']])
    else:
        add('stations_base/'+r['station_id']+'.wav',r['base_zh'])
for k,t in clips.items():
    if '/stations_zh/' in k:
        assert k.split('/',1)[1].replace('stations_zh','stations_base') in targets
assert all('stations_base/'+r['sdk_id']+'.wav' in targets for r in json.loads((root/'ETS2-1.62.3-stop-map.json').read_text(encoding='utf8'))['rows'])
header='category rel_path language text reason is_short'
save('synthesis_manifest_viewpoints.tsv','category rel_path language text needs_review',optional)
audit=[]
for v in voices:
    jobs=[]
    for path,text in sorted(targets.items()):
        exists=v+'/'+path in clips
        if path.startswith('stations_base/'):
            reason='旧合成去后缀' if v+'/'+path.replace('stations_base','stations_zh') in clips else '缺纯站名'
        elif 'door_off_' in path: reason='整句重合成'
        elif exists: reason='保留录音'
        else: reason='缺失'
        audit.append([v,path,clips.get(v+'/'+path,text),reason])
        if reason!='保留录音':
            jobs.append([path.split('/')[-2],path,'ZH',text,reason,int(path.startswith('parts/route_tokens/') and Path(path).stem in route_numbers.SHORT)])
    jobs.sort(key=lambda x: (not ('door_off_' in x[1] or '/tickets/' in x[1]),x[1]))
    print(v,len(jobs),Counter(x[0] for x in jobs))
    save(f'synthesis_manifest_{v}.tsv',header,jobs)
    audit.append([v,'chime.wav',clips[v+'/chime.wav'],'保留提示音'])
for k,t in clips.items():
    if k.startswith('bj-en/'): audit.append(['shared',k,t,'保留共用英语'])
save('comparison.tsv','speaker rel_path text decision',audit)
(root/'dist').mkdir(exist_ok=True)
with zipfile.ZipFile(root/'dist/Colab-Drive.zip','w',zipfile.ZIP_STORED) as z:
    for path in [*out.glob('*.tsv'),*(old/'work'/f'dataset_{v}.zip' for v in voices)]:
        z.write(path,path.name)
