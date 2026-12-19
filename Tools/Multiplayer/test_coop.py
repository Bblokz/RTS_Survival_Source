import unittest
from compare_coop import CASES, compare_coop


def fixture(case, side):
    duration = 45000 if case == 'CoopResume' else 220000 if case == 'CoopLoad' else 8000
    state = dict(run='demo', case=case, side=side, hash='a' * 64, rev=0, stage=1, state=2, duration=duration,
                 result=0, hq=11, phase=0, seat=3, progress=0, target=0, votes=0, skip=0, film=0)
    lines = []
    if case in ('CoopStart', 'CoopLoad') and side == 'host':
        lines.extend(f'COOP_WALLET run=demo owner={seat} radixite=600 metal=200 parts=100' for seat in (1, 2))

    def step(ms, **changes):
        state.update(changes, ms=ms, time=ms, rev=state['rev'] + 1, crc=100 + state['rev'])
        lines.append('COOP ' + ' '.join(f'{k}={v}' for k, v in state.items()))

    step(0, **({'progress': 17, 'target': 4} if case in ('CoopStart', 'CoopLoad') else {}))
    if case == 'CoopSkip':
        step(1800, votes=1, film=2)
        step(3100, votes=3, skip=3600, film=3)
        step(3600, votes=0, film=4)
    if case == 'CoopResume':
        step(1800, votes=1, film=2)
    if case == 'CoopSupply':
        for index, value in enumerate((2, 21, 212, 2121), 1):
            step(index * 1000, progress=value, target=2, stage=2 if index == 4 else 1)
    elif case == 'CoopAlarm':
        step(4000, stage=2, phase=1, progress=3)
        step(5000, phase=2, progress=4, target=10)
    else:
        step(4000, stage=2, hq=31 if case == 'CoopMissionLoss' else 11)
    if case == 'CoopResume':
        lines.append(f'COOP_CUT run=demo case={case} side={side} rev=3 crc=102 rows=20 generation=2 votes=1 bay=1 holder=2 preparation=1 remaining=20000')
    if case == 'CoopLoad':
        step(30000, phase=2)
    if case == 'CoopMissionLoss':
        step(5000, state=4, result=2, hq=33)
    else:
        step(duration, state=3, result=1)
    return lines


class MatchTests(unittest.TestCase):
    def test_valid(self):
        for case in CASES:
            with self.subTest(case=case):
                compare_coop(fixture(case, 'host'), fixture(case, 'client'), case, 'demo')

    def test_grant(self):
        host = [row.replace('metal=200', 'metal=199') for row in fixture('CoopStart', 'host')]
        with self.assertRaisesRegex(ValueError, 'opening resources'):
            compare_coop(host, fixture('CoopStart', 'client'), 'CoopStart', 'demo')

    def test_vote_on_returned_reader(self):
        guest = [row.replace('generation=2 votes=1', 'generation=2 votes=0')
                 for row in fixture('CoopResume', 'client')]
        with self.assertRaisesRegex(ValueError, 'paused reader votes'):
            compare_coop(fixture('CoopResume', 'host'), guest, 'CoopResume', 'demo')

    def test_different_bay_clock(self):
        guest = [row.replace('remaining=20000', 'remaining=19999') for row in fixture('CoopResume', 'client')]
        with self.assertRaisesRegex(ValueError, 'cut mismatch'):
            compare_coop(fixture('CoopResume', 'host'), guest, 'CoopResume', 'demo')

    def test_invalid(self):
        faults = [('target=4', 'target=3'), ('phase=2', 'phase=1'), ('duration=8000', 'duration=9000'),
                  ('hq=31', 'hq=33'), ('progress=2121', 'progress=2112'), ('votes=1', 'votes=0'),
                  ('rows=20', 'rows=19')]
        for case, (before, after) in zip(CASES, faults):
            with self.subTest(case=case), self.assertRaises(ValueError):
                logs = [[row.replace(before, after) for row in fixture(case, side)] for side in ('host', 'client')]
                compare_coop(*logs, case, 'demo')



def world_vector():
    """Format 7, schema 2 timer delta followed by a preparing supply bay."""
    from struct import pack
    from start_model import FORMAT
    timer = pack('<BIB7I', 4, 1, 7, 2, 100, 8000, 0, 1000, 0, 8100)
    part = pack('<BIIBBIB', 1, 1, 2, 0, 1, 200, 1) + timer
    mission = pack('<HIH', 2, 2, len(part)) + part
    bay = pack('<IBBBQBBHiQ', 5, 2, 0, 1, 8000, 2, 1, 32000, -100, 200)
    bay += 2 * pack('<IQBB', 0, 0, 0, 0)
    assert max(len(mission), len(bay)) < 128
    return bytes([FORMAT, 7, len(mission)]) + mission + bytes([8, len(bay)]) + bay


class CoopWireTests(unittest.TestCase):
    def test_ordered_world(self):
        from pathlib import Path
        expected = Path(__file__).with_name('coop_known_bytes.txt').read_text().strip()
        self.assertEqual(world_vector().hex().upper(), expected)


if __name__ == '__main__':
    unittest.main()
