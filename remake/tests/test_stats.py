import gzip
import json
import os
from unittest.mock import patch
import sys
import tempfile
import unittest
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'docs-web'))
from stats import collect, merge


class StatsTest(unittest.TestCase):
    def test_rotation_and_merge(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            log, state, cn, metadata = (root / name for name in
                                        ('access.log', 'state.json', 'cn.json', 'metadata.json'))
            day = date(2026, 1, 3)
            prefix = '2026-01-01T16:10:00+00:00 GET /ETS2-BJ/'
            asset = prefix + 'BeijingBus-Setup-latest-v1.0.0.exe '
            with gzip.open(root / 'access.log.2.gz', 'wt') as f:
                f.write(prefix + ' 304 0 -\n' + asset + '200 10 10\n')
            (root / 'access.log.1').write_text(asset + '200 8 10\n' + asset + '206 5 5\n')
            log.write_text(asset.replace('latest-v1.0.0', 'preview-v2.0.0-beta.1') + '200 10 10\n'
                           + prefix + 'metadata.json 200 8 8\n'
                           + '2026-01-03T00:01:00+08:00 GET /ETS2-BJ/ 200 1 1\n')
            for _ in range(2):
                collect(log, state, cn, day)
                self.assertEqual(json.loads(cn.read_text()), dict(start='2026-01-02',
                    through='2026-01-02', views=1, stable=1, preview=1, ranges=1))
            (root / 'jp.json').write_bytes(cn.read_bytes())
            original = json.loads((Path(__file__).resolve().parents[2]/'docs-web/metadata.json').read_text())
            original.pop('stats', None)
            metadata.write_text(json.dumps(original))
            (root / 'github.json').write_text(json.dumps([[dict(draft=False, assets=[
                dict(name='BeijingBus-Setup-v1.0.0.exe', download_count=7),
                dict(name='other.zip', download_count=99)])]]))
            with patch.dict(os.environ, {'GITHUB_STEP_SUMMARY': str(root/'first.md')}):
                merge(metadata, root, day)
            (root / 'jp.json').unlink()
            collect(log, state, cn, date(2026, 1, 4))
            summary = root / 'summary.md'
            with patch.dict(os.environ, {'GITHUB_STEP_SUMMARY': str(summary)}):
                merge(metadata, root, date(2026, 1, 4))
            self.assertIn('东京 | 2026-01-02 | 2026-01-02 | 沿用上次数据', summary.read_text('utf8'))
            data = json.loads(metadata.read_text())
            stats = data.pop('stats')
            self.assertEqual(data, original)
            self.assertEqual(stats['github'], 7)
            self.assertEqual(stats['cn']['views'], 2)
            self.assertEqual(stats['jp']['views'], 1)
            self.assertEqual(stats['jp']['through'], '2026-01-02')


if __name__ == '__main__':
    unittest.main()
