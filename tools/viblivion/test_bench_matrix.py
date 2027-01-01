import copy
import unittest

from trial_matrix import check


def cases():
    entries=[]
    for vr in (False,True):
        for opt in ('OBNG','RenderThread=1+presurvey','RenderThread=1','RenderThread=1+opaque'):
            start=2*len(entries)
            meta=dict.fromkeys(('kernel','cpu','files','runtime','shaders','glyphs','plan','paired_plan','runner'),'pinned')
            meta.update(vr=vr,engine='classic' if opt=='OBNG' else 'native',assets='base',
                        binary='saved' if 'presurvey' in opt else 'new',started=start,finished=start+1)
            entries.append((meta,dict(options=opt,positions=int(vr)+(opt=='OBNG'))))
    return entries


class Matrix(unittest.TestCase):
    def test_strict_controls(self):
        rows=cases()
        check(rows,'opaque')
        for bad in (rows[:-1],rows+[rows[0]],rows[:-1]+[rows[-2]]):
            with self.assertRaises(ValueError):
                check(bad,'opaque')
        for field in ('profile','pass_profile','validation','assets','binary','runtime','files','started'):
            bad=copy.deepcopy(rows)
            bad[2][0][field]=True
            with self.assertRaises(ValueError):
                check(bad,'opaque')
        for field in ('options','positions'):
            bad=copy.deepcopy(rows)
            bad[-1][1][field]='other'
            with self.assertRaises(ValueError):
                check(bad,'opaque')
        with self.assertRaises(ValueError):
            check(rows,'mask')
