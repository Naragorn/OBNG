"""Synthetic plugins, a fake captured square and the real offline baker."""
from argparse import Namespace
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

from check_billboards import audit
import billboards as job
import profile_trees as profile
import steam

ENGINE = Path(sys.argv.pop(1)).absolute() if __name__ == '__main__' else None


def field(tag, data):
    return struct.pack('<4sH', tag, len(data))+data


def record(tag, form, body, flags=0):
    return struct.pack('<4s4I', tag, len(body), flags, form, 0)+body


def plugin(items, master=False):
    header = field(b'HEDR', struct.pack('<fII', 1., 1, 0x800))
    if master:
        header += field(b'MAST', b'Oblivion.esm\0')+field(b'DATA', bytes(8))
    return (record(b'TES4', 0, header, int(not master)) +
            struct.pack('<4sI4sII', b'GRUP', 20+len(items), b'TREE', 0, 0)+items)


def tree(model=b'\\Oak.spt', height=1024, width=512, icon=b'Leaf.dds'):
    return (field(b'MODL', model+b'\0')+field(b'ICON', icon+b'\0')+field(b'BNAM', struct.pack('<ff', width, height))+
            field(b'SNAM', struct.pack('<III', 0,10,20)))


def solid(colour):
    data = bytearray(128)
    struct.pack_into('<4s6I', data, 0, b'DDS ',124,0x81007,4,4,8,0)
    struct.pack_into('<II4s', data, 76, 32,4,b'DXT1')
    struct.pack_into('<I', data, 108, 0x1000)
    return data+struct.pack('<HHI', colour, 0, 0)


def square(args, work, missing):
    for t, key in missing:
        h = job.HEADER.pack(b'OTG1',t.form,t.seed,0,2,key.encode(),b'')
        pts = [struct.pack('<8f', 0,y,z,0,0,1,0,0) for y,z in
               [(-256,0),(256,0),(-256,512),(256,512)]]
        (args.output/f'{key}.otg').write_bytes(h+b''.join(pts[i] for i in [0,1,2,1,2,3]))


class Trees(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.data = self.root/'Data'
        self.data.mkdir()
        self.base = self.data/'Oblivion.esm'
        self.base.write_bytes(plugin(record(b'TREE', 5, tree())))
        self.mod = self.data/'Last.esp'
        self.mod.write_bytes(plugin(b'', True))
        self.order = self.root/'order'
        self.order.write_text('Oblivion.esm\nLast.esp\n')
        self.spt = self.data/'Trees/Oak.spt'
        self.spt.parent.mkdir()
        self.spt.write_bytes(b'example')
        self.leaf = self.data/'textures/TREES/leaves/leaf.dds'
        self.leaf.parent.mkdir(parents=True)
        self.leaf.write_bytes(solid(0x7e0))
        self.cache = self.root/'cache'
        self.cache.mkdir()
        self.args = Namespace(data=self.data, order=self.order, plugins=None, engine=ENGINE, output=self.cache,
                              side=128, archive=None, runner=None, dll=None, verify_inputs=False)

    def test_winners(self):
        raw = tree(b'\\Mod\\New.spt')
        changed = record(b'TREE',5, struct.pack('<I',len(raw))+zlib.compress(raw), 0x40000)
        self.mod.write_bytes(plugin(changed+record(b'TREE',0x01000006,tree()), True))
        tasks, stats, _ = profile.inventory(profile.sources(self.args))
        self.assertEqual(stats['records'],2)
        oak = tasks[profile.PREFIX+'oak.dds']
        self.assertEqual((oak.form,oak.seed),(0x01000006,10))
        self.assertIn('\\mod\\new.spt',tasks[profile.PREFIX+'mod/new.dds'].request('a'*64))
        self.mod.write_bytes(plugin(record(b'TREE',5,b'',0x20), True))
        self.assertFalse(profile.inventory(profile.sources(self.args))[0])
        self.mod.write_bytes(plugin(record(b'TREE',5,b'',0x1000), True))
        self.assertTrue(profile.inventory(profile.sources(self.args))[0])
        self.mod.write_bytes(plugin(record(b'TREE',0x02000001,tree()), True))
        with self.assertRaisesRegex(ValueError, 'invalid form'):
            profile.inventory(profile.sources(self.args))

    def test_paths_and_threshold(self):
        for path in (b'\\..\\Oak.spt', b'\\a.b.spt', b'\\c:\\x.spt', b'\\a\nZ.spt', b'a.spt'):
            with self.assertRaises(ValueError):
                profile.parse(1,tree(path))
        todo, stats = profile.select({1:tree(height=350),2:tree(width=200),3:b''}, {})
        self.assertEqual((len(todo),stats['small'],stats['empty']),(0,2,1))
        self.assertTrue(profile.parse(1,tree(height=0,width=0)).large())
        self.assertTrue(profile.parse(1,tree(height=351,width=201)).large())
        with self.assertRaisesRegex(ValueError,'incompatible'):
            profile.select({1:tree(),2:tree(icon=b'other.dds')},{})
        self.assertFalse(profile.select({1:tree(),2:tree(icon=b'other.dds')},
                                       {(profile.PREFIX+'oak.dds').lower():None})[0])

    def test_pipeline_and_cache(self):
        with self.assertRaisesRegex(ValueError,'uncached'):
            job.stage(self.args)
        with patch.object(job,'capture',side_effect=square) as call:
            out = job.stage(self.args)/profile.PREFIX/'oak.dds'
            before = out.read_bytes()
            # Exact half-width, half-height square, rooted at the bottom of the image.
            self.assertEqual(audit(before), [4096,1024,256,64,16,4,1,0])
            self.assertEqual(call.call_count,1)
            with patch.object(job,'inventory',side_effect=AssertionError):
                job.stage(self.args)
            out.write_bytes(b'broken')
            job.stage(self.args)
            self.assertEqual(out.read_bytes(),before)
            self.leaf.write_bytes(solid(0xf800))
            job.stage(self.args)
            self.assertNotEqual(out.read_bytes(),before)
            self.assertEqual(call.call_count,1)
            self.spt.write_bytes(b'changed')
            job.stage(self.args)
            self.assertEqual(call.call_count,2)
            self.leaf.unlink()
            with self.assertRaisesRegex(ValueError,'missing asset'):
                job.stage(self.args)
            self.assertTrue(out.exists())
            supplied = self.data/'Textures/Trees/Billboards/OAK.DDS'
            supplied.parent.mkdir(parents=True,exist_ok=True)
            supplied.write_bytes(b'from mod')
            job.stage(self.args)
            self.assertFalse(out.exists())
            self.assertEqual(supplied.read_bytes(),b'from mod')

    def test_wrong_capture_and_invalid_geometry(self):
        t = profile.parse(5,tree())
        key = 'f'*64
        square(self.args,None,[(t,key)])
        path = self.cache/f'{key}.otg'
        with self.assertRaisesRegex(ValueError,'stale'):
            job.geometry(path,t,'e'*64)
        path.write_bytes(path.read_bytes()[:-1])
        with self.assertRaisesRegex(ValueError,'length'):
            job.geometry(path,t,key)
        result = subprocess.run([ENGINE,path,self.leaf,self.leaf,'1024','256',self.root/'bad'],capture_output=True)
        self.assertEqual(result.returncode,1)
        self.assertIn(b'bad triangle count',result.stderr)
        self.assertFalse((self.root/'bad').exists())

    def test_capture_slot(self):
        t = profile.parse(5,tree())
        self.args.runner = ['runner.py']
        self.args.dll = self.root/'OBNGTreeCapture.dll'
        with patch.object(subprocess,'run') as invoke, self.assertRaisesRegex(ValueError,'no capture'):
            job.capture(self.args, self.root, [(t,'e'*64)])
        self.assertTrue({'--parallel','--exclusive','--headless','--no-steamvr'} <= set(invoke.call_args.args[0]))
        self.assertTrue((self.root/'OBNGTreeCapture.txt').read_bytes().endswith(b'\\oak.spt\n'))

    def test_publication_refusal(self):
        def changed(args,work,missing):
            square(args,work,missing)
            self.order.write_text('Oblivion.esm\n')
        with patch.object(job,'capture',side_effect=changed), self.assertRaisesRegex(ValueError,'changed'):
            job.stage(self.args)
        self.assertFalse((self.cache/'Data').exists())
        (self.cache/'Data').mkdir()
        (self.cache/'Data/user').touch()
        with self.assertRaisesRegex(ValueError,'unmanaged'):
            job.stage(self.args)
        if sys.platform == 'linux':
            (self.cache/'link').symlink_to(self.base)
            with self.assertRaisesRegex(ValueError,'linked'):
                job.stage(self.args)

    @unittest.skipUnless(sys.platform == 'linux', 'linked mod directories')
    def test_linked_billboards(self):
        folder = self.leaf.parent.parent
        linked = self.root/'assets'
        linked.mkdir()
        (linked/'Oak.dds').write_bytes(b'owner')
        (folder/'Billboards').symlink_to(linked)
        self.assertFalse(profile.inventory(profile.sources(self.args))[0])
        (linked/'loop').symlink_to(folder)
        with self.assertRaisesRegex(ValueError, 'recursive'):
            profile.sources(self.args)

    @unittest.skipUnless(sys.platform == 'linux', 'Proton launcher')
    def test_cached_launch(self):
        self.args.order = None
        self.args.plugins = self.order
        with patch.object(job,'capture',side_effect=square):
            job.stage(self.args)
        out = self.leaf.parent.parent/'Billboards/oak.dds'
        check = f"import sys; from pathlib import Path; assert sys.argv[1:]==['--','game']; assert Path({str(out)!r}).read_bytes()[:4] == b'DDS '; exit(9)"
        command = [sys.executable, job.__file__, '--engine',ENGINE, '--plugins',self.order,
                   '--data',self.data,'--side','128','--output',self.cache,'--launch',sys.executable,'-c',check,'--','game']
        run = subprocess.run(command, capture_output=True)
        self.assertEqual(run.returncode,9,run.stderr)
        self.assertFalse(out.is_symlink())
        self.assertIn(b'current',run.stdout)

    def test_switches(self):
        ini = self.data/'OBSE/Plugins/OBNG.ini'
        ini.parent.mkdir(parents=True)
        env = dict(SteamAppId='22330', STEAM_COMPAT_INSTALL_PATH=str(self.root),
                   STEAM_COMPAT_DATA_PATH=str(self.root/'prefix'))
        for a,b in [(0,0),(1,0),(0,1),(1,1)]:
            ini.write_text(f'[Landscape]\nEnabled={a}\n[TreeLOD]\nEnabled={b}\nSide=512\n')
            args = steam.arguments(env, ['proton','--','game'])
            self.assertEqual(args[-3:],['proton','--','game'])
            self.assertEqual(args.count('--launch'),a+b)
            self.assertEqual(any(x.endswith('billboards.py') for x in args),bool(b))
            self.assertEqual('512' in args,bool(b))
        ini.write_text('[TreeLOD]\nEnabled=1\nSide=257\n')
        with self.assertRaisesRegex(ValueError,'Side'):
            steam.arguments(env,['proton'])


if __name__ == '__main__':
    unittest.main()
