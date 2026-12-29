#!/usr/bin/env bash
# Run from cron, outside the public document root. Requires bash, curl, flock and python3.
set -euo pipefail
umask 022
dest="${ETS2_DEST:-/var/www/html/ETS2-BJ}"
repo=StevenShenPRC/ETS2_Coach_BJ_announcer
raw="https://raw.githubusercontent.com/$repo/remake/docs-web"
[[ "$dest" == /* && "$dest" != / ]] || exit 2
mkdir -p "$dest"
cd "$dest"
exec 9>.sync.lock
flock -n 9 || exit 0
tmp=$(mktemp -d .sync.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
fetch() {
  curl -fsSL --proto '=https' --proto-redir '=https' --connect-timeout 20 \
    --max-time 1200 --retry 3 --retry-delay 5 -o "$2" "$1"
}
# All CSS, artwork and JavaScript are inline, so a single rename deploys the site.
web=0
if fetch "$raw/index.html" "$tmp/index.html" && grep -q 'id="bj-download"' "$tmp/index.html"; then
  mv -f "$tmp/index.html" index.html
else
  echo "网页同步失败，保留原页面" >&2
  web=1
fi
fetch "$raw/metadata.json" "$tmp/metadata.json"
python3 - "$tmp/metadata.json" "$repo" >"$tmp/fields" <<'PY'
import json, sys, re, pathlib
def version(s):
    if not re.fullmatch(r'(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}',s):
        raise ValueError('invalid stable version')
    return tuple(map(int,s.split('.')))
data=json.load(open(sys.argv[1]))
v=data['version']
new=version(v)
old=pathlib.Path('metadata.json')
if old.exists() and version(json.loads(old.read_text())['version'])>new:
    raise ValueError('refusing downgrade')
name='BeijingBus-Setup-v'+v+'.exe'
local_name='BeijingBus-Setup-latest-v'+v+'.exe'
url='https://github.com/'+sys.argv[2]+'/releases/download/release-v'+v+'/'+name
if data['filename']!=name or data['url']!=url or not re.fullmatch('[a-f0-9]{64}',data['sha256']):
    raise ValueError('invalid asset')
if type(data['size']) is not int or not 0<data['size']<1073741824:
    raise ValueError('invalid size')
print(local_name,url,data['size'],data['sha256'])
PY
read -r file url size hash <"$tmp/fields"
verify() {
  [[ -f "$1" && $(stat -c %s "$1") == "$size" ]] &&
    printf '%s  %s\n' "$hash" "$1" | sha256sum -c --status -
}
install_asset() {
  if ! verify "$file"; then
    fetch "$url" "$tmp/$file"
    verify "$tmp/$file" || { echo '安装包校验失败，保留当前版本' >&2; exit 1; }
    mv -f "$tmp/$file" "$file"
  fi
}
install_asset
mv -f "$tmp/metadata.json" metadata.json
for old in BeijingBus-Setup-latest-v*.exe; do
  if [[ "$old" != "$file" && "$old" =~ ^BeijingBus-Setup-latest-v[0-9]+\.[0-9]+\.[0-9]+\.exe$ ]]; then
    rm -f -- "$old"
  fi
done
page=1
while :; do
  fetch "https://api.github.com/repos/$repo/releases?per_page=100&page=$page" "$tmp/releases-$page"
  count=$(python3 -c 'import json,sys; a=json.load(open(sys.argv[1])); isinstance(a,list) or sys.exit(1); print(len(a))' "$tmp/releases-$page")
  (( count == 100 )) || break
  (( ++page ))
done
python3 - "$repo" "$tmp" >"$tmp/fields" <<'PY'
import json, pathlib, re, sys
repo, folder = sys.argv[1], pathlib.Path(sys.argv[2])
base = tuple(map(int,json.load(open('metadata.json'))['version'].split('.')))
candidates = []
for path in folder.glob('releases-*'):
    for release in json.loads(path.read_text()):
        if release['draft'] or not release['prerelease']:
            continue
        m = re.fullmatch(r'release-v([0-9]+\.[0-9]+\.[0-9]+)-(alpha|beta|rc)(?:\.?([0-9]+))?', release['tag_name'])
        if not m:
            continue
        core = tuple(map(int, m[1].split('.')))
        if core <= base:
            continue
        v = m[0][9:]
        for asset in release['assets']:
            if asset['name'] == f'BeijingBus-Setup-v{v}.exe' and asset['state'] == 'uploaded':
                key = (core, m[2], int(m[3] or 0), release['published_at'])
                candidates.append((key, v, asset))
if not candidates:
    print('none')
else:
    _, v, asset = max(candidates, key=lambda item: item[0])
    name, size = asset['name'], asset['size']
    url = f'https://github.com/{repo}/releases/download/release-v{v}/{name}'
    digest = re.fullmatch('sha256:([a-f0-9]{64})', asset.get('digest') or '')
    if not digest or asset['browser_download_url'] != url or type(size) is not int or not 0 < size < 1073741824:
        raise ValueError('invalid preview installer or missing SHA-256')
    data = dict(version=v, filename=name, size=size, url=url, sha256=digest[1])
    (folder/'prerelease.json').write_text(json.dumps(data))
    print('BeijingBus-Setup-preview-v'+v+'.exe', url, size, digest[1])
PY
read -r file url size hash <"$tmp/fields"
if [[ "$file" == none ]]; then
  rm -f -- prerelease.json
else
  install_asset
  mv -f "$tmp/prerelease.json" prerelease.json
fi
for old in BeijingBus-Setup-preview-v*.exe; do
  if [[ "$old" != "$file" && "$old" =~ ^BeijingBus-Setup-preview-v[0-9]+\.[0-9]+\.[0-9]+-(alpha|beta|rc)(\.?[0-9]+)?\.exe$ ]]; then
    rm -f -- "$old"
  fi
done
exit "$web"
