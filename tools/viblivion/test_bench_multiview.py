import unittest
import tempfile
from unittest.mock import patch

from multiview_report import trace, summary, verify
from multiview_overlay import publish
from paired_run import native_run
from bench_frames import ROW
from pathlib import Path


class Multiview(unittest.TestCase):
    def test_incomplete_pairs(self):
        rows = [(i,42,10,140) for i in range(10)]
        self.assertEqual(summary(rows,1,7,6)['remaining'],98)
        with self.assertRaises(ValueError):
            summary(rows,1,7,18)
        rows[3]=(3,0,140,140)
        with self.assertRaises(ValueError):
            summary(rows,1,7,6)

    def test_count_conservation(self):
        with patch('multiview_report.CAPACITY', 3), patch.object(Path, 'read_bytes') as data:
            start = ROW.pack(0,2,0,0)+ROW.pack(13,2,11,15)
            for row in ((17,2,11,14),(12,1,1,4),(22,-1,0,4)):
                data.return_value = start + ROW.pack(*row)
                with self.assertRaises(ValueError):
                    trace(Path('.'))
            data.return_value = start + ROW.pack(17,2,11,15)
            self.assertEqual(len(trace(Path('.'))),2)

    def test_proof(self):
        rows = [f'MvRepeat layer={eye} exact=1\n'
                f'MvProof time={t}.0 layer={eye} pixels=13625536 pairs=508 hdr=0 z=0 stencil=0 changed=0 delta=0'
                for t in (22,27,56,60) for eye in (0,1)]
        text = '\n'.join(rows)
        self.assertEqual(verify(text,0),8)
        for keyword in ('hdr','z','stencil','changed','delta','layer'):
            with self.assertRaises(ValueError):
                verify(text.replace(keyword+'=0',keyword+'=1',1),0)
        for bad in ('\n'.join(rows[1:]),text.replace('pairs=508','pairs=0'),text.replace('pixels=1','pixels=2'),
                    text.replace('exact=1','exact=0',1),text.split('\n',1)[1],text+'\nMvRepeat layer=1 exact=1'):
            with self.assertRaises(ValueError):
                verify(bad,0)

    def test_diagnostic_exclusions(self):
        for variant in ('mv','pre-mv','pre-mv-core','mv-sync','mv-core','mv-proof'):
            with self.assertRaises(ValueError):
                native_run('unused',False,variant)
            with self.assertRaises(ValueError):
                native_run('unused',True,variant,gpu_profile=True)

    def test_guard_private_edits(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'custom.inc'
            manifest = path.with_suffix('.json')
            publish({path:'first'},manifest)
            publish({path:'second'},manifest)
            self.assertEqual(path.read_text(),'second')
            path.write_text('local edit')
            other = path.with_suffix('.other')
            with self.assertRaisesRegex(ValueError,'outside the adapter'):
                publish({other:'new',path:'third'},manifest)
            self.assertEqual(path.read_text(),'local edit')
            self.assertFalse(other.exists())
            other.symlink_to(path)
            with self.assertRaisesRegex(ValueError,'link'):
                publish({other:'link'},manifest)
