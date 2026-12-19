import unittest
from compare_match_costs import COOP, compare_costs


class CostTests(unittest.TestCase):
    def sample(self, **overrides):
        return [f'PERF {key} ' + ','.join(map(str, overrides.get(key, [0]*120))) + ','
                for key in (*COOP, 'frame', 'owner', 'vision', 'paint')]

    def test_idle(self):
        compare_costs(self.sample(), self.sample())
        active = self.sample(mission=[1]*120)
        compare_costs(active, active, True)
        with self.assertRaisesRegex(ValueError, 'host.mission'):
            compare_costs(active, self.sample())

    def test_limits(self):
        for key in (*COOP, 'owner', 'vision', 'paint'):
            for bad in ([10000]*120, [0]*113+[2000]*7):
                with self.subTest(key=key), self.assertRaisesRegex(ValueError, 'guest.'+key):
                    compare_costs(self.sample(mission=[1]*120),
                                  self.sample(**{'mission': [1]*120, key: bad}), True)

    def test_missing(self):
        with self.assertRaises(ValueError):
            compare_costs([], [])
