"""Independent model of the runtime actor records of the state channel (FRTSNetRuntimeActorWire), of the two
extras a state can carry (FRTSNetComponentLookWire, FRTSNetLinePieceWire) and of the world message that carries
a record (FRTSNetWorldRecordWire, format 7, record kind 3), for the known values of
RTSNetRuntimeActorRecordsTests.cpp. Written from the format descriptions in the headers, not from the C++
writers: numbers are built with struct and by string formatting of binary digits.

    python runtime_actor_records_model.py           prints the known bytes and the sizes the design note quotes
    python runtime_actor_records_model.py --check   compares them with the bytes written into the C++ test"""
import re
import struct
import sys
from pathlib import Path

WORLD_FORMAT_VERSION = 7
WORLD_KIND_RUNTIME_ACTOR = 0x03

RECORD_CLASS, RECORD_SPAWNED, RECORD_STATE, RECORD_REMOVED, RECORD_MAP_ACTOR_OWNER = 1, 2, 3, 4, 5
KIND_BUILDING_EXPANSION, KIND_FIELD_CONSTRUCTION, KIND_FIELD_TRENCH = 1, 5, 11
KIND_FOLLOWER, KIND_CARGO_TRAIN, KIND_TRENCH_POSITION = 13, 14, 15

FLAG_PITCH_ROLL, FLAG_SCALE, FLAG_OWNER, FLAG_LIFE, FLAG_EXTRA, FLAG_HIDDEN, FLAG_MOVING = 1, 2, 4, 8, 16, 32, 64


def number(value):
    """Seven bits per byte, lowest group first, top bit set on every byte but the last."""
    digits = format(value, 'b')
    digits = digits.zfill(-(-len(digits) // 7) * 7)
    groups = [digits[i:i + 7] for i in range(0, len(digits), 7)][::-1]
    return [int(('1' if i < len(groups) - 1 else '0') + g, 2) for i, g in enumerate(groups)]


def text(value):
    raw = list(value.encode('utf-8'))
    return number(len(raw)) + raw


def int32(value):
    return list(struct.pack('<i', value))


def uint16(value):
    return list(struct.pack('<H', value))


def int16(value):
    return list(struct.pack('<h', value))


def int8(value):
    return list(struct.pack('<b', value))


def state(location, yaw, pitch_roll=None, scale=None, owner=0, life=None, extra=None, hidden=False, moving=False):
    """Flags, three int32, yaw, then by flag: pitch and roll; scale; owner; status, progress, level; extra."""
    flags = 0
    flags |= FLAG_PITCH_ROLL if pitch_roll else 0
    flags |= FLAG_SCALE if scale else 0
    flags |= FLAG_OWNER if owner else 0
    flags |= FLAG_LIFE if life else 0
    flags |= FLAG_EXTRA if extra else 0
    flags |= FLAG_HIDDEN if hidden else 0
    flags |= FLAG_MOVING if moving else 0
    out = [flags] + int32(location[0]) + int32(location[1]) + int32(location[2]) + uint16(yaw)
    if pitch_roll:
        out += uint16(pitch_roll[0]) + uint16(pitch_roll[1])
    if scale:
        out += uint16(scale[0]) + uint16(scale[1]) + uint16(scale[2])
    if owner:
        out += [owner]
    if life:
        out += list(life)
    if extra:
        out += number(len(extra)) + list(extra)
    return out


def class_body(class_number, path):
    return [RECORD_CLASS] + number(class_number) + text(path)


def spawned_body(actor_id, kind, class_number, state_bytes):
    return [RECORD_SPAWNED] + number(actor_id) + [kind] + number(class_number) + state_bytes


def state_body(actor_id, state_bytes):
    return [RECORD_STATE] + number(actor_id) + state_bytes


def piece_changes(actor_id, pairs):
    return [6] + number(actor_id) + [byte for pair in pairs for byte in pair]


def removed_body(actor_id):
    return [RECORD_REMOVED] + number(actor_id)


def map_actor_owner_body(level, name, owner):
    return [RECORD_MAP_ACTOR_OWNER] + text(level) + text(name) + [owner]


def component_looks(looks):
    """Count, then per look: flags, name number, [mesh number], [material number], [3 int16], [3 uint16]."""
    out = [len(looks)]
    for look in looks:
        flags = 0
        flags |= 0x01 if look.get('mesh') else 0
        flags |= 0x02 if look.get('material') else 0
        flags |= 0x04 if look.get('clears') and not look.get('material') else 0
        flags |= 0x08 if 'location' in look else 0
        flags |= 0x10 if 'scale' in look else 0
        flags |= 0x20 if 'index' in look else 0
        flags |= 0x40 if 'rotation' in look else 0
        out += [flags] + number(look.get('index', look.get('name')))
        if look.get('mesh'):
            out += number(look['mesh'])
        if look.get('material'):
            out += number(look['material'])
        if 'location' in look:
            out += int16(look['location'][0]) + int16(look['location'][1]) + int16(look['location'][2])
        if 'scale' in look:
            out += uint16(look['scale'][0]) + uint16(look['scale'][1]) + uint16(look['scale'][2])
        for angle in look.get('rotation', ()):
            out += uint16(angle)
    return out


def line_pieces(header, pieces):
    """Count, header, then 16 bytes per piece."""
    out = [len(pieces), header]
    for piece in pieces:
        out += [piece['type'], piece['state']]
        out += int16(piece['location'][0]) + int16(piece['location'][1]) + int16(piece['location'][2])
        out += uint16(piece['yaw']) + int8(piece['pitch']) + int8(piece['roll'])
        out += uint16(piece['length_scale']) + uint16(piece['rise'])
    return out


def world_message(bodies):
    out = [WORLD_FORMAT_VERSION]
    for body in bodies:
        out += [WORLD_KIND_RUNTIME_ACTOR] + number(len(body)) + body
    return out


MINE_CLASS = '/Game/RTS_Survival/Blueprints/FieldConstructions/Mines/BP_AntiTankMine.BP_AntiTankMine_C'


def known():
    cases = {}
    car = number(300) + number(0) + state((100000, -20, 2), 0x4000)
    car += number(7) + number(128) + state((98000, -20, 2), 0x4000)
    cases['Train'] = spawned_body(1, KIND_CARGO_TRAIN, 2, state((0, 0, 0), 0, owner=3, life=(1, 0, 0), extra=car))
    link = number(200) + number(300) + [2] + number(500)
    cases['Position'] = spawned_body(1, KIND_TRENCH_POSITION, 2, state((0, 0, 0), 0, owner=2, life=(1, 0, 0), extra=link))
    flight = state((100000, -45000, 4300), 0) + state((60000, -30000, 250), 0)
    cases['Glider'] = spawned_body(1, KIND_FOLLOWER, 2,
                                   state((0, 0, 0), 0, owner=1, life=(5, 0, 0), moving=True, extra=flight))
    cases['ClassBody'] = class_body(3, '/Game/Units/Pit.Pit_C')
    # A mine: place, facing and owner, nothing else.
    mine_state = state((120000, -45000, 310), 0x4000, owner=2)
    cases['SpawnedMineBody'] = spawned_body(200, KIND_FIELD_CONSTRUCTION, 3, mine_state)
    # An expansion under construction: status 3 (being built), progress 128, no level.
    cases['SpawnedExpansionBody'] = spawned_body(7, KIND_BUILDING_EXPANSION, 1,
                                                 state((-2500, 98000, 0), 0xC000, owner=1, life=(3, 128, 0)))
    # Every field at once, negative place, an extra of three bytes.
    cases['FullStateBody'] = state_body(300, state((-1, 2147483647, -2147483648), 0xFFFF, pitch_roll=(0x0100, 0xFF00),
                                                   scale=(1500, 1000, 250), owner=4, life=(0x84, 255, 3),
                                                   extra=[0xAA, 0xBB, 0xCC], hidden=True, moving=True))
    cases['RemovedBody'] = removed_body(16384)
    cases['MapActorOwnerBody'] = map_actor_owner_body('/Game/Maps/Sub_A', 'BP_SupplyPoint_2', 2)
    cases['PersistentOwnerBody'] = map_actor_owner_body('', 'BP_SupplyPoint_2', 0)
    cases['PieceChanges'] = piece_changes(300, [(0, 2), (1, 1)])
    cases['IndexedLook'] = component_looks([{'index': 1, 'mesh': 6, 'rotation': (0, 16384, 0)}])
    cases['Looks'] = component_looks([
        {'name': 5, 'mesh': 6, 'material': 7, 'location': (0, 0, -150), 'scale': (1000, 1000, 1000)},
        {'name': 200, 'clears': True},
        {'name': 9, 'location': (-32767, 32767, 12), 'scale': (0, 65535, 2500)},
    ])
    cases['LinePieces'] = line_pieces(0x81, [
        {'type': 2, 'state': 2, 'location': (0, 0, 0), 'yaw': 0x2000, 'pitch': 0, 'roll': 0, 'length_scale': 1000, 'rise': 25},
        {'type': 7, 'state': 1, 'location': (250, -433, 18), 'yaw': 0xE000, 'pitch': -12, 'roll': 127, 'length_scale': 1150,
         'rise': 600},
    ])
    cases['WorldMessage'] = world_message([cases['ClassBody'], cases['SpawnedMineBody'], cases['RemovedBody']])
    return cases


def sizes():
    """The byte counts the design note quotes."""
    mine_state = state((120000, -45000, 310), 0x4000, owner=2)
    mine = spawned_body(200, KIND_FIELD_CONSTRUCTION, 3, mine_state)
    per_mine_in_message = 1 + len(number(len(mine))) + len(mine)
    class_record = class_body(3, MINE_CLASS)
    burst = 200 * per_mine_in_message + 1 + len(number(len(class_record))) + len(class_record)
    with_path_each = 200 * (per_mine_in_message + len(text(MINE_CLASS)))
    trench = state_body(40, state((0, 0, 0), 0, owner=1, extra=line_pieces(0, [
        {'type': 1, 'state': 0, 'location': (0, 0, 0), 'yaw': 0, 'pitch': 0, 'roll': 0, 'length_scale': 1000, 'rise': 30}] * 10)))
    return {
        'mine spawn record body': len(mine),
        'mine spawn record in a world message': per_mine_in_message,
        '200 mines, class told once': burst,
        '200 mines, world messages of 900 bytes': -(-burst // 900),
        '200 mines, class path in every record': with_path_each,
        'removed record in a world message': 2 + len(removed_body(200)),
        'expansion spawn record body': len(known()['SpawnedExpansionBody']),
        'expansion state record body': len(state_body(7, state((-2500, 98000, 0), 0xC000, owner=1, life=(3, 128, 0)))),
        'trench of 10 pieces, state record body': len(trench),
    }


def as_cpp(data):
    return ', '.join('0x%02X' % b for b in data)


def check(test_path):
    source = Path(test_path).read_text(encoding='utf-8')
    failures = 0
    for name, data in known().items():
        match = re.search(r'const uint8 Known%s\[\] = \{([^}]*)\};' % re.escape(name), source)
        found = [int(token, 16) for token in re.findall(r'0x[0-9A-Fa-f]{2}', match.group(1))] if match else None
        ok = found == data
        failures += 0 if ok else 1
        print('%-22s %s' % (name, 'same' if ok else 'DIFFERENT (test has %s)' % ('nothing' if found is None else len(found))))
    return failures


def main():
    if '--check' in sys.argv:
        test_path = (Path(__file__).resolve().parents[2]
                     / 'RTS_Survival/Game/Net/State/Tests/RTSNetRuntimeActorRecordsTests.cpp')
        return 1 if check(test_path) else 0
    for name, data in known().items():
        print('\tconst uint8 Known%s[] = {%s};' % (name, as_cpp(data)))
    for name, value in sizes().items():
        print('# %-45s %d' % (name, value))
    return 0


if __name__ == '__main__':
    sys.exit(main())
