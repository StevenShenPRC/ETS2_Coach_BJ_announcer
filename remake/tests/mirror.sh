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
jq -n --arg url "$url" --arg name "$asset" --arg hash "$(sha256sum "$MOCK/$asset"|cut -d' ' -f1)" \
  '{version:"1.2.1",filename:$name,url:$url,sha256:$hash,size:6}' >"$MOCK/metadata.json"
touch "$ETS2_DEST/BeijingBus-Setup-latest-v1.2.0.exe" "$ETS2_DEST/keep.exe"
bash docs-web/sync.sh
cmp "$MOCK/$asset" "$ETS2_DEST/$mirror"
cmp docs-web/index.html "$ETS2_DEST/index.html"
test -f "$ETS2_DEST/keep.exe"
test ! -e "$ETS2_DEST/BeijingBus-Setup-latest-v1.2.0.exe"
cp "$MOCK/metadata.json" "$base/original"
sed -i 's/1\.2\.1/1.2.2/g' "$MOCK/metadata.json"
printf 'broken' >"$MOCK/BeijingBus-Setup-v1.2.2.exe"
echo '<!-- refresh -->' >>"$MOCK/index.html"
if bash docs-web/sync.sh; then exit 1; fi
cmp "$base/original" "$ETS2_DEST/metadata.json"
cmp "$MOCK/index.html" "$ETS2_DEST/index.html"
cmp "$MOCK/$asset" "$ETS2_DEST/$mirror"
