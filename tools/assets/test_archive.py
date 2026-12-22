import io
import struct
import unittest
import zlib

from archive import ArchiveError, entries, read


def fixture(data=b"source", default=False, toggle=False, filename=b"tree.nif", folder=b"meshes"):
    name = filename + b"\0"
    directory = folder + b"\0"
    body = struct.pack("<I", len(data)) + zlib.compress(data) if default != toggle else data
    flags = 3 | (4 if default else 0)
    header = struct.pack("<4s8I", b"BSA\0", 103, 36, flags, 1, 1, len(directory), len(name), 1)
    folders = struct.pack("<QII", 0, 1, 52 + len(name)) + bytes([len(directory)]) + directory
    size = len(body) | (0x40000000 if toggle else 0)
    files = struct.pack("<QII", 0, size, len(header) + len(folders) + 16 + len(name))
    return io.BytesIO(header + folders + files + name + body)


class ArchiveTests(unittest.TestCase):
    def test_empty_root_directory_in_invalidation_archive(self):
        body = bytearray(fixture(data=b"", filename=b"dummy.dds", folder=b"").getvalue())
        body[52:54] = b"\0"
        body.extend(b"\0\0\0\0")
        stream = io.BytesIO(body)
        entry, = entries(stream)
        self.assertEqual(entry.name, "dummy.dds")
        self.assertEqual(read(stream, entry), b"")

    def test_toggles(self):
        for default in (True, False):
            for toggle in (True, False):
                stream = fixture(default=default, toggle=toggle)
                entry, = entries(stream)
                self.assertEqual(entry.name, "meshes/tree.nif")
                self.assertEqual(read(stream, entry), b"source")
                self.assertEqual(read(stream, entry, 3), b"sou")

    def test_reject_invalid_directory_and_size(self):
        for stream in (fixture(folder=b"..\\textures"), fixture(filename=b"..\\tree.nif"),
                       io.BytesIO(fixture().getvalue()[:-1]), io.BytesIO(b"BSA\0"),
                       io.BytesIO(fixture().getvalue().replace(b"tree.nif\0", b"tree.nif!"))):
            with self.assertRaises(ArchiveError):
                list(entries(stream))

    def test_refuse_truncated_or_oversized_deflate(self):
        stream = fixture(default=True)
        entry, = entries(stream)
        for size in (2, 20, 1 << 30):
            stream.seek(entry.offset)
            stream.write(struct.pack("<I", size))
            with self.assertRaises(ArchiveError):
                read(stream, entry)

    def test_compressed_corruption(self):
        stream = fixture(default=True)
        entry, = entries(stream)
        with self.assertRaises(ArchiveError):
            read(io.BytesIO(stream.getvalue()[:-2]), entry)
        stream.seek(-2, 2)
        stream.write(b"\x00\x00")
        with self.assertRaises(ArchiveError):
            read(stream, entry)
