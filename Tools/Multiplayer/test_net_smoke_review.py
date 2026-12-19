"""Regression checks for the merged start, lobby and slot review."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from compare_net_smoke_m3 import limits, read


class ReviewTests(unittest.TestCase):
    def test_independent_guest_boot_counts(self):
        stamp = '[2026.12.18-20.21.22:123][ 10]'
        signature = 'LogTest: Error: One per boot'
        baseline = {signature: {'match.client': 1}}
        with TemporaryDirectory() as folder:
            for name in ('client-first.log', 'client-return.log'):
                (Path(folder)/name).write_text(stamp+signature+'\n', encoding='utf8')
            read(Path(folder), 'client', baseline, case='ResumeProcess')
            (Path(folder)/'client-return.log').write_text((stamp+signature+'\n')*2, encoding='utf8')
            with self.assertRaisesRegex(ValueError, r'client-return.log observed=2 limit=1'):
                read(Path(folder), 'client', baseline, case='ResumeProcess')

    def test_camera_boundary(self):
        from compare_net_smoke_fight import off_camera
        switches = [{'_ordinal': 10, 'render': '60.004'}, {'_ordinal': 20, 'render': '90.001'}]
        for index, away in [(9, False), (11, True), (19, True), (21, False)]:
            self.assertEqual(away, off_camera({'_ordinal': index, 'stamp': '60003', 'late': '0.00135'}, switches))

    def test_diagnostic(self):
        baseline = limits()
        signature = next(key for key in baseline if 'M_StochasticDecisionTree' in key)
        maximum = baseline[signature]['match.host']
        stamp = '[2026.12.18-20.21.22:123][ 10]'
        with TemporaryDirectory() as folder:
            def check(text, count=1, side='host', profile='match', case=''):
                (Path(folder) / (side + '.log')).write_text((stamp + text + '\n') * count, encoding='utf8')
                read(Path(folder), side, baseline, case=case, fixture=profile)
            check(signature, maximum)
            for case, peak in [('OrdersLive', 17), ('OwnerLive', 17), ('VisionLive', 10),
                               ('ResumeProcess', 14), ('ResumeTakeover', 10)]:
                limit = peak + max(2, (peak+1)//2)
                check(signature, limit, case=case)
                with self.assertRaisesRegex(ValueError, 'error_count'):
                    check(signature, limit+1, case=case)
            for args in [(signature, maximum+1), (signature, 1, 'client'), (signature, 1, 'host', 'refusal'),
                         (signature, 1, 'host', 'match', 'LobbyBadHash'),
                         (signature.replace('M_StochasticDecisionTree', 'M_Unrelated'),),
                         (signature.replace('EnsureStochasticDecisionTreeIsValid', 'DifferentFunction'),),
                         (signature.splitlines()[0],), (signature + '\n[additional context]',)]:
                with self.subTest(args=args), self.assertRaises(ValueError):
                    check(*args)

    def test_combat_limits(self):
        from derive_m3_error_limits import bound
        baseline = limits()
        signature = next(key for key in baseline if key.endswith('::Scavengers'))
        self.assertEqual({'fight.host': 3}, baseline[signature])
        self.assertEqual(48, bound(signature, 'fight', 32))
        self.assertEqual(1, bound('LogRTS: Error: startup', 'fight', 1))
        with TemporaryDirectory() as folder:
            path = Path(folder)
            entry = '[2026.12.18-23.33.49:576][238]' + signature + '\n'
            (path / 'host.log').write_text(entry * 3, encoding='utf8')
            excess = []
            read(path, 'host', baseline, fixture='fight', excess=excess)
            self.assertFalse(excess)
            (path / 'host.log').write_text(entry * 7, encoding='utf8')
            read(path, 'host', baseline, fixture='fight', excess=excess)
            self.assertEqual(['fight.host observed=7 limit=3 ' + signature.replace('\n', ' | ')], excess)
            with self.assertRaisesRegex(ValueError, 'unexpected_error combined.host observed=7 limit=0'):
                read(path, 'host', baseline, fixture='combined', excess=excess)

    def test_standalone_logout_fast_path(self):
        # Even a successful early-out inside the lobby lookup would add work to every solo logout.
        source = Path(__file__).resolve().parents[2] / 'RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.cpp'
        logout = source.read_text(encoding='utf8').split('void URTSNetMatchBootstrap::OnGuestLogout(')[1]
        self.assertRegex(logout, r'^[^{]*\{\s*if \(not bM_CountedWorld \|\|[^{]+\{\s*return;')


if __name__ == '__main__':
    unittest.main()
