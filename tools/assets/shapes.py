"""Generate the private Better Cities shape index on stdout. No asset bytes are exported."""
import argparse
import hashlib
import json
from pathlib import Path

import archive

RESOURCE = "Better Cities - Resources.bsa"


def records(stream, rows):
    selected = {row["path"] for row in rows
                if row["source"].lower() == RESOURCE.lower() and row.get("drawCandidates")
                and row["reason"] == "ok" and row["copies"] == 1}
    for entry in archive.entries(stream):
        if entry.name not in selected or entry.compressed or not 0 < entry.length <= 8 * 1024 * 1024:
            continue
        yield entry.offset, entry.length, hashlib.sha256(archive.read(stream, entry)).hexdigest()


def unique(rows):
    index = list(dict.fromkeys(rows))
    if not index or len(index) > 5000 or len({o for o, _, _ in index}) != len(index):
        raise ValueError("missing or ambiguous entries")
    return index


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    parser.add_argument("inventory", type=Path, help="analyze.py --files output for this Data directory")
    args = parser.parse_args()
    inventory = json.loads(args.inventory.read_text(encoding="utf-8"))
    if inventory["errors"] or inventory["archives"]["missing"] or "files" not in inventory:
        parser.error("inventory incomplete")
    source, = [file for file in args.data.iterdir() if file.name.lower() == RESOURCE.lower()]
    with source.open("rb") as stream:
        index = unique(records(stream, inventory["files"]))
    for record in index:
        print(*record)


if __name__ == "__main__":
    main()
