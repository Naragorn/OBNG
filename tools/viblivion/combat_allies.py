"""Per-collection repeats and the event snapshot preceding each interval's busiest step."""

import argparse
import re
from collections import Counter
from pathlib import Path

import combat_report as report

TOTAL = [
    'steps',
    'passes',
    'checks',
    'repeats',
    'accepted',
    'repeatAccepted',
    'newCombat',
    'newDetect',
    'fanout',
    'changed',
    'fallback',
]
PEAK = [
    'peakEnd',
    'peak',
    'collections',
    'added',
    'duplicate',
    'longest',
    'events',
    'combat',
    'members',
    'actors',
    'within',
    'maxEvents',
]


def parse(lines):
    rows = []
    for line in lines:
        if not line.startswith('AllyCensus '):
            continue
        _, start, end, *parts = line.split()
        record = {key: int(value) for key, value in (part.split('=') for part in parts)}
        if set(record) != set(TOTAL + PEAK + ['other', 'lost', 'skipped']):
            raise ValueError('incomplete census')
        if any(record[key] for key in ('lost', 'other', 'skipped')):
            raise ValueError('partial census or unexpected caller')
        start, end = int(start), int(end)
        if end <= start or (rows and rows[-1]['end'] != start):
            raise ValueError('overlapping or missing intervals')
        if record['peak'] > record['checks'] or (record['peak'] and not start < record['peakEnd'] <= end):
            raise ValueError('bad peak')
        rows.append(dict(record, start=start, end=end))
    if not rows:
        raise ValueError('empty census')
    return rows


def total(rows):
    return Counter({key: sum(row[key] for row in rows) for key in TOTAL})


def peak(rows):
    return max(rows, key=lambda row: row['peak'])


def complete_intervals(rows, tick):
    window = [r for r in rows if r['start'] >= tick + 50000000 and r['end'] <= tick + 150000000]
    if not window or window[0]['start'] > tick + 63000000 or window[-1]['end'] < tick + 137000000:
        raise ValueError('short window')
    return window


def summarize(folder):
    list(report.classic_windows(folder, 'stress'))
    log = (folder / 'OBVR.log').read_text(errors='replace')
    path = folder / 'plugin-logs/OBNG.log'
    rows = parse(path.read_text(errors='replace').splitlines())
    print('logged totals', dict(total(rows)))
    ticks = re.findall(r'HandScript: mark wave(\d+) .*?tick (\d+)\)', log)
    for count, stamp in ticks:
        tick = int(stamp)
        window = complete_intervals(rows, tick)
        busiest = peak(window)
        print(count, dict(total(window)), 'busiest step', {k: busiest[k] for k in PEAK})
    last = int(ticks[-1][1])
    print('last wave, interval peaks including debug and late steps')
    print('offset', *PEAK[1:], *TOTAL[6:10])
    for row in rows:
        if row['peakEnd'] >= last:
            print(
                f'{(row["peakEnd"] - last) / 1e7:.3f}s',
                *(row[k] for k in PEAK[1:]),
                *(row[k] for k in TOTAL[6:10]),
            )
    print('highest recorded count', peak(rows))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    summarize(parser.parse_args().folder)
