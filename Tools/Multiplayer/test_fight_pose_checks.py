"""Exact fight snapshots, including cases previously judged by animation-specific rules."""
import unittest
from collections import defaultdict

from fight_pose_checks import pose_checks, quiet_window


class FightPoseChecks(unittest.TestCase):
    def setUp(self):
        self.host = defaultdict(list)
        self.client = defaultdict(list)
        self.host['FIGHT_HISTORY'].append(dict(through='129'))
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

    def late_change(self, converged):
        self.host['FIGHT_SENT'].extend([dict(key='257', stamp='104803', combat='00'),
                                        dict(key='257', stamp='104905', combat='00')])
        self.host['FIGHT_UNIT'][1].update(combat='00')
        self.client['FIGHT_UNIT'][1].update(applied='00', applied_ms='104803')
        follow = dict(key='257', sample='31', sample_t='107.804', combat='00')
        self.host['FIGHT_UNIT'].append(follow)
        self.client['FIGHT_UNIT'].append(dict(follow, applied='00', applied_ms='104803'))
        if not converged:
            self.client['FIGHT_UNIT'][-1].update(combat='8002')
        self.host['FIGHT_SENT'].append(dict(key='257', stamp='110000', combat='882D8022'))
        self.client['FIGHT_UNIT'][2].update(applied_ms='110000')

    def test_late_change_converges(self):
        self.late_change(True)
        self.assertIn('257@107803', self.check_samples([])[1])
        self.client['FIGHT_UNIT'].pop()
        self.check_samples(['settled_state'])

    def test_late_change_does_not_converge(self):
        self.late_change(False)
        self.check_samples(['settled_state'])

    def test_three_followups_exhausted(self):
        self.late_change(True)
        for stamp, value, sample in [(106000, '01', '32'), (108000, '00', '33')]:
            self.host['FIGHT_SENT'].append(dict(key='257', stamp=str(stamp), combat=value))
            row = dict(key='257', sample=sample, sample_t=str(stamp/1000 + 3), combat=value)
            self.host['FIGHT_UNIT'].append(row)
            self.client['FIGHT_UNIT'].append(dict(row, applied=value, applied_ms=str(stamp)))
        self.check_samples(['settled_state'])

    def test_end_sample_needs_its_own_followup(self):
        self.host['FIGHT_SENT'].append(dict(key='257', stamp='118900', combat='00'))
        self.host['FIGHT_UNIT'][2].update(combat='00')
        self.client['FIGHT_UNIT'][2].update(applied='00', applied_ms='118900')
        self.check_samples(['end_state'])
        row = dict(sample='21', key='257', sample_t='121.905', combat='00')
        self.host['FIGHT_UNIT'].append(row)
        self.client['FIGHT_UNIT'].append(dict(row, applied='00', applied_ms='118900'))
        self.check_samples([])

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
