"""Read the directory and individual payloads of named TES4 v103 BSAs.

Sources are opened by the caller, including seekable memory fixtures. No
archive path is ever passed to the filesystem or extracted to a directory.
"""
from dataclasses import dataclass
import struct
import zlib

LIMIT = 32 * 1024 * 1024
MAX_INDEX = 64 * 1024 * 1024
HEADER = struct.Struct("<4s8I")
RECORD = struct.Struct("<QII")


class ArchiveError(ValueError):
    pass


@dataclass(frozen=True)
class Entry:
    name: str
    offset: int
    length: int
    compressed: bool


def _get(stream, count):
    data = stream.read(count)
    if len(data) != count:
        raise ArchiveError("truncated archive")
    return data


def _path(folder, leaf):
    directory = folder.replace(b"\\", b"/")
    if not leaf or b"/" in leaf or b"\\" in leaf:
        raise ArchiveError("invalid filename")
    full = directory + b"/" + leaf if directory else leaf
    if b":" in full or b"\0" in full or any(p in (b"", b".", b"..") for p in full.split(b"/")):
        raise ArchiveError("invalid path")
    return full.decode("cp1252", errors="surrogateescape").lower()


def entries(stream):
    length = stream.seek(0, 2)
    stream.seek(0)
    magic, version, base, flags, nd, nf, folders, filenames, _ = HEADER.unpack(_get(stream, HEADER.size))
    if magic != b"BSA\0" or version != 103 or base != HEADER.size or flags & 3 != 3:
        raise ArchiveError("expected named Oblivion archive v103")
    data_start = base + (nd + nf) * RECORD.size + nd + folders + filenames
    if nd > 131072 or nf > 524288 or data_start > min(length, MAX_INDEX):
        raise ArchiveError("bad directory size")
    dirs = list(RECORD.iter_unpack(_get(stream, nd * RECORD.size)))
    if sum(count for _, count, _ in dirs) != nf:
        raise ArchiveError("inconsistent file count")
    # Oblivion - Invalidation.bsa counts the root terminator but emits just
    # a zero length prefix. Its only entry is the empty dummy.dds.
    empty_root = nd == 1 and folders == 1 and _get(stream, 1) == b"\0"
    if empty_root:
        data_start -= 1
    stream.seek(data_start - filenames)
    names = _get(stream, filenames)
    if names.count(b"\0") != nf or (names and names[-1]):
        raise ArchiveError("bad filename table")
    index = 0
    pos = base + nd * RECORD.size
    for _, count, offset in dirs:
        if offset - filenames != pos:
            raise ArchiveError("unexpected folder offset")
        stream.seek(pos)
        size = _get(stream, 1)[0]
        folder = _get(stream, size)
        if not empty_root and not folder.endswith(b"\0"):
            raise ArchiveError("bad folder name")
        pos += size + 1 + count * RECORD.size
        if pos > data_start - filenames:
            raise ArchiveError("folder overlaps names")
        records = _get(stream, count * RECORD.size)
        for _, stored, start in RECORD.iter_unpack(records):
            end = names.index(b"\0", index)
            name = _path(folder[:-1], names[index:end])
            index = end + 1
            byte_count = stored & ~0x40000000
            if start < data_start or start + byte_count > length:
                raise ArchiveError("bad payload bounds")
            yield Entry(name, start, byte_count, bool(flags & 4) ^ bool(stored & 0x40000000))
    if pos != data_start - filenames:
        raise ArchiveError("inconsistent folder table")


def read(stream, entry, prefix=None):
    """Bound decompression. A prefix is only useful for screening candidates."""
    stream.seek(entry.offset)
    if entry.length > LIMIT or (prefix is not None and not 0 < prefix <= LIMIT):
        raise ArchiveError("input size limit")
    if not entry.compressed:
        return _get(stream, min(entry.length, prefix or LIMIT))
    if entry.length < 5:
        raise ArchiveError("missing compressed payload")
    size, = struct.unpack("<I", _get(stream, 4))
    if size > LIMIT:
        raise ArchiveError("output size limit")
    remaining = entry.length - 4
    partial = prefix is not None and prefix < size
    want = prefix if partial else size + 1
    decoder = zlib.decompressobj()
    out = bytearray()
    while remaining and not decoder.eof and len(out) < want:
        chunk = _get(stream, min(remaining, 65536))
        remaining -= len(chunk)
        try:
            out.extend(decoder.decompress(chunk, want - len(out)))
        except zlib.error as exc:
            raise ArchiveError("bad deflate stream") from exc
    if partial and len(out) == prefix:
        return bytes(out)
    if not decoder.eof or decoder.unused_data or remaining or len(out) != size:
        raise ArchiveError("compressed size mismatch")
    return bytes(out)
