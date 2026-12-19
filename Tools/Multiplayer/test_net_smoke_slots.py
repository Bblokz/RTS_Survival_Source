import unittest

from compare_net_smoke_slots import CASES, compare_pair, compare_slots, criteria, fixture_digest


class SlotChecks(unittest.TestCase):
    def test_cases(self):
        for case in CASES:
            for side in ('host', 'client'):
                mode = int(case != 'SlotsOff')
                expected = criteria(case, side)
                expected['SlotDigest'] = fixture_digest(case)
                rows = [dict(check=key, expected=value, observed=value) for key, value in expected.items()]
                self.assertEqual(compare_slots(rows, case, side, mode), fixture_digest(case))
                self.assertRaises(ValueError, compare_slots, rows, case, side, 1-mode)
                self.assertRaises(ValueError, compare_slots, [], case, side, mode)
                for index, row in enumerate(rows):
                    with self.subTest(case=case, side=side, key=row['check']):
                        missing = rows[:index] + rows[index+1:]
                        self.assertRaises(ValueError, compare_slots, missing, case, side, mode)
                        self.assertRaises(ValueError, compare_slots, rows + [row], case, side, mode)
                        for change in (dict(observed='bad'), dict(expected='bad'),
                                       dict(observed='bad', expected='bad')):
                            bad = rows[:index] + [dict(row, **change)] + rows[index+1:]
                            self.assertRaises(ValueError, compare_slots, bad, case, side, mode)
                self.assertRaises(ValueError, compare_slots, rows[::-1], case, side, mode)
                self.assertRaises(ValueError, compare_slots, rows + [dict(row, check='SlotUnknown')], case, side, mode)

    def test_peer_digest(self):
        compare_pair('A' * 64, 'A' * 64)
        self.assertRaises(ValueError, compare_pair, 'A' * 64, 'B' * 64)


if __name__ == '__main__':
    unittest.main()
