"""Read-only asset inventory. Run with --help for the native inspector build."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import struct
import subprocess

from archive import ArchiveError, LIMIT, entries, read


def loose(folder, seen):
    """Support linked mod-manager trees while rejecting ancestor cycles."""
    real = folder.resolve()
    if real in seen or len(seen) >= 64:
        raise ArchiveError("recursive directory")
    for item in sorted(folder.iterdir()):
        if item.is_dir():
            yield from loose(item, seen | {real})
        elif item.suffix.lower() in (".dds", ".nif") and item.is_file():
            yield item


def scan_archive(path, inspect):
    with path.open("rb") as stream:
        index = list(entries(stream))
        for entry in index:
            if not entry.name.endswith((".nif", ".dds")):
                continue
            row = {"source": path.name, "path": entry.name}
            try:
                prefix = 128 if entry.name.endswith(".dds") else None
                if entry.compressed:
                    stream.seek(entry.offset)
                    size = int.from_bytes(stream.read(4), "little")
                else:
                    size = entry.length
                data = read(stream, entry, prefix)
                row.update(inspect(entry.name, data, size))
            except (OSError, ArchiveError) as error:
                row.update(reason="error", error=str(error))
            yield row


def select_archives(names, ini, plugins):
    """Approximate OpenMasterArchives (1.2.0416, 0x0042F610) for a stock Plugins.txt."""
    settings = {}
    section = ""
    for raw in ini.splitlines():
        line = raw.strip()
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].lower()
        elif section == "archive" and "=" in line:
            k, v = line.split("=", 1)
            settings.setdefault(k.strip().lower(), v.strip())
    available = {name.lower(): name for name in names}
    if len(available) != len(names):
        raise ValueError("case-colliding archive names")
    selected, missing = [], []
    if int(settings.get("busearchives", "1")):
        if "sarchivelist" not in settings:
            raise ValueError("profile needs an explicit [Archive] SArchiveList")
        for item in settings["sarchivelist"].split(","):
            name = item.strip()
            if not name:
                continue
            if name.lower() in available:
                selected.append(available[name.lower()])
            else:
                missing.append(name)
        for line in plugins.splitlines():
            if line.startswith("#") or ".esp" not in line:
                continue
            prefix = line.split(".esp", 1)[0].lower()
            if not prefix or any(c in prefix for c in r"*?\/"):
                raise ValueError("unsupported plugin name")
            selected.extend(raw for name, raw in available.items() if name.startswith(prefix))
    chosen = set(selected)
    return {"selected": [n for n in names if n in chosen], "matches": len(selected),
            "excluded": [n for n in names if n not in chosen], "missing": missing}


def inventory(root, inspect, selected=None):
    rows = []
    for path in sorted(root.iterdir()):
        try:
            if path.suffix.lower() == ".bsa" and path.is_file():
                if selected is None or path.name in selected:
                    rows.extend(scan_archive(path, inspect))
            elif path.name.lower() in ("meshes", "textures") and path.is_dir():
                for p in loose(path, set()):
                    name = p.relative_to(root).as_posix().lower()
                    row = {"source": "loose", "path": name}
                    try:
                        size = p.stat().st_size
                        if size > LIMIT and not name.endswith(".dds"):
                            raise ArchiveError("input size limit")
                        with p.open("rb") as f:
                            data = f.read(128 if name.endswith(".dds") else size)
                        row.update(inspect(name, data, size))
                    except (OSError, ArchiveError) as error:
                        row.update(reason="error", error=str(error))
                    rows.append(row)
        except (ArchiveError, OSError) as error:
            rows.append({"source": path.name, "path": "", "reason": "error", "error": str(error)})
    counts = Counter(r["path"] for r in rows if r["path"])
    for row in rows:
        row["copies"] = counts[row["path"]]
    return rows


def totals(rows):
    counts = Counter({k: 0 for k in ("nif", "dds", "parsed", "eligible", "vertices", "shapes", "duplicates",
                                     "unused", "drawCandidates", "bare", "bareTriangles", "trees", "mipBytes", "protected",
                                     "compacted", "bytesSaved")})
    for row in rows:
        if not row["path"]:
            continue
        key = row["path"][-3:]
        counts[key] += 1
        counts["parsed"] += key == "nif" and row["reason"] == "ok"
        counts["eligible"] += row["reason"] == "eligible"
        for k in counts:
            counts[k] += row.get(k, 0)
    return dict(counts)


def summary(rows):
    groups = defaultdict(list)
    for row in rows:
        groups[row["source"]].append(row)
    paths = {r["path"] for r in rows if r["path"]}
    return {"entries": totals(rows), "paths": len(paths), "conflictingPaths": len({r["path"] for r in rows if r["copies"] > 1}),
            "uncontested": totals(r for r in rows if r["copies"] == 1),
            "reasons": dict(Counter(r["reason"] for r in rows)), "errors": sum(r["reason"] == "error" for r in rows),
            "sources": {name: totals(items) for name, items in groups.items()}}


def run(root, inspector, selected=None):
    with subprocess.Popen([inspector.resolve()], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        def inspect(path, data, size):
            proc.stdin.write(struct.pack("<III", path.endswith(".dds"), len(data), min(size, 0xffffffff)))
            proc.stdin.write(data)
            proc.stdin.flush()
            return json.loads(proc.stdout.readline())

        rows = inventory(root, inspect, selected)
        proc.stdin.close()
        if proc.wait():
            raise SystemExit("inspector failed")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__,
        epilog="Build with clang++ -O2 -std=c++20 -Isrc tools/assets/inspect.cpp -o build-asset-inspect")
    parser.add_argument("data", type=Path)
    parser.add_argument("--inspector", type=Path, default=Path("build-asset-inspect"))
    parser.add_argument("--files", action="store_true", help="include per-file results")
    parser.add_argument("--plugins", type=Path, help="stock Plugins.txt used with --ini")
    parser.add_argument("--ini", type=Path, help="Oblivion.ini used with --plugins")
    args = parser.parse_args()
    if bool(args.ini) != bool(args.plugins):
        parser.error("--plugins and --ini must be used together")
    names = sorted(p.name for p in args.data.iterdir() if p.suffix.lower() == ".bsa" and p.is_file())
    archives = {"selected": names, "missing": []}
    if args.ini:
        archives = select_archives(names, args.ini.read_text(encoding="cp1252", errors="surrogateescape"),
                                   args.plugins.read_text(encoding="cp1252", errors="surrogateescape"))
    rows = run(args.data, args.inspector, set(archives["selected"]))
    result = summary(rows)
    result["archives"] = archives
    if args.files:
        result["files"] = rows
    print(json.dumps(result, indent=2))
    return int(bool(result["errors"] or archives["missing"]))


if __name__ == "__main__":
    raise SystemExit(main())
