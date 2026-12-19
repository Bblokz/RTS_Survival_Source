import unittest
from compare_p1 import CASES, compare_p1


def fixture(case, side):
    events = []

    def emit(check, number, value, stamp=1):
        events.append((stamp, check, number, value))

    emit('Stage', 1, 2)
    if case == 'CoopStages':
        for stage in range(1, 17):
            if stage not in (1, 3):
                emit('Stage', stage, 1)
            if stage != 1:
                emit('Stage', stage, 2)
            emit('Stage', stage, 4 if stage in (4, 5) else 3)
        assets = [key for key in range(1, 26) if key not in (7, 14)]
        for sequence, asset in enumerate(assets, 1):
            emit('Cue', sequence, asset)
        for key in range(1, 21):
            emit('UI', key, key, 41000 + (key-1)*5000)
        for key in range(1, 31):
            stamp = 42000 + (key-1)*1000
            emit('Timer', key, stamp-2000, stamp)
        for key, seat in enumerate((2, 2, 1, 1, 1, 2), 1):
            emit('Grant', key, seat)
        emit('Repair', 1, 1, 35000)
    if case == 'CoopRestore':
        emit('Cut', 500, 819)
        emit('Issued', 5, 1, 13000)
        emit('Grant', 5, 1, 13000)
        emit('Cue', 1, 3)
        emit('Replay', 0, 0, 10000)
    elif case == 'CoopEndOptional':
        emit('Stage', 13, 3)
        emit('Grant', 1, 1)
    else:
        if case in ('CoopEndRelay', 'CoopEndTie'):
            emit('Stage', 7, 3)
            emit('EnemyHQ', 3, 1)
        if case in ('CoopEndHost', 'CoopEndGuest'):
            emit('Order', 1 if case == 'CoopEndHost' else 2, 1, 5000)
        reason = 1 if case in ('CoopEndRelay', 'CoopStages') else 3
        emit('Homes', reason, reason)
        emit('Result', 12, reason, 156000 if case == 'CoopStages' else 10000)
    emit('Safety', 0, 0, 170000)
    lines = ['M3 check=Release run=test']
    for sequence, (stamp, check, number, value) in enumerate(sorted(events, key=lambda e: e[0]), 1):
        generation = 2 if side == 'client' and case == 'CoopRestore' and stamp >= 9000 else 1
        lines.append(f'P1 run=test case={case} side={side} round={generation} generation={generation} '
                     f'tick=1 ms={stamp} sequence={sequence} check={check} id={number} value={value}')
    return lines + ['RESULT PASS run=test']


class Compare(unittest.TestCase):
    def test_all_cases(self):
        for case in CASES:
            compare_p1(fixture(case, 'host'), fixture(case, 'client'), case, 'test')

    def test_corruption(self):
        for case, before, after in [
                ('CoopStages', 'run=test', 'run=old'),
                ('CoopStages', 'UI id=4 value=4', 'UI id=4 value=3'),
                ('CoopStages', 'Timer id=1 value=40000', 'Timer id=1 value=39899'),
                ('CoopStages', 'check=Stage id=2', 'check=Stage id=3'),
                ('CoopStages', 'Cue id=2', 'Cue id=1'),
                ('CoopStages', 'Repair id=1', 'Repair id=2'),
                ('CoopStages', 'Safety id=0', 'Safety id=1'),
                ('CoopEndHost', 'Order id=1', 'Order id=2'),
                ('CoopEndGuest', 'Order id=2 value=1', 'Order id=2 value=0'),
                ('CoopEndTie', 'Result id=12 value=3', 'Result id=12 value=1'),
                ('CoopEndOptional', 'Grant id=1', 'Grant id=2'),
                ('CoopEndRelay', 'EnemyHQ id=3 value=1', 'EnemyHQ id=3 value=0'),
                ('CoopRestore', 'Replay id=0', 'Replay id=1'),
                ('CoopRestore', 'Cut id=500', 'Cut id=501'),
                ('CoopRestore', 'Issued id=5 value=1', 'Issued id=5 value=2'),
                ('CoopRestore', 'RESULT PASS', 'RESULT FAIL')]:
            with self.subTest(case=case, before=before):
                host, client = [fixture(case, side) for side in ('host', 'client')]
                target = host if before.startswith(('Order', 'EnemyHQ', 'Issued')) else client
                target[:] = [line.replace(before, after) for line in target]
                with self.assertRaises(ValueError):
                    compare_p1(host, client, case, 'test')

    def test_omissions(self):
        for case in CASES:
            host, client = [fixture(case, side) for side in ('host', 'client')]
            for bad in ([], client[1:], client[:-1], client[:2] + client[3:], client + client):
                with self.assertRaises(ValueError):
                    compare_p1(host, bad, case, 'test')


if __name__ == '__main__':
    unittest.main()
