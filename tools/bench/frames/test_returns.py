import csv
import io
from pathlib import Path
import tempfile
import unittest

import host
import returns


class TripTest(unittest.TestCase):
    def test_one_outdoor_move(self):
        ends = [1, 21, 22, 24, 26]
        rows = [returns.frames.Frame(t, t, 0, 0, int(i in (1, 2))) for i, t in enumerate(ends)]
        self.assertEqual(returns.transition(rows, ends, 'ready', 2, 25, 1000), ('ready', 20, 3, 22))
        for start, stop, hz in ((2, 25, 0), (0, 25, 1000), (21, 25, 1000), (2, 22, 1000),
                                (2, 26, 1000), (25, 2, 1000)):
            with self.assertRaises(ValueError):
                returns.transition(rows, ends, 'ready', start, stop, hz)
        with self.assertRaises(ValueError):
            returns.transition(rows, ends[:-1], 'ready', 2, 25, 1000)

    def test_pool_complete_intervals(self):
        def pair(start, duration):
            return (returns.frames.Frame(start, start, 0, 0, 0),
                    returns.frames.Frame(start+duration, start+duration, 0, 0, 0))
        data = [('market', 15, [pair(0, 100)]), ('woods1', 17, [pair(150, 5)]),
                ('repeat1', 18, [pair(250, 12)]), ('woods2', 23, [pair(350, 10), pair(360, 12)]),
                ('repeat2', 20, [pair(450, 21)])]
        self.assertEqual(returns.repeated(data[:3], 1000), {})
        groups = returns.repeated(data, 1000)
        self.assertEqual(list(groups), ['woods', 'repeat'])
        self.assertEqual(groups['woods']['mean'], 9)
        self.assertEqual(groups['woods']['worst'], 12)
        self.assertEqual(groups['woods']['load_mean'], 20)
        self.assertEqual(groups['repeat']['load_worst'], 20)
        self.assertEqual(groups['repeat']['over'], 1)
        with self.assertRaises(ValueError):
            returns.repeated(data + [('woods3', 10, [])], 1000)

    def test_move_clock(self):
        names = ['ready', 'first', 'market', *returns.MOVES, 'done']
        marks = {name: i*100 for i, name in enumerate(names)}
        def sample(t, menu=0):
            return returns.frames.Frame(t-1, t, 0, 0, menu)
        rows = [sample(280), sample(304), sample(357, 1), sample(360, 1), sample(377),
                sample(599), sample(630, 1), sample(656), sample(800)]
        self.assertEqual(returns.changes(rows, marks, 1000), [('out', 53., 20., 77.), ('back', 31., 26., 56.)])
        for bad in (rows[1:], rows[:-1], rows[:2] + rows[4:], rows[:5] + [sample(380, 1)] + rows[5:],
                    [sample(299, 1)] + rows[1:]):
            with self.assertRaises(ValueError):
                returns.changes(bad, marks, 1000)

    def test_first_move_requires_complete_menu_edges_and_matching_loads(self):
        names = ['ready', 'first', 'market', *returns.MOVES, 'done']
        marks = {name: 10+i*100 for i, name in enumerate(names)}
        def sample(t, menu=0):
            return returns.frames.Frame(t-1, t, 0, 0, menu)
        rows = [sample(5), sample(63, 1), sample(70), sample(300), sample(340, 1), sample(360),
                sample(600), sample(630, 1), sample(670), sample(740)]
        spans = returns.changes(rows, marks, 1000, include_first=True)
        self.assertEqual(spans, [('ready', 58., 7., 60.), ('out', 40., 20., 50.), ('back', 30., 40., 60.)])
        self.assertEqual(returns.changes(rows, marks, 1000), spans[1:])
        for bad in (rows[1:], [sample(5, 1)]+rows[1:], rows[:1]+rows[2:], rows[:2]+rows[3:]):
            with self.assertRaises(ValueError):
                returns.changes(bad, marks, 1000, include_first=True)
        with self.assertRaisesRegex(ValueError, 'one load'):
            returns.print_changes(rows, marks, 1000, [(50, 0, 0)]*2)
        with self.assertRaisesRegex(ValueError, 'frequency'):
            returns.changes(rows, marks, 0)

    def test_round_trips(self):
        for count in (1, 2, 6, 12):
            text = returns.scenario(returns.BASE.read_text(), count)
            names = [s.split()[1] for s in text.splitlines() if s.startswith('mark ')]
            commands = {s.split()[1] for s in text.splitlines() if s.startswith('console-at ')}
            self.assertTrue(commands <= set(names))
            self.assertEqual(len(names), len(set(names)))
            marks = {name: n for n, name in enumerate(names)}
            trips = returns.visits(marks)
            self.assertEqual(len(trips), 1 + 2 * count)
            self.assertEqual(trips[0], ('market', 'out1'))
            self.assertEqual(trips[-1], (f'repeat{count}', 'done'))
            self.assertEqual(text.count('coc ICMarketDistrict01'), count+1)
            self.assertEqual(text.count('cow Tamriel -27 -3'), count)
            marks.pop('woods1')
            with self.assertRaises(ValueError):
                returns.visits(marks)
        for n in (0, 13):
            with self.assertRaises(ValueError):
                returns.scenario(returns.BASE.read_text(), n)

    def test_original_and_events(self):
        labels = ['ready', 'first', 'market', *returns.MOVES, 'done']
        marks = {k: i for i, k in enumerate(labels)}
        self.assertEqual(returns.visits(marks)[1], ('woods', 'back'))
        event = ('Load trace: a load starts at frame 5\n'
                 'Load trace: the load took 24.5 ms - 10 passes of the main loop, 2 presents, 0 world renders\n')
        log = event * 2 + ''.join('HandScript: mark ' + m + ' (t=5)\n' + event for m in ['ready', 'out', 'back'])
        self.assertEqual(returns.loads(log, marks), [(24.5, 10, 2)] * 5)
        for bad in [log+event, log[:-len(event)], log.replace('mark out', 'mark market')]:
            with self.assertRaises(ValueError):
                returns.loads(bad, marks)

    def test_long_load_trace(self):
        names = ['ready', 'out1', 'back1', 'out2', 'back2', 'out3', 'back3']
        marks = {name: n for n, name in enumerate(names)}
        start = 'Load trace: a load starts at frame 7\n'
        end = 'Load trace: the load took 24.5 ms - 10 passes of the main loop, 2 presents, 0 world renders\n'
        def trace(count):
            events = (start + end)*2
            for i, name in enumerate(names, 2):
                events += f'HandScript: mark {name} (t=5)\n' + start*(i < count) + end
            return events
        good = trace(6)
        for log in (good, trace(9)):
            self.assertEqual(returns.loads(log, marks), [(24.5, 10, 2)]*9)
        for bad in [trace(5), trace(7), good + start, good + end, good[:-len(end)],
                    good.replace(start, '', 1), good.replace(start, start + start, 1),
                    good.replace('mark out3', 'mark out2'), good.replace(end, 'HandScript: mark ready (t=5)\n' + end, 1)]:
            with self.assertRaises(ValueError):
                returns.loads(bad, marks)

    def test_missing_fields_at_exit_and_invalid_samples(self):
        def read(rows):
            target = io.StringIO()
            w = csv.writer(target)
            w.writerow(host.HEADER)
            w.writerows(rows)
            target.seek(0)
            return returns.observations(target, {'ready': 11, 'done': 20})
        a, b = [10, 42, 30, 20, 33, 0, 5, 21], [20, 42, 30, 20, 33, 0, 6, 22]
        zombie = [21, 42, '', '', '', '', 6, 22]
        self.assertEqual(len(read([a, b, zombie])), 2)
        for rows in ([], [b], [a, zombie], [a, b, a], [a, [21, 43]+b[2:]],
                     [a, [21, 42]+b[2:7]+[1]], [a, [2*returns.RATE+10]+b[1:]]):
            with self.assertRaises(ValueError):
                read(rows)


class HostTest(unittest.TestCase):
    def test_slot_and_process(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            args = ['run', '--parallel', '--headless', '--exclusive', '--artifact-root', tmp]
            self.assertEqual(host.destination(args), root)
            for missing in args[1:-1]:
                with self.assertRaises(ValueError):
                    host.destination([v for v in args if v != missing])
            self.assertIsNone(host.game(root))
            (root / 'trip/20261228-122300-slot2').mkdir(parents=True)
            slot = root / 'slot-2/game'
            slot.mkdir(parents=True)
            self.assertEqual(host.game(root, root), slot)
            with self.assertRaises(ValueError):
                host.destination(args)
            for name, folder, binary in [('1', root, 'Oblivion.exe'), ('2', slot, 'Other.exe'),
                                         ('3', slot, r'Z:\slot\OBLIVION.exe')]:
                p = root / name
                p.mkdir()
                (p / 'cwd').symlink_to(folder)
                (p / 'cmdline').write_bytes(binary.encode() + b'\0')
            self.assertEqual(host.locate(slot, root), root / '3')
            (root / 'trip/20261228-122303-slot3').mkdir()
            with self.assertRaises(ValueError):
                host.game(root, root)

    def test_exiting_game_without_an_address_space(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'io').write_text('read_bytes: 4096\n')
            (root/'status').write_text('State:\tR (running)\n')
            prefix = '123 (game) R ' + '0 ' * 19
            for tail in ('100 0','0 42','0'):
                (root/'stat').write_text(prefix+tail)
                with self.assertRaises(KeyError):
                    host.sample(root, root)
            (root/'stat').write_text(prefix+'0 0')
            self.assertIsNone(host.sample(root, root))
            (root/'status').write_text('VmSwap:\t0 kB\n')
            with self.assertRaises(KeyError):
                host.sample(root, root)

    def test_cpu_ticks_and_terminated_process(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'stat').write_text('123 (name with ) spaces) R ' + '0 ' * 10 + '100 22 17')
            (root / 'status').write_text(''.join(f'{k}:\t10 kB\n' for k in host.MEMORY))
            (root / 'io').write_text('read_bytes: 4096\n')
            row = host.sample(root, root, root/'no-ac')
            self.assertEqual(row[2:8], (10, 10, 10, 10, 122, 4096))
            self.assertEqual(len(row), len(host.HEADER))
            self.assertEqual(row[8:], ('',)*(len(host.DEVICE)+1+len(host.HWMON)))
            other = root / 'hwmon/hwmon0'
            other.mkdir(parents=True)
            (other / 'name').write_text('nvme')
            self.assertIsNone(host.sensors(root))
            amd = root / 'hwmon/hwmon3'
            amd.mkdir()
            (amd / 'name').write_text('amdgpu\n')
            (amd / 'freq1_input').write_text('920000000')
            (amd / 'temp1_input').write_text('59000')
            (amd / 'power1_average').write_text('12500000')
            self.assertEqual(host.sample(root, root, root/'no-ac', amd)[-1], '')
            (amd / 'power1_cap').write_text('15000000')
            self.assertEqual(host.sensors(root), amd)
            row = host.sample(root, root, root/'no-ac', host.sensors(root))
            self.assertEqual(row[-4:], (920000000, 59000, 12500000, 15000000))
            (root / 'stat').write_text('123 (exiting) Z 0')
            self.assertIsNone(host.sample(root, root))


if __name__ == '__main__':
    unittest.main()
