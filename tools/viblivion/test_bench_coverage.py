"""Coverage counts isolate the final alpha test without changing depth."""
import unittest
from coverage_report import triplets, records, totals, ROW, CAPACITY, validate_samples
from paired_plan import preset
from vegetation_checks import coverage_ini


def row(mode, passed, calls, state=0x535, serial=1):
    return 17, 26, passed, calls, 405, serial, mode, state, 10, 4, -2, int(mode != 1)


class Coverage(unittest.TestCase):
    def test_isolation(self):
        meta = dict(engine='native', profile=True, options='RenderThread=1')
        for vr in (True,False):
            ini = preset(b'', True, vr, profile=True)
            out = coverage_ini(ini, meta)
            self.assertEqual(out.replace(b'bBenchAlphaCoverage=1\r\n', b''), ini)
        for override in (dict(engine='classic'), dict(profile=False), dict(fragment_probe=True),
                         dict(shader_pairs=1), dict(early='early'), dict(fog='fog'), dict(alpha='alpha')):
            with self.assertRaises(ValueError):
                coverage_ini(b'',meta | override)

    def test_pairing(self):
        rows = [row(1,100,150),row(2,0,0),row(0,8,121)]
        rows += [row(mode,0,0,0x73d,2) for mode in (0,1,2)]
        data = bytearray(CAPACITY*ROW.size)
        ROW.pack_into(data,0,len(rows),*([0]*11))
        for i, record in enumerate(reversed(rows),1):
            ROW.pack_into(data,i*ROW.size,*record)
        groups = list(triplets(records(data)))
        self.assertIn((17,405,1,0,0,0,0),groups)
        self.assertEqual(totals([r[3:] for r in groups]), [2,1,8,100,92.0,121,150])
        self.assertEqual(totals([[0,0,0,0]])[4],'')
        for short in (data[:-1],bytes(len(data))):
            with self.assertRaises(ValueError):
                records(short)

    def test_empty_denominator(self):
        occluded = [[0,0,200,0]]
        validate_samples('market',occluded)
        self.assertEqual(totals(occluded),[1,0,0,0,'',200,0])
        for name, selection in [('market',[]),('road',occluded)]:
            with self.assertRaises(ValueError):
                validate_samples(name,selection)

    def test_refusals(self):
        a,b,c = row(0,7,10), row(1,12,16), row(2,0,0)
        for broken in ([],[a,b],[a,b,c,a],[a,b,row(2,1,0)],[a,b,row(2,0,1)],[a,row(1,6,9),c],
                       [a,b,row(2,0,0,0x53d)],[a,b,row(2,0,0,0x5b5)],[a,(*b[:-1],1),c],
                       [a,b,(16,*c[1:])],[a,b,(*c[:8],11,*c[9:])],[row(i,0,0,serial=2) for i in range(3)]):
            with self.assertRaises(ValueError):
                list(triplets(broken))
