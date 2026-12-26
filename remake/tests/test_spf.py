import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import spf


def archive(entries):
    buf = io.BytesIO()
    with ZipFile(buf, 'w') as z:
        for name, data in entries.items():
            z.writestr(name, data)
    return buf.getvalue()


class SPFTests(unittest.TestCase):
    def test_mapping(self):
        self.assertEqual(spf.target('v2.1.0-beta1')['targetSdk'], 'v1.2.9')
        for suffix in ('', '-alpha.1', '-beta.12', '-rc.1'):
            self.assertEqual(spf.target('v2.0.0'+suffix)['targetSdk'], 'v1.2.9')
        for v in ['2.0.1', '2.0.00', '2.0.0-invalid']:
            with self.assertRaises(ValueError):
                spf.target(v)

    def test_reject(self):
        with self.assertRaises(ValueError):
            spf.unpack(b'bad', 'wrong', True)
        for name in ('../bad.h', 'C:/bad.h', 'a.h', 'bad.h:foo'):
            blob = archive({**dict.fromkeys(spf.HEADERS, b'h'), name:b'x', 'folder/A.h':b'y'})
            with self.assertRaises(ValueError):
                spf.unpack(blob, 'sha256:'+spf.sha(blob), True)
        blob = archive({spf.DLL:b'x'})
        for sdk in (True, False):
            with self.assertRaises(ValueError):
                spf.unpack(blob, 'sha256:'+spf.sha(blob), sdk)

    def test_pipeline(self):
        tag = 'v1.2.9'
        files = {'pack/plugins/'+spf.DLL: b'dll', 'pack/plugins/spfAssets/fonts/font.ttf':b'font'}
        for lang in ('en','de','zh'):
            files['pack/plugins/spfAssets/localization/'+lang+'.json'] = b'{}'
        responses = {'spf-framework_'+tag+'.zip':archive(files),
                     'SPF_API_'+tag+'.zip':archive(dict.fromkeys(spf.HEADERS,b'header'))}
        def fetch(url):
            return responses[url.split('/')[-1]]
        with tempfile.TemporaryDirectory() as tmp, patch.object(spf,'ROOT',Path(tmp)/'remake'):
            license_file = Path(tmp)/'old/third_party/spf/LICENSE'
            license_file.parent.mkdir(parents=True)
            license_file.write_text('Apache License Version 2.0')
            spf.ROOT.mkdir()
            lock = spf.ROOT/'sdk-versions.json'
            row = dict(targetSdk=tag,dllSha256=spf.sha(b'dll'),
                       archives={k.split('_v')[0]:spf.sha(data) for k,data in responses.items()})
            lock.write_text(json.dumps({'2.0.0':row}))
            spf.prepare('2.0.0-beta.1',fetch)
            payload = spf.payload('2.0.0')
            for name, data in files.items():
                self.assertEqual(payload[name[5:]],data)
            (spf.ROOT/'out/spf'/tag/'runtime'/spf.DLL).write_bytes(b'bad')
            with self.assertRaises(ValueError):
                spf.payload('2.0.0')
            row['dllSha256'] = '0'*64
            lock.write_text(json.dumps({'2.0.0':row}))
            with self.assertRaises(ValueError):
                spf.prepare('2.0.0',fetch)


if __name__ == '__main__':
    unittest.main()
