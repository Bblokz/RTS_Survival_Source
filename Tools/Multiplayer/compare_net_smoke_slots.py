"""Check S3 rows after S1 has verified the run, ordered envelope, errors and both summaries."""
import hashlib
import struct

CASES = ('Slots', 'SlotsCamo', 'SlotsOff')
CLEAR = '0,0,0,0'
GREEN = '5,50,3,100'
GREY = '50,50,50,100'


def fixture_digest(case):
    enemy = 3 if case == 'Slots' else 0
    revision, guest_colour = (10, 4) if case == "Lobby" else (1, 2)
    rows = ((1, 1, 1, 1, 1, 1), (2, 1, 1, 2, guest_colour, 2), (3, 2, 2, 255, enemy, 0))
    table = struct.pack('<IBB', revision, 7, 3) + b''.join(struct.pack('<BBBBBI', *row) for row in rows)
    return hashlib.sha256(table).hexdigest().upper()


def criteria(case, side):
    if case not in CASES or side not in ('host', 'client'):
        raise ValueError('slot case or side')
    paint = (CLEAR, '80,2,2,100', '2,10,85,100', GREEN if case == 'Slots' else CLEAR)
    result = dict(SlotViewer='1' if side == 'host' else '2', SlotActive='7', SlotHuman='3', SlotPoints='1',
                  SlotTrace_2_3='1', SlotTrace_3_2='1', SlotTrace_1_2='0', SlotTrace_2_1='0', SlotTrace_2_0='1')
    if case == 'Slots':
        result.update(SlotLiveSoldier='1', SlotLiveHull='1', SlotLiveChildren='1', SlotGlass='1')
    if side == 'host':
        result['SlotGrid'] = '3'
    for source in range(4):
        for target in range(4):
            hostile = (source == 3) != (target == 3)
            result[f'SlotPair_{source}_{target}'] = '00' if not source or not target else '10' if hostile else '01'
    for family in ('Hull', 'Infantry', 'Weapon', 'Building', 'Capture'):
        for owner in (range(3, -1, -1) if family == 'Capture' else range(1, 4)):
            result[f'SlotPaint_{family}_{owner}'] = paint[owner]
            result[f'SlotIcon_{family}_{owner}'] = GREY if owner == 3 and paint[owner] == CLEAR else paint[owner]
    return result


def compare_slots(rows, case, side, mode):
    if str(mode) != ('0' if case == 'SlotsOff' else '1'):
        raise ValueError('slot event mode')
    pending = criteria(case, side)
    digest = None
    captures = []
    for row in rows:
        key = row['check']
        if not key.startswith('Slot'):
            continue
        if key == 'SlotDigest':
            if digest or row['observed'] != fixture_digest(case):
                raise ValueError('slot digest')
            digest = want = row['observed']
        else:
            want = pending.pop(key, None)
        if want is None or row['observed'] != want or row['expected'] != want:
            raise ValueError(f'{side} {key} expected {want} received {row["observed"]}')
        if '_Capture_' in key:
            captures.append(key)
    if pending or not digest:
        raise ValueError(f'incomplete slots {side} {sorted(pending)}')
    order = [f'Slot{kind}_Capture_{owner}' for owner in (3, 2, 1, 0) for kind in ('Paint', 'Icon')]
    if captures != order:
        raise ValueError('slot capture order')
    return digest


def compare_pair(host_digest, client_digest):
    if not host_digest or host_digest != client_digest:
        raise ValueError('slot table mismatch')
