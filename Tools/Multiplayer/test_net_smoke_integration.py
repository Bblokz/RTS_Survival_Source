"""Cross-stage control header and hostile spectator checks."""
from pathlib import Path
import re
import unittest
import tempfile

from start_model import packet
from test_net_smoke_m3 import fixture
from compare_net_smoke_m3 import compare, read


def guard(side):
    lines = fixture(side, 'OrderGuard')
    seq = sum(line.startswith('M3 ') for line in lines)

    def row(body):
        nonlocal seq
        seq += 1
        lines.insert(-1, f'M3 run=test case=OrderGuard side={side} round=1 generation=1 tick=200 '
                         f'host_ms=27000 sequence={seq} check={body}')

    if side == 'client':
        row('GuardFlood expected=bounded observed=bounded')
        row('GuardRequest expected=1 observed=1')
    row('GuardDenial expected=Foreign observed=Foreign request=1 accepted=0 reason=3 effect_tick=201')
    return lines


class IntegrationTests(unittest.TestCase):
    def test_control_headers(self):
        names = """Prepare ManifestPart Probe Echo Ready Arm Armed Commit Seen Abort Anchor Confirm
            SlotTable SlotsApplied Present Loaded OrderBind OrderUnbind OrderPart OrderReceipt
            ReceiptQuery ReceiptReply OwnerBegin OwnerRows OwnerEnd OwnerDelta OwnerApplied NeedOwnerBaseline
            OwnerNotice VisionChange MineView ResumePlannedDrop Life PauseState Rights ResumeInventory
            SnapshotBegin SnapshotPart SnapshotReceipt SectionApplied ReplaceSection SnapshotEnd SnapshotApplied NeedMissionFull CoopFilmVote"""
        root = Path(__file__).resolve().parents[2]
        link = (root / 'RTS_Survival/Game/Net/Start/RTSMatchLink.h').read_text(encoding='utf8')
        enum = link.split('enum class ERTSControl')[1].split('};')[0]
        self.assertEqual(re.findall(r'(\w+)\s*=\s*(\d+)', enum),
                         [(name, str(i)) for i, name in enumerate(names.split(), 1)])
        for kind in range(17, 46):
            self.assertEqual(packet(kind, b'\xab').hex(),
                             f'{kind:02x}01010000000200000003000000040000000100000001000000010001000000ab')

    def test_wallet(self):
        def wallet(side):
            lines = fixture(side, 'OwnerWire')
            seq = sum(line.startswith('M3 ') for line in lines)
            for i, (kind, revision, metal) in enumerate([('AlliedSource', 1, 0), ('WalletApplied', 1, 10000),
                    ('WalletGap', 1, 10000), ('WalletApplied', 3, 9963), ('WalletApplied', 4, 10000)], 1):
                lines.insert(-1, f'M3 run=test case=OwnerWire side={side} round=1 generation=1 tick=200 '
                              f'host_ms=27000 sequence={seq+i} check={kind} expected={revision} observed={revision} '
                              f'metal={metal} capacity=10000 digest={str(revision)*64}')
            return lines
        host, client = wallet('host'), wallet('client')
        compare(host, client, 'OwnerWire', 'test')
        for original, replacement in [('WalletGap', 'WalletApplied'), ('metal=9963', 'metal=9964'),
                                      ('AlliedSource', 'WalletGap'), ('digest=333', 'digest=AAA'),
                                      ('capacity=10000', 'capacity=9999'), ('observed=4', 'observed=5')]:
            with self.subTest(original=original), self.assertRaises(ValueError):
                compare(host, [line.replace(original, replacement) for line in client], 'OwnerWire', 'test')

    def test_expected_resume_callbacks(self):
        stamp = '[2026.12.19-09.00.00:123][ 10]'
        marker = stamp + 'LogTemp: Display: RTS_NET_SMOKE RETURN_CALLBACK run=test case=Resume kind=Lost\n'
        callback = (stamp + 'LogNet: Error: UEngine::BroadcastNetworkFailure: FailureType = ConnectionLost, '
                    'ErrorString = Your connection to the host has been lost., '
                    'Driver = Name:GameNetDriver Def:GameNetDriver IpNetDriver_1\n')
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'client.log'
            log.write_text(callback + marker)
            read(Path(folder), 'client', {}, 'Resume', 'test')
            for bad in [callback, callback * 2 + marker, callback + marker.replace('10]', '11]'),
                        callback + marker.replace('Lost', 'Closed'), callback.replace('lost.', 'gone.') + marker]:
                log.write_text(bad)
                with self.assertRaises(ValueError):
                    read(Path(folder), 'client', {}, 'Resume', 'test')

    def test_guard(self):
        host, client = guard('host'), guard('client')
        compare(host, client, 'OrderGuard', 'test')
        for original, replacement in [('observed=Foreign', 'observed=unexpected'), ('reason=3', 'reason=2'),
                                      ('effect_tick=201', 'effect_tick=202'), ('accepted=0', 'accepted=1'),
                                      ('tick=200', 'tick=0'), ('GuardRequest', 'GuardDenial'), ('observed=bounded', 'observed=failed')]:
            with self.subTest(original=original), self.assertRaises(ValueError):
                compare(host, [line.replace(original, replacement) for line in client], 'OrderGuard', 'test')


if __name__ == '__main__':
    unittest.main()
