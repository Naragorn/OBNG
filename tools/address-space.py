#!/usr/bin/env python3
"""What fills a 32-bit game's address space under Proton: /proc/<pid>/maps summed below 4 GiB by what is mapped.

  tools/address-space.py <pid> [--top 25] [--blocks]

Reads only. Kinds: a file's name (libraries, DLLs, devices), "private rw" / "private rwx" (anonymous, readable -
heaps, stacks, the game's own heap among them), "reserved" (anonymous without access: address space held, nothing
behind it). --blocks lists the largest single mappings and the largest free blocks too.
"""
import argparse
import collections
import os
import re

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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("pid", type=int)
    parser.add_argument("--top", type=int, default=25)
    parser.add_argument("--blocks", action="store_true")
    args = parser.parse_args()
    rows = read(args.pid)
    sums, counts = collections.Counter(), collections.Counter()
    for start, end, perms, name in rows:
        sums[kind(perms, name)] += end - start
        counts[kind(perms, name)] += 1
    used = sum(sums.values())
    free, at = [], 0x10000
    for start, end, _, _ in sorted(rows):
        if start > at:
            free.append((start - at, at))
        at = max(at, end)
    if at < LIMIT:
        free.append((LIMIT - at, at))
    free.sort(reverse=True)
    mb = 1 << 20
    print(f"used {used / mb:.0f} MB of 4096, free {sum(f[0] for f in free) / mb:.0f} MB in {len(free)} blocks, "
          f"largest {free[0][0] / mb:.0f} MB; {len(rows)} mappings")
    for name, size in sums.most_common(args.top):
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
