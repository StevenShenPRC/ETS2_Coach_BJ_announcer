"""Resolve and verify the two official SPF archives before CMake configuration."""
import hashlib
import io
import json
import os
from pathlib import Path, PureWindowsPath
import re
from urllib.request import Request, urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
REPO = 'TrackAndTruckDevs/SPF-Framework'
HEADERS = {'SPF_' + s + '.h' for s in ('Config_API', 'KeyBinds_API', 'Localization_API',
                                       'Manifest_API', 'Plugin', 'UI_API')}
DLL = 'spf-framework.dll'


def target(version):
    match = re.fullmatch(r'v?(\d+\.\d+\.\d+)(?:-(?:alpha|beta|rc)(?:\.?\d+)?)?', version)
    versions = json.loads((ROOT/'sdk-versions.json').read_text('utf8'))
    if not match or match[1] not in versions:
        raise ValueError(f'No SPF mapping for {version}')
    row = versions[match[1]]
    if not re.fullmatch(r'v\d+\.\d+\.\d+', row['targetSdk']):
        raise ValueError('Invalid SPF tag')
    return row


def download(url):
    with urlopen(Request(url, headers={'User-Agent': 'BeijingBus-build'}), timeout=60) as response:
        return response.read()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def unpack(blob, digest, sdk):
    if digest != 'sha256:' + sha(blob):
        raise ValueError('Missing or incorrect GitHub asset SHA256')
    files, seen = {}, set()
    with ZipFile(io.BytesIO(blob)) as archive:
        for item in archive.infolist():
            if item.is_dir():
                continue
            path = PureWindowsPath(item.filename)
            if path.anchor or '..' in path.parts or any(
                    ':' in part or part.endswith((' ', '.')) for part in path.parts):
                raise ValueError(item.filename)
            if sdk:
                if path.suffix.lower() not in ('.h', '.hpp', '.inl'):
                    continue
                key = path.name
            elif 'spfAssets' in path.parts:
                key = '/'.join(path.parts[path.parts.index('spfAssets'):])
            elif path.name == DLL:
                key = DLL
            else:
                continue
            if key.casefold() in seen:
                raise ValueError('Duplicate SPF entry ' + key)
            seen.add(key.casefold())
            files[key] = archive.read(item)
    if sdk:
        missing = HEADERS.difference(files)
        if missing:
            raise ValueError(f'Missing SDK headers: {sorted(missing)}')
    else:
        langs = [k for k in files if k.startswith('spfAssets/localization/') and k.endswith('.json')]
        if DLL not in files or 'spfAssets/localization/en.json' not in langs or len(langs) < 2:
            raise ValueError('Incomplete SPF runtime or localization')
        for k in langs:
            json.loads(files[k].decode('utf-8-sig'))
    return files


def prepare(version, fetch=download):
    row = target(version)
    tag = row['targetSdk']
    content, archives = {}, {}
    for stem, folder in [('SPF_API', 'include'), ('spf-framework', 'runtime')]:
        name = f'{stem}_{tag}.zip'
        url = f'https://github.com/{REPO}/releases/download/{tag}/{name}'
        digest = 'sha256:' + row['archives'][stem]
        entries = unpack(fetch(url), digest, folder == 'include')
        archives[name] = {'url': url, 'digest': digest}
        content.update({folder+'/'+k: v for k, v in entries.items()})
    if sha(content['runtime/'+DLL]) != row['dllSha256']:
        raise ValueError('SPF DLL differs from published SHA256')
    license_data = (ROOT.parent/'old/third_party/spf/LICENSE').read_bytes()
    if b'Apache License' not in license_data or b'Version 2.0' not in license_data:
        raise ValueError('Review changed SPF license')
    content['LICENSE'] = license_data
    dest = ROOT/'out/spf'/tag
    manifest = {'targetSdk': tag, 'archives': archives, 'files': {k:sha(v) for k,v in content.items()}}
    for name, data in content.items():
        path = dest/name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
    (dest/'manifest.json').write_text(json.dumps(manifest, indent=2), 'utf8')
    print(tag, archives, len(content), 'verified files')


def payload(version):
    row = target(version)
    folder = ROOT/'out/spf'/row['targetSdk']
    data = (folder/'manifest.json').read_bytes()
    manifest = json.loads(data)
    if manifest['targetSdk'] != row['targetSdk'] or manifest['files']['runtime/'+DLL] != row['dllSha256']:
        raise ValueError('Stale SPF preparation')
    result = {'data/SPF-manifest.json': data}
    for key, digest in manifest['files'].items():
        blob = (folder/key).read_bytes()
        if sha(blob) != digest:
            raise ValueError('Changed SPF file: '+key)
        if key.startswith('runtime/'):
            result['plugins/'+key[8:]] = blob
        elif key == 'LICENSE':
            result['data/SPF-LICENSE.txt'] = blob
    return result


if __name__ == '__main__':
    ref = os.environ.get('GITHUB_REF', '')
    cache = os.environ.get('SPF_ARCHIVES')
    def source(url):
        return (Path(cache)/url.split('/')[-1]).read_bytes() if cache else download(url)
    prepare(ref.removeprefix('refs/tags/release-') if ref.startswith('refs/tags/release-') else (ROOT/'VERSION').read_text().strip(), source)
