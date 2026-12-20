import unittest
from compare_coop_load import compare_load, lasting


def fixture():
    host = [f'LOAD_FORCE seat={i} soldiers=144 vehicles=24' for i in (1, 2)]
    host += [f'LOAD_TRAINED seat={i}' for i in (1, 2)]
    host += ['LOAD_END start=31000 ms=180000 active=1 built=2 trained=3 first=8 second=8']
    host += [f'LOAD_WAVE number={i} base=10 resolved=14' for i in (1, 2)]
    common = ['DRIVESITE host_camera has_ground=1 off_cm=1']*180
    common += [f'LOAD_VIEW ms={i*1000} shooter=7' for i in range(60, 70)]
    common += [f'FIGHT_UNIT sample={i} key=3 hp=6400 level=1 modules=0 combat=0' for i in (3, 2)]
    common += [f'FIGHT_TOTAL t={i} frames={i*60} presentation_frames={i*60} wire={i*80000} '
               f'move={i*50000} m2={i*11000} entries=0,{i},{i},{i},{i}, '
               'waiting=0 held=0 stalled_states=0 aim_closed=1 cease=1 events_ms=0.07 total_ms=0.39 presentation_ms=0.04' for i in range(1, 224)]
    common += [f'STRACK key={kind}{unit} cls={kind} t={i/5} lt={i/5} x={i*15} y=0 z=0 '
               f'w=1 driven=1 spd={75 if i < 60 else 0}'
               for kind in 'vs' for unit in range(11) for i in range(70)]
    return host+common, common


class LoadChecks(unittest.TestCase):
    def test_lasting(self):
        aim, health = ('3', 'combat'), ('4', 'hp')
        self.assertEqual({}, lasting({aim: ('8400', '8300')}, {aim: ('8500', '8400')}))
        self.assertEqual({health: ('90', '70')}, lasting({health: ('90', '80')}, {health: ('90', '70')}))

    def test_load(self):
        compare_load(*fixture())

    def test_failures(self):
        for side, before, after in (
            (0, 'soldiers=144', 'soldiers=143'), (0, 'resolved=14', 'resolved=10'),
            (0, 'second=8', 'second=0'), (0, 'built=2', 'built=0'), (0, 'ms=180000', 'ms=179999'),
            (0, 'events_ms=0.07', 'events_ms=0.081'), (0, 'total_ms=0.39', 'total_ms=0.41'),
            (1, 'presentation_ms=0.04', 'presentation_ms=0.051'), (1, 'off_cm=1', 'off_cm=201'),
            (0, 'aim_closed=1', 'aim_closed=0'), (1, 'held=0', 'held=1'),
            (0, 'LOAD_TRAINED seat=2', 'LOAD_TRAINED seat=1'),
            (1, 'LOAD_VIEW', 'hidden'),
            (1, 'z=0', 'z=100'), (1, 'hp=6400', 'hp=6000'), (1, 'key=3 ', 'key=4 ')):
            pair = list(fixture())
            pair[side] = [row.replace(before, after) for row in pair[side]]
            with self.subTest(field=before), self.assertRaises(ValueError):
                compare_load(*pair)
