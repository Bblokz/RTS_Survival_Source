import tempfile
import unittest
from collections import defaultdict
from pathlib import Path

from compare_net_smoke_m3 import read, limits
from compare_net_smoke_runtime import write_runtime_checks

HEADER = '[2026.01.01-12.00.00:000][  1]'


class AuditChecks(unittest.TestCase):
    def test_arrival_always_reported(self):
        sides = {side: defaultdict(list) for side in ('host', 'client')}
        output = []
        write_runtime_checks(sides, output)
        self.assertIn('RTS_NET_SMOKE STATE_CHECK SKIP state_runtime_actors_arrive '
                      'not judged (no drive or host runtime actors)', output)
        sides['host']['DRIVE'].append('started')
        output.clear()
        write_runtime_checks(sides, output)
        self.assertTrue(any('FAIL state_runtime_actors_arrive' in row for row in output))

    def test_unrelated_error_preserves_coop_rows(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'host.log'
            log.write_text(HEADER + 'LogRTS: Error: new failure\n' + HEADER +
                           'LogTemp: Display: RTS_NET_SMOKE LIVE sample seen=1\n')
            diagnostics = []
            events = read(log.parent, 'host', limits(), diagnostics=diagnostics)
            self.assertIn('LIVE sample seen=1', events)
            self.assertIn('new failure', diagnostics[0])

    def test_verified_voice_rate(self):
        signature = ("LogRTS: Error: Cannot find voice-line type 'ERTSVoiceLine::Stressed' in FUnitVoiceLinesData\n"
                     " for unit voice line type: ERTSVoiceLineUnitType::LightJagers")
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'host.log'
            for seconds, count, bound in [(100, 7, 10), (100, 11, 10), (30, 4, 3)]:
                log.write_text((HEADER + signature + '\n') * count + HEADER +
                               f'LogTemp: Display: RTS_NET_SMOKE FIGHT_TOTAL stamp={seconds}\n')
                excess = []
                read(log.parent, 'host', limits(), fixture='fight', excess=excess)
                self.assertEqual(bool(excess), count > bound)
                if excess:
                    self.assertIn(f'observed={count} limit={bound}', excess[0])
            log.write_text(log.read_text().replace('LightJagers', 'OtherUnit'))
            with self.assertRaisesRegex(ValueError, 'unexpected_error'):
                read(log.parent, 'host', limits(), fixture='fight')
