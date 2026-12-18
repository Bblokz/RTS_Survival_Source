"""Exact fight snapshots, including cases previously judged by animation-specific rules."""
import unittest
from collections import defaultdict

from fight_pose_checks import pose_checks, quiet_window


class FightPoseChecks(unittest.TestCase):
    def setUp(self):
        self.host = defaultdict(list)
        self.client = defaultdict(list)
        self.host['FIGHT_HISTORY'].append(dict(through='120'))
        self.host['FIGHT_STOP'].append(dict(stamp='100.005', ordered='2'))
        self.host['FIGHT_SENT'].append(dict(key='257', stamp='90237', combat='882D8022'))
        for sample, time in [('1', '90.4'), ('3', '105.01'), ('2', '119.01')]:
            row = dict(sample=sample, key='257', sample_t=time, combat='882D8022')
            self.host['FIGHT_UNIT'].append(row)
            self.client['FIGHT_UNIT'].append(dict(row, applied=row['combat'], applied_ms='90237'))

    def check_samples(self, expected):
        errors, info = [], []

        def require(ok, label, detail):
            if not ok:
                errors.append(label)

        pose_checks(self.host, self.client, require, info)
        quiet_window(self.host, require)
        self.assertEqual(errors, expected)
        return info

    def test_return_is_information_only(self):
        self.client['FIGHT_UNIT'][0].update(combat='882B8022', writer='CrewReload')
        self.assertIn('CrewReload', self.check_samples([])[0])
        self.client['FIGHT_UNIT'][0].update(combat='8003', applied='00', writer='EnterCover')
        self.assertIn('EnterCover', self.check_samples([])[0])

    def test_no_countdown_or_transition_exceptions(self):
        self.client['FIGHT_UNIT'][1].update(combat='882C8022')
        self.client['FIGHT_UNIT'][2].update(combat='8003', applied='00')
        self.check_samples(['settled_state', 'end_state'])

    def test_stamp_and_newest_due_publication(self):
        self.host['FIGHT_SENT'].append(dict(key='257', stamp='105011', combat='00'))
        self.check_samples(['end_state'])
        self.client['FIGHT_UNIT'][2].update(applied_ms='105011', combat='00', applied='00')
        self.host['FIGHT_UNIT'][2].update(combat='00')
        self.check_samples([])
        self.client['FIGHT_UNIT'][1].update(applied_ms='90238')
        self.check_samples(['settled_state'])

    def test_no_missing_or_duplicate_soldiers(self):
        self.client['FIGHT_UNIT'].append(self.client['FIGHT_UNIT'][1])
        self.check_samples(['settled_state'])
        self.client['FIGHT_UNIT'].clear()
        self.check_samples(['settled_state', 'end_state'])

    def test_unpublished_host_change(self):
        self.host['FIGHT_UNIT'][1].update(combat='882C8022')
        self.host['FIGHT_UNIT'][2].update(combat='00')
        self.check_samples(['settled_state', 'end_state'])

    def test_quiet_window(self):
        self.host['FIGHT_EVENT'].append(dict(type='3', stamp='103266'))
        self.check_samples([])
        self.host['FIGHT_EVENT'].append(dict(type='2', stamp='103266'))
        self.check_samples(['stand'])
        self.host['FIGHT_EVENT'].clear()
        self.host['FIGHT_ORDER'].append(dict(stamp='101'))
        self.check_samples(['stand'])


if __name__ == '__main__':
    unittest.main()
