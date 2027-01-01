from dataclasses import replace
import unittest

from fixed_report import commands
from selector_run import includes_third, isolate, selection
from test_bench_survey import draw


class Selector(unittest.TestCase):
    def test_bounds(self):
        for size,step in ((6840,10),(9120,20)):
            for start,count,inside in ((0,2,False),(0,3,True),(1,1,False),(1,2,True),
                                       (2,1,True),(3,225,False)):
                d=replace(draw(),n=size,start=3*start*step,count=count*step)
                self.assertEqual(includes_third(d),inside)
                if inside:
                    self.assertEqual(isolate(d,2).count,step)
                else:
                    with self.assertRaises(ValueError):
                        isolate(d,2)

    def test_relocation(self):
        a=draw()
        d=replace(a,vs=a.vs[:352]+bytes(range(16))+a.vs[368:])
        self.assertEqual(isolate(d,2).vs,d.vs)
        third=isolate(d,3)
        self.assertEqual(third.vs[:368],d.vs[:368])
        self.assertEqual(third.vs[368:384],d.vs[352:368])
        self.assertEqual(third.vs[384:],d.vs[384:])
        self.assertEqual(third.start,90)
        group=dict(mono=[d,replace(a,count=10,start=90)])
        data=selection(False,group,group)
        items,groups=commands(data)
        self.assertEqual([x[0][7] for x in items.values()],[60,90,60,90])
        self.assertEqual(groups,{0:{1,2},1:{3,4}})
        for slot in (1,4):
            with self.assertRaises(ValueError):
                isolate(d,slot)
