#!/usr/bin/env python3
"""What fills a 32-bit game's address space under Proton: /proc/<pid>/maps summed below 4 GiB by what is mapped.

  tools/address-space.py <pid> [--top 25] [--blocks]
  tools/address-space.py --segments <segments.csv

Offline output reports holes in Linux mappings. Windows allocation limits may differ.
Low runs from 64 KiB to 2 GiB and high from 2 GiB to 4 GiB. The combined band
also includes contiguous gaps spanning that boundary. Mappings without access count as occupied.

Reads only. Kinds: a file's name (libraries, DLLs, devices), "private rw" / "private rwx" (anonymous, readable -
heaps, stacks, the game's own heap among them), "reserved" (anonymous without access: address space held, nothing
behind it). --blocks lists the largest single mappings and the largest free blocks too.
"""
import argparse
import collections
import itertools
import os
import re
import sys

LIMIT = 1 << 32


def read(pid):
    rows = []
    with open(f"/proc/{pid}/maps") as maps:
        for line in maps:
            parts = line.split(None, 5)
            start, end = (int(x, 16) for x in parts[0].split("-"))
            if start >= LIMIT:
                continue
            end = min(end, LIMIT)
            name = parts[5].strip() if len(parts) > 5 else ""
            rows.append((start, end, parts[1], name))
    return rows


def kind(perms, name):
    if name:
        base = os.path.basename(name.replace(" (deleted)", ""))
        base = re.sub(r"\.so[.\d]*$", ".so", base)
        if name.startswith("/memfd:") or name.startswith("/dev/shm") or "/tmp/" in name:
            return "shared memory: " + re.sub(r"[-_.]?[0-9a-f]{6,}.*$", "", base)
        return base
    if perms.startswith("---"):
        return "reserved (no access)"
    return "private " + perms[:3].replace("-", "")


def holes(rows, begin=0x10000, limit=LIMIT):
    """Gaps in [begin, limit), including any unmapped tail. Require sorted, nonoverlapping spans."""
    if not 0 <= begin < limit <= LIMIT:
        raise ValueError('bad address band')
    gaps = []
    at, previous = begin, 0
    for start, end in rows:
        if start < previous or end <= start:
            raise ValueError('unordered or invalid mapping')
        previous = end
        if start > at and at < limit:
            gaps.append((min(start, limit) - at, at))
        at = max(at, end)
    if at < limit:
        gaps.append((limit - at, at))
    return sorted(gaps, reverse=True)


def gap_stats(gaps):
    size, address = gaps[0] if gaps else (0, None)
    return sum(size for size, _ in gaps), size, address


def snapshots(source):
    """Report each mark separately. The live reader and this one use the same low cutoff."""
    from bench.frames.segments import checked_regions
    split = LIMIT // 2
    bands = ((0x10000, split), (split, LIMIT), (0x10000, LIMIT))
    for mark, entries in itertools.groupby(checked_regions(source), key=lambda row: row[0]):
        rows = [(a, b) for _, _, _, a, b, _, _ in entries]
        yield mark, [gap_stats(holes(rows, a, b)) for a, b in bands]


def report_snapshots(source):
    print("mark", *(f"{name}_total_MiB {name}_largest_MiB {name}_at" for name in ('low', 'high', 'all')))
    for mark, bands in snapshots(source):
        columns = []
        for total, size, address in bands:
            columns.extend([f"{total/2**20:.3f}", f"{size/2**20:.3f}",
                            f"0x{address:08X}" if address is not None else '-'])
        print(mark, *columns)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("pid", type=int, nargs="?")
    parser.add_argument("--segments", action="store_true", help="use mapping snapshots on stdin")
    parser.add_argument("--top", type=int)
    parser.add_argument("--blocks", action="store_true")
    args = parser.parse_args()
    if args.segments:
        if args.pid is not None or args.blocks or args.top is not None:
            parser.error("--segments takes no live process or display options")
        try:
            return report_snapshots(sys.stdin)
        except (ValueError, KeyError) as err:
            parser.error(str(err))
    if args.pid is None:
        parser.error("provide a pid or --segments")
    rows = read(args.pid)
    sums, counts = collections.Counter(), collections.Counter()
    for start, end, perms, name in rows:
        sums[kind(perms, name)] += end - start
        counts[kind(perms, name)] += 1
    used = sum(sums.values())
    free = holes((start, end) for start, end, _, _ in sorted(rows))
    total, largest, _ = gap_stats(free)
    mb = 1 << 20
    print(f"used {used / mb:.0f} MB of 4096, free {total / mb:.0f} MB in {len(free)} blocks, "
          f"largest {largest / mb:.0f} MB; {len(rows)} mappings")
    for name, size in sums.most_common(25 if args.top is None else args.top):
        print(f"  {size / mb:8.1f} MB  {counts[name]:5d}  {name}")
    if args.blocks:
        print("largest mappings:")
        for start, end, perms, name in sorted(rows, key=lambda r: r[0] - r[1])[:15]:
            print(f"  {(end - start) / mb:8.1f} MB  {start:08X}  {perms}  {name or '-'}")
        print("largest free blocks:")
        for size, start in free[:10]:
            print(f"  {size / mb:8.1f} MB  {start:08X}")


if __name__ == "__main__":
    main()
