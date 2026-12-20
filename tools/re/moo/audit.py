"""Static TES4 script audit. Never execute scripts or load game DLLs."""

import re
import struct
import zlib
from collections import Counter
from dataclasses import dataclass


@dataclass
class Script:
    tag: str
    form: int
    name: str
    source: str
    code: bytes
    kind: int
    refs: set[int]
    ref_count: int


def records(data):
    pos = 0
    while pos < len(data):
        if pos + 20 > len(data):
            raise ValueError("short record header")
        tag, size, flags, form = struct.unpack_from("<4sIII", data, pos)
        pos += 20
        if tag == b"GRUP":
            if size < 20 or pos + size - 20 > len(data):
                raise ValueError("bad group size")
            yield from records(data[pos : pos + size - 20])
            pos += size - 20
            continue
        if pos + size > len(data):
            raise ValueError("short record")
        body = data[pos : pos + size]
        pos += size
        if flags & 0x40000:
            (expected,) = struct.unpack_from("<I", body)
            body = zlib.decompress(body[4:])
            if len(body) != expected:
                raise ValueError("bad compressed size")
        yield tag.decode(), form, body


def fields(body):
    pos = 0
    extended = None
    while pos < len(body):
        if pos + 6 > len(body):
            raise ValueError("short field header")
        key, size = struct.unpack_from("<4sH", body, pos)
        pos += 6
        if extended is not None:
            size, extended = extended, None
        if pos + size > len(body):
            raise ValueError("short field")
        if key == b"XXXX":
            (extended,) = struct.unpack("<I", body[pos : pos + size])
        else:
            yield key, body[pos : pos + size]
        pos += size
    if extended is not None:
        raise ValueError("dangling field size")


def sources(rows):
    for tag, form, body in rows:
        name = ""
        code, source, kind = b"", None, -1
        refs = set()
        ref_count = 0
        found = False
        for key, data in [*fields(body), (b"END", b"")]:
            if key == b"EDID":
                name = data.rstrip(b"\0").decode("latin1")
            if key in (b"SCHR", b"END"):
                if source is not None:
                    yield Script(tag, form, name, source, code, kind, refs, ref_count)
                    found = True
                elif code:
                    raise ValueError(f"unpaired bytecode in {form:x}")
                refs = set()
                code, source = b"", None
                if key == b"SCHR":
                    (ref_count,) = struct.unpack_from("<I", data, 4)
                    (kind,) = struct.unpack_from("<H", data, 16)
            if key == b"SCRO":
                refs.add(struct.unpack("<I", data)[0])
            if key == b"SCDA":
                code = data
            if key == b"SCTX":
                source = data.decode("latin1")
        if tag == "SCPT" and not found:
            raise ValueError(f"Missing source for {name}")


def tokens(source):
    cleaned = re.sub(r'"[^"\r\n]*"|;[^\r\n]*', " ", source)
    return re.findall(r"\b[a-z_]\w*", cleaned.lower(), re.ASCII)


def compiled(code, ref_count):
    """Count statement opcodes and candidate nested command tokens in their operands."""
    hits = Counter()
    pos = 0
    while pos < len(code):
        if code[pos : pos + 2] == b"\x1c\0":
            pos += 4
        if pos + 4 > len(code):
            raise ValueError(f"short instruction at {pos}")
        op, size = struct.unpack_from("<HH", code, pos)
        pos += 4
        if pos + size > len(code):
            raise ValueError(f"short operand at {pos} op {op:x} size {size}")
        if op >= 0x1000:
            hits[op] += 1
        args = code[pos : pos + size]
        for match in re.finditer(rb"X", args):
            at = match.start()
            # Vanilla X op size, or extender X ref op size (size includes its own word).
            for delta in (1, 3):
                if delta == 1 and not (
                    args[max(at - 1, 0) : at] == b" "
                    or (at >= 4 and args[at - 4 : at - 2] == b" r")
                ):
                    continue
                if (
                    delta == 3
                    and int.from_bytes(args[at + 1 : at + 3], "little") > ref_count
                ):
                    continue
                start = match.start() + delta
                if start + 4 <= size:
                    sub, length = struct.unpack_from("<HH", args, start)
                    if (
                        0x1000 <= sub < 0x8000
                        and (delta == 1 or length >= 2)
                        and start + 4 + length <= size + (2 if delta == 3 else 0)
                    ):
                        hits[sub] += 1
        pos += size
    return hits
