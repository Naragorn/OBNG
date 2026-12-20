"""Non-SCPT inputs to the MOO port."""

import hashlib
import re
import struct
from collections import Counter, defaultdict

from audit import fields, tokens


def links(rows, by_id):
    attached, refs, conditions = defaultdict(set), defaultdict(set), Counter()
    for tag, form, body in rows:
        for key, data in fields(body):
            if key in {b"SCRI", b"SCIT", b"SCRO"}:
                (target,) = struct.unpack_from("<I", data)
                if key == b"SCRO":
                    refs[form].add(target)
                elif target in by_id:
                    attached[tag].add(by_id[target])
            if key == b"CTDA":
                (index,) = struct.unpack_from("<I", data, 8)
                conditions[0x1000 + index] += 1
    return attached, refs, conditions


def batch(text):
    stats, stages = Counter(), Counter()
    for line in text.splitlines():
        words = tokens(line)
        if not words:
            continue
        stats[words[0]] += 1
        stats.update(w for w in words[1:] if w in {"sv_construct", "getformfrommod"})
        if match := re.match(r"\s*setstage\s+MOO\s+(\d+)", line, re.IGNORECASE):
            stages[int(match[1])] += 1
    if sum(stages.values()) != stats["setstage"]:
        raise ValueError("unexpected batch stage")
    return stats, stages


def archives(folder):
    for file in sorted(folder.glob("Maskar*Overhaul - *.bsa")):
        with file.open("rb") as f:
            magic, version, start, flags, dirs, count, folders, length, _ = (
                struct.unpack("<4s8I", f.read(36))
            )
            if (magic, version, start, flags & 3) != (b"BSA\0", 103, 36, 3):
                raise ValueError(file)
            f.seek(start + dirs * 17 + folders + count * 16)
            raw = f.read(length)
            paths = raw.rstrip(b"\0").split(b"\0")
            if len(raw) != length or len(paths) != count:
                raise ValueError(file)
            extensions = Counter(p.split(b".")[-1].decode().lower() for p in paths)
            yield (
                file.name,
                file.stat().st_size,
                count,
                " ".join(f"{e}={n}" for e, n in sorted(extensions.items())),
            )


def batches(folder, scripts):
    required = {
        name.split("\\")[-1].lower()
        for s in scripts
        for line in s.source.splitlines()
        if "runbatchscript" in tokens(line)
        for name in re.findall(r'"([^"]+)"', line)
    }
    for file in sorted(folder.glob("Maskar*Overhaul*.ini")):
        data = file.read_bytes()
        stats, stages = batch(data.decode("latin1"))
        matched = file.name.lower() in required
        required.discard(file.name.lower())
        yield file.name, matched, hashlib.sha256(data).hexdigest(), stats, stages
    if required:
        raise ValueError(f"unresolved batch files {required}")


def stage_targets(rows):
    for tag, form, body in rows:
        if tag != "QUST":
            continue
        stage = None
        for key, data in fields(body):
            if key == b"INDX":
                (stage,) = struct.unpack("<H", data)
            if key == b"SCTX":
                yield stage, re.search(rb"(?i)\bcall\s+(\w+)", data)[1].decode().lower()


def overlap(refs, base, altar):
    from audit import records

    header = next(records(altar))[2]
    masters = [v for k, v in fields(header) if k == b"MAST"]
    if not masters or masters[0] != b"Oblivion.esm\0":
        raise ValueError("base FormID mapping changed")
    types = {f: t for t, f, b in records(base) if f in refs}
    overrides = {f for t, f, b in records(altar) if f in refs}
    totals = Counter(types.get(f, "unresolved") for f in refs)
    changed = Counter(types.get(f, "unresolved") for f in overrides)
    for tag in sorted(totals):
        yield tag, totals[tag], changed[tag]
