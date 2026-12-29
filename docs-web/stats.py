"""Build cumulative public counters from dedicated Nginx logs, then merge in CI."""
import argparse
import gzip
import json
import os
import re
from collections import Counter
from datetime import datetime, timedelta, timezone
from pathlib import Path

BJ = timezone(timedelta(hours=8))
KEYS = ('views', 'stable', 'preview', 'ranges')
INSTALLER = r'BeijingBus-Setup-v[0-9]+\.[0-9]+\.[0-9]+(?:-(?:alpha|beta|rc)(?:\.?[0-9]+)?)?\.exe'
MIRROR = re.compile(r'/ETS2-BJ/BeijingBus-Setup-(latest|preview)-v[0-9]+\.[0-9]+\.[0-9]+(?:-(?:alpha|beta|rc)(?:\.?[0-9]+)?)?\.exe')


def write(path, data):
    tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(data, indent=2) + '\n')
    tmp.replace(path)


def logs(path):
    files = [path] + sorted(p for p in path.parent.glob(path.name + '.*')
                            if re.fullmatch(r'\.\d+(?:\.gz)?', p.name[len(path.name):]))
    return {p: p.stat().st_ino for p in files}


def collect(log, state, output, today):
    records = json.loads(state.read_text()) if state.exists() else {}
    files = logs(log)
    # Replay complete days only. Retain twice the replay window in logrotate.
    start = today - timedelta(days=7)
    if records:
        last = datetime.fromisoformat(max(records)).date()
        start = min(start, last + timedelta(days=1))
    daily = {}
    earliest = today
    for path in files:
        with (gzip.open if path.suffix == '.gz' else open)(path, 'rt') as stream:
            for line in stream:
                if not line.endswith('\n'):
                    continue
                stamp, method, uri, status, sent, length = line.split()
                day = datetime.fromisoformat(stamp).astimezone(BJ).date()
                earliest = min(earliest, day)
                if not start <= day < today or method != 'GET':
                    continue
                counts = daily.setdefault(day.isoformat(), Counter())
                if uri in ('/ETS2-BJ/', '/ETS2-BJ/index.html') and status in ('200','304'):
                    counts['views'] += 1
                match = MIRROR.fullmatch(uri)
                if match and status == '206':
                    counts['ranges'] += 1
                if match and status == '200' and sent == length and int(sent) > 0:
                    counts['stable' if match[1] == 'latest' else 'preview'] += 1
    if files != logs(log):
        raise ValueError('rotation during scan, retry after logrotate')
    if records and last < today - timedelta(days=15) and earliest > start:
        raise ValueError('statistics gap: restore archived logs before proceeding')
    day = start if records else max(start, earliest)
    if records:
        day = max(day, datetime.fromisoformat(min(records)).date())
    while day < today:
        key = day.isoformat()
        row = daily.get(key, Counter())
        if any(row[k] < n for k,n in records.get(key, {}).items()):
            raise ValueError('incomplete log history for ' + key)
        records[key] = dict(row)
        day += timedelta(days=1)
    if not records:
        return
    write(state, records)
    totals = {k: sum(row.get(k, 0) for row in records.values()) for k in KEYS}
    write(output, dict(start=min(records), through=max(records), **totals))


def merge(metadata, folder, today):
    data = json.loads(metadata.read_text())
    stats = data.setdefault('stats', {})
    updated = set()
    for site in ('cn', 'jp'):
        path = folder / (site + '.json')
        if not path.exists():
            continue
        row = json.loads(path.read_text())
        old = stats.get(site, {})
        if not (isinstance(row, dict) and isinstance(row.get('start'), str)
                and isinstance(row.get('through'), str)
                and row['start'] <= row['through'] == (today - timedelta(days=1)).isoformat()
                and re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2}', row['start'])
                and all(type(row.get(k)) is int and old.get(k, 0) <= row[k] < 10**14 for k in KEYS)):
            print('::warning::Stale or decreasing counters for ' + site)
            continue
        updated.add(site)
        stats[site] = {k: row[k] for k in ('start','through',*KEYS)}
    pages = json.loads((folder/'github.json').read_text())
    stats['github'] = sum(a['download_count'] for page in pages for r in page
                          if not r['draft'] for a in r['assets'] if re.fullmatch(INSTALLER, a['name']))
    stats['asOf'] = today.isoformat()
    if len(json.dumps(data, indent=2)) >= 16384:
        raise ValueError('desktop manifest size limit')
    write(metadata, data)
    lines = ['### 镜像统计（北京时间）', '', '| 站点 | 起始日期 | 截止日期 | 状态 |',
             '| --- | --- | --- | --- |']
    for key, name in [('cn', '主站'), ('jp', '东京')]:
        row = stats.get(key, {})
        status = '已更新' if key in updated else ('沿用上次数据' if row else '暂无数据')
        lines.append(f"| {name} | {row.get('start', '—')} | {row.get('through', '—')} | {status} |")
    lines.extend(['', f"GitHub 下载量截至 {stats['asOf']}，共 {stats['github']} 次。"])
    summary = '\n'.join(lines)
    print(summary)
    if os.getenv('GITHUB_STEP_SUMMARY'):
        with open(os.environ['GITHUB_STEP_SUMMARY'], 'a', encoding='utf8') as stream:
            print(summary, file=stream)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest='command', required=True)
    local = commands.add_parser('collect')
    for arg in ('log','state','output'):
        local.add_argument(arg, type=Path)
    ci = commands.add_parser('merge')
    ci.add_argument('metadata', type=Path)
    ci.add_argument('folder', type=Path)
    args = vars(parser.parse_args())
    action = args.pop('command')
    (collect if action == 'collect' else merge)(**args, today=datetime.now(BJ).date())
