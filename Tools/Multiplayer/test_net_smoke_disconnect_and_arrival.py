"""Regression fixtures for refusal teardown and replicated runtime arrivals."""
from collections import defaultdict
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from compare_net_smoke_m3 import compare, read
from compare_net_smoke_runtime import ARRIVE_CHECK_NAME, write_runtime_checks
from test_net_smoke_m3 import fixture

CASE = 'StartBadChecksum'
PREFIX = '[2026.12.18-21.29.11:237][ 89]LogNet: Error: UEngine::BroadcastNetworkFailure: FailureType = '
DRIVER = ', Driver = Name:GameNetDriver Def:GameNetDriver IpNetDriver_0'
CLOSE = PREFIX + 'FailureReceived, ErrorString = Host closed the connection.' + DRIVER
LOST = PREFIX + 'ConnectionLost, ErrorString = Your connection to the host has been lost.' + DRIVER


class Refusal(unittest.TestCase):
    def check_logs(self, suffix, before='', side='client', case=CASE, change=None):
        with TemporaryDirectory() as folder:
            logs = []
            for peer in ('host', 'client'):
                lines = ['RTS_NET_SMOKE ' + event for event in fixture(peer, case)]
                if peer == side:
                    lines = [before] + lines + suffix
                data = '\n'.join(lines)
                if change and change[0] == peer:
                    data = data.replace(*change[1:])
                (Path(folder) / (peer + '.log')).write_text(data, encoding='utf8')
                logs.append(read(Path(folder), peer, set(), case, 'test'))
            compare(*logs, case, 'test')

    def test_exact_close(self):
        for suffix in ([], [CLOSE], [LOST], [CLOSE, LOST], [CLOSE, LOST.replace(':237', ':238')]):
            self.check_logs(suffix)

    def test_wrong_context(self):
        for options in (dict(before=CLOSE), dict(before=LOST), dict(side='host'), dict(case='Start')):
            with self.assertRaises(ValueError):
                self.check_logs([CLOSE], **options)
        for peer in ('host', 'client'):
            for key in ('expected', 'observed'):
                with self.assertRaises(ValueError):
                    self.check_logs([CLOSE], change=(peer, key+'=Checksum', key+'=Format'))

    def test_unrelated_errors(self):
        for suffix in ([LOST, LOST], [CLOSE, CLOSE], [CLOSE, LOST, LOST], [CLOSE.replace('closed', 'reset')],
                       [CLOSE, LOST.replace('_0', '_1')], [LOST.replace('lost.', 'lost!')],
                       [CLOSE, LOST.replace('[ 89]', '[ 90]')], [CLOSE, PREFIX + 'Timeout']):
            with self.assertRaises(ValueError):
                self.check_logs(suffix)


class Arrival(unittest.TestCase):
    def checks(self, drive=None, spawn=False, arrive=False):
        sides = {side: defaultdict(list) for side in ('host', 'client')}
        if drive:
            sides['host'][drive].append('started=1')
        if spawn:
            for time in (1, 10):
                sides['host']['UNIT'].append(f'key=N:1 origin=local repl=1 class=Tank kind=vehicle t={time}')
        if arrive:
            sides['client']['UNIT'].append('key=N:1 class=Tank kind=vehicle t=2')
        out = []
        write_runtime_checks(sides, out)
        return [line.split()[2] for line in out if ARRIVE_CHECK_NAME in line]

    def test_scope_and_arrival(self):
        self.assertEqual(self.checks(), ['SKIP'])
        self.assertEqual(self.checks(spawn=True), ['FAIL'])
        for drive in ('DRIVE', 'SQUADDRIVE', 'SCALEDRIVE', 'FIGHT_TOTAL'):
            self.assertEqual(self.checks(drive), ['FAIL'])
            self.assertEqual(self.checks(drive, True), ['FAIL'])
            self.assertEqual(self.checks(drive, True, True), ['PASS'])


if __name__ == '__main__':
    unittest.main()
