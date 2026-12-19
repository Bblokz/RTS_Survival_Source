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

    def test_spike(self):
        data = self.sample(owner=[0]*119+[10001])
        line = 'PERF_SPIKE key=owner frame=120 us10=10001 cause=capture phase='
        for phase in ('startup', 'restore', 'takeover'):
            compare_costs(data+[line+phase], self.sample())
        with self.assertRaisesRegex(ValueError, 'frame=120 cause=capture'):
            compare_costs(data+[line+'play'], self.sample())
        with self.assertRaisesRegex(ValueError, 'missing_trace'):
            compare_costs(data, self.sample())
        compare_costs(self.sample(vision=[0]*113+[1800]*7), self.sample(owner=[0]*113+[1500]*7))

    def test_work_frame_edges(self):
        for side, vision in enumerate((180, 150)):
            for key, limit in dict(owner=150, vision=vision, paint=15, **dict.fromkeys(COOP, 24)).items():
                def endpoint(cost):
                    return self.sample(**{'mission': [1]*120, key: [0]*113+[cost]*7})
                pair = [self.sample(mission=[1]*120) for _ in range(2)]
                pair[side] = endpoint(limit*10)
                compare_costs(*pair, True)
                pair[side] = endpoint(limit*10+1)
                with self.assertRaisesRegex(ValueError, 'p95='):
                    compare_costs(*pair, True)

    def test_missing(self):
        with self.assertRaises(ValueError):
            compare_costs([], [])
