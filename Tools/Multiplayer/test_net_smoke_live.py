import tempfile
import unittest
from pathlib import Path
from compare_net_smoke_live import SCRIPT, compare_live


def order(index, name, revision):
    reason = {'foreign': 3, 'stale': 4, 'missing_apartment': 12}.get(name, 0)
    status = f'id={index} tick=99 accepted={int(not reason)} reason={reason} rev={0 if reason else revision}'
    return ([f'LIVE sent name={name} id={index} at=50', 'LIVE effect seat=2 at=100 '+status],
            ['LIVE receipt at=200 '+status])


class LiveTests(unittest.TestCase):
    def test_orders_and_owner(self):
        host, guest = ['LIVE research paid=1 private=1'], []
        for i, name in enumerate(SCRIPT, 1):
            sent, received = order(i, name, i)
            host.extend(sent)
            guest.extend(received)
        for i in range(1, 14):
            sample = (f'LIVE frame rev={i} digest=d{i} balances=1:4, metal={1000-i*4} jobs={int(i==9)} orders={int(i==4)*2} '
                      f'pending={int(i==10)} done={int(i>=11)} leaks=0 at=300 matches=1')
            host.append(sample)
            guest.append(sample)
        guest[9:9] = ['LIVE wallet rev=2 checked=3 drift=0'] * 30
        for case in ('OwnerLive', 'OrdersLive'):
            if case == 'OrdersLive':
                for i, name in enumerate(('enter', 'evacuate', 'missing_apartment'), 10):
                    sent, received = order(i, name, i)
                    host.extend(sent)
                    guest[-1:-1] = received
                guest[-1:-1] = ['WORLD side=client refused=0']
                for peer in host, guest:
                    peer[-1:-1] = ['LIVE window soldier=7 version=1 building=10 socket=3 at=160',
                                   'LIVE window soldier=7 version=2 building=0 socket=0 at=290']
                refused = next(x for x in guest if x.startswith('LIVE receipt ') and 'id=12 ' in x)
                for bad in (guest + [refused], [x for x in guest if x != refused],
                            [x.replace('reason=12', 'reason=0') for x in guest],
                            [x.replace('refused=0', 'refused=1') for x in guest],
                            guest + ['LIVE receipt id=0 local=1 reason=12']):
                    with self.assertRaises(ValueError):
                        compare_live(host, bad, case, None, 'r', False)
                for broken in ('socket=0', 'socket=4', 'socket=3 at=2000160'):
                    with self.assertRaises(ValueError):
                        compare_live(host, [x.replace('socket=3 at=160', broken if 'at=' in broken else broken+' at=160') for x in guest], case, None, 'r', False)
            compare_live(host, guest, case, None, 'r', False)
            with self.assertRaisesRegex(ValueError, 'paint p95_us'):
                compare_live(host + ['LIVE cost paint_budget_us=15 paint_p95_us=15.1 frames=256'],
                             guest, case, None, 'r', False)
            for pos, original, broken in [(9, 'drift=0', 'drift=1'), (0, 'reason=3', 'reason=0'), (2, 'at=200', 'at=1100000'),
                                          (3, 'tick=99', 'tick=100'), (-1, 'balances=', 'balances=9'), (-1, 'metal=', 'metal=9'),
                                          (-1, 'leaks=0', 'leaks=1'), (8, 'accepted=1', 'accepted=0')]:
                bad = guest.copy()
                bad[pos] = bad[pos].replace(original, broken)
                with self.assertRaises(ValueError):
                    compare_live(host, bad, case, None, 'r', False)
            with self.assertRaises(ValueError):
                compare_live(host, guest + ['LIVE drift rev=2 resource=1 expected=4 actual=5'], case, None, 'r', False)
            for field in ('jobs=1', 'orders=2', 'pending=1', 'done=1'):
                broken = [[x.replace(field, field[:-1]+'0') for x in side] for side in (host, guest)]
                with self.assertRaises(ValueError):
                    compare_live(*broken, case, None, 'r', False)

    def test_cells(self):
        cells = [f'LIVE cells x=5 y=10 bits=7 sources=3 mine={int(i>=5)} at={i*1000000}' for i in range(13)]
        host = cells + ['LIVE reveal at=5000000']
        compare_live(host, cells, 'VisionLive', None, 'r', True)
        compare_live(host, cells + ['LIVE cells x=5 y=10 bits=7 sources=3 mine=0 at=4699999',
                                    'LIVE registering sources=1 mine=0 at=10'], 'VisionLive', None, 'r', False)
        with self.assertRaises(ValueError):
            compare_live(host, cells + ['LIVE registering sources=1 mine=1 at=10'], 'VisionLive', None, 'r', False)
        with self.assertRaisesRegex(ValueError, 'unpaired'):
            compare_live(host, cells + ['LIVE cells x=5 y=10 bits=7 sources=3 mine=0 at=4999999'],
                         'VisionLive', None, 'r', False)
        with self.assertRaises(ValueError):
            compare_live(*[[x.replace('bits=7', 'bits=31') for x in side] for side in (host, cells)],
                         'VisionLive', None, 'r', True)
        for before, after in [('mine=0', 'mine=1'), ('mine=1', 'mine=0'), ('bits=7', 'bits=5'), ('sources=3', 'sources=2')]:
            with self.assertRaises(ValueError):
                compare_live(host, [x.replace(before, after) for x in cells], 'VisionLive', None, 'r', True)

    def test_replacement_and_timeout(self):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder/'process.txt').write_text('run=x pid=4 utc=1000 replacement=5')
            first = ['LIVE initial pid=4 run=x failures=0 checks=15 digests=20']
            host = ['LIVE kill at=1', 'LIVE paused at=10 utc=50001000 sim=1 tick=30 deadline=12000010',
                    'LIVE continued tick=120 distance=400']
            timeout = host + ['LIVE takeover tick=31', 'LIVE effect seat=1 accepted=1 tick=32',
                              'LIVE release tick=30 sim=1 world=1 proof=delegated at=12000020']
            compare_live(timeout, first, 'ResumeTakeover', folder, 'x', False)
            with self.assertRaises(ValueError):
                compare_live(timeout[:-1]+[timeout[-1].replace('12000020','100')], first, 'ResumeTakeover', folder, 'x', False)
            release = 'LIVE release tick=30 sim=1 world=1 generation=2 complete=1 at=30 target=29 proof='+'a'*64
            sent, reply = order(1, 'return', 2)
            guest = first + ['LIVE recovery pid=5 ok=1', release, 'LIVE input generation=2 enabled=1', 'LIVE frame rev=2 at=300'] + reply
            host += [release] + sent
            for side, origin in ((host, 'local'), (guest, 'replicated')):
                side.extend(['LIVE pits count=1', 'LIVE pit turret=Flak88 owner=3 expected=3 bound=Pit'])
                side.append('LIVE mission schema=1 tick=30 sim=1 valid=1')
                side.append('DIGEST t=5')
                for i in (1, 2):
                    side.append(f'UNIT t=5 key=N:{i} class=Ger_Vehicle_PanzerII_Luchs_C origin={origin} '
                                f'owner={i} x=4 y=5 z=6 yaw=0 hp=100 alive=1')
            compare_live(host, guest, 'ResumeProcess', folder, 'x', False)
            with self.assertRaisesRegex(ValueError, 'return did not release.*section'):
                compare_live(timeout, first + ['LIVE recovery pid=5 ok=1', 'LIVE snapshot section=1 status=repair'],
                             'ResumeProcess', folder, 'x', False)
            for before, after in [('enabled=1', 'enabled=0'), ('schema=1', 'schema=2'), ('owner=3', 'owner=2'), ('pid=5', 'pid=4'), ('complete=1', 'complete=0'), ('proof=a', 'proof=b'),
                                  ('hp=100', 'hp=101'), ('x=4', 'x=55'), ('ok=1', 'ok=0'), ('at=30 target', 'at=110000 target')]:
                with self.assertRaises(ValueError):
                    compare_live(host, [x.replace(before, after) for x in guest], 'ResumeProcess', folder, 'x', False)
