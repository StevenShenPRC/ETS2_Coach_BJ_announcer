#!/usr/bin/env bash
set -euo pipefail
bash -n docs-web/sync.sh
base=$(mktemp -d)
trap 'rm -rf -- "$base"' EXIT
export ETS2_DEST="$base/public" MOCK="$base/mock"
mkdir -p "$MOCK" "$ETS2_DEST"
cp docs-web/index.html "$MOCK/"
cat >"$base/curl" <<'EOF'
#!/usr/bin/env bash
set -eu
while [[ "$1" != "-o" ]]; do shift; done
cp "$MOCK/${3##*/}" "$2"
EOF
chmod +x "$base/curl"
export PATH="$base:$PATH"
asset=BeijingBus-Setup-v1.2.1.exe
mirror=BeijingBus-Setup-latest-v1.2.1.exe
printf 'MZmock' >"$MOCK/$asset"
url="https://github.com/StevenShenPRC/ETS2_Coach_BJ_announcer/releases/download/release-v1.2.1/$asset"
api="$MOCK/releases?per_page=100&page=1"
python3 - "$url" "$asset" "$api" <<'PY'
import hashlib,json,os,pathlib,sys
url,name,api=sys.argv[1:]
root=pathlib.Path(os.environ["MOCK"])
sha=hashlib.sha256(b'MZmock').hexdigest()
(root/'metadata.json').write_text(json.dumps(dict(version='1.2.1',filename=name,url=url,size=6,sha256=sha)))
rows=[]
for v in ['2.0.0-beta.10','2.0.0-beta2','1.2.1-rc1']:
    file=name.replace('1.2.1',v)
    (root/file).write_bytes(b'MZmock')
    asset=dict(name=file,state='uploaded',size=6,digest='sha256:'+sha,browser_download_url=url.replace('1.2.1',v))
    rows.append(dict(tag_name='release-v'+v,draft=False,prerelease=True,published_at='today',assets=[asset]))
pathlib.Path(api).write_text(json.dumps(rows))
PY
touch "$ETS2_DEST/BeijingBus-Setup-latest-v1.2.0.exe" "$ETS2_DEST/keep.exe"
bash docs-web/sync.sh
cmp "$MOCK/$asset" "$ETS2_DEST/$mirror"
cmp docs-web/index.html "$ETS2_DEST/index.html"
test -f "$ETS2_DEST/keep.exe"
test ! -e "$ETS2_DEST/BeijingBus-Setup-latest-v1.2.0.exe"
pre=BeijingBus-Setup-preview-v2.0.0-beta.10.exe
cmp "$MOCK/$asset" "$ETS2_DEST/$pre"
grep -Fq '2.0.0-beta.10' "$ETS2_DEST/prerelease.json"
sed -i 's/beta.10/rc1/g' "$api"
printf broken >"$MOCK/BeijingBus-Setup-v2.0.0-rc1.exe"
if bash docs-web/sync.sh; then exit 1; fi
grep -Fq '2.0.0-beta.10' "$ETS2_DEST/prerelease.json"
test -f "$ETS2_DEST/$pre"
echo '[]' >"$api"
bash docs-web/sync.sh
test ! -e "$ETS2_DEST/prerelease.json"
test ! -e "$ETS2_DEST/$pre"
cp "$MOCK/metadata.json" "$base/original"
sed -i 's/1\.2\.1/1.2.2/g' "$MOCK/metadata.json"
printf 'broken' >"$MOCK/BeijingBus-Setup-v1.2.2.exe"
echo '<!-- refresh -->' >>"$MOCK/index.html"
if bash docs-web/sync.sh; then exit 1; fi
cmp "$base/original" "$ETS2_DEST/metadata.json"
cmp "$MOCK/index.html" "$ETS2_DEST/index.html"
cmp "$MOCK/$asset" "$ETS2_DEST/$mirror"
