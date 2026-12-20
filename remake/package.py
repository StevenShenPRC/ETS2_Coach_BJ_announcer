"""Build the offline setup from the x64 binaries."""
from pathlib import Path
import json, os, subprocess, sys, zipfile
import catalog

root = Path(__file__).resolve().parent
out = root / 'out'
dist = root / 'dist'
out.mkdir(exist_ok=True)
dist.mkdir(exist_ok=True)
binary = Path(sys.argv[1]) if len(sys.argv)>1 else out / 'Release'
table = root / 'station-map-ets2-1.62.tsv'
entries = {tuple(line.split()) for line in table.read_text('utf8').splitlines()}
for row in json.loads((root/'ETS2-1.62.3-stop-map.json').read_text('utf8'))['rows']:
    if tuple(str(row[k]) for k in ('stop_class','sdk_id','x','z')) not in entries:
        raise ValueError(row)
csc = Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
settings = out/'BeijingBus-Settings.exe'
subprocess.run([csc,'/nologo','/target:winexe','/platform:x64',f'/out:{settings}',root/'Settings.cs'],check=True)
payload = out / 'payload.zip'
with zipfile.ZipFile(payload,'w',zipfile.ZIP_DEFLATED) as z:
    z.write(settings,'data/'+settings.name)
    for name in ['CoachAnnouncer.dll','scs-telemetry.dll']:
        z.write(binary/name, 'plugins/'+name)
    z.write(binary/'CoachAnnouncerPanel.dll',
            'plugins/spfPlugins/CoachAnnouncerPanel/CoachAnnouncerPanel.dll')
    for lang in ('en.json','zh.json'):
        z.write(root/'panel/localization'/lang,
                'plugins/spfPlugins/CoachAnnouncerPanel/localization/'+lang)
    for path in [table,root/'settings.ini',root/'vehicle-doors.tsv',
                 root/'vendor/scs-sdk-plugin/LICENSE',
                 root/'../old/third_party/spf/LICENSE',
                 root/'../old/third_party/scs_sdk/sdk_license.txt', root/'../old/NOTICE-STATION-MAP.txt',
                 root/'../old/TRUCKDASH-LICENSE.txt',root/'../old/THIRD_PARTY_NOTICES.md']:
        if path.name == 'LICENSE' and 'scs-sdk-plugin' in path.parts:
            arc = 'data/RenCloud-LICENSE.txt'
        elif path.name == 'LICENSE' and 'spf' in path.parts:
            arc = 'data/SPF-LICENSE.txt'
        else:
            arc = 'data/' + path.name
        z.write(path, arc)
    for key, _, _ in catalog.build():
        z.write(root/'audio'/(key+'.wav'),'data/audio/'+key+'.wav')
    for name in ('catalog.js','editor.html','editor.js','default.bjp'):
        z.write(root/'audio'/name,'data/audio/'+name)
exe = dist/'BeijingBus-Setup.exe'
csc = Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run([csc,'/nologo','/target:winexe','/platform:x64','/optimize+',
                '/r:System.IO.Compression.dll',f'/resource:{payload},payload',
                f'/out:{exe}',root/'Setup.cs'],check=True)
subprocess.run([exe,'--self-test'],check=True,timeout=120,cwd=out)
