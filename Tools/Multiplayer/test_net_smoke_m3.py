"""Positive and single-fault S1 log fixtures. Run with python -B test_net_smoke_m3.py."""
import unittest
from compare_net_smoke_m3 import compare, FAULTS, FROZEN
from compare_net_smoke_slots import fixture_digest


def fixture(side, case='Start', delta=0):
    host = side == 'host'
    lines = ['HOST_LISTENING run=test map=fixture'] if host else []
    seq = 0

    def row(kind, value=1, expected=1, extra=''):
        nonlocal seq
        seq += 1
        lines.append(f'M3 run=test case={case} side={side} round=1 generation=1 tick=0 host_ms=21000 '
                     f'sequence={seq} check={kind} expected={expected} observed={value} {extra}')

    for index in range(125):
        row('Frozen', 0, 0, f'local_us={100000*index} ' + ' '.join(f'{key}=0' for key in FROZEN))
    row('Ping', 0, 0)
    row('Seed', 7)
    row('Hold', 12000000)
    report = dict(seats=fixture_digest(case), viewer=1 if host else 2,
                  protocol=20, format=7, mask=15, classes=3, loaded=3, count=10, checksum=99,
                  mode=int(case not in ('StartOff', 'SlotsOff')), epoch=1, package='p', setup='s', manifest='m',
                  samples=12, rtt=0, error=0)
    if case.startswith('StartBad') and not host:
        report[FAULTS[case[8:]]] ^= 1
    row('Ready', extra=' '.join(f'{k}={v}' for k, v in report.items()))
    if case.startswith('StartBad'):
        row('Refusal', case[8:], case[8:], 'begun=0 fires=0 world=0')
    else:
        row('Commit', 20000000, 20000000)
        row('Release', 20000000+delta, 20000000)
        if host and case != 'StartOff':
            row('TickZero')
        row('BeginPlay')
        lines[-1] = lines[-1].replace('host_ms=21000', 'host_ms=20100')
        row('Simulation')
        lines[-1] = lines[-1].replace('tick=0 host_ms=21000', 'tick=1 host_ms=20300')
        if case == 'Lobby':
            row('LobbyApplied')
            lines[-1] = lines[-1].replace('tick=0', 'tick=1')
        if host:
            row('SecondAdmission', 'MatchRunning')
            lines.append('MOVEWHY sent_first=1')
        else:
            if case != 'StartOff':
                row('Applied')
            lines.append('MOVE applied=1')
    lines.append(f'RESULT PASS run=test side={side} checks_failed=0 ensures=0 digests=0')
    return lines


class StartTests(unittest.TestCase):
    def test_scenarios(self):
        for case in ['Start', 'StartHost', 'StartOff', 'Standard'] + ['StartBad'+key for key in FAULTS]:
            compare(fixture('host', case), fixture('client', case), case, 'test')
            if case.startswith('StartBad'):
                for bad in ('observed=wrong', 'world=1', 'begun=1', 'fires=1'):
                    client = fixture('client', case)
                    client[-2] += ' ' + bad
                    with self.assertRaises(ValueError):
                        compare(fixture('host', case), client, case, 'test')

    def test_integrated(self):
        from test_net_smoke_lobby import fixture as lobby
        from compare_net_smoke_slots import CASES, criteria, fixture_digest
        for case in ('Lobby', 'LobbyBadHash') + CASES:
            pair = []
            for side in ('host', 'client'):
                lines = fixture(side, case)
                if case == 'Lobby':
                    lines = lobby(side, case)[:-2] + lines
                elif case == 'LobbyBadHash':
                    lines = lobby(side, case)
                else:
                    sequence = sum(line.startswith('M3 ') for line in lines)
                    values = dict(criteria(case, side), SlotDigest=fixture_digest(case))
                    for key, value in values.items():
                        sequence += 1
                        lines.insert(-1, f'M3 run=test case={case} side={side} round=1 generation=1 tick=1 '
                                     f'host_ms=21000 sequence={sequence} check={key} expected={value} observed={value}')
                pair.append(lines)
            compare(*pair, case, 'test')
            if case == 'Lobby':
                with self.assertRaises(ValueError):
                    client = [line + ' observed=0' if 'check=LobbyApplied ' in line else line for line in pair[1]]
                    compare(pair[0], client, case, 'test')
                for wrong in ('seats=' + fixture_digest('SlotsCamo'), 'viewer=1'):
                    client = [line + ' ' + wrong if 'check=Ready ' in line else line for line in pair[1]]
                    with self.assertRaises(ValueError):
                        compare(pair[0], client, case, 'test')
            with self.assertRaises(ValueError):
                if case == 'LobbyBadHash':
                    pair[1].insert(-1, 'DIGEST unexpected')
                elif case == 'Lobby':
                    pair[1] = [row for row in pair[1] if 'check=Commit' not in row]
                else:
                    pair[1][-2] = pair[1][-2].replace('tick=1', 'tick=0')
                compare(*pair, case, 'test')


    def test_first_tick(self):
        for tick in ('tick=0 host_ms=20300', 'tick=1 host_ms=20601', 'tick=1 host_ms=20751'):
            client = [line.replace('tick=1 host_ms=20300', tick) for line in fixture('client')]
            with self.assertRaises(ValueError):
                compare(fixture('host'), client, 'Start', 'test')
        late = lambda side: [line.replace('host_ms=20300', 'host_ms=20751') for line in fixture(side)]
        with self.assertRaisesRegex(ValueError, 'lateness_us=751000 .*max_us=750000'):
            compare(late('host'), late('client'), 'Start', 'test')

    def test_deadlines(self):
        for loss, limit in ((False, 50000), (True, 100000)):
            compare(fixture('host'), fixture('client', delta=limit), 'Start', 'test', loss)
            for delta in (-1, limit+1):
                with self.assertRaises(ValueError):
                    compare(fixture('host'), fixture('client', delta=delta), 'Start', 'test', loss)

    def test_faults(self):
        for side in ('client', 'host'):
            def reject(change):
                host, client = fixture('host'), fixture('client')
                change(host if side == 'host' else client)
                with self.assertRaises(ValueError):
                    compare(host, client, 'Start', 'test')

            def replace(find, value):
                def change(lines):
                    index = next(i for i, line in enumerate(lines) if find in line)
                    lines[index] = lines[index].replace(find, value)
                reject(change)

            for key in FROZEN:
                replace(f'{key}=0', f'{key}=1')
            for word in ('Ready', 'Release', 'Simulation', 'BeginPlay', 'Ping', 'Commit', 'Hold',
                         'TickZero' if side == 'host' else 'Applied'):
                reject(lambda lines: lines.pop(next(i for i, line in enumerate(lines) if 'check='+word in line)))
                reject(lambda lines: lines.append(next(line for line in lines if 'check='+word in line)))
            for key in ('DIGEST', 'MOVE', 'STATE', 'SIMULATION', 'FIGHT_EVENT'):
                reject(lambda lines: lines.insert(0, key+' t=1'))
            for field in ('protocol', 'format', 'mask', 'classes', 'count', 'checksum', 'loaded', 'mode',
                          'samples', 'epoch', 'package', 'manifest', 'setup'):
                replace(' '+field+'=', ' '+field+'=9')
            for key in ('run=test', 'case=Start', 'generation=1', 'round=1', 'sequence=1', 'ensures=0'):
                replace(key, key+'2')
            replace('RESULT PASS', 'RESULT FAIL')
            replace('observed=20000000', 'observed=20000001')
            replace('error=0', 'error=50001')
            replace('observed=7', 'observed=8')
            if side == 'host':
                replace('sent_first=1', 'sent_first=0')
                replace('observed=MatchRunning', 'observed=Accepted')
                reject(lambda lines: lines.pop(0))
            else:
                replace('observed=12000000', 'observed=11999999')
                replace('applied=1', 'applied=0')


if __name__ == '__main__':
    unittest.main()
