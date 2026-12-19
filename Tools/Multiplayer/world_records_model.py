"""Independent model of a world message of the state channel (FRTSNetWorldRecordWire, format 7) for the known
values of RTSNetWorldRecordsTests.cpp. Written from the format description in RTSNetWorldRecords.h, not from the
C++ writer: a length is little-endian base-128, built here by string formatting of the binary digits instead of
shifting.

    python world_records_model.py           prints the known bytes
    python world_records_model.py --check   compares them with the bytes written into the C++ test"""
import re
import sys
from pathlib import Path

FORMAT_VERSION = 7


def number(value):
    """Seven bits per byte, lowest group first, top bit set on every byte but the last."""
    digits = format(value, 'b')
    digits = digits.zfill(-(-len(digits) // 7) * 7)
    groups = [digits[i:i + 7] for i in range(0, len(digits), 7)][::-1]
    return [int(('1' if i < len(groups) - 1 else '0') + g, 2) for i, g in enumerate(groups)]


def text(value):
    raw = list(value.encode('utf-8'))
    return number(len(raw)) + raw


def class_in_use_record(path):
    return [0x01] + text(path)


def map_actor_removed_record(name, level=''):
    """The level's package name goes before the actor name; an empty one is the persistent level."""
    return [0x02] + text(level) + text(name)


def known():
    cases = {}
    message = [FORMAT_VERSION]
    message += class_in_use_record('/Game/Units/Tank.Tank_C')
    message += map_actor_removed_record('Rus_BXP_Pit_C_4')
    message += class_in_use_record('/Game/Units/Squad.Squad_C')
    cases['WorldMessage'] = message
    # A path of 200 bytes: its length takes two bytes on the wire.
    cases['LongPathMessage'] = [FORMAT_VERSION] + class_in_use_record('/Game/' + 'a' * 194)
    # A name outside ASCII: the length counts bytes of UTF-8, not characters.
    cases['UmlautNameMessage'] = [FORMAT_VERSION] + map_actor_removed_record('Träger_2')
    # The same actor name in two levels: two records, told apart by the level.
    cases['TwoLevelsMessage'] = ([FORMAT_VERSION] + map_actor_removed_record('Rus_BXP_Pit_C_4', '/Game/Maps/Sub_A')
                                 + map_actor_removed_record('Rus_BXP_Pit_C_4', '/Game/Maps/Sub_B'))
    # Slot 130, generation 2, amount 41, start -500 ms (zigzag).
    cases['PoolMessage'] = ([FORMAT_VERSION, 4] + text('/L') + text('P') + number(130)
                            + number(2) + number(41 + 1) + number(2 * 500 - 1))
    cases['MissionMessage'] = [FORMAT_VERSION, 7] + number(8) + [0]*8
    cases['DeathMessage'] = [FORMAT_VERSION, 6] + number((33 << 2) | 1)
    cases['ObjectMessage'] = [FORMAT_VERSION, 5] + number((99 << 2) | 3) + [2, 0x34, 0x12] + number(2) + [7, 8]
    return cases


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
        print('%-18s %s' % (name, 'same' if ok else 'DIFFERENT (test has %s)' % ('nothing' if found is None else len(found))))
    return failures


def main():
    if '--check' in sys.argv:
        test_path = Path(__file__).resolve().parents[2] / 'RTS_Survival/Game/Net/State/Tests/RTSNetWorldRecordsTests.cpp'
        return 1 if check(test_path) else 0
    for name, data in known().items():
        print('const uint8 Known%s[] = {%s};' % (name, as_cpp(data)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
