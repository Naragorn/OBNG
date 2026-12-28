"""Small synthetic plugins for the pre-launch pipeline. No game installation required."""
from argparse import Namespace
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

from check import audit
import generate
from launch import activate, locked
import materials
import records

ENGINE = Path(sys.argv.pop(1)).absolute() if __name__ == '__main__' else None


def field(tag, data):
    return struct.pack('<4sH', tag, len(data)) + data


def record(tag, form, data, flags=0):
    return struct.pack('<4s4I', tag, len(data), flags, form, 0) + data


def group(kind, key, data):
    return struct.pack('<4s4I', b'GRUP', len(data)+20, key, kind, 0) + data


def header(master=False):
    data = field(b'HEDR', bytes(12))
    if master:
        data += field(b'MAST', b'Oblivion.esm\0')
    return record(b'TES4', 0, data, 0 if master else 1)


def cell(x, y, height, flags=0):
    form = 10000 + (x+32)*32 + y
    coords = record(b'CELL', form, field(b'XCLC', struct.pack('<ii', x, y)))
    # Sloping east, descending to the north. Include non-zero first and row deltas.
    delta = (bytes([255])+bytes([1])*32)*33
    heightmap = struct.pack('<f', height) + delta + bytes(3)
    land = field(b'DATA', struct.pack('<I', 5)) + field(b'VHGT', heightmap)
    body = struct.pack('<I', len(land)) + zlib.compress(land)
    return coords + group(6, form, group(9, form, record(b'LAND', form+4000, body, flags | 0x40000)))


def world(data):
    wrld = record(b'WRLD', 60, field(b'EDID', b'Tamriel\0'))
    return group(0, int.from_bytes(b'WRLD', 'little'), wrld + group(1, 60, group(4, 0, group(5, 0, data))))


def dds(colour):
    data = bytearray(128)
    data[:8] = b'DDS |\0\0\0'
    struct.pack_into('<II', data, 12, 4, 4)
    struct.pack_into('<I4s', data, 80, 4, b'DXT1')
    return data + struct.pack('<HHI', colour, 0, 0)


class Tests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.data = self.root/'Data'
        self.data.mkdir()
        self.base = self.data/'Oblivion.esm'
        self.mod = self.data/'override.esp'
        self.order = self.root/'order'
        self.order.write_text('Oblivion.esm\nOVERRIDE.esp\n')
        self.options = Namespace(order=self.order, plugins=None, data=self.data, world=[60],
                                 archive=None, engine=ENGINE, tile=None, verify_inputs=False,
                                 default_missing=False, output=self.root/'cache')

    def test_compression(self):
        blob = struct.pack('<I', 3)+zlib.compress(b'abc')
        self.assertEqual(records.payload(blob, 0x40000), b'abc')
        for bad in (blob+b'x', blob[:-1], b'\x02'+blob[1:], b'\xff'*4):
            with self.assertRaises(ValueError):
                records.payload(bad, 0x40000)

    def test_repeated_extended(self):
        extended = field(b'XXXX', struct.pack('<I', 3))
        self.assertEqual(list(records.fields(extended*3+field(b'OFST', b'')+b'abc')), [(b'OFST', b'abc')])
        for bad in (extended, b'xx', field(b'VHGT', b'ab')[:-1]):
            with self.assertRaises(ValueError):
                list(records.fields(bad))

    def test_master_slots(self):
        self.assertEqual(records.resolve(0x1000001, (0, 4, 5)), 0x4000001)
        self.assertEqual(records.resolve(0x2000001, (0, 4, 5)), 0x5000001)
        with self.assertRaises(ValueError):
            records.resolve(0x3000001, (0, 4, 5))
        self.mod.write_bytes(header(True))
        with self.assertRaisesRegex(ValueError, 'missing'):
            records.read([self.mod])

    def test_flags(self):
        self.base.write_bytes(header()+world(cell(-3, 5, 0)))
        for flag, present in [(0, True), (0x20, False), (0x1000, True)]:
            self.mod.write_bytes(header(True)+world(cell(-3, 5, 1, flag)))
            grid = records.read([self.base, self.mod]).grid(60)
            self.assertEqual((-3, 5) in grid, present)
            if present:
                height, = struct.unpack_from('<f', dict(records.fields(grid[-3,5][1]))[b'VHGT'])
                self.assertEqual(height, 0 if flag else 1)

    def test_steam_opt_in(self):
        import steam
        env = dict(SteamAppId='22330', STEAM_COMPAT_INSTALL_PATH=str(self.root),
                   STEAM_COMPAT_DATA_PATH=str(self.root/'prefix'))
        command = ['proton', '--', 'Oblivion.exe']
        self.base.touch()
        self.assertEqual(steam.arguments(env, command), command)
        ini = self.data/'OBSE/Plugins/OBNG.ini'
        ini.parent.mkdir(parents=True)
        ini.write_text('[Landscape]\nEnabled=1\nWorlds=60,0x3e50a\nDefaultMissing=1\n')
        args = steam.arguments(env, command)
        self.assertEqual(args[-4:], ['--launch', *command])
        self.assertIn('255242', args)
        self.assertIn('--default-missing', args)
        with self.assertRaises(ValueError):
            steam.arguments(dict(env, SteamAppId='1'), command)

    def test_paint_only(self):
        terrain = records.Terrain(worlds={60:'tamriel'}, cells={1:(60,0,0)})
        terrain.lands[1] = (60, (0,), 0, field(b'DATA', struct.pack('<I', 0x1c)))
        self.assertFalse(terrain.grid(60))
        terrain.lands[1] = (60, (0,), 0, field(b'DATA', b''))
        with self.assertRaisesRegex(ValueError, 'flags'):
            terrain.grid(60)

    def test_strip(self):
        self.base.write_bytes(header()+world(b''.join(cell(x, y, 0) for x in range(32) for y in range(32))))
        self.mod.write_bytes(header(True)+world(cell(8, 8, 128)))
        texture = self.data/'textures/Landscape/DEFAULT.DDS'
        texture.parent.mkdir(parents=True)
        texture.write_bytes(dds(0x001f))
        with locked(self.options.output):
            root = generate.stage(self.options)
        mesh = (root/generate.files('60.00.00.32')[0]).read_bytes()
        count, = struct.unpack_from('<H', mesh, 193)
        self.assertGreater(count, 129*129+4*129)
        points = list(struct.iter_unpack('<fff', mesh[198:198+12*count]))
        triangles, strips, length = struct.unpack_from('<HHH', mesh, 198+20*count+26)
        self.assertEqual((triangles, strips), (length-2, 1))
        indices = struct.unpack_from(f'<{length}H', mesh, 198+20*count+33)
        area = 0
        for i in range(triangles):
            a, b, c = (points[k] for k in indices[i:i+3])
            cross = (b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
            signed = -cross if i%2 else cross
            self.assertGreaterEqual(signed, 0)
            area += signed
        self.assertEqual(area, 2*131072**2)

    def test_colour(self):
        self.assertEqual(materials.average(dds(0xf800)), bytes([255,0,0]))
        with self.assertRaises(ValueError):
            materials.average(dds(0)[:-1])
        self.assertEqual(materials.average(dds(0x7e0)), bytes([0,255,0]))
        with self.assertRaises(ValueError):
            materials.cell_packet((0,), field(b'BTXT', b'bad'), None)

    @unittest.skipUnless(sys.platform == 'linux', 'Proton launcher')
    def test_launch(self):
        cache = self.root/'cache'
        cache.mkdir()
        (cache/'a').write_bytes(b'a')
        (cache/'B').write_bytes(b'b')
        (self.data/'b').write_bytes(b'c')
        with self.assertRaises(ValueError):
            activate(self.data, cache, ['false'])
        self.assertFalse((self.data/'a').exists())
        self.assertEqual((self.data/'b').read_bytes(), b'c')
        (self.data/'b').unlink()
        cmd = [sys.executable, '-c', f"from pathlib import Path; assert Path({str(self.data/'a')!r}).read_bytes()==b'a'; exit(7)"]
        self.assertEqual(activate(self.data, cache, cmd), 7)
        self.assertFalse(list(self.data.iterdir()))
        with locked(self.root), self.assertRaises(OSError), locked(self.root):
            self.fail('double lock')

    def test_native_pipeline(self):
        self.base.write_bytes(header()+world(b''.join(cell(x, y, 32*(x-y))
                                                     for x in range(-32,32) for y in range(32))))
        self.mod.write_bytes(header(True)+world(cell(-15, 20, 200)))
        texture = self.data/'textures/Landscape/DEFAULT.DDS'
        texture.parent.mkdir(parents=True)
        texture.write_bytes(dds(0xf800))
        with locked(self.options.output):
            root = generate.stage(self.options)
            audit(root, records.read([self.base, self.mod]), 60)
            near = root/generate.files('60.-32.00.32')[0]
            other = root/generate.files('60.00.00.32')[0]
            rgb = root/generate.files('60.00.00.32')[1]
            self.assertEqual(materials.average(rgb.read_bytes()), bytes([255,0,0]))
            before = near.read_bytes()
            with patch('subprocess.run', wraps=subprocess.run) as invoke:
                generate.stage(self.options)
                self.assertEqual(invoke.call_count, 0)
                self.mod.write_bytes(header(True)+world(cell(-15, 20, 400)))
                generate.stage(self.options)
                self.assertEqual(invoke.call_count, 1)
                self.assertNotEqual(before, near.read_bytes())
                other.write_bytes(b'broken')
                generate.stage(self.options)
                self.assertEqual(invoke.call_count, 2)
                self.assertGreater(other.stat().st_size, 1000)
                self.mod.write_bytes(header(True)+world(cell(-1, 20, 123)))
                generate.stage(self.options)
                self.assertEqual(invoke.call_count, 4)
            self.mod.write_bytes(header(True)+world(cell(-15, 20, 1, 0x20)))
            before = near.read_bytes()
            with self.assertRaisesRegex(ValueError, 'missing asset'):
                generate.stage(self.options)
            self.assertEqual(near.read_bytes(), before)
            (root/'user').touch()
            with self.assertRaisesRegex(ValueError, 'unmanaged'):
                generate.stage(self.options)

    def test_missing_material(self):
        class Fixture:
            textures = {0:'default.dds', 2:'missing.dds'}

            def grid(self, world):
                data = field(b'BTXT', struct.pack('<II', 2, 0))
                return {(x,y): ((0,),data) for x in range(32) for y in range(32)}

        default = self.root/'default.dds'
        default.write_bytes(dds(0xf800))
        index = {'textures/landscape/default.dds': (default,None)}
        with self.assertRaisesRegex(ValueError, 'missing.dds'):
            list(generate.packets(Fixture(), index, 60, None, None))
        missing = set()
        list(generate.packets(Fixture(), index, 60, None, missing))
        self.assertEqual(missing, {'textures/landscape/missing.dds'})


if __name__ == '__main__':
    unittest.main()
