#!/usr/bin/env python3
"""Counts the uncompressed DDS textures of a Data folder: loose files and archives, a loose file hiding the archives'.

Usage: count_textures.py [DATA]      (default: the Windows game's Data)
Reads only the first bytes of every texture. Changes nothing."""
import collections, os, struct, sys, zlib

DATA = sys.argv[1] if len(sys.argv) > 1 else '/run/media/nadi/Programs/Steam/steamapps/common/Oblivion/Data'


def archive(path):
    """(name, first 128 bytes) of every texture in one BSA (version 103)."""
    with open(path, 'rb') as f:
        magic, version, _, flags, folders, files, folder_names, file_names, _ = struct.unpack('<4s8I', f.read(36))
        if magic != b'BSA\0' or version not in (103, 104):
            return
        table = [struct.unpack('<QII', f.read(16)) for _ in range(folders)]
        entries = []
        for _, count, _ in table:
            name = f.read(f.read(1)[0]).rstrip(b'\0').decode('cp1252')
            for _ in range(count):
                _, size, offset = struct.unpack('<QII', f.read(16))
                entries.append((name, size, offset))
        names = f.read(file_names).split(b'\0')
        for (folder, size, offset), name in sorted(zip(entries, names), key=lambda e: e[0][2]):
            full = (folder + '\\' + name.decode('cp1252')).lower()
            if not full.endswith('.dds'):
                continue
            f.seek(offset)
            if bool(flags & 4) != bool(size & 0x40000000):
                f.seek(4, 1)
                yield full, zlib.decompressobj().decompress(f.read(2048), 128)
            else:
                yield full, f.read(128)


def loose(root):
    for base, _, names in os.walk(os.path.join(root, next(d for d in os.listdir(root) if d.lower() == 'textures'))):
        for name in names:
            if name.lower().endswith('.dds'):
                path = os.path.join(base, name)
                with open(path, 'rb') as f:
                    yield os.path.relpath(path, root).replace('/', '\\').lower(), f.read(128)


def look(head):
    """(format, width, height, mipmaps, bits, alpha mask) of a DDS header, None when it is none."""
    if len(head) < 128 or head[:4] != b'DDS ':
        return None
    height, width = struct.unpack_from('<II', head, 12)
    mips = struct.unpack_from('<I', head, 28)[0]
    flags, four, bits, _, _, _, alpha = struct.unpack_from('<I4s5I', head, 80)
    cube = struct.unpack_from('<I', head, 112)[0] & 0x200
    if flags & 4:
        return four.decode('latin1'), width, height, mips, 0, 0, cube
    return f'{bits} bit', width, height, mips, bits, alpha if flags & 1 else 0, cube


def main():
    found = {}
    archives = sorted((p for p in os.listdir(DATA) if p.lower().endswith('.bsa')), key=lambda p: os.path.getmtime(os.path.join(DATA, p)))
    for name in archives:
        for path, head in archive(os.path.join(DATA, name)):
            found[path] = (name, head)
    for path, head in loose(DATA):
        found[path] = ('loose', head)
    formats, rows, broken = collections.Counter(), [], 0
    for path, (where, head) in found.items():
        seen = look(head)
        if seen is None:
            broken += 1
            continue
        kind, w, h, mips, bits, alpha, cube = seen
        menu = path.startswith('textures\\menus')
        formats[kind] += 1
        if bits:
            full = w * h * bits // 8 * (4 / 3 if mips > 1 else 1) * (6 if cube else 1)
            rows.append((full, path, kind, w, h, mips, bool(alpha), bool(cube), menu, where))
    print(f'{len(found)} textures, {broken} not readable'); print('formats:', dict(formats.most_common()))
    for title, pick in (('menus', lambda r: r[8]), ('normal maps', lambda r: not r[8] and '_n.' in r[1]),
                        ('others', lambda r: not r[8] and '_n.' not in r[1])):
        part = [r for r in rows if pick(r)]
        large = [r for r in part if min(r[3], r[4]) >= 256]
        print(f'{title}: {len(part)}, {sum(r[0] for r in part) / 1e6:.0f} MB; 256 and more a side: {len(large)}, {sum(r[0] for r in large) / 1e6:.0f} MB')
    folders = collections.defaultdict(lambda: [0, 0])
    for r in rows:
        if not r[8]:
            key = '\\'.join(r[1].split('\\')[1:3]) + ' <' + r[9] + '>'
            folders[key][0] += 1
            folders[key][1] += r[0]
    print('\nfolders:')
    for key, (count, size) in sorted(folders.items(), key=lambda i: -i[1][1])[:25]:
        print(f'{size / 1e6:8.1f} MB {count:5}  {key}')
    print('\nlargest:')
    for r in sorted((r for r in rows if not r[8]), reverse=True)[:15]:
        print(f'{r[0] / 1e6:8.1f} MB {r[3]}x{r[4]} {r[2]} mips {r[5]} {r[1]} <{r[9]}>')


main()
