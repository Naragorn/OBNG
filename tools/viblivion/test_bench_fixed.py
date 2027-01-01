from dataclasses import replace
from struct import pack_into
import unittest

from fixed_run import serialize, projection
from fixed_report import commands, check_draw, rollup, validate_sources
from survey_records import decode
from test_bench_survey import draw, fixture


class Fixed(unittest.TestCase):
    def test_packet(self):
        a,b = draw(),draw(.05,.1)
        data = serialize(dict(mono=[a]),dict(mono=[b]),False)
        inputs, groups = commands(data)
        self.assertEqual(groups,{0:{1,2},1:{3,4}})
        self.assertEqual(inputs[2][1],projection(a,b)+a.ps)
        self.assertEqual(check_draw(a,inputs[1]),1)
        for bad in (replace(a,textures=(0,)*24+(12,)*8),replace(a,ready=False),replace(a,vb=1),replace(a,start=60),replace(a,vs=b.vs)):
            with self.assertRaises(ValueError):
                check_draw(bad,inputs[1])
        for bad in (data[:-1], data+b'X', data[8:]):
            with self.assertRaises(ValueError):
                commands(bad)
        with self.assertRaises(ValueError):
            serialize(dict(mono=[a]),dict(left=[b]),False)

    def test_controls(self):
        data=fixture()
        pack_into('<8I',data,256,100,30,0,0,1,1,2,30)
        self.assertEqual(decode(data,1,(1280,800),True).replay,2)
        with self.assertRaises(ValueError):
            decode(data,1,(1280,800))
        for index,value in ((2,1),(3,1),(6,0),(6,385),(7,31)):
            bad=bytearray(data)
            pack_into('<I',bad,256+index*4,value)
            with self.assertRaises(ValueError):
                decode(bad,1,(1280,800),True)

    def test_repeated_group(self):
        a=draw()
        data=serialize(dict(mono=[a]),dict(mono=[a]),False)
        rows=[replace(a,frame=i,replay=1+j+i%2*2) for i in range(4) for j in range(2)]
        def summarize(batch):
            return rollup('test',data,{},dict(road=(50,150)),batch)
        self.assertEqual(len(summarize(rows)),4)
        original = dict(classic=dict(mono=[a]),native=dict(mono=[a]))
        results = dict(classic=summarize(rows),native=summarize(rows))
        validate_sources(data,original,results)
        for engine in ('classic','native'):
            for bad in (replace(a,samples=(11,8,7,5)),replace(a,samples=(10,7,7,5)),replace(a,vb=1)):
                with self.assertRaises(ValueError):
                    validate_sources(data,{**original,engine:dict(mono=[bad])},results)
        for bad in (rows[:-1],rows[2:],rows+[rows[-1]],rows[:-1]+[replace(rows[-1],live=999,ready=False)],
                    rows[:-1]+[replace(rows[-1],samples=(101,8,7,5))]):
            with self.assertRaises(ValueError):
                summarize(bad)
