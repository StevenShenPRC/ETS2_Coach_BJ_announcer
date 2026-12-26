"""Build the offline setup from the x64 binaries."""
from pathlib import Path
import json, os, subprocess, sys, zipfile
import catalog, spf, voicepack

root = Path(__file__).resolve().parent
out = root / 'out'
dist = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else root / 'dist'
out.mkdir(exist_ok=True)
dist.mkdir(exist_ok=True)
binary = Path(sys.argv[1]) if len(sys.argv)>1 else out / 'Release'
table = root / 'station-map-ets2-1.62.tsv'
entries = {tuple(line.split()) for line in table.read_text('utf8').splitlines()}
for row in json.loads((root/'ETS2-1.62.3-stop-map.json').read_text('utf8'))['rows']:
    if tuple(str(row[k]) for k in ('stop_class','sdk_id','x','z')) not in entries:
        raise ValueError(row)
csc = Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
import re
ref = os.environ.get('GITHUB_REF','')
tag = ref.removeprefix('refs/tags/release-v')
version = tag if ref.startswith('refs/tags/release-v') else (root/'VERSION').read_text().strip()
if not re.fullmatch(r'(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)(?:-(?:alpha|beta|rc)(?:\.?\d+)?)?',version):
    raise ValueError(version)
filename = 'BeijingBus-Setup-v'+version+'.exe'
spf_version = spf.target(version)['targetSdk'].removeprefix('v')
info = out/'BuildInfo.cs'
info.write_text(f'using System.Reflection;\n[assembly: AssemblyInformationalVersion("{version}")]\nstatic class BuildInfo {{ public const string Version="{version}"; public const string SpfVersion="{spf_version}"; }}\n')
updater=out/'BeijingBus-Update.exe'
subprocess.run([csc,'/nologo','/codepage:65001','/target:winexe','/platform:x64','/r:System.Web.Extensions.dll',
                f'/out:{updater}',info,root/'Update.cs'],check=True)
subprocess.run([updater,'--self-test'],check=True,timeout=15)
settings = out/'BeijingBus-Settings.exe'
sdk = Path(os.environ.get('NUGET_PACKAGES',Path.home()/'.nuget/packages'))/'microsoft.web.webview2/1.0.2903.40'
refs = [sdk/'lib/net462'/f'Microsoft.Web.WebView2.{part}.dll' for part in ('Core','WinForms')]
import shutil
for dll in [*refs,sdk/'runtimes/win-x64/native/WebView2Loader.dll']:
    shutil.copy2(dll,out/dll.name)
subprocess.run([csc,'/nologo','/codepage:65001','/target:winexe','/platform:x64',*[f'/r:{dll}' for dll in refs],
                '/r:System.Web.Extensions.dll','/r:System.IO.Compression.dll',f'/out:{settings}',info,root/'Settings.cs',root/'SettingsStore.cs'],check=True)
subprocess.run([settings,'--self-test'],check=True,timeout=60,cwd=out)
bridge = out/'SettingsBridgeTest.exe'
subprocess.run([csc,'/nologo','/codepage:65001','/platform:x64','/r:System.Web.Extensions.dll',
                f'/out:{bridge}',root/'SettingsStore.cs',root/'tests/SettingsBridgeTest.cs'],check=True)
subprocess.run([bridge,(binary/'settings_host.exe').resolve()],check=True,timeout=45)
maintenance = out/'BeijingBus-Maintenance.exe'
setup_flags = [csc,'/nologo','/codepage:65001','/target:winexe','/platform:x64','/optimize+',
               '/r:System.IO.Compression.dll','/r:System.Web.Extensions.dll']
subprocess.run([*setup_flags, f'/out:{maintenance}', info, root/'Setup.cs'],check=True)
framework = spf.payload(version)
entries = catalog.build()
voices = catalog.voices()
for voice in voices:
    voicepack.build(voice, entries)
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    audio = Path(tmp)/'audio'
    audio.mkdir()
    for voice in voices:
        shutil.copy2(voicepack.OUTPUT/(voice['id']+'.bjvoice.zip'), audio)
    shutil.copy2(root/'audio/default.bjp', audio)
    (audio/'broken.bjvoice.zip').write_bytes(b'not a ZIP')
    subprocess.run([settings,'--test-voices',audio],check=True,timeout=30)
    subprocess.run([binary/'audio_host.exe','packs',root/'audio',audio],check=True,timeout=120)
payload = out / 'payload.zip'
with zipfile.ZipFile(payload,'w',zipfile.ZIP_DEFLATED) as z:
    for dll in [*refs,out/'WebView2Loader.dll']:
        z.write(dll,'data/'+dll.name)
    z.write(root.parent/'LICENSE','data/LICENSE')
    for name, blob in framework.items():
        z.writestr(name, blob)
    z.write(maintenance,'data/'+maintenance.name)
    z.write(out/'ui/settings.js','data/audio/settings.js')
    z.write(updater,'data/'+updater.name)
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
                 root/'../old/third_party/scs_sdk/sdk_license.txt', root/'../old/NOTICE-STATION-MAP.txt',
                 root/'../old/TRUCKDASH-LICENSE.txt',root/'../old/THIRD_PARTY_NOTICES.md']:
        if path.name == 'LICENSE' and 'scs-sdk-plugin' in path.parts:
            arc = 'data/RenCloud-LICENSE.txt'
        else:
            arc = 'data/' + path.name
        z.write(path, arc)
    for voice in voices:
        name = voice['id']+'.bjvoice.zip'
        z.write(voicepack.OUTPUT/name,'data/audio/'+name,zipfile.ZIP_STORED)
    for name in ('catalog.js','editor.html','editor.js','default.bjp'):
        z.write(root/'audio'/name,'data/audio/'+name)
exe = dist/filename
with zipfile.ZipFile(payload) as z:
    for name, blob in framework.items():
        if z.read(name) != blob:
            raise ValueError('Incorrect SPF payload: '+name)
subprocess.run([*setup_flags,f'/resource:{payload},payload',
                f'/out:{exe}',info,root/'Setup.cs'],check=True)
subprocess.run([exe,'--self-test'],check=True,timeout=600,cwd=out)
if os.environ.get('GITHUB_OUTPUT'):
    with open(os.environ['GITHUB_OUTPUT'],'a',encoding='utf8') as output:
        print('filename='+filename,file=output)
import hashlib
(dist/'SHA256SUMS.txt').write_text(''.join(
    hashlib.sha256(file.read_bytes()).hexdigest()+'  '+file.name+'\n'
    for file in (exe,dist/'BeijingBus.scs') if file.is_file()),encoding='ascii')
