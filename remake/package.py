"""Build the mod-manager notice and offline setup from the x64 binaries."""
from pathlib import Path
import json, os, subprocess, sys, zipfile, hashlib, wave

root = Path(__file__).resolve().parent
out = root / 'out'
dist = root / 'dist'
out.mkdir(exist_ok=True)
dist.mkdir(exist_ok=True)
url = "https://github.com/StevenShenPRC/ETS2_Coach_BJ_announcer/releases/latest"
version = os.getenv("GITHUB_REF_NAME", "local")
if not version.startswith("remake-v"):
    version = "dev"
notice = dist / 'BeijingBus.scs'
with zipfile.ZipFile(notice, 'w', zipfile.ZIP_STORED) as z:
    z.writestr('manifest.sii', '''SiiNunit
{
mod_package : .package_name {
    package_version: "%s"
    display_name: "北京公交报站 | 请查看详情下载 EXE"
    author: "StevenShenPRC"
    category[]: "other"
    description_file: "description.txt"
}
}
''' % version)
    z.writestr('description.txt', f"""北京公交报站 · Windows x64
本包仅提供安装指引。请在浏览器中打开
{url}

下载 BeijingBus-Setup.exe，完全退出游戏后运行。
确认 ETS2 根目录，安装报站与遥测 DLL。重新启动游戏并允许 SDK 插件。
客运合同中使用小键盘 1 欢迎、2 下一站、3 到站、5 终点。
已安装用户无需重复安装。可停用此提示包。
""")
binary = Path(sys.argv[1]) if len(sys.argv)>1 else out / 'Release'
table = root / 'station-map-ets2-1.62.tsv'
entries = {tuple(line.split()) for line in table.read_text('utf8').splitlines()}
for row in json.loads((root/'ETS2-1.62.3-stop-map.json').read_text('utf8'))['rows']:
    if tuple(str(row[k]) for k in ('stop_class','sdk_id','x','z')) not in entries:
        raise ValueError(row)
payload = out / 'payload.zip'
with zipfile.ZipFile(payload,'w',zipfile.ZIP_DEFLATED) as z:
    for name in ['CoachAnnouncer.dll','scs-telemetry.dll']:
        z.write(binary/name, 'plugins/'+name)
    for path in [table,root/'settings.ini',root/'vehicle-doors.tsv',root/'vendor/LICENSE',
                 root/'../old/third_party/scs_sdk/sdk_license.txt', root/'../old/NOTICE-STATION-MAP.txt',
                 root/'../old/TRUCKDASH-LICENSE.txt',root/'../old/THIRD_PARTY_NOTICES.md']:
        z.write(path,'data/'+('RenCloud-LICENSE.txt' if path.name=='LICENSE' else path.name))
    for pack in ['xiaolijun','xiaoyuan']:
        for path in sorted((root/'audio'/pack).rglob('*.wav')):
            with wave.open(str(path)) as w:
                if w.getparams()[:3] != (1,2,22050) or not w.getnframes():
                    raise ValueError(path)
            z.write(path,'data/'+path.relative_to(root).as_posix())
exe = dist/'BeijingBus-Setup.exe'
csc = Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run([csc,'/nologo','/target:winexe','/platform:x64','/optimize+',
                '/r:System.IO.Compression.dll',f'/resource:{payload},payload',
                f'/out:{exe}',root/'Setup.cs'],check=True)
subprocess.run([exe,'--self-test'],check=True,timeout=120)
(dist/'SHA256SUMS.txt').write_text(''.join(
    hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.name+'\n' for p in [exe,notice]),'ascii')
