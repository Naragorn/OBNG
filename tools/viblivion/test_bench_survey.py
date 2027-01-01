from dataclasses import replace
from math import nan
from pathlib import Path
from struct import pack_into
import unittest

from paired_run import classic_args, diagnostic_mode
from survey_records import counters, decode, META, STRIDE
from survey_report import camera, views


def fixture(x=0.0,ax=0.0):
    data = bytearray(STRIDE)
    state = (1,1,4,1,5,10,1,1,5,6,1,7,0,0,0,0)
    META.pack_into(data,0,100,10,7,8,1280,800,6840,30,2270,52,4,405,*state,*([0]*32),10,8,7,5,1,1,0,4)
    pack_into('<16f',data,288+9*16,1,ax,0,-x,0,0,2,-6,0,1,0,-2,0,1,0,2)
    return data


def draw(x=0.0,ax=0.0):
    return decode(fixture(x,ax),1,(1280,800))


class Survey(unittest.TestCase):
    def test_draw(self):
        r=draw()
        self.assertEqual(len(r.instances()),227*16)
        self.assertEqual(camera(r),(0,-2,3,-1,1,-.5,.5,4))
        self.assertEqual(camera(draw(ax=.25))[:5],(.5,-2,3,-1.25,.75))
        for index,value in ((4,4036),(6,400),(7,31),(8,2280),(9,48),(10,5),(11,14),(24,1),(64,3),(65,2),(66,1),(67,6)):
            data=fixture()
            pack_into('<I',data,32+4*(index-4),value)
            with self.assertRaises(ValueError):
                decode(data,1,(1280,800))
        with self.assertRaises(ValueError):
            camera(draw(nan))

    def test_controls(self):
        counters((10,8,7,5),4)
        for group,live in (((10,8,7,4),2),((10,8,4,5),0),((10,8,7,5),6),((0xffffffff,0,0,0),0)):
            with self.assertRaises(ValueError):
                counters(group,live)

    def test_eyes(self):
        a,b=draw(-2),draw(2)
        self.assertEqual(list(views([a,a,b],True)),['left','right'])
        self.assertEqual(list(views([a],False)),['mono'])
        for group in ([a,b,a],[a],[b,a],[a,replace(a,frame=11)]):
            with self.assertRaises(ValueError):
                views(group,True)

    def test_classic_timestamps(self):
        for vr in (True,False):
            path = Path('slot')
            self.assertNotIn('--plugin-set',classic_args(path,vr))
            args = classic_args(path,vr,passes=True)
            self.assertIn('--exclusive',args)
            self.assertEqual(args.count('--plugin-set'),3)
            self.assertIn('OBNG.ini:Probe:GpuPassesEvery=5',args)
            for fixed in (True,False):
                with self.assertRaises(ValueError):
                    classic_args(path,vr,True,fixed,passes=True)

    def test_isolation(self):
        diagnostic_mode('grass-survey')
        for args in (dict(gpu_profile=True),dict(fragment_probe=True),dict(shader_pairs=1),dict(shader_validation='sync')):
            with self.assertRaises(ValueError):
                diagnostic_mode('grass-survey',**args)
        for vr in (True,False):
            control=classic_args(Path('run'),vr)
            survey=classic_args(Path('run'),vr,True)
            self.assertIn('--exclusive',survey)
            self.assertNotIn('--light',survey)
            self.assertIn('OBNG_FRAME_TRACE=1',survey)
            self.assertIn('OBNG_GRASS_SURVEY='+('2' if vr else '1'),survey)
            self.assertFalse(any('OBNG_GRASS_SURVEY' in s for s in control))
