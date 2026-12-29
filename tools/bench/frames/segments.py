"""Diagnostic only. Sample mapping counters once inside a marked visit.

The observer reads metadata about the game process in its own exclusive
slot. It never reads game memory. Don't include such runs in timings.
"""

import csv
import re
import time

HEADER = ('mark', 'tick', 'end', 'pid', 'start', 'stop', 'access', 'kind',
          'resident_KiB', 'anon_KiB', 'private_dirty_KiB')
ADDRESS = re.compile(r'^([0-9a-f]+)-([0-9a-f]+) ([-rwxps]{4}) \S+ \S+ \d+\s*(.*)')
MARK = re.compile(rb'^HandScript: mark (\S+) .* tick (\d+)\)')
LOOK = re.compile(r'(market|(?:repeat|woods)\d*|forest|return50|rear)')
KIB = re.compile(r'^(Rss|Anonymous|Private_Dirty):\s+(\d+) kB$')


def kind(name):
    if not name or name.startswith('[anon:'):
        return 'anon'
    if name in ('[heap]', '[stack]'):
        return name[1:-1]
    if name.startswith(('/memfd:', '/dev/shm/', '/dev/zero')):
        return 'shared'
    if name.startswith('/dev/'):
        return 'device'
    if name.startswith('['):
        return 'other'
    return 'file'


def mappings(text):
    """Report each complete region. Discard paths, offsets and inodes."""
    area = None
    last = -1
    for line in text.splitlines():
        found = ADDRESS.match(line)
        if found:
            if area:
                yield complete(area, values)
            start, end = int(found[1], 16), int(found[2], 16)
            if start < last or start >= end:
                raise ValueError('unordered or invalid mapping')
            last = end
            area = (hex(start), hex(end), found[3], kind(found[4]))
            values = {}
        elif item := KIB.match(line):
            if not area or item[1] in values:
                raise ValueError('unmatched memory counter')
            values[item[1]] = int(item[2])
    if not area:
        raise ValueError('no mappings')
    yield complete(area, values)


def complete(area, values):
    if len(values) != 3:
        raise ValueError('missing memory counter')
    rss = values['Rss']
    if max(values['Anonymous'], values['Private_Dirty']) > rss:
        raise ValueError('invalid memory counter')
    return (*area, rss, values['Anonymous'], values['Private_Dirty'])


class Snapshots:
    def __init__(self, output):
        self.output = output
        self.table = csv.writer(output)
        self.table.writerow(HEADER)
        self.position = 0
        self.pending = None
        self.seen = set()

    def update(self, log, now):
        if not log.exists():
            return None
        with log.open('rb') as f:
            f.seek(self.position)
            for line in f:
                if not line.endswith(b'\n'):
                    break
                self.position += len(line)
                mark = MARK.match(line)
                if mark:
                    name = mark[1].decode()
                    self.pending = (name, int(mark[2])) if LOOK.fullmatch(name) else None
        if not self.pending:
            return None
        name, tick = self.pending
        if now < tick + 80_000_000:
            return None
        if now > tick + 130_000_000 or name in self.seen:
            raise ValueError(f'late or duplicate memory sample at {name}')
        self.seen.add(name)
        self.pending = None
        return name

    def capture(self, slot, process, now):
        name = self.update(slot / 'OBVR.log', now)
        if name:
            start = time.monotonic_ns() // 100
            text = (process / 'smaps').read_text(errors='replace')
            end = time.monotonic_ns() // 100
            for row in mappings(text):
                self.table.writerow((name, start, end, process.name, *row))
            self.output.flush()


def checked_regions(source):
    """Validate the timeline and bounds once for all address splits."""
    groups = {}
    last = -1
    pid = None
    current = None
    for row in csv.DictReader(source):
        mark = row['mark']
        tick, end, process = map(int, (row['tick'], row['end'], row['pid']))
        start, stop = int(row['start'], 16), int(row['stop'], 16)
        resident, anon = int(row['resident_KiB']), int(row['anon_KiB'])
        if mark != current:
            if mark in groups or not LOOK.fullmatch(mark) or tick <= last:
                raise ValueError('repeated or misordered mark')
            groups[mark] = [tick, end]
            current = mark
            pid = pid or process
            last = end
            high = 0
        data = groups[mark]
        if (process <= 0 or process != pid or end < tick or data != [tick, end] or start < high or stop <= start
                or anon > resident or anon < 0):
            raise ValueError('inconsistent region')
        high = stop
        yield mark, tick, end, start, stop, resident, anon
    if not groups:
        raise ValueError('no snapshots')


def report(source):
    """Split anonymous resident memory at 4 GiB without guessing split regions."""
    groups = {}
    for mark, tick, end, start, stop, resident, anon in checked_regions(source):
        data = groups.setdefault(mark, [tick, end, 0, 0, 0, 0])
        data[2] += resident
        where = 3 if stop <= 1 << 32 else 4 if start >= 1 << 32 else 5
        data[where] += anon
    return groups


if __name__ == '__main__':
    import sys

    rows = report(sys.stdin)
    print('mark read_ms RSS_MiB anonymous_MiB(below4GiB above4GiB crossing)')
    for mark, (start, end, *values) in rows.items():
        print(mark, '%.1f' % ((end-start)/10000), *('%.1f' % (v/1024) for v in values))
