"""Regression checks for the merged start, lobby and slot review."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from compare_net_smoke_m3 import limits, read


class ReviewTests(unittest.TestCase):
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
