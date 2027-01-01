"""Require active, isolated tile receipts and reject corrupt references."""
import unittest
from paired_run import diagnostic_mode
from tile_checks import draws, receipts, summary, tile_ini
from tile_report import ROW, decode, timing_arm, check_matrix
from vegetation_report import variant

BASE = dict(engine='native',options='RenderThread=1',profile=False,tile='tile512')


class Tiles(unittest.TestCase):
    def test_isolation(self):
        for name in ('tile512','tile1024'):
            ini = tile_ini(b'[Display]\r\n',dict(BASE, tile=name+'-proof'))
            self.assertIn(b'bBenchEarlyProof=1',ini)
            self.assertIn(b'iBenchGrassTile='+name[4:].encode(),ini)
            diagnostic_mode(name,shader_pairs=1)
            for args in (dict(shader_pairs=1),dict(fragment_probe=True),dict(gpu_profile=True)):
                with self.assertRaises(ValueError):
                    diagnostic_mode(name+'-proof',**args)
        with self.assertRaises(ValueError):
            variant(BASE,False)
        with self.assertRaises(ValueError):
            diagnostic_mode('tile512',gpu_profile=True,shader_validation='core')
        for changes in (dict(engine='classic'),dict(profile=True,tile='tile1024-proof'),
                        dict(tile='tile300'),dict(wave='wave'),dict(coverage=True),dict(shader_pairs=2),
                        dict(shader_pairs=3,profile=True),dict(reference=True),dict(options='RenderThread=0')):
            with self.assertRaises(ValueError):
                tile_ini(b'',BASE | changes)

    def test_receipts(self):
        self.assertEqual(draws(4036,3376,512),56)
        self.assertEqual(draws(1280,800,1024),2)
        line = 'TileSummary split=14 extra=770\n'
        self.assertEqual(summary(line,False,56),(14,770))
        with self.assertRaises(ValueError):
            summary(line,False,16)
        for bad in (line+line, line+'TileBind', line+'AlphaProof', line.replace('770','1100')):
            with self.assertRaises(ValueError):
                summary(bad,False,56)
        pair = 'TileBind reference=1 eligible=1 draws=1\nTileBind reference=0 eligible=1 draws=56\n'
        receipts(pair,56,1)
        for bad in (pair+pair, pair.replace('56','1'), pair.replace('eligible=1','eligible=0'), pair+'TileBind'):
            with self.assertRaises(ValueError):
                receipts(bad,56,1)

    def test_trace(self):
        original = ROW.pack(3,30,3,1,0,0)
        tiled = ROW.pack(3,30,3,1,1,55)
        self.assertEqual(decode(original+tiled,1)[2][-1],55)
        for bad in (tiled+original,original[:-1],original+ROW.pack(3,30,1,2,2,55),
                    original+ROW.pack(3,30,3,1,1,64),original+ROW.pack(3,30,3,1,1,0)):
            with self.assertRaises(ValueError):
                decode(bad,1)

    def test_timing_controls(self):
        rows = []
        for vr in (False,True):
            for variant in (dict(engine='classic'),dict(binary='previous'),{},dict(tile='tile512'),dict(tile='tile512-proof')):
                meta = dict(vr=vr,binary='new',engine='native',options='RenderThread=1',profile=False) | variant
                arm = timing_arm(meta,'previous')
                item = dict(positions={'road':(2,3,int(vr))},options='RenderThread=1'+('+tile512' if arm=='candidate' else ''))
                rows.append((arm,meta,item))
        check_matrix(rows)
        for bad in (rows[1:], rows[:-1], rows+[rows[1]], rows[:3]+rows[4:]):
            with self.assertRaises(ValueError):
                check_matrix(bad)
        for i, field, value in ((3,'positions',{}),(2,'options','RenderThread=1+wave'),(9,'tile','tile1024-proof')):
            bad = [(a,dict(m),dict(r)) for a,m,r in rows]
            bad[i][1 if field == 'tile' else 2][field] = value
            with self.assertRaises(ValueError):
                check_matrix(bad)
        for change in (dict(profile=True),dict(tile='tile16'),dict(binary='previous'),dict(validation='sync')):
            with self.assertRaises(ValueError):
                timing_arm(dict(BASE,binary='new') | change,'previous')
