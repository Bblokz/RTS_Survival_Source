"""Offline regression checks for M2 smoke decisions."""
import unittest

from compare_net_smoke_deaths_states import compare
from compare_net_smoke_soldier_position import SoldierErrors, entry_repair_of


class SoldierPosition(unittest.TestCase):
    def test_age(self):
        for stamp, bound in ((10, 200), (9.9, 250), (9.7, 350), (1, 350)):
            self.assertEqual(entry_repair_of(dict(t=10, entry_t=stamp), 500), (stamp, bound))
        for stamp in (-1, 11, 'nan', 'inf', 'bad'):
            self.assertIsNone(entry_repair_of(dict(t=10, entry_t=stamp), 500))

    def test_loss(self):
        found = SoldierErrors()
        host = ((0, 0, 0), 0, 500, True, 0, 'unseen', None)
        row = dict(t=10, x=468.4, y=0, z=0, yaw=0, spd=6980.8)
        found.add(7, host, row, 'Q:7:4', True)
        self.assertEqual(found.missing_entry_times, 1)
        self.assertEqual(found.unseen_known[7], [468.4])
        self.assertEqual(len(found.over_travel_cap), 1)
        row.update(x=350, entry_t=9)
        found.add(7, host, row, 'Q:7:4', True)
        self.assertEqual(found.unseen_late['Q:7:4', 9], [(350, 350)])
        self.assertEqual(len(found.over_travel_cap), 1)
        found.add(7, host, row, 'Q:7:4', False)
        found.add(7, host[:5] + ('seen', None), row, 'Q:7:4', True)
        self.assertEqual(found.seen[7], [350])
        self.assertEqual(found.unseen_known[7], [468.4, 350])


class DeathsAndStates(unittest.TestCase):
    def test_delivery(self):
        deaths = 'cookoff engine plain aircraft expansion infantry mine'.split()
        names = deaths + 'damage capture garrison team truck building'.split()
        keys = dict(zip(names, range(1, len(names)+1)))
        host = [f'RTS_NET_SMOKE EV_FIXTURE name={name} key={key}' for name, key in keys.items()]
        events = []

        def send(name, field, *values):
            for value in values:
                events.append(f'RTS_NET_SMOKE EV_STATE key={keys[name]} field={field} data={value}')

        for name in deaths:
            send(name, -1, '01020304')
        send('damage', 0, '011E00')
        send('damage', 1, '026400')
        for field in (3, 5, 6):
            send('damage', field, f'{1 << field:02X}00', f'{1 << field:02X}01')
        send('capture', 8, '80020101000100')
        send('garrison', 7, f"8001{keys['building']:02X}")
        send('team', 6, '4004', '4006')
        send('truck', 6, '4000', '4001')
        host.extend(events)
        compare(host, events)
        for incomplete in (events[1:], events[:-1], events + events[:1]):
            with self.assertRaises(ValueError):
                compare(host, incomplete)


if __name__ == '__main__':
    unittest.main()
