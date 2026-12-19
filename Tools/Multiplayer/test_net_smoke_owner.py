import unittest

from compare_net_smoke_owner import compare_owner, compare_owner_pair, expected


def fixture(side):
    rows = []

    def add(key, value, **kwargs):
        rows.append(dict(side=side, check='Owner'+key, tick='1', expected=str(value),
                         observed=str(value), host_ms='100' if side == 'host' else '150', **kwargs))

    for name, count in expected(side).items():
        add(name, count)
    for i in range(20):
        add(f'Snapshot_{i+1}', f'{i+1:064X}', revision=str(i+3))
    for i in range(30):
        elapsed = 100*i + (0 if side == 'host' else 50)
        add(f'Timer_{i+1}', elapsed, stamp=str(1000+elapsed), revision=str(i+23), tech='4')
    return rows


class OwnerChecks(unittest.TestCase):
    def test_valid(self):
        compare_owner_pair(*(compare_owner(fixture(side), side) for side in ('host', 'client')))

    def test_every_check(self):
        for side in ('host', 'client'):
            rows = fixture(side)
            for i, row in enumerate(rows):
                for replacement in ([], [row, row], [dict(row, observed='9999999')]):
                    with self.assertRaises(ValueError, msg=row['check']):
                        compare_owner(rows[:i]+replacement+rows[i+1:], side)

    def test_cross_peer(self):
        left = compare_owner(fixture('host'), 'host')
        for key in left:
            for field, value in [('revision', '9999'), ('host_ms', '1101'), ('observed', 'B'*64)]:
                right = compare_owner(fixture('client'), 'client')
                right[key][field] = value
                with self.assertRaises(ValueError):
                    compare_owner_pair(left, right)
        right = compare_owner(fixture('client'), 'client')
        right['OwnerTimer_1']['stamp'] = '1150'
        right['OwnerSnapshot_1']['host_ms'] = '1100'
        compare_owner_pair(left, right)
        right['OwnerTimer_1']['stamp'] = '1151'
        with self.assertRaises(ValueError):
            compare_owner_pair(left, right)


if __name__ == '__main__':
    unittest.main()
